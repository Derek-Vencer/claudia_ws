#include "rgb_fx.h"
#include "chroma.h"
#include <string.h>
bool fx_config_valid(const struct fx_config *c)
{
    return c&&c->mode>=FX_STATIC&&c->mode<=FX_CUSTOM&&c->scope&&
        !(c->scope&~CHROMA_STATIC_SCOPE_ALL)&&c->pct<=CHROMA_STATIC_MAX_PERCENT&&
        c->fps>=1u&&c->fps<=30u&&c->fast<=1u&&c->period>=250u&&c->period<=10000u;
}
unsigned int fx_row_bytes(unsigned int chip){return chip==2u?9u:18u;}
static uint8_t mul(uint8_t v,unsigned int level){return (uint8_t)(((unsigned int)v*level+127u)/255u);}
static struct fx_color hue(unsigned int h)
{
    unsigned int part=(h%1536u)/256u;uint8_t f=(uint8_t)h;
    switch(part){
    case 0:return (struct fx_color){255,f,0};
    case 1:return (struct fx_color){(uint8_t)(255u-f),255,0};
    case 2:return (struct fx_color){0,255,f};
    case 3:return (struct fx_color){0,(uint8_t)(255u-f),255};
    case 4:return (struct fx_color){f,0,255};
    default:return (struct fx_color){255,0,(uint8_t)(255u-f)};
    }
}
static unsigned int diff(unsigned int a,unsigned int b){return a>b?a-b:b-a;}
static bool bound(const struct fx_binding *b){return b->valid&&b->r<FX_R&&b->s<FX_S;}
void fx_render(struct fx_image *out,const struct fx_scene *scene,
               const struct fx_config *c,uint32_t now,uint32_t elapsed)
{
    memset(out,0,sizeof(*out));if(!scene||!fx_config_valid(c))return;
    unsigned int phase=(unsigned int)((elapsed%c->period)*1536u/c->period);
    unsigned int order=0,age_min=UINT32_MAX;const struct fx_binding *origin=0;
    if(c->mode==FX_RIPPLE)
        for(unsigned int i=0;i<FX_CHIPS;++i)for(unsigned int g=0;g<FX_GROUPS;++g)
            for(unsigned int w=0;w<FX_SWITCHES;++w){
                const struct fx_binding *b=&scene->layout[i][g][w];
                if(!chroma_static_populated(i,w+1u,g+1u)||!bound(b))continue;
                uint32_t t=scene->press[b->s][b->r],age=now-t;
                if(t&&age<age_min){age_min=age;origin=b;}
            }
    for(unsigned int i=0;i<FX_CHIPS;++i)for(unsigned int g=0;g<FX_GROUPS;++g)
        for(unsigned int w=0;w<FX_SWITCHES;++w){
            if(!chroma_static_populated(i,w+1u,g+1u))continue;
            unsigned int idx=order++;
            if(!(c->scope&(1u<<i)))continue;
            const struct fx_binding *b=&scene->layout[i][g][w];
            struct fx_color v={c->r,c->g,c->b};unsigned int level=255u;
            switch(c->mode){
            case FX_BREATH:level=phase<768u?phase*255u/768u:(1536u-phase)*255u/768u;break;
            case FX_CYCLE:v=hue(phase);break;
            case FX_WAVE:v=hue(phase+(bound(b)?(unsigned int)b->x*48u:idx*1536u/162u));break;
            case FX_REACTIVE:{
                uint32_t t=bound(b)?scene->press[b->s][b->r]:0,age=now-t;
                level=t&&age<650u?(650u-age)*255u/650u:0;break;}
            case FX_RIPPLE:{
                level=0;
                if(origin&&bound(b)&&age_min<1600u){
                    unsigned int d=diff(origin->x,b->x)+diff(origin->y,b->y);
                    unsigned int radius=age_min/45u,delta=diff(d,radius);
                    if(delta<3u)level=(3u-delta)*85u*(1600u-age_min)/1600u;
                }break;}
            case FX_CUSTOM:v=scene->custom[i][g][w];break;
            default:break;
            }
            uint8_t bgr[3]={v.b,v.g,v.r};
            unsigned int col=3u*(w/2u)+(w%2u);
            for(unsigned int k=0;k<3u;++k)
                out->row[i][3u*g+k][col]=chroma_scale(mul(bgr[k],level),c->pct);
        }
}
