/* SPDX-License-Identifier: GPL-3.0-or-later
 * 3DFX 1.06 flight probe and optional clearance trial. Included from the game-thread session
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
static unsigned sc_bird_checked,sc_bird_clearance;
static struct {
    ScBirdTrack track[SC_FLYERS];
    ScBirdStreak streak[SC_FLYERS];
    unsigned pending_actor,pending_lift,attempts,lifts,longest;
    float max_lift;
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

/* Independently qualify the 0x80 box path, inclusive upper Y bound,
 * original clearance, and six-argument stdcall rotation. If any anchor
 * is unknown, the original measurement can still run by itself. */
static int sc_bird_can_lift(const ScBirdProfile *p){
    unsigned char box[11],upper[24],rotate[16],tail[11],height[4];
    return sc_phys_read(p->query+0x2b8u,box,sizeof(box))&&
        !memcmp(box,"\x3d\x80\x00\x00\x00\x0f\x84\x01\x02\x00\x00",sizeof(box))&&
        sc_phys_read(p->query+0x531u,upper,sizeof(upper))&&
        !memcmp(upper,"\xd9\x87\x98\x00\x00\x00\xd8\x46\x30\xd8\x5c\x24\x28\xdf\xe0\xf6\xc4\x01\x0f\x85\xb7\x00\x00\x00",sizeof(upper))&&
        sc_phys_read(0x4b55b8u,height,sizeof(height))&&sc_game_u32(height)==0x3d99999au&&
        sc_phys_read(p->rotate,rotate,sizeof(rotate))&&
        !memcmp(rotate,"\x83\xec\x1c\x56\x8b\x74\x24\x24\x85\xf6\x0f\x84\xa9\x00\x00\x00",sizeof(rotate))&&
        sc_phys_read(p->rotate+0x9bu,tail,sizeof(tail))&&
        !memcmp(tail,"\x8b\xf0\x8b\xc6\x5e\x83\xc4\x1c\xc2\x18\x00",sizeof(tail));
}

typedef DWORD (WINAPI *ScBirdQuery)(DWORD,DWORD);
/* Forward once, with the original arguments. Count the same obstacle
 * predicate as the caller. No logging or game writes here. */
static DWORD WINAPI sc_bird_query(DWORD actor,DWORD mask){
    const ScBirdProfile *p=sc_bird_profile;
    DWORD hit=((ScBirdQuery)(uintptr_t)p->query)(actor,mask);
    sc_birds.pending_actor=sc_birds.pending_lift=0;
    if(sc_birds.active&&mask==0x1391u){
        unsigned slot=sc_bird_slot(actor,p->workers,p->soldiers);
        if(slot<SC_FLYERS){
            DWORD flags=0;
            if(hit&&(hit>0xffffffa8u||!sc_phys_read(hit+0x54u,&flags,4))){
                flags=0;++sc_birds.misses;
            }
            sc_bird_contact(&sc_birds.track[slot].contact,hit,flags);
            ++sc_birds.calls;
            if(flags&0x1390u){++sc_birds.turns;sc_birds.pending_actor=actor;}
            ScBirdStreak *s=&sc_birds.streak[slot];
            float dt=sc_motion_trial?sc_motion_delta():0.2f;
            if(sc_bird_stuck(s,hit,flags,dt)&&sc_bird_clearance&&
               (sc_birds.level==1u||sc_birds.level==2u))sc_birds.pending_lift=1;
            if(s->run>sc_birds.longest)sc_birds.longest=s->run;
        }else if(hit&&sc_motion_trial){
            DWORD human=actor-sc_motion_profile->civilians,shot=actor-sc_motion_profile->shots;
            if(human<45u*SC_BIRD_STRIDE&&human%SC_BIRD_STRIDE==0)++sc_motion_stats.civilians;
            if(shot<124u*SC_BIRD_STRIDE&&shot%SC_BIRD_STRIDE==0)++sc_motion_stats.shots;
        }
    }
    return hit;
}
/* This is the single rotation call immediately following the query on the
 * game thread. Only the two flyer pools get a time-scaled increment.
 * The optional lift runs separately after the original rotation. */
static DWORD WINAPI sc_bird_rotate(DWORD matrix,float x,float y,float z,float angle,DWORD mode){
    const ScBirdProfile *p=sc_bird_profile;
    DWORD actor=sc_birds.pending_actor;
    unsigned lift_pending=sc_birds.pending_lift;
    sc_birds.pending_actor=sc_birds.pending_lift=0;
    if(actor&&sc_birds.active&&x==0.f&&y==1.f&&z==0.f&&angle==10.f&&mode==2u)
        angle=sc_motion_adjust(&sc_motion_stats.flyers,angle,sc_motion_delta());
    DWORD result=((ScMotionRotate)(uintptr_t)p->rotate)(matrix,x,y,z,angle,mode);
    if(!actor||!lift_pending||!matrix||result!=matrix||!sc_birds.active)return result;
    unsigned slot=sc_bird_slot(actor,p->workers,p->soldiers);
    if(slot>=SC_FLYERS)return result;
    ++sc_birds.attempts;
    DWORD a[0x88/4],hit=sc_birds.streak[slot].obstacle;
    float top,body[4];
    if(!hit||hit>0xffffff63u||!sc_phys_read(actor,a,sizeof(a))||
       !sc_phys_read(hit+0x98u,&top,sizeof(top))){++sc_birds.misses;return result;}
    if(a[0x18/4]!=matrix||a[0x80/4]!=1u||a[0x84/4]!=0u||
       a[0x54/4]!=(slot<SC_WORKERS?2u:0x20u))return result;
    memcpy(body,a+0x24/4,sizeof(body));
    float *m=(float*)(uintptr_t)matrix;
    float lift=sc_bird_lift(m,body,body[3],top);
    if(lift>0.f){
        m[13]+=lift;
        ++sc_birds.lifts;
        if(lift>sc_birds.max_lift)sc_birds.max_lift=lift;
    }
    return result;
}
static unsigned sc_bird_install(const ScPhysicsProfile *phys,unsigned trial){
    if(!phys)return 0;
    unsigned idx=(unsigned)(phys-sc_phys_profiles);
    if(idx>=sizeof(sc_bird_profiles)/sizeof(sc_bird_profiles[0]))return 0;
    const ScBirdProfile *p=&sc_bird_profiles[idx];
    if(!sc_bird_qualify(p))return 0;
    ScCarouselPlan plan={0};
    plan.count=1;
    plan.patch[0]=(ScCarouselPatch){0,4,p->query-p->call-5u,
                                   (DWORD)(uintptr_t)sc_bird_query-p->call-5u};
    sc_bird_clearance=trial&&sc_bird_can_lift(p);
    if(sc_bird_clearance||sc_motion_trial){
        plan.patch[1]=(ScCarouselPatch){62,4,p->rotate-p->call-67u,
                                       (DWORD)(uintptr_t)sc_bird_rotate-p->call-67u};
        plan.count=2;
    }
    sc_bird_profile=p;
    unsigned status=sc_apply_carousel_plan((unsigned char*)(uintptr_t)0x400000u,
        (unsigned char*)(uintptr_t)(p->call+1u),plan.count==2?66u:4u,&plan);
    if(status!=1u&&status!=3u){sc_bird_profile=NULL;sc_bird_clearance=0;}
    return status;
}
static void sc_bird_summary(ScPadReport report,DWORD now,const char *event){
    char line[320];
    int n=snprintf(line,sizeof(line),
        "bird_%s level=%u ms=%u calls=%u turns=%u windows=%u tight=%u repeated=%u both=%u misses=%u details=%u "
        "longest80=%u attempts=%u lifts=%u max_lift_1e3=%u",
        event,sc_birds.level,(unsigned)(now-sc_birds.start),sc_birds.calls,sc_birds.turns,
        sc_birds.windows,sc_birds.tight,sc_birds.repeated,sc_birds.both,sc_birds.misses,sc_birds.details,
        sc_birds.longest,sc_birds.attempts,sc_birds.lifts,(unsigned)(sc_birds.max_lift*1000.f+0.5f));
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
    if(!state||!ptr||t->matrix!=ptr||t->model!=model)sc_birds.streak[slot]=(ScBirdStreak){0};
    if(!state||!ptr){*t=(ScBirdTrack){0};return;}
    float m[15];
    if(ptr>0xffffffffu-sizeof(m)||!sc_phys_read(ptr,m,sizeof(m))){
        ++sc_birds.misses;*t=(ScBirdTrack){0};sc_birds.streak[slot]=(ScBirdStreak){0};return;
    }
    ScBirdSample sample={m[12],m[13],m[14],m[8],m[10]};
    if(!sc_bird_valid(sample)){++sc_birds.misses;sc_birds.streak[slot]=(ScBirdStreak){0};}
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
        unsigned off=GetEnvironmentVariableW(L"SCORCHED_BIRD_CLEARANCE",trial,4)==1u&&trial[0]==L'0';
        unsigned status=sc_bird_install(sc_phys_bind(),!off);
        report(sc_bird_profile?"bird_probe_installed":"bird_probe_unsupported",status,0,0,0);
        if(sc_bird_profile)report(sc_bird_clearance?"bird_clearance_installed":
            off?"bird_clearance_disabled":"bird_clearance_unsupported",status,0,0,0);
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
        memset(sc_birds.streak,0,sizeof(sc_birds.streak));
    }
    sc_birds.last=now;
    /* Two bulk reads followed by one checked matrix read per live slot. */
    static DWORD pool[SC_WORKERS][SC_BIRD_STRIDE/4];
    for(unsigned group=0;group<2;++group){
        unsigned count=group?SC_SOLDIERS:SC_WORKERS,first=group?SC_WORKERS:0;
        if(!sc_phys_read(group?p->soldiers:p->workers,pool,count*sizeof(pool[0]))){
            ++sc_birds.misses;
            memset(sc_birds.streak+first,0,count*sizeof(ScBirdStreak));
            memset(sc_birds.track+first,0,count*sizeof(ScBirdTrack));continue;
        }
        for(unsigned i=0;i<count;++i)sc_bird_observe(report,now,first+i,pool[i]);
    }
    if(now-sc_birds.summary>=5000u)sc_bird_summary(report,now,"summary");
}
#endif
