#include "rgb_fx.h"
#include "chroma.h"
#include "rgb_physical_map.h"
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
            if(!chroma_static_populated(i,w+1u,g+1u)&&v)return 9999u;
        }
        if(on)++count;
    }
    for(unsigned int i=0;i<3u;++i)for(unsigned int j=0;j<18u;++j)
        for(unsigned int k=0;k<18u;++k)
            if((k%3u==2u||k>=fx_row_bytes(i))&&image.row[i][j][k])return 9999u;
    return count;
}
static bool pixel_on(unsigned int i,unsigned int g,unsigned int w)
{
    unsigned int col=3u*(w/2u)+w%2u;
    return image.row[i][g*3u][col]||image.row[i][g*3u+1u][col]||image.row[i][g*3u+2u][col];
}
int main(void)
{
    CHECK(rgb_physical_map_valid());
    CHECK(rgb_wave_hue(0,0)==0&&rgb_wave_hue(1365,512)==0&&rgb_wave_hue(2730,1024)==0);
    CHECK(rgb_physical_distance(0,0,300,400)==500);
    struct fx_config c={FX_STATIC,7,25,255,255,255,30,0,2000};
    CHECK(fx_config_valid(&c));fx_render(&image,&scene,&c,1000,0);
    CHECK(nonzero()==162);
    c.scope=1;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==66);
    c.scope=2;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==64);
    c.scope=4;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==32);
    c.scope=7;c.pct=0;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==0);
    c.pct=101;CHECK(!fx_config_valid(&c));c.pct=100;
    c.mode=FX_STATIC;fx_render(&image,&scene,&c,1000,0);
    CHECK(nonzero()==162&&image.row[0][0][0]==255&&image.row[0][1][0]==255&&image.row[0][2][0]==255);
    c.pct=25;
    c.mode=FX_BREATH;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==0);
    fx_render(&image,&scene,&c,2000,1000);CHECK(nonzero()==162);
    c.mode=FX_CYCLE;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==162);
    c.mode=FX_WAVE;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==162);
    c.mode=FX_REACTIVE;fx_render(&image,&scene,&c,1000,0);CHECK(nonzero()==0);
    const struct rgb_physical_position *origin=0,*target=0;
    unsigned int oi=0,og=0,ow=0,ti=0,tg=0,tw=0;
    for(unsigned int i=0;i<FX_CHIPS;++i)for(unsigned int g=0;g<FX_GROUPS;++g)
        for(unsigned int w=0;w<FX_SWITCHES;++w){
            const struct rgb_physical_position *p=&rgb_physical_map[i][g][w];
            if(!p->position_valid)continue;
            if(!origin&&p->trigger_valid){origin=p;oi=i;og=g;ow=w;}
            if(!target&&!p->trigger_valid){target=p;ti=i;tg=g;tw=w;}
        }
    CHECK(origin&&target);
    scene.press[origin->s][origin->r]=1000;
    fx_render(&image,&scene,&c,1100,0);CHECK(nonzero()==1&&pixel_on(oi,og,ow));
    scene.layout[oi][og][ow].valid=2;
    fx_render(&image,&scene,&c,1100,0);CHECK(nonzero()==0);
    scene.layout[oi][og][ow].valid=0;
    fx_render(&image,&scene,&c,1700,0);CHECK(nonzero()==0);
    c.mode=FX_RIPPLE;fx_render(&image,&scene,&c,1000,0);CHECK(pixel_on(oi,og,ow));
    uint32_t arrival=rgb_physical_distance(origin->x,origin->y,target->x,target->y)/3u;
    CHECK(arrival<1600u);
    fx_render(&image,&scene,&c,1000u+arrival,0);CHECK(pixel_on(ti,tg,tw));
    fx_render(&image,&scene,&c,2700,0);CHECK(nonzero()==0);
    c.mode=FX_CUSTOM;scene.custom[2][0][0]=(struct fx_color){255,128,0};
    scene.custom[2][2][1]=(struct fx_color){255,255,255}; /* excluded */
    fx_render(&image,&scene,&c,1000,0);
    CHECK(nonzero()==1&&image.row[2][0][0]==0&&image.row[2][1][0]==32&&image.row[2][2][0]==64);
    c.pct=100;fx_render(&image,&scene,&c,1000,0);
    CHECK(nonzero()==1&&image.row[2][0][0]==0&&image.row[2][1][0]==128&&image.row[2][2][0]==255);
    c.fps=31;CHECK(!fx_config_valid(&c));
    puts("[RGB_FX_SELFTEST] PASS physical map, global wave direction, smooth breathing, default trigger, unbound ripple, BGR and caps");
    return 0;
}
