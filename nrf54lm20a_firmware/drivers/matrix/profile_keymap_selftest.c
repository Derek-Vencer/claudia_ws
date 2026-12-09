#include "profile_keymap.h"
#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)
int km_selftest(void)
{
    static struct km_state k;
    static const km_layers defaults={
        {{4,KM_LAYER(1),KM_PROFILE_NEXT,4,KM_CONSUMER(0xcd),0}},
        {{5,KM_TRANSPARENT,KM_TRANSPARENT,KM_TRANSPARENT,KM_TRANSPARENT,KM_LAYER(2)}},
        {{6,KM_TRANSPARENT,KM_TRANSPARENT,KM_TRANSPARENT,KM_TRANSPARENT,KM_TRANSPARENT}}
    };
    struct nrf54lm20a_matrix_frame f={0};
    struct km_output o;
    CHECK(!km_init(&k,defaults));
    CHECK(!km_set(&k,1,0,0,0,7));
    CHECK(k.map[0][0][0][0]==4 && k.map[2][0][0][0]==4);
    CHECK(km_set(&k,3,0,0,0,4)<0 && km_set(&k,0,0,0,0,KM_TRANSPARENT)<0);
    f.s[0]=1;CHECK(!km_update(&k,&f,&o,0)&&nrf54lm20a_key_pressed(&o.keys,4));
    f.s[0]=3;CHECK(!km_update(&k,&f,&o,0)&&nrf54lm20a_key_pressed(&o.keys,4)&&k.layers==3);
    f.s[0]=2;CHECK(!km_update(&k,&f,&o,0)&&!nrf54lm20a_key_pressed(&o.keys,4));
    f.s[0]=3;CHECK(!km_update(&k,&f,&o,0)&&nrf54lm20a_key_pressed(&o.keys,5));
    f.s[0]=34;CHECK(!km_update(&k,&f,&o,0)&&k.layers==7);
    f.s[0]=35;CHECK(!km_update(&k,&f,&o,0)&&nrf54lm20a_key_pressed(&o.keys,6));
    f.s[0]=0;CHECK(!km_update(&k,&f,&o,0)&&k.layers==1&&!nrf54lm20a_key_pressed(&o.keys,6));
    f.s[0]=9;CHECK(!km_update(&k,&f,&o,0)&&nrf54lm20a_key_pressed(&o.keys,4));
    f.s[0]=8;CHECK(!km_update(&k,&f,&o,0)&&nrf54lm20a_key_pressed(&o.keys,4));
    f.s[0]=12;CHECK(!km_update(&k,&f,&o,0)&&k.profile==1&&nrf54lm20a_key_pressed(&o.keys,4));
    f.s[0]=0;CHECK(!km_update(&k,&f,&o,0)&&!nrf54lm20a_key_pressed(&o.keys,4));
    f.s[0]=17;CHECK(!km_update(&k,&f,&o,0)&&nrf54lm20a_key_pressed(&o.keys,7)&&o.media==4);
    km_reset(&k);f.s[0]=0;
    CHECK(!km_update(&k,&f,&o,0)&&!o.media&&k.profile==1);
    f.s[0]=4;CHECK(!km_update(&k,&f,&o,0)&&k.profile==2);
    f.s[0]=0;CHECK(!km_update(&k,&f,&o,0));
    f.s[0]=4;CHECK(!km_update(&k,&f,&o,0)&&k.profile==0);
    /* Eight native consumer codes: verify all press/release masks and
     * single-usage selection. Retain held usage on simultaneous presses. */
    static const uint16_t usages[8]={0xb5,0xb6,0xcd,0xe2,0xe9,0xea,0x6f,0x70};
    for(unsigned int i=0;i<8;++i){
        CHECK(km_consumer_bit(KM_CONSUMER(usages[i]))==(int)i);
        CHECK(!km_set(&k,0,0,0,i,KM_CONSUMER(usages[i])));
    }
    for(unsigned int i=0;i<8;++i){
        f.s[0]=1u<<i;
        CHECK(!km_update(&k,&f,&o,0)&&o.media==(1u<<i));
        CHECK(km_consumer_select(o.media,0)==usages[i]);
        f.s[0]=0;CHECK(!km_update(&k,&f,&o,0)&&!o.media);
    }
    CHECK(km_consumer_select(0,0xe9)==0);
    CHECK(km_consumer_select(0x90,0x70)==0x70);
    CHECK(km_consumer_select(0x10,0x70)==0xe9);
    CHECK(km_consumer_select(0xc0,0)==0x6f);
    CHECK(km_consumer_bit(0x106e)<0);
    return 0;
}
