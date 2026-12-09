#include "raw_api.h"
#include <errno.h>
#include <string.h>
int raw_api_dispatch(struct km_state *k,const char *version,
                     const uint8_t *q,size_t len,uint8_t out[RAW_API_SIZE])
{
    if(!k||!version||!q||!out||len<2||len>RAW_API_SIZE||q[0]!=0xfa||
       k->profile>=KM_PROFILES)return -EINVAL;
    memset(out,0,RAW_API_SIZE);
    unsigned int p,l,r,s;
    switch(q[1]){
    case RAW_API_VERSION: {
        /* ASCII FW <version>, compatible with legacy Version parser. */
        size_t n=strlen(version);
        if(n>RAW_API_SIZE-4u)return -ERANGE;
        memcpy(out,"FW ",3);
        memcpy(out+3,version,n);
        return 1;
    }
    case RAW_API_PROFILE_SET:
        if(len<3||q[2]<1||q[2]>KM_PROFILES)return -ERANGE;
        /* Never remap a held action; physical release still uses its latch. */
        k->profile=(uint8_t)(q[2]-1u);
        return 0;
    case RAW_API_PROFILE_GET:
        out[0]=(uint8_t)(k->profile+1u);
        out[1]=k->layers;
        out[2]=(k->layers&4u)?2u:(k->layers&2u)?1u:0u;
        out[3]='K';out[4]='M';out[5]=1; /* existing extension marker */
        out[6]='L';out[7]='Y';out[8]=1;out[9]=k->forced_layer;
        out[19]='C';out[20]='C';out[21]=1; /* existing brightness capability */
        out[22]='C';out[23]='M';out[24]=1; /* extended Consumer action table */
        out[25]='P';out[26]='C';out[27]=1; /* direct profile key actions */
        return 1;
    case RAW_API_LAYER_SET:
        if(len<3)return -EINVAL;
        return km_set_active_layer(k,q[2]);
    case RAW_API_LAYER_GET:
        out[0]=(k->layers&4u)?2u:(k->layers&2u)?1u:0u;
        out[1]=k->layers;
        out[2]=k->forced_layer;
        out[3]=(uint8_t)(k->profile+1u);
        out[4]='L';out[5]='Y';out[6]=1;
        return 1;
    case RAW_API_KEY_SET:
    case RAW_API_KEY_GET:
        if(len<(q[1]==RAW_API_KEY_SET?8u:6u))return -EINVAL;
        if(q[2]<1||q[2]>KM_PROFILES||q[3]>=KM_LAYERS||
           q[4]>=NRF54LM20A_MATRIX_R||q[5]>=NRF54LM20A_MATRIX_S)return -ERANGE;
        p=q[2]-1u;l=q[3];r=q[4];s=q[5];
        if(q[1]==RAW_API_KEY_SET)
            return km_set(k,p,l,s,r,(km_action)(((uint16_t)q[6]<<8)|q[7]));
        memcpy(out,q+2,4);
        km_action a=k->map[p][l][s][r];
        out[4]=(uint8_t)(a>>8);out[5]=(uint8_t)a;
        return 1;
    default:
        return -ENOTSUP;
    }
}
