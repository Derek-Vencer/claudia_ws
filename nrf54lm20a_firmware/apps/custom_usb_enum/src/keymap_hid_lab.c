#include "keymap_hid_lab.h"
#include "profile_keymap.h"
#include "hid_report.h"
#include "debug_hid.h"
#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include NRF54LM20A_PRIVATE_KEYMAP_HEADER
#if NRF54LM20A_KEYMAP_STORAGE
#include "keymap_nv.h"
#endif

/* Explicit IDs preserve the keyboard bitmap and separate consumer controls.
 * Debug HID remains on its original interface and protocol. */
const uint8_t km_hid_descriptor[]={
    0x05,0x01,0x09,0x06,0xa1,0x01,0x85,0x01,
    0x05,0x07,0x19,0xe0,0x29,0xe7,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x08,0x81,0x02,
    0x19,0x04,0x29,0xdf,0x75,0x01,0x95,0xdc,0x81,0x02,
    0x75,0x04,0x95,0x01,0x81,0x03,
    0x05,0x08,0x19,0x01,0x29,0x05,0x75,0x01,0x95,0x05,0x91,0x02,
    0x75,0x03,0x95,0x01,0x91,0x03,0xc0,
    0x05,0x0c,0x09,0x01,0xa1,0x01,0x85,0x02,
    0x15,0x00,0x25,0x01,0x09,0xb5,0x09,0xb6,0x09,0xcd,0x09,0xe2,0x09,0xe9,0x09,0xea,
    0x75,0x01,0x95,0x06,0x81,0x02,0x75,0x02,0x95,0x01,0x81,0x03,0xc0
};
const uint16_t km_hid_descriptor_size=sizeof(km_hid_descriptor);
#define DEPTH 32u
struct report {uint8_t n,b[KM_KBD_REPORT_SIZE];};
static struct report queue[DEPTH];
static unsigned int head,used;
static struct km_state keymap;
static struct nrf54lm20a_debounce debounce;
static bool armed,failed;
#if NRF54LM20A_KEYMAP_STORAGE
static bool raw_any=true;
static int64_t last_activity;
static struct km_state reset_state;
static bool storage_idle(void)
{
    if(!armed||failed||raw_any||used||k_uptime_get()-last_activity<250)return false;
    for(unsigned int s=0;s<NRF54LM20A_MATRIX_S;++s)
        if(keymap.previous.s[s]||debounce.stable.s[s]||debounce.candidate.s[s])return false;
    return true;
}
void km_lab_storage_service(bool link_idle)
{
    km_nv_service(&keymap,link_idle&&storage_idle());
}
#endif
static int reason;
static uint32_t faults,changes,unknown,omitted;
static unsigned int budget;
static uint8_t wanted_k[KM_KBD_REPORT_SIZE],wanted_m[KM_MEDIA_REPORT_SIZE];
static uint8_t sent_k[KM_KBD_REPORT_SIZE],sent_m[KM_MEDIA_REPORT_SIZE];
static struct k_spinlock sent_lock;
static bool add(const uint8_t *b,uint8_t n)
{
    if(used==DEPTH)return false;
    struct report *e=&queue[(head+used)%DEPTH];
    e->n=n;memcpy(e->b,b,n);++used;return true;
}
static void clear_reports(void)
{
    head=used=0;
    memset(wanted_k,0,sizeof(wanted_k));wanted_k[0]=1;
    memset(wanted_m,0,sizeof(wanted_m));wanted_m[0]=2;
    (void)add(wanted_k,sizeof(wanted_k));(void)add(wanted_m,sizeof(wanted_m));
}
void km_lab_reset(void)
{
#if NRF54LM20A_KEYMAP_STORAGE
    raw_any=true;last_activity=k_uptime_get();
#endif
    km_reset(&keymap);
    (void)nrf54lm20a_debounce_init(&debounce,(struct nrf54lm20a_debounce_config){10000,10000,100000});
    armed=false;failed=false;reason=0;clear_reports();
    k_spinlock_key_t l=k_spin_lock(&sent_lock);
    memcpy(sent_k,wanted_k,sizeof(sent_k));memcpy(sent_m,wanted_m,sizeof(sent_m));
    k_spin_unlock(&sent_lock,l);
}
int km_lab_init(void)
{
    int rc=km_selftest();if(rc)return -EINVAL;
    rc=km_init_profiles(&keymap,bench_defaults);
    if(rc)return rc;
#if NRF54LM20A_KEYMAP_STORAGE
    km_nv_init(&keymap); /* On error, keep verified defaults; do not auto overwrite. */
#endif
    km_lab_reset();return 0;
}
void km_lab_fault(int rc)
{
    if(failed)return;
    failed=true;armed=false;reason=rc;++faults;
    km_reset(&keymap);clear_reports();
    nrf54lm20a_usb_debug_printf("[KEYMAP] FAULT rc=%d; release queued",rc);
}
static void edge(unsigned int r,unsigned int s,bool down,km_action a,unsigned int p,unsigned int l)
{
    ++changes;
    if(a==KM_NONE&&down)++unknown;
    if(budget){--budget;nrf54lm20a_usb_debug_printf("[KEY_EVENT] %s R%u S%u P%u mask=%x action=%04x",
        down?"PRESS":"RELEASE",r,s,p+1,l,(unsigned int)a);}
    else ++omitted;
    if(down&&a==KM_PROFILE_NEXT){
        nrf54lm20a_usb_debug_printf("[PROFILE] active=%u",p+1);
#if NRF54LM20A_KEYMAP_STORAGE
        km_nv_changed();
#endif
    }
}
void km_lab_frame(const struct nrf54lm20a_matrix_frame *f,uint32_t now_us)
{
#if NRF54LM20A_KEYMAP_STORAGE
    raw_any=false;
    for(unsigned int s=0;s<NRF54LM20A_MATRIX_S;++s)if(f->s[s])raw_any=true;
    if(raw_any)last_activity=k_uptime_get();
#endif
    if(failed)return;
    if(!armed){
        for(unsigned int s=0;s<NRF54LM20A_MATRIX_S;++s)if(f->s[s])return;
        armed=true;
        nrf54lm20a_usb_debug_printf("[KEYMAP] ARMED P%u",keymap.profile+1);
    }
    int rc=nrf54lm20a_debounce_update(&debounce,f,now_us);
    if(rc<0){km_lab_fault(rc);return;}
    if(!rc)return;
    struct km_output o;
    budget=8;
    rc=km_update(&keymap,&debounce.stable,&o,edge);
    if(rc){km_lab_fault(rc);return;}
    uint8_t kb[KM_KBD_REPORT_SIZE]={1},media[KM_MEDIA_REPORT_SIZE]={2,o.media};
    rc=nrf54lm20a_nkro_encode(&o.keys,kb+1);
    if(rc){km_lab_fault(rc);return;}
    if(memcmp(kb,wanted_k,sizeof(kb))){
        if(!add(kb,sizeof(kb))){km_lab_fault(-ENOSPC);return;}
        memcpy(wanted_k,kb,sizeof(kb));
    }
    if(memcmp(media,wanted_m,sizeof(media))){
        if(!add(media,sizeof(media))){km_lab_fault(-ENOSPC);return;}
        memcpy(wanted_m,media,sizeof(media));
    }
}
unsigned int km_lab_peek(uint8_t *out)
{
    if(!used)return 0;
    memcpy(out,queue[head].b,queue[head].n);return queue[head].n;
}
void km_lab_sent(void)
{
    if(!used)return;
    struct report *e=&queue[head];
    k_spinlock_key_t l=k_spin_lock(&sent_lock);
    if(e->b[0]==1)memcpy(sent_k,e->b,sizeof(sent_k));
    else memcpy(sent_m,e->b,sizeof(sent_m));
    k_spin_unlock(&sent_lock,l);
    head=(head+1u)%DEPTH;--used;
}
int km_lab_get(unsigned int id,uint16_t len,uint8_t *buf)
{
    if(!buf||(id!=1&&id!=2))return -ENOTSUP;
    k_spinlock_key_t l=k_spin_lock(&sent_lock);
    unsigned int n=MIN(len,id==1?sizeof(sent_k):sizeof(sent_m));
    memcpy(buf,id==1?sent_k:sent_m,n);
    k_spin_unlock(&sent_lock,l);return (int)n;
}
void km_lab_idle(unsigned int id)
{
    if(used)return;
    if(id==1)(void)add(wanted_k,sizeof(wanted_k));
    else if(id==2)(void)add(wanted_m,sizeof(wanted_m));
}
void km_lab_status(void)
{
    nrf54lm20a_usb_debug_printf("[KEYMAP] P%u layers=%x armed=%d fault=%d q=%u faults=%u edges=%u none=%u omit=%u",
        keymap.profile+1,keymap.layers,(int)armed,reason,used,faults,changes,unknown,omitted);
#if NRF54LM20A_KEYMAP_STORAGE
    km_nv_status();
#endif
}

#if NRF54LM20A_RAW_API
int km_lab_api(const uint8_t *q,size_t len,uint8_t out[RAW_API_SIZE])
{
    if(failed&&q&&len>=2&&q[0]==0xfa&&q[1]==RAW_API_LAYER_SET)return -EIO;
#if NRF54LM20A_KEYMAP_STORAGE
    if(q&&out&&len>=2&&len<=RAW_API_SIZE&&q[0]==0xfa){
        if(q[1]==KM_NV_STATUS_GET){km_nv_reply(&keymap,0,out);return 1;}
        if(q[1]==KM_NV_FACTORY_RESET){
            /* Explicit extension guard: FA 03 4E 56 01. Older legacy
             * reset packets must not reset this project's keymap. */
            int result=-EINVAL;
            if(len>=5&&q[2]=='N'&&q[3]=='V'&&q[4]==1){
                result=-EBUSY;
                if(storage_idle()){
                    result=km_init_profiles(&reset_state,bench_defaults);
                    if(!result)result=km_nv_factory(&reset_state);
                    if(!result){keymap=reset_state;km_lab_reset();}
                }
            }
            km_nv_reply(&keymap,result,out);
            return 1;
        }
    }
    uint8_t old_profile=keymap.profile;
    km_action old_action=0;
    bool key_set=q&&len>=8&&q[0]==0xfa&&q[1]==RAW_API_KEY_SET&&
        q[2]>=1&&q[2]<=KM_PROFILES&&q[3]<KM_LAYERS&&
        q[4]<NRF54LM20A_MATRIX_R&&q[5]<NRF54LM20A_MATRIX_S;
    if(key_set)old_action=keymap.map[q[2]-1u][q[3]][q[5]][q[4]];
#endif
    int rc=raw_api_dispatch(&keymap,NRF54LM20A_FW_VERSION,q,len,out);
#if NRF54LM20A_KEYMAP_STORAGE
    if(rc>=0){
        if(keymap.profile!=old_profile||(key_set&&old_action!=keymap.map[q[2]-1u][q[3]][q[5]][q[4]]))
            km_nv_changed();
        if(q[1]==RAW_API_PROFILE_GET&&rc==1){
            out[10]='N';out[11]='V';out[12]=1;
        }
    }
#endif
    if(rc>=0){
        if(q[1]==RAW_API_PROFILE_SET)
            nrf54lm20a_usb_debug_printf("[PROFILE] API active=%u mask=%x",keymap.profile+1,keymap.layers);
        else if(q[1]==RAW_API_PROFILE_GET)
            nrf54lm20a_usb_debug_printf("[PROFILE] GET active=%u mask=%x",keymap.profile+1,keymap.layers);
        else if(q[1]==RAW_API_LAYER_SET)
            nrf54lm20a_usb_debug_printf("[LAYER] SET P%u force=%02x mask=%x",keymap.profile+1,keymap.forced_layer,keymap.layers);
        else if(q[1]==RAW_API_LAYER_GET)
            nrf54lm20a_usb_debug_printf("[LAYER] GET P%u active=%u force=%02x mask=%x",out[3],out[0],out[2],out[1]);
        else if(q[1]==RAW_API_KEY_SET)
            nrf54lm20a_usb_debug_printf("[API] SET P%u L%u R%u S%u action=%02x%02x",q[2],q[3],q[4],q[5],q[6],q[7]);
    }
    return rc;
}
#endif
