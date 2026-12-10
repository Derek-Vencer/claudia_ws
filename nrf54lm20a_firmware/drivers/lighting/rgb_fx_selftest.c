#include "rgb_fx.h"
#include "chroma.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){printf("[RGB_FX_SELFTEST] FAIL line=%d\n",__LINE__);return 1;}}while(0)
static struct fx_scene scene;
static struct fx_image image;
static unsigned int nonzero(void)
{
    unsigned int count=0;
    for(unsigned int i=0;i<3u;++i)for(unsigned int g=0;g<6u;++g)for(unsigned int w=0;w<12u;++w){
        unsigned int col=3u*(w/2u)+w%2u;
        bool on=false;
        for(unsigned int k=0;k<3u;++k){
            uint8_t v=image.row[i][g*3u+k][col];
            if(v)on=true;
            if(v>64u||(!chroma_static_populated(i,w+1u,g+1u)&&v))return 9999u;
        }
        if(on)++count;
    }
    for(unsigned int i=0;i<3u;++i)for(unsigned int j=0;j<18u;++j)
        for(unsigned int k=0;k<18u;++k)
            if((k%3u==2u||k>=fx_row_bytes(i))&&image.row[i][j][k])return 9999u;
    return count;
}
int main(void)
{
    struct fx_config c={FX_STATIC,7,25,255,255,255,30,0,2000};
    CHECK(fx_config_valid(&c));fx_render(&image,&scene,&c,1000,0);
    CHECK(nonzero()==162);
    c.scope=1;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==66);
    c.scope=2;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==64);
    c.scope=4;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==32);
    c.scope=7;c.pct=0;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==0);
    c.pct=26;CHECK(!fx_config_valid(&c));c.pct=25;
    c.mode=FX_BREATH;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==0);
    fx_render(&image,&scene,&c,2000,1000);CHECK(nonzero()==162);
    c.mode=FX_CYCLE;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==162);
    c.mode=FX_WAVE;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==162);
    c.mode=FX_REACTIVE;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==0);
    scene.layout[0][0][0]=(struct fx_binding){0,0,0,0,1};
    scene.layout[0][0][1]=(struct fx_binding){1,0,5,0,1};
    scene.press[0][0]=1000;
    fx_render(&image,&scene,&c,1100,0);CHECK(nonzero()==1);
    fx_render(&image,&scene,&c,1700,0);CHECK(nonzero()==0);
    c.mode=FX_RIPPLE;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==1);
    fx_render(&image,&scene,&c,1225,0);CHECK(nonzero()==1&&image.row[0][2][1]>0);
    fx_render(&image,&scene,&c,2700,0);CHECK(nonzero()==0);
    c.mode=FX_CUSTOM;scene.custom[2][0][0]=(struct fx_color){255,128,0};
    scene.custom[2][2][1]=(struct fx_color){255,255,255}; /* excluded */
    fx_render(&image,&scene,&c,1000,0);
    CHECK(nonzero()==1&&image.row[2][0][0]==0&&image.row[2][1][0]==32&&image.row[2][2][0]==64);
    c.fps=31;CHECK(!fx_config_valid(&c));
    puts("[RGB_FX_SELFTEST] PASS modes, 162 map, BGR, caps, reserved bytes, binding and fade");
    return 0;
}
