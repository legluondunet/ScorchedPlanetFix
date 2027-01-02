/* SPDX-License-Identifier: GPL-3.0-or-later
 * Log-only 3DFX 1.06 flight probe. Included from the game-thread session
 * after sc_phys_bind, sc_phys_read and the cadence profile definitions. */
#ifndef SCORCHED_BIRD_RUNTIME_H
#define SCORCHED_BIRD_RUNTIME_H
#include "scorched_bird_probe.h"

typedef struct {
    DWORD loops,workers,soldiers,level_site,level,map,call,query,rotate;
} ScBirdProfile;
static const ScBirdProfile sc_bird_profiles[]={
    {0x410bcf,0x5746b0,0x52c1a0,0x41efb0,0x52c15c,0x4b8214,0x478fb8,0x420fa0,0x48bbc0},
    {0x410d22,0x5746e0,0x52c1d0,0x41f100,0x52c18c,0x4b820c,0x479268,0x4210f0,0x48be70}
};
static const ScBirdProfile *sc_bird_profile;
static unsigned sc_bird_checked;
static struct {
    ScBirdTrack track[SC_FLYERS];
    unsigned active,level,calls,turns,windows,tight,repeated,both,misses,details;
    DWORD start,last,summary;
} sc_birds;

static int sc_bird_loop(const unsigned char *code,DWORD pool,unsigned count){
    return code[0]==0xbe&&sc_game_u32(code+1)==pool+0x64u&&
        !memcmp(code+5,"\x8d\x46\x9c\x81\xc6\x60\x01\x00\x00\x50\xff\x96\xa0\xfe\xff\xff\x81\xfe",18)&&
        sc_game_u32(code+23)==pool+0x64u+count*SC_BIRD_STRIDE&&
        !memcmp(code+27,"\x72\xe8",2);
}
static int sc_bird_qualify(const ScBirdProfile *p){
    unsigned char loops[58],level[24],flight[73],query[20];
    if(!sc_phys_read(p->loops,loops,sizeof(loops))||
       !sc_phys_read(p->level_site,level,sizeof(level))||
       !sc_phys_read(p->call-6u,flight,sizeof(flight))||
       !sc_phys_read(p->query,query,sizeof(query)))return 0;
    /* Require both exact dispatcher bounds, the paired loaded/requested
     * map fields, the two-argument stdcall query and the 10 degree branch. */
    return sc_bird_loop(loops,p->workers,SC_WORKERS)&&
        sc_bird_loop(loops+29,p->soldiers,SC_SOLDIERS)&&
        !memcmp(level,"\x83\xec\x34\xa1",4)&&sc_game_u32(level+4)==p->map&&
        !memcmp(level+8,"\x53\x56\x57\x55\x8b\x6c\x24\x48\x89\x2d",10)&&
        sc_game_u32(level+18)==p->level&&!memcmp(level+22,"\x3b\xc5",2)&&
        !memcmp(query,"\x8b\x44\x24\x08\x6a\x00\x8b\x4c\x24\x08\x50\x51\xe8\x0f\x00\x00\x00\xc2\x08\x00",20)&&
        !memcmp(flight,"\x68\x91\x13\x00\x00\x56\xe8",7)&&
        sc_game_u32(flight+7)==p->query-p->call-5u&&
        !memcmp(flight+11,"\x8b\x4c\x24\x78\x85\xc0\x89\x01\x74\x40\xf7\x40\x54\x90\x13\x00\x00\x74\x37"
                          "\xd9\x80\x98\x00\x00\x00\xd8\x05\xb8\x55\x4b\x00\x8b\x46\x18\x6a\x02"
                          "\x68\x00\x00\x20\x41\x6a\x00\x68\x00\x00\x80\x3f\x6a\x00\xd9\x58\x34\x8b\x46\x18\x50\xe8",58)&&
        sc_game_u32(flight+69)==p->rotate-(p->call+67u);
}

typedef DWORD (WINAPI *ScBirdQuery)(DWORD,DWORD);
/* Forward once, with the original arguments. Count the same obstacle
 * predicate as the caller. No floating point, logging or game writes here. */
static DWORD WINAPI sc_bird_query(DWORD actor,DWORD mask){
    const ScBirdProfile *p=sc_bird_profile;
    DWORD hit=((ScBirdQuery)(uintptr_t)p->query)(actor,mask);
    if(sc_birds.active&&mask==0x1391u){
        unsigned slot=sc_bird_slot(actor,p->workers,p->soldiers);
        if(slot<SC_FLYERS){
            DWORD flags=0;
            if(hit&&(hit>0xffffffa8u||!sc_phys_read(hit+0x54u,&flags,4))){
                flags=0;++sc_birds.misses;
            }
            sc_bird_contact(&sc_birds.track[slot].contact,hit,flags);
            ++sc_birds.calls;
            if(flags&0x1390u)++sc_birds.turns;
        }
    }
    return hit;
}
static unsigned sc_bird_install(const ScPhysicsProfile *phys){
    if(!phys)return 0;
    unsigned idx=(unsigned)(phys-sc_phys_profiles);
    if(idx>=sizeof(sc_bird_profiles)/sizeof(sc_bird_profiles[0]))return 0;
    const ScBirdProfile *p=&sc_bird_profiles[idx];
    if(!sc_bird_qualify(p))return 0;
    ScCarouselPlan plan={0};
    plan.count=1;
    plan.patch[0]=(ScCarouselPatch){0,4,p->query-p->call-5u,
                                   (DWORD)(uintptr_t)sc_bird_query-p->call-5u};
    sc_bird_profile=p;
    unsigned status=sc_apply_carousel_plan((unsigned char*)(uintptr_t)0x400000u,
        (unsigned char*)(uintptr_t)(p->call+1u),4,&plan);
    if(status!=1u&&status!=3u)sc_bird_profile=NULL;
    return status;
}
static void sc_bird_summary(ScPadReport report,DWORD now,const char *event){
    char line[320];
    int n=snprintf(line,sizeof(line),
        "bird_%s level=%u ms=%u calls=%u turns=%u windows=%u tight=%u repeated=%u both=%u misses=%u details=%u",
        event,sc_birds.level,(unsigned)(now-sc_birds.start),sc_birds.calls,sc_birds.turns,
        sc_birds.windows,sc_birds.tight,sc_birds.repeated,sc_birds.both,sc_birds.misses,sc_birds.details);
    if(n>0&&(unsigned)n<sizeof(line))report(line,0,0,0,0);
    sc_birds.summary=now;
}
static void sc_bird_end(ScPadReport report,DWORD now){
    if(sc_birds.active&&report)sc_bird_summary(report,now,"end");
    sc_birds.active=0;
}
static void sc_bird_observe(ScPadReport report,DWORD now,unsigned slot,const DWORD *a){
    ScBirdTrack *t=&sc_birds.track[slot];
    DWORD ptr=a[0x18/4],model=a[0x84/4],state=a[0x80/4];
    if(!state||!ptr){*t=(ScBirdTrack){0};return;}
    float m[15];
    if(ptr>0xffffffffu-sizeof(m)||!sc_phys_read(ptr,m,sizeof(m))){
        ++sc_birds.misses;*t=(ScBirdTrack){0};return;
    }
    ScBirdSample sample={m[12],m[13],m[14],m[8],m[10]};
    if(!sc_bird_valid(sample))++sc_birds.misses;
    sc_bird_sample(t,now,ptr,model,sample);
    if(!t->samples||now-t->begin<SC_BIRD_WINDOW_MS)return;
    unsigned tight=sc_bird_tight(t),repeated=sc_bird_repeated(t);
    ++sc_birds.windows;
    sc_birds.tight+=tight;sc_birds.repeated+=repeated;sc_birds.both+=tight&&repeated;
    /* Keep a bound even if every actor becomes stuck. Continue counting
     * all windows after the budget for detailed events is exhausted. */
    if((tight||repeated)&&sc_birds.details<256u){
        char line[480];
        int n=snprintf(line,sizeof(line),
            "bird_window level=%u ms=%u duration=%u group=%s slot=%u model=%u behavior=%u state=%u "
            "samples=%u tight=%u repeated=%u calls=%u turns=%u peak=%u mask=%08x "
            "r2_1e6=%u dy_1e3=%u min_dot_1e3=%d xz_1e3=%u,%u speed_bits=%08x",
            sc_birds.level,(unsigned)(now-sc_birds.start),(unsigned)(now-t->begin),
            slot<SC_WORKERS?"worker":"soldier",slot<SC_WORKERS?slot:slot-SC_WORKERS,
            (unsigned)model,(unsigned)a[0x7c/4],(unsigned)state,t->samples,tight,repeated,
            t->contact.calls,t->contact.turns,t->contact.peak,t->contact.mask,
            (unsigned)(t->max_r2*1000000.f),(unsigned)(t->max_dy*1000.f),
            (int)(t->min_dot*1000.f),(unsigned)(sample.x*1000.f),(unsigned)(sample.z*1000.f),
            (unsigned)a[0x1c/4]);
        if(n>0&&(unsigned)n<sizeof(line))report(line,++sc_birds.details,0,0,0);
    }
    *t=(ScBirdTrack){0};
    sc_bird_sample(t,now,ptr,model,sample);
}
static void sc_bird_outer(ScPadReport report){
    if(!report)return;
    if(!sc_bird_checked){
        sc_bird_checked=1;
        wchar_t log[4]={0},trial[4]={0};
        if(GetEnvironmentVariableW(L"SCORCHED_FIX_LOG",log,4)!=1u||log[0]!=L'1')return;
        if(GetEnvironmentVariableW(L"SCORCHED_BIRD_PROBE",trial,4)==1u&&trial[0]==L'0'){
            report("bird_probe_disabled",0,0,0,0);return;
        }
        unsigned status=sc_bird_install(sc_phys_bind());
        report(sc_bird_profile?"bird_probe_installed":"bird_probe_unsupported",status,0,0,0);
    }
    const ScBirdProfile *p=sc_bird_profile;
    if(!p)return;
    DWORD now=GetTickCount();
    if(sc_pad_session_visual_phase()!=2u){sc_bird_end(report,now);return;}
    if(sc_birds.active&&now-sc_birds.last<50u)return;
    DWORD index=0,map=0;
    unsigned level=sc_phys_read(p->level,&index,4)&&sc_phys_read(p->map,&map,4)&&
                   index==map&&index<18u?(unsigned)index+1u:0u;
    if(!sc_birds.active||level!=sc_birds.level){
        sc_bird_end(report,now);
        memset(&sc_birds,0,sizeof(sc_birds));
        sc_birds.active=1;sc_birds.level=level;sc_birds.start=now;
        sc_bird_summary(report,now,"begin");
    }else if(now-sc_birds.last>250u){
        memset(sc_birds.track,0,sizeof(sc_birds.track));
    }
    sc_birds.last=now;
    /* Two bulk reads followed by one checked matrix read per live slot. */
    static DWORD pool[SC_WORKERS][SC_BIRD_STRIDE/4];
    for(unsigned group=0;group<2;++group){
        unsigned count=group?SC_SOLDIERS:SC_WORKERS,first=group?SC_WORKERS:0;
        if(!sc_phys_read(group?p->soldiers:p->workers,pool,count*sizeof(pool[0]))){
            ++sc_birds.misses;
            memset(sc_birds.track+first,0,count*sizeof(ScBirdTrack));continue;
        }
        for(unsigned i=0;i<count;++i)sc_bird_observe(report,now,first+i,pool[i]);
    }
    if(now-sc_birds.summary>=5000u)sc_bird_summary(report,now,"summary");
}
#endif
