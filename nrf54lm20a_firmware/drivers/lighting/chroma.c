#include "chroma.h"
#include <errno.h>
#include <string.h>
int chroma_pwm_location(unsigned int switches,unsigned int sw,unsigned int cs,uint8_t *page,uint8_t *reg)
{
    if(!page||!reg||(switches!=6&&switches!=12)||!sw||sw>switches||!cs||cs>18)return -EINVAL;
    unsigned int row=cs-1,col=sw-1;
    *page=(uint8_t)(row>=14);
    if(*page)row-=14;
    *reg=(uint8_t)(1u+18u*row+3u*(col/2u)+(col%2u));
    return 0;
}
int chroma_media_address(const uint8_t addresses[4],uint8_t ack,uint8_t *address)
{
    if(!addresses||!address)return -EINVAL;
    *address=0;
    if((ack&3u)!=3u)return -ENODEV;
    if((ack&12u)==12u)return -EADDRINUSE;
    if(!(ack&12u))return -ENODEV;
    *address=addresses[(ack&4u)?2:3];return 0;
}
static void op(struct chroma_plan *p,uint8_t reg,uint8_t value,bool read)
{
    p->ops[p->count++]=(struct chroma_op){reg,value,read};
}
static void page(struct chroma_plan *p,uint8_t n)
{
    op(p,0xff,0xc5,false);op(p,0xfe,n,false);
}
int chroma_reset_plan(struct chroma_plan *p)
{
    if(!p)return -EINVAL;
    p->count=0;page(p,1);op(p,0xdf,0xae,false);
    page(p,1);op(p,0x60,0,true);op(p,0x61,0,true);
    return 0;
}
int chroma_pixel_plan(struct chroma_plan *p,unsigned int switches,unsigned int sw,unsigned int group,
                      uint8_t red,uint8_t green,uint8_t blue)
{
    if(!p)return -EINVAL;
    p->count=0;
    if(!group||group>6||(!red&&!green&&!blue))return -EINVAL;
    uint8_t pages[3],regs[3],values[3]={blue,green,red};
    const unsigned int first=(group-1u)*3u+1u;
    for(unsigned int i=0;i<3;++i)
        if(chroma_pwm_location(switches,sw,first+i,&pages[i],&regs[i]))return -EINVAL;
    const uint8_t mode=switches==6?0xb2u:0x02u; /* 6/12 SW, 8-bit, SSD off */
    page(p,1);op(p,0x60,mode,false);op(p,0x61,CHROMA_GCC_LAB,false);
    for(unsigned int i=0;i<3;++i)op(p,(uint8_t)(0x49u+first+i-1u),values[i]?255u:0u,false);
    for(unsigned int i=0;i<3;++i){
        page(p,pages[i]);op(p,regs[i],values[i],false);op(p,regs[i],values[i],true);
    }
    page(p,1);op(p,0x60,(uint8_t)(mode|1u),false);op(p,0xfd,0,false);
    op(p,0x60,(uint8_t)(mode|1u),true);op(p,0x61,CHROMA_GCC_LAB,true);
    return 0;
}

/* US population masks, group = three CS sinks. U16 group 3 SW2 (NC)
 * and SW4 (mixed-color locations) are excluded from uniform frames. */
static const uint16_t population[3][6]={
    {0xfff,0xfff,0xfff,0xfff,0xfed,0xcbd},
    {0xfff,0xfef,0xfdf,0xff7,0x5f7,0x5ff},
    {0x03f,0x03f,0x035,0x03f,0x03f,0x00f},
};
_Static_assert(CHROMA_MAX_OPS>=480u,"static plan capacity");
bool chroma_static_populated(unsigned int chip,unsigned int sw,unsigned int group)
{
    return chip<3u&&sw>=1u&&sw<=(chip==2u?6u:12u)&&group>=1u&&group<=6u&&
        (population[chip][group-1u]&(1u<<(sw-1u)))!=0;
}
unsigned int chroma_static_count(uint8_t scope)
{
    if(!scope||(scope&~CHROMA_STATIC_SCOPE_ALL))return 0;
    unsigned int n=0;
    for(unsigned int i=0;i<3;++i)if(scope&(1u<<i))
        for(unsigned int g=1;g<=6;++g)for(unsigned int s=1;s<=12;++s)
            if(chroma_static_populated(i,s,g))++n;
    return n;
}
static uint8_t scale(uint8_t pwm,uint8_t percent)
{
    return (uint8_t)(((unsigned int)pwm*percent+50u)/100u);
}
int chroma_static_plan(struct chroma_plan *p,unsigned int chip,uint8_t red,uint8_t green,uint8_t blue,uint8_t percent)
{
    if(!p)return -EINVAL;
    p->count=0;
    if(chip>=3u||!percent||percent>CHROMA_STATIC_MAX_PERCENT)return -EINVAL;
    uint8_t values[3]={scale(blue,percent),scale(green,percent),scale(red,percent)};
    if(!(values[0]||values[1]||values[2]))return -EINVAL;
    const unsigned int switches=chip==2u?6u:12u;
    const uint8_t mode=chip==2u?0xb2u:0x02u;
    /* Stay in software shutdown until ALL chosen chips are prepared. */
    page(p,1);op(p,0x60,mode,false);op(p,0x61,CHROMA_GCC_LAB,false);
    for(unsigned int cs=1;cs<=18;++cs){
        uint8_t v=values[(cs-1u)%3u]?255u:0u;
        uint8_t reg=(uint8_t)(0x49u+cs-1u);
        op(p,reg,v,false);op(p,reg,v,true);
    }
    for(unsigned int cs=1;cs<=18;++cs){
        if(cs==1u||cs==15u)page(p,(uint8_t)(cs>=15u));
        for(unsigned int sw=1;sw<=switches;++sw){
            uint8_t pg,reg;
            if(chroma_pwm_location(switches,sw,cs,&pg,&reg))return -EINVAL;
            uint8_t v=chroma_static_populated(chip,sw,(cs-1u)/3u+1u)?values[(cs-1u)%3u]:0;
            op(p,reg,v,false);op(p,reg,v,true);
        }
    }
    page(p,1);op(p,0x60,mode,true);op(p,0x61,CHROMA_GCC_LAB,true);
    return 0;
}
int chroma_static_enable_plan(struct chroma_plan *p,unsigned int chip)
{
    if(!p)return -EINVAL;
    p->count=0;
    if(chip>=3u)return -EINVAL;
    uint8_t mode=chip==2u?0xb3u:0x03u;
    page(p,1);op(p,0x60,mode,false);op(p,0xfd,0,false);
    op(p,0x60,mode,true);op(p,0x61,CHROMA_GCC_LAB,true);
    return 0;
}
