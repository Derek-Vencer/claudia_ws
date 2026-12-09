#include "chroma.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){printf("[RGB_SELFTEST] FAIL line=%d\n",__LINE__);return 1;}}while(0)
static int simulate(const struct chroma_plan *p,uint8_t regs[2][256])
{
    unsigned int page=0;bool unlock=false;
    for(size_t i=0;i<p->count;++i){
        struct chroma_op a=p->ops[i];
        if(a.read){if(regs[page][a.reg]!=a.value)return -1;}
        else if(a.reg==0xff){if(a.value!=0xc5)return -2;unlock=true;}
        else if(a.reg==0xfe){if(!unlock||a.value>1)return -3;page=a.value;unlock=false;}
        else if(page==1&&a.reg==0xdf){if(a.value!=0xae)return -4;memset(regs,0,512);page=0;}
        else regs[page][a.reg]=a.value;
    }
    return 0;
}
int main(void)
{
    uint8_t page,reg,addr;
    CHECK(!chroma_pwm_location(12,1,1,&page,&reg)&&page==0&&reg==1);
    CHECK(!chroma_pwm_location(12,12,14,&page,&reg)&&page==0&&reg==0xfb);
    CHECK(!chroma_pwm_location(12,12,15,&page,&reg)&&page==1&&reg==0x11);
    CHECK(!chroma_pwm_location(12,12,18,&page,&reg)&&page==1&&reg==0x47);
    CHECK(!chroma_pwm_location(6,6,14,&page,&reg)&&page==0&&reg==0xf2);
    CHECK(!chroma_pwm_location(6,6,18,&page,&reg)&&page==1&&reg==0x3e);
    CHECK(chroma_pwm_location(6,7,1,&page,&reg)<0&&chroma_pwm_location(12,0,1,&page,&reg)<0);
    CHECK(chroma_pwm_location(12,1,19,&page,&reg)<0);
    const uint8_t addresses[]={0x60,0x61,0x62,0x63}; /* synthetic fixture */
    CHECK(!chroma_media_address(addresses,7,&addr)&&addr==0x62);
    CHECK(!chroma_media_address(addresses,11,&addr)&&addr==0x63);
    CHECK(chroma_media_address(addresses,15,&addr)==-EADDRINUSE&&!addr);
    CHECK(chroma_media_address(addresses,3,&addr)==-ENODEV&&!addr);
    CHECK(chroma_media_address(addresses,6,&addr)==-ENODEV&&!addr);
    struct chroma_plan reset,p;uint8_t regs[2][256];
    CHECK(!chroma_reset_plan(&reset));
    for(unsigned int n=6;n<=12;n+=6)for(unsigned int s=1;s<=n;++s)for(unsigned int g=1;g<=6;++g){
        memset(regs,0xff,sizeof(regs));CHECK(!simulate(&reset,regs));
        CHECK(!chroma_pixel_plan(&p,n,s,g,17,42,81)&&p.count<=CHROMA_MAX_OPS);
        CHECK(!simulate(&p,regs));
        CHECK(regs[1][0x60]==(n==6?0xb3:3)&&regs[1][0x61]==CHROMA_GCC_LAB);
        const uint8_t bgr[]={81,42,17};
        for(unsigned int i=0;i<3;++i){
            unsigned int cs=3u*(g-1)+i+1;
            CHECK(!chroma_pwm_location(n,s,cs,&page,&reg)&&regs[page][reg]==bgr[i]);
            CHECK(regs[1][0x49+cs-1]==255);
        }
        /* All other PWM high bytes and scaling sinks are still zero. */
        for(unsigned int cs=1;cs<=18;++cs)for(unsigned int col=1;col<=n;++col){
            if(col==s&&(cs-1)/3==g-1)continue;
            CHECK(!chroma_pwm_location(n,col,cs,&page,&reg)&&!regs[page][reg]);
        }
    }
    CHECK(chroma_pixel_plan(&p,6,7,1,1,1,1)<0&&!p.count);
    CHECK(chroma_pixel_plan(&p,12,1,7,1,1,1)<0&&!p.count);
    CHECK(chroma_pixel_plan(&p,12,1,1,0,0,0)<0&&!p.count);
    CHECK(chroma_static_count(1)==66&&chroma_static_count(2)==64&&chroma_static_count(4)==32);
    CHECK(chroma_static_count(7)==162&&!chroma_static_count(0)&&!chroma_static_count(8));
    CHECK(!chroma_static_populated(2,2,3)&&!chroma_static_populated(2,4,3));
    CHECK(!chroma_static_populated(3,1,1)&&!chroma_static_populated(2,7,1));
    for(unsigned int chip=0;chip<3;++chip){
        unsigned int switches=chip==2u?6u:12u;
        for(unsigned int percent=1;percent<=25;++percent){
            memset(regs,0xff,sizeof(regs));CHECK(!simulate(&reset,regs));
            CHECK(!chroma_static_plan(&p,chip,255,128,64,(uint8_t)percent)&&p.count<=CHROMA_MAX_OPS);
            CHECK(!simulate(&p,regs)&&regs[1][0x60]==(chip==2u?0xb2:2)&&regs[1][0x61]==4);
            const unsigned int bgr[]={64,128,255};
            for(unsigned int cs=1;cs<=18;++cs)for(unsigned int sw=1;sw<=switches;++sw){
                unsigned int v=chroma_static_populated(chip,sw,(cs-1u)/3u+1u)?(bgr[(cs-1u)%3u]*percent+50u)/100u:0;
                CHECK(!chroma_pwm_location(switches,sw,cs,&page,&reg)&&regs[page][reg]==v&&v<=64);
            }
            CHECK(!chroma_static_enable_plan(&p,chip)&&!simulate(&p,regs)&&regs[1][0x60]==(chip==2u?0xb3:3));
        }
    }
    CHECK(chroma_static_plan(&p,0,255,255,255,26)<0&&!p.count);
    CHECK(chroma_static_plan(&p,3,255,255,255,10)<0&&!p.count);
    CHECK(chroma_static_plan(&p,0,0,0,0,10)<0&&!p.count);
    CHECK(chroma_static_plan(&p,0,255,0,0,0)<0&&!p.count);
    puts("[RGB_STATIC_SELFTEST] PASS: 162 mapped positions, all PWM/readback, shutdown/enable split, brightness cap, exclusions");
    puts("[RGB_SELFTEST] PASS: CHROMA 216/108 PWM page/stride, BGR, fixed current cap, reset/readback, address ambiguity");
    return 0;
}
