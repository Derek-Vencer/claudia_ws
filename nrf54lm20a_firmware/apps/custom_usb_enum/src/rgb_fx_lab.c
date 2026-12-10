/* Dedicated low-priority worker. Legacy diagnostic and fast engine never own
 * the bus or SDB simultaneously. Main loop never waits for I2C or worker. */
#include "rgb_fx_lab.h"
#include "rgb_fx.h"
#include "rgb_physical_map.h"
#include "chroma.h"
#include "debug_hid.h"
#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>
#define NODE DT_NODELABEL(rgb_lab)
static const struct device *const bus=DEVICE_DT_GET(DT_PHANDLE(NODE,bus));
static const struct gpio_dt_spec sdb=GPIO_DT_SPEC_GET(NODE,enable_gpios);
static const uint8_t addresses[]={DT_PROP_BY_IDX(NODE,addresses,0),DT_PROP_BY_IDX(NODE,addresses,1),
    DT_PROP_BY_IDX(NODE,addresses,2),DT_PROP_BY_IDX(NODE,addresses,3)};
static uint8_t bank[3];
enum {FX_IDLE,FX_STARTING,FX_RUNNING,FX_STOPPING,FX_UNSAFE};
static struct k_spinlock guard;
static atomic_t cancelled;
K_SEM_DEFINE(wake,0,1);
static unsigned int state;
static struct fx_config config;
static struct fx_scene scene,snapshot;
static struct fx_image desired,committed;
static struct chroma_plan reset;
static uint32_t held[FX_S],frames,revision;
static uint16_t frame_ms,overruns;
static int last_error;
static int64_t expiry;
static bool clock_fast;
bool rgb_fx_quiet(void)
{
    k_spinlock_key_t k=k_spin_lock(&guard);bool q=state==FX_IDLE;k_spin_unlock(&guard,k);return q;
}
bool rgb_fx_running(void)
{
    k_spinlock_key_t k=k_spin_lock(&guard);bool q=state==FX_RUNNING;k_spin_unlock(&guard,k);return q;
}
void rgb_fx_stop(void)
{
    k_spinlock_key_t k=k_spin_lock(&guard);
    bool active=state!=FX_IDLE;
    if(active){atomic_set(&cancelled,1);if(state!=FX_UNSAFE)state=FX_STOPPING;}
    k_spin_unlock(&guard,k);
    if(active)k_sem_give(&wake);
}
void rgb_fx_keys(const uint32_t stable[8])
{
    uint32_t now=k_uptime_get_32();if(!now)now=1;
    k_spinlock_key_t k=k_spin_lock(&guard);
    for(unsigned int s=0;s<FX_S;++s){
        uint32_t down=stable[s]&~held[s];held[s]=stable[s];
        if(state==FX_RUNNING||state==FX_STARTING)
            for(unsigned int r=0;r<FX_R;++r)if(down&BIT(r))scene.press[s][r]=now;
    }
    k_spin_unlock(&guard,k);
}
static int wr(uint8_t a,uint8_t reg,uint8_t v)
{
    if(atomic_get(&cancelled))return -ECANCELED;
    uint8_t d[]={reg,v};return i2c_write(bus,d,sizeof(d),a);
}
static int rd(uint8_t a,uint8_t reg,uint8_t *v)
{
    if(atomic_get(&cancelled))return -ECANCELED;
    return i2c_write_read(bus,a,&reg,1,v,1);
}
static int check(uint8_t a,uint8_t reg,uint8_t want)
{
    uint8_t v=0;int rc=rd(a,reg,&v);return rc?rc:v==want?0:-EIO;
}
static int page(uint8_t a,uint8_t pg)
{
    int rc=wr(a,0xff,0xc5);return rc?rc:wr(a,0xfe,pg);
}
static int burst(uint8_t a,uint8_t reg,const uint8_t *v,unsigned int n)
{
    uint8_t d[37];
    if(!n||n>36u)return -EINVAL;
    if(atomic_get(&cancelled))return -ECANCELED;
    d[0]=reg;memcpy(d+1,v,n);return i2c_write(bus,d,n+1u,a);
}
static int bus_clock(bool fast)
{
    return i2c_configure(bus,I2C_MODE_CONTROLLER|I2C_SPEED_SET(fast?I2C_SPEED_FAST:I2C_SPEED_STANDARD));
}
static int start_hw(bool fast)
{
    if(!rgb_physical_map_valid())return -EINVAL;
    int rc=gpio_pin_set_dt(&sdb,0);if(rc)return rc;
    k_msleep(10);
    if(atomic_get(&cancelled))return -ECANCELED;
    clock_fast=fast; /* restore even if fast configure fails */
    if(fast){rc=bus_clock(true);if(rc)return rc;}
    uint8_t ack=0,v=0,media=0;
    for(unsigned int i=0;i<4u;++i){
        rc=rd(addresses[i],0x60,&v);
        if(!rc)ack|=(uint8_t)BIT(i);
        else if(atomic_get(&cancelled))return -ECANCELED;
    }
    rc=chroma_media_address(addresses,ack,&media);
    if(rc||media!=addresses[3])return rc?rc:-ENODEV;
    bank[0]=addresses[0];bank[1]=addresses[1];bank[2]=media;
    rc=chroma_reset_plan(&reset);if(rc)return rc;
    for(unsigned int i=0;i<3u;++i)
        for(size_t j=0;j<reset.count;++j){
            const struct chroma_op *o=&reset.ops[j];
            rc=o->read?check(bank[i],o->reg,o->value):wr(bank[i],o->reg,o->value);
            if(rc)return rc;
        }
    if(atomic_get(&cancelled))return -ECANCELED;
    rc=gpio_pin_set_dt(&sdb,1);if(rc)return rc;
    k_msleep(10);
    uint8_t scaling[18];memset(scaling,255,sizeof(scaling));
    for(unsigned int i=0;i<3u;++i){
        uint8_t a=bank[i],mode=i==2u?0xb2u:0x02u;
        if((rc=page(a,1))||(rc=wr(a,0x60,mode))||
           (rc=wr(a,0x61,CHROMA_GCC_LAB))||(rc=burst(a,0x49,scaling,sizeof(scaling)))||
           (rc=wr(a,0x60,(uint8_t)(mode|1u))))return rc;
    }
    k_msleep(10); /* preserve SSD-before-Update guard */
    for(unsigned int i=0;i<3u;++i){
        uint8_t a=bank[i];uint8_t mode=i==2u?0xb3u:0x03u;
        if((rc=page(a,1))||(rc=check(a,0x60,mode))||(rc=check(a,0x61,CHROMA_GCC_LAB)))return rc;
        for(unsigned int j=0;j<18u;++j)if((rc=check(a,(uint8_t)(0x49u+j),255u)))return rc;
    }
    memset(&committed,0,sizeof(committed));return 0;
}
static bool row_dirty(unsigned int chip,unsigned int row,bool first)
{
    return first||memcmp(desired.row[chip][row],committed.row[chip][row],fx_row_bytes(chip))!=0;
}
static int flush(bool first)
{
    uint8_t dirty=0;int rc;
    /* Page 0: CS1..14; page 1: CS15..18. U16 gaps are reserved:
     * write its nine valid bytes per row only. PWM low nibbles stay zero. */
    for(unsigned int i=0;i<3u;++i){
        unsigned int n=fx_row_bytes(i);
        for(unsigned int pg=0;pg<2u;++pg){
            unsigned int start=pg?14u:0u,end=pg?18u:14u;
            bool selected=false;
            for(unsigned int row=start;row<end;){
                if(!row_dirty(i,row,first)){++row;continue;}
                if(!selected){rc=page(bank[i],(uint8_t)pg);if(rc)return rc;selected=true;}
                unsigned int rows=1;
                if(i!=2u&&row+1u<end&&row_dirty(i,row+1u,first))rows=2;
                /* Copy the two C array rows explicitly into a bounded burst. */
                uint8_t data[36];memcpy(data,desired.row[i][row],n);
                if(rows==2u)memcpy(data+n,desired.row[i][row+1u],n);
                rc=burst(bank[i],(uint8_t)(1u+18u*(row-start)),data,n*rows);
                if(rc)return rc;
                dirty|=(uint8_t)BIT(i);row+=rows;
            }
        }
    }
    /* Stage all chips before sequential latching; hardware has no common latch. */
    for(unsigned int i=0;i<3u;++i)if(dirty&BIT(i)){
        if((rc=page(bank[i],1))||(rc=wr(bank[i],0xfd,0)))return rc;
    }
    committed=desired;return 0;
}
static void safe_off(int err)
{
    if(err==-ECANCELED)err=0;
    if(err)nrf54lm20a_usb_debug_printf("[RGB_FX] FAIL rc=%d",err);
    for(;;){
        int rc=gpio_pin_set_dt(&sdb,0);
        if(!rc&&clock_fast){rc=bus_clock(false);if(!rc)clock_fast=false;}
        k_spinlock_key_t k=k_spin_lock(&guard);
        if(!rc){
            last_error=err;state=FX_IDLE;config.mode=FX_OFF;
            k_spin_unlock(&guard,k);
            break;
        }
        last_error=rc;state=FX_UNSAFE;k_spin_unlock(&guard,k);
        if(!err)err=rc;
        k_msleep(100); /* do not release ownership unless SDB/clock are safe */
    }
    nrf54lm20a_usb_debug_printf("[RGB_FX] OFF rc=%d",err);
}
static void worker(void *a,void *b,void *c)
{
    ARG_UNUSED(a);ARG_UNUSED(b);ARG_UNUSED(c);
    for(;;){
        k_sem_take(&wake,K_FOREVER);
        k_spinlock_key_t k=k_spin_lock(&guard);
        bool active=state==FX_STARTING||state==FX_STOPPING;
        bool fast=config.fast!=0;k_spin_unlock(&guard,k);
        if(!active)continue;
        int rc=atomic_get(&cancelled)?-ECANCELED:start_hw(fast);
        if(rc){safe_off(rc);continue;}
        uint32_t epoch=k_uptime_get_32(),seen=UINT32_MAX;bool first=true;
        for(;;){
            int64_t begin=k_uptime_get();
            struct fx_config cfg;uint32_t rev;
            k=k_spin_lock(&guard);
            cfg=config;snapshot=scene;rev=revision;
            bool stop=atomic_get(&cancelled)||begin>=expiry;
            k_spin_unlock(&guard,k);
            if(stop){rc=0;break;}
            uint32_t now=(uint32_t)begin;if(seen!=rev){epoch=now;seen=rev;}
            fx_render(&desired,&snapshot,&cfg,now,now-epoch);
            rc=flush(first);if(rc)break;
            int64_t duration=k_uptime_get()-begin;
            unsigned int interval=(1000u+cfg.fps-1u)/cfg.fps;
            k=k_spin_lock(&guard);
            ++frames;frame_ms=(uint16_t)MIN(duration,65535);
            if(duration>interval&&overruns<UINT16_MAX)++overruns;
            if(!atomic_get(&cancelled))state=FX_RUNNING;
            k_spin_unlock(&guard,k);
            if(first){
                nrf54lm20a_usb_debug_printf("[RGB_MAP] id=%s positions=162 defaults=110",rgb_physical_map_id());
                nrf54lm20a_usb_debug_printf("[RGB_FX] READY clock=%u fps=%u frame_ms=%u GCC=%u",fast?400u:100u,cfg.fps,(unsigned int)duration,CHROMA_GCC_LAB);
            }
            first=false;
            if(duration<interval)k_sem_take(&wake,K_MSEC(interval-duration));
            else k_msleep(1); /* do not catch up in a tight loop */
        }
        safe_off(rc);
    }
}
K_THREAD_DEFINE(rgb_fx_thread,3072,worker,NULL,NULL,NULL,7,0,0);
static void reply(uint8_t cmd,int rc,uint8_t out[32])
{
    memset(out,0,32);out[0]='F';out[1]='X';out[2]=1;out[3]=cmd;
    k_spinlock_key_t k=k_spin_lock(&guard);
    out[4]=(uint8_t)state;out[5]=config.mode;out[6]=config.scope;out[7]=config.pct;
    out[8]=config.r;out[9]=config.g;out[10]=config.b;out[11]=config.fps;
    sys_put_le16(config.period,out+12);out[14]=config.fast;out[15]=CHROMA_STATIC_MAX_PERCENT;
    sys_put_le32((uint32_t)rc,out+16);sys_put_le32((uint32_t)last_error,out+20);
    sys_put_le32(frames,out+24);sys_put_le16(frame_ms,out+28);sys_put_le16(overruns,out+30);
    k_spin_unlock(&guard,k);
}
int rgb_fx_api(const uint8_t *q,size_t len,uint8_t out[32],bool available,bool can_start)
{
    if(!q||!out||len<2u||q[0]!=0xfa||q[1]<RGB_FX_SET||q[1]>RGB_FX_BIND)return -EINVAL;
    uint8_t cmd=q[1];int rc=0;bool launch=false;
    if(cmd==RGB_FX_INFO){}
    else if(cmd==RGB_FX_SET&&len>=3u&&!q[2])rgb_fx_stop();
    else if(!available)rc=-EBUSY;
    else if(cmd==RGB_FX_SET){
        if(len<12u)rc=-EINVAL;
        else{
            struct fx_config next={q[2],q[3],q[4],q[5],q[6],q[7],q[11],q[10],sys_get_le16(q+8)};
            if(!fx_config_valid(&next))rc=-EINVAL;
            else{
                int64_t until=k_uptime_get()+60000;
                k_spinlock_key_t k=k_spin_lock(&guard);
                if(state==FX_IDLE){
                    if(!can_start)rc=-EBUSY;
                    else{
                        atomic_clear(&cancelled);memset(scene.press,0,sizeof(scene.press));
                        frames=0;frame_ms=overruns=0;last_error=0;state=FX_STARTING;launch=true;
                    }
                }else if((state!=FX_RUNNING&&state!=FX_STARTING)||next.fast!=config.fast)rc=-EBUSY;
                if(!rc){config=next;expiry=until;++revision;}
                k_spin_unlock(&guard,k);
            }
        }
    }else{
        if(len<(cmd==RGB_FX_PIXEL?8u:9u)||!chroma_static_populated(q[2],q[3],q[4]))rc=-EINVAL;
        else{
            unsigned int i=q[2],w=q[3]-1u,g=q[4]-1u;
            k_spinlock_key_t k=k_spin_lock(&guard);
            if(state==FX_STOPPING||state==FX_UNSAFE)rc=-EBUSY;
            else if(cmd==RGB_FX_PIXEL)scene.custom[i][g][w]=(struct fx_color){q[5],q[6],q[7]};
            else if(q[5]==255u&&q[6]==255u)scene.layout[i][g][w]=(struct fx_binding){255u,255u,0u,0u,2u};
            else if(q[5]>=FX_R||q[6]>=FX_S||(q[5]==16u&&q[6]<4u)||q[7]>31u||q[8]>31u)rc=-EINVAL;
            else scene.layout[i][g][w]=(struct fx_binding){q[5],q[6],0u,0u,1u}; /* E9 geometry is immutable */
            k_spin_unlock(&guard,k);
        }
    }
    if(launch)k_sem_give(&wake);
    reply(cmd,rc,out);return 1;
}
