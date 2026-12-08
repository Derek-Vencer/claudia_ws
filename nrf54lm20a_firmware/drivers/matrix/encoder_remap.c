#include "encoder_remap.h"
#include <errno.h>
#include <string.h>
static int media_bit(km_action a)
{
    switch(a){
    case KM_CONSUMER(0xb5):return 0;
    case KM_CONSUMER(0xb6):return 1;
    case KM_CONSUMER(0xcd):return 2;
    case KM_CONSUMER(0xe2):return 3;
    case KM_CONSUMER(0xe9):return 4;
    case KM_CONSUMER(0xea):return 5;
    default:return -1;
    }
}
bool km_rotary_valid(km_action a,unsigned int layer)
{
    return layer<KM_LAYERS&&(a==KM_NONE||(a>=4&&a<=0xe7)||
           media_bit(a)>=0||(layer>0&&a==KM_TRANSPARENT));
}
km_action km_rotary_resolve(const struct km_state *k,unsigned int index,int step)
{
    if(!k||k->profile>=KM_PROFILES||index>=2||(step!=1&&step!=-1))return KM_NONE;
    unsigned int s=KM_ROTARY_SLOT(index,step);
    for(int l=(int)KM_LAYERS-1;l>=0;--l){
        if(!(k->layers&(1u<<l)))continue;
        km_action a=k->map[k->profile][l][s][KM_ROTARY_R];
        if(a!=KM_TRANSPARENT)return a;
    }
    return KM_NONE;
}
bool km_rotary_defaults_ok(const struct km_state *k)
{
    if(!k)return false;
    for(unsigned int p=0;p<KM_PROFILES;++p)
        for(unsigned int l=0;l<KM_LAYERS;++l)
            for(unsigned int s=0;s<KM_ROTARY_S_COUNT;++s){
                km_action a=k->map[p][l][s][KM_ROTARY_R];
                if(a!=KM_NONE&&!(l&&a==KM_TRANSPARENT))return false;
            }
    return true;
}
int km_rotary_press(km_action a,const uint8_t kb[30],const uint8_t media[2],uint8_t out[30])
{
    if(!kb||!media||!out||kb[0]!=1||media[0]!=2)return -EINVAL;
    if(a==KM_NONE)return 0;
    unsigned int byte,bit,n;
    const uint8_t *base;
    if(a>=4&&a<=0xe7){
        base=kb;n=30;
        if(a>=0xe0){byte=1;bit=a-0xe0;}
        else {byte=2u+(a-4u)/8u;bit=(a-4u)%8u;}
    }else{
        int b=media_bit(a);
        if(b<0)return -EINVAL;
        base=media;n=2;byte=1;bit=(unsigned int)b;
    }
    if(base[byte]&(1u<<bit))return 0;
    memcpy(out,base,n);out[byte]|=(uint8_t)(1u<<bit);
    return (int)n;
}
