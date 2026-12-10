#include "rgb_fx.h"
#include "rgb_physical_map.h"
#include "chroma.h"
#include <string.h>
bool fx_config_valid(const struct fx_config *c)
{
    return c&&c->mode>=FX_STATIC&&c->mode<=FX_CUSTOM&&c->scope&&
        !(c->scope&~CHROMA_STATIC_SCOPE_ALL)&&c->pct<=CHROMA_STATIC_MAX_PERCENT&&
        c->fps>=1u&&c->fps<=30u&&c->fast<=1u&&c->period>=250u&&c->period<=10000u;
}
unsigned int fx_row_bytes(unsigned int chip){return chip==2u?9u:18u;}
bool fx_power_valid(const struct fx_power_config *p)
{
    return p&&p->timeout<=3600u&&p->standby_pct<=100u&&
        p->down_ms>=100u&&p->down_ms<=5000u&&p->up_ms>=100u&&p->up_ms<=5000u;
}
uint16_t fx_fade_value(const struct fx_fade *f,uint32_t now)
{
    uint32_t age=now-f->at;
    if(!f->duration||age>=f->duration)return f->to;
    uint32_t u=age*1024u/f->duration;
    uint32_t q=(u*u*(3072u-2u*u)+524288u)>>20;
    return (uint16_t)(((uint32_t)f->from*(1024u-q)+(uint32_t)f->to*q+512u)/1024u);
}
void fx_fade_target(struct fx_fade *f,uint16_t target,uint16_t duration,uint32_t now)
{
    if(f->to==target)return;
    uint16_t from=fx_fade_value(f,now);
    *f=(struct fx_fade){from,target,now,duration};
}
uint32_t fx_phase_step(uint32_t phase,uint32_t delta,unsigned int period,bool reverse)
{
    if(!period)return phase;
    uint32_t step=(uint32_t)(((uint64_t)(delta%period)<<32)/period);
    return reverse?phase-step:phase+step;
}
static uint8_t pwm(uint8_t v,unsigned int pct_q8,uint32_t level)
{
    /* Q8 percent plus Q16 effect level, round only at final 8-bit output. */
    return (uint8_t)(((uint64_t)v*pct_q8*level+UINT64_C(838848000))/UINT64_C(1677696000));
}
static uint32_t breathing(uint32_t phase)
{
    uint32_t u=phase>>21;
    if(u>1024u)u=2048u-u;
    /* Q10 smoothstep over a triangular time phase; zero slope at endpoints. */
    uint32_t q=(u*u*(3072u-2u*u)+524288u)>>20;
    return (q*65535u+512u)/1024u;
}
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
/* A constant-sum RGB crossfade avoids limiter entry/exit during Color Cycle.
 * Each primary remains full scale; intermediate mixes share 255 PWM units. */
static struct fx_color cycle_color(uint32_t phase)
{
    uint64_t t=(uint64_t)phase*3u;
    unsigned int part=(unsigned int)(t>>32);
    uint8_t f=(uint8_t)((((uint32_t)t>>16)*255u+32767u)/65535u);
    if(part==0u)return (struct fx_color){(uint8_t)(255u-f),f,0};
    if(part==1u)return (struct fx_color){0,(uint8_t)(255u-f),f};
    return (struct fx_color){f,0,(uint8_t)(255u-f)};
}
static bool trigger(const struct fx_scene *scene,unsigned int i,unsigned int g,unsigned int w,uint8_t *r,uint8_t *s)
{
    const struct rgb_physical_position *p=&rgb_physical_map[i][g][w];
    const struct fx_binding *b=&scene->layout[i][g][w];
    if(!p->position_valid||b->valid==2u)return false;
    if(b->valid==1u){*r=b->r;*s=b->s;}
    else if(p->trigger_valid){*r=p->r;*s=p->s;}
    else return false;
    return *r<FX_R&&*s<FX_S&&!(*r==16u&&*s<4u);
}
void fx_ripple_prune(struct fx_ripple_bank *bank,uint32_t now)
{
    unsigned int kept=0;
    for(unsigned int i=0;i<bank->count;++i)
        if(now-bank->wave[i].at<FX_RIPPLE_LIFE_MS)bank->wave[kept++]=bank->wave[i];
    bank->count=kept;
}
bool fx_ripple_add(struct fx_ripple_bank *bank,const struct fx_scene *scene,
                   struct fx_press_event event,uint32_t now)
{
    if(now-event.at>=FX_RIPPLE_LIFE_MS)return false;
    uint32_t sum_x=0,sum_y=0,n=0;
    /* Resolve the origin once in the worker, not in the key scan or each frame. */
    for(unsigned int i=0;i<FX_CHIPS;++i)for(unsigned int g=0;g<FX_GROUPS;++g)
        for(unsigned int w=0;w<FX_SWITCHES;++w){
            uint8_t r,s;if(!trigger(scene,i,g,w,&r,&s)||r!=event.r||s!=event.s)continue;
            const struct rgb_physical_position *p=&rgb_physical_map[i][g][w];
            sum_x+=p->x;sum_y+=p->y;++n;
        }
    if(!n)return false;
    if(bank->count>=FX_RIPPLE_CAP){
        if(bank->dropped<UINT32_MAX)++bank->dropped;
        return false; /* never evict an existing wave to admit a new one */
    }
    bank->wave[bank->count++]=(struct fx_ripple){event.at,(uint16_t)((sum_x+n/2u)/n),(uint16_t)((sum_y+n/2u)/n)};
    return true;
}
uint32_t fx_ripple_level(const struct fx_ripple_bank *bank,unsigned int x,unsigned int y,uint32_t now)
{
    uint32_t level=0;
    if(!bank)return 0;
    for(unsigned int i=0;i<bank->count;++i){
        const struct fx_ripple *e=&bank->wave[i];
        uint32_t age=now-e->at;
        if(age>=FX_RIPPLE_LIFE_MS)continue;
        uint32_t radius=age*3u,lo=radius>350u?radius-350u:0u,hi=radius+350u;
        uint32_t dx=x>e->x?x-e->x:e->x-x,dy=y>e->y?y-e->y:e->y-y;
        uint32_t d2=dx*dx+dy*dy;
        /* Cheap squared-distance rejection avoids most square roots. */
        if(d2<lo*lo||d2>=hi*hi)continue;
        uint32_t d=rgb_physical_distance(x,y,e->x,e->y),delta=d>radius?d-radius:radius-d;
        if(delta>=350u)continue;
        uint32_t v=(350u-delta)*65535u/350u;
        if(age>1200u)v=v*(FX_RIPPLE_LIFE_MS-age)/400u;
        if(v>level)level=v; /* MAX blend preserves old waves; no additive overflow */
        if(level==65535u)break;
    }
    return level;
}
uint32_t fx_chip_load(const struct fx_image *image,unsigned int chip)
{
    uint32_t sum=0;
    for(unsigned int row=0;row<FX_ROWS;++row)
        for(unsigned int col=0;col<fx_row_bytes(chip);++col)sum+=image->row[chip][row][col];
    return chip==2u?sum*2u:sum;
}
bool fx_limit_frame(struct fx_image *image)
{
    uint32_t sum=0;
    for(unsigned int chip=0;chip<FX_CHIPS;++chip)sum+=fx_chip_load(image,chip);
    if(sum<=CHROMA_LED_LOAD_LIMIT)return false;
    /* Conservative aggregate PWM bound, proportional scaling with floor.
     * This is not measured USB current or a thermal/peak-current guarantee. */
    for(unsigned int chip=0;chip<FX_CHIPS;++chip)
        for(unsigned int row=0;row<FX_ROWS;++row)
            for(unsigned int col=0;col<fx_row_bytes(chip);++col)
                image->row[chip][row][col]=(uint8_t)((uint32_t)image->row[chip][row][col]*CHROMA_LED_LOAD_LIMIT/sum);
    return true;
}
void fx_render_phase(struct fx_image *out,const struct fx_scene *scene,
               const struct fx_ripple_bank *bank,const struct fx_config *c,uint32_t now,uint32_t phase_q32,uint16_t pct_q8)
{
    memset(out,0,sizeof(*out));if(!scene||!fx_config_valid(c))return;
    if(pct_q8>FX_PCT_Q8_MAX)pct_q8=FX_PCT_Q8_MAX;
    unsigned int phase=(unsigned int)(((uint64_t)phase_q32*1536u)>>32);
    for(unsigned int i=0;i<FX_CHIPS;++i)for(unsigned int g=0;g<FX_GROUPS;++g)
        for(unsigned int w=0;w<FX_SWITCHES;++w){
            const struct rgb_physical_position *p=&rgb_physical_map[i][g][w];
            if(!chroma_static_populated(i,w+1u,g+1u)||!p->position_valid||!(c->scope&(1u<<i)))continue;
            struct fx_color v={c->r,c->g,c->b};uint32_t level=65535u;
            switch(c->mode){
            case FX_BREATH:level=breathing(phase_q32);break;
            case FX_CYCLE:v=cycle_color(phase_q32);break;
            case FX_WAVE:v=hue(rgb_wave_hue(p->x,phase));break;
            case FX_REACTIVE:{
                uint8_t r,s;uint32_t t=trigger(scene,i,g,w,&r,&s)?scene->press[s][r]:0u,age=now-t;
                level=t&&age<650u?(650u-age)*65535u/650u:0u;break;}
            case FX_RIPPLE:level=fx_ripple_level(bank,p->x,p->y,now);break;
            case FX_CUSTOM:v=scene->custom[i][g][w];break;
            default:break;
            }
            uint8_t bgr[3]={v.b,v.g,v.r};
            unsigned int col=3u*(w/2u)+(w%2u);
            for(unsigned int k=0;k<3u;++k)
                out->row[i][3u*g+k][col]=pwm(bgr[k],pct_q8,level);
        }
}

void fx_render(struct fx_image *out,const struct fx_scene *scene,
               const struct fx_ripple_bank *bank,const struct fx_config *c,uint32_t now,uint32_t elapsed)
{
    uint32_t phase=c&&c->period?fx_phase_step(0,elapsed,c->period,false):0;
    fx_render_phase(out,scene,bank,c,now,phase,c?(uint16_t)(c->pct*256u):0);
}
