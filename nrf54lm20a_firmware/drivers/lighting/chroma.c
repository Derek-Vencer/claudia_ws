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
