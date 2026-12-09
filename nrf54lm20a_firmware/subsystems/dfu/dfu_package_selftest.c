#include "dfu_package.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){printf("[USB_DFU_SELFTEST] FAIL line=%d\n",__LINE__);return 1;} }while(0)
static void put(uint8_t *p,uint32_t v){for(unsigned int i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
int main(void)
{
    CHECK(nrf54lm20a_dfu_selftest()==0);
    uint8_t p[KDF_MANIFEST]={0};struct nrf54lm20a_dfu_image i;
    memcpy(p,"KDF1",4);put(p+4,KDF_TARGET);put(p+8,33);put(p+12,0x2050f);put(p+16,0x2050f);p[20]=123;
    CHECK(!kdf_manifest_parse(p,sizeof(p),&i)&&i.size==33&&i.release==0x2050f&&i.sha256[0]==123);
    CHECK(kdf_manifest_parse(p,sizeof(p)-1,&i)<0);
    p[4]^=1;CHECK(kdf_manifest_parse(p,sizeof(p),&i)<0);p[4]^=1;
    put(p+8,KDF_CAPACITY+1);CHECK(kdf_manifest_parse(p,sizeof(p),&i)<0);put(p+8,33);
    put(p+16,0);CHECK(kdf_manifest_parse(p,sizeof(p),&i)<0);put(p+16,0x2050f);
    CHECK(!kdf_chunk_check(33,0,0,16)&&!kdf_chunk_check(33,16,16,16)&&!kdf_chunk_check(33,32,32,1));
    CHECK(kdf_chunk_check(33,0,0,1)<0&&kdf_chunk_check(33,16,0,16)<0&&kdf_chunk_check(33,32,32,2)<0);
    CHECK(kdf_chunk_check(33,UINT32_MAX,0,16)<0&&kdf_chunk_check(33,16,UINT32_MAX,16)<0);
    CHECK(kdf_chunk_check(33,0,0,0)<0&&kdf_chunk_check(33,0,0,17)<0);
    puts("[USB_DFU_SELFTEST] PASS: existing policy, manifest bounds, aligned sequential chunks");
    return 0;
}
