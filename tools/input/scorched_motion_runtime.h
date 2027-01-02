/* SPDX-License-Identifier: GPL-3.0-or-later
 * Logged 3DFX 1.06 trial. Scale only the qualified incremental rotations.
 * Do not change the world dispatcher, timer, matrix library or pose angles. */
#ifndef SCORCHED_MOTION_RUNTIME_H
#define SCORCHED_MOTION_RUNTIME_H
#include "scorched_motion.h"
typedef DWORD (WINAPI *ScMotionRotate)(DWORD,float,float,float,float,DWORD);
typedef struct {
    DWORD yaw,avoid[5],rotate,civilians,shots;
} ScMotionProfile;
static const ScMotionProfile sc_motion_profiles[]={
    {0x450b33,{0x43bf4a,0x4425e1,0x44a6c1,0x44bcd4,0x458e34},0x48bbc0,0x537e90,0x54a960},
    {0x450d91,{0x43c20a,0x4428a1,0x44a981,0x44bf94,0x4590e4},0x48be70,0x537ec0,0x54a990}
};
typedef struct {
    const volatile float *delta;
    const volatile DWORD *phase,*demo,*record;
    const volatile unsigned char *pause;
} ScMotionClock;
typedef struct {
    unsigned yaw,avoid[5],flyers,civilians,shots,scaled;
    float requested,applied;
} ScMotionStats;
static ScMotionStats sc_motion_stats;
static ScMotionClock sc_motion_clock;
static const ScMotionProfile *sc_motion_profile;
static ScMotionRotate sc_motion_original;
static unsigned sc_motion_checked,sc_motion_trial,sc_motion_active;
static DWORD sc_motion_start,sc_motion_last;

/* Negative is the bypass sentinel. A valid zero tick contributes no turn. */
static float sc_motion_delta(void){
    const ScMotionClock *c=&sc_motion_clock;
    if(!sc_motion_trial||*c->phase!=2u||*c->pause||*c->demo||*c->record)return -1.f;
    float dt=*c->delta;
    return dt>=0.f&&dt<=8.f?dt:-1.f;
}
static float sc_motion_adjust(unsigned *counter,float angle,float dt){
    if(dt<0.f||angle==0.f)return angle;
    ++*counter;
    float adjusted=sc_motion_angle(angle,dt);
    if(adjusted!=angle)++sc_motion_stats.scaled;
    return adjusted;
}
static DWORD WINAPI sc_motion_yaw(DWORD m,float x,float y,float z,float a,DWORD mode){
    float dt=sc_motion_delta();
    if(dt>=0.f&&mode==2u&&x==0.f&&y==-1.f&&z==0.f&&a>=-4.01f&&a<=4.01f){
        sc_motion_stats.requested+=a<0.f?-a:a;
        a=sc_motion_adjust(&sc_motion_stats.yaw,a,dt);
        sc_motion_stats.applied+=a<0.f?-a:a;
    }
    return sc_motion_original(m,x,y,z,a,mode);
}
#define SC_MOTION_AVOID(i) \
    static DWORD WINAPI sc_motion_avoid_##i(DWORD m,float x,float y,float z,float a,DWORD mode){ \
        if(mode==2u&&x==0.f&&y==1.f&&z==0.f&&a==10.f) \
            a=sc_motion_adjust(&sc_motion_stats.avoid[i],a,sc_motion_delta()); \
        return sc_motion_original(m,x,y,z,a,mode); \
    }
SC_MOTION_AVOID(0)
SC_MOTION_AVOID(1)
SC_MOTION_AVOID(2)
SC_MOTION_AVOID(3)
SC_MOTION_AVOID(4)
#undef SC_MOTION_AVOID

static int sc_motion_qualify(const ScPhysicsProfile *phys,unsigned idx){
    const ScMotionProfile *p=&sc_motion_profiles[idx];
    const ScCadenceProfile *c=&sc_cadence_profiles[idx];
    unsigned char yaw[61],site[38],layout[32],rotate[16],tail[11],v[4];
    unsigned n=idx?39u:42u;
    /* Check the lateral-mode branch and filtered heading input, the
     * signed Y axis, destination, then the untouched lateral delta. */
    if(!sc_cadence_qualify(phys)||
       !sc_phys_read(0x400000u+c->demo,v,4)||!sc_phys_read(0x400000u+c->record,v,4)||
       !sc_phys_read(p->yaw-n,yaw,n+19u)||
       (idx?memcmp(yaw,"\x38\x9e\xb7\x00\x00\x00\x75\x26",8):
            memcmp(yaw,"\x80\xbe\xb7\x00\x00\x00\x00\x75\x28",9))||
       memcmp(yaw+(idx?8:9),"\xd9\x86\x90\x00\x00\x00\xd8\x0d\x54\x4f\x4b\x00\x6a\x02\x8b\x46\x18\x83\xec\x04\xd9\x1c\x24",23)||
       (idx?memcmp(yaw+n-8,"\x53\x68\x00\x00\x80\xbf\x53\x50\xe8",9):
            memcmp(yaw+n-10,"\x6a\x00\x68\x00\x00\x80\xbf\x6a\x00\x50\xe8",11))||
       sc_game_u32(yaw+n+1)!=p->rotate-p->yaw-5u||
       memcmp(yaw+n+5,"\xeb\x2c\xd9\x86\x90\x00\x00\x00\xd8\x0d",10)||
       sc_game_u32(yaw+n+15)!=0x400000u+phys->delta||
       !sc_phys_read(0x4b4f54u,v,4)||sc_game_u32(v)!=0x40800000u||
       !sc_phys_read(p->rotate,rotate,sizeof(rotate))||
       memcmp(rotate,"\x83\xec\x1c\x56\x8b\x74\x24\x24\x85\xf6\x0f\x84\xa9\x00\x00\x00",16)||
       !sc_phys_read(p->rotate+0x9bu,tail,sizeof(tail))||
       memcmp(tail,"\x8b\xf0\x8b\xc6\x5e\x83\xc4\x1c\xc2\x18\x00",11))return 0;
    for(unsigned i=0;i<5;i++){
        DWORD call=p->avoid[i];
        if(!sc_phys_read(call-33u,site,sizeof(site))||
           ((i==1u||i==2u)?memcmp(site,"\x85\xed\x74\x3b\xf7\x45\x54\x90\x13\x00\x00\x74\x19",13):
                           memcmp(site,"\x85\xff\x74\x3b\xf7\x47\x54\x90\x13\x00\x00\x74\x32",13))||
           memcmp(site+13,"\x6a\x02\x8b\x46\x18\x68\x00\x00\x20\x41\x6a\x00\x68\x00\x00\x80\x3f\x6a\x00\x50\xe8",21)||
           sc_game_u32(site+34)!=p->rotate-call-5u)return 0;
    }
    /* Other users of the shared flight function are observation only. */
    return sc_phys_read(0x4b4618u,layout,32)&&sc_game_u32(layout)==p->civilians&&
        sc_game_u32(layout+4)==45u&&sc_game_u32(layout+8)==0x80u&&sc_game_u32(layout+12)==4u&&
        sc_game_u32(layout+16)==p->shots&&sc_game_u32(layout+20)==124u&&
        sc_game_u32(layout+24)==0x80u&&sc_game_u32(layout+28)==8u;
}
static unsigned sc_motion_install(const ScPhysicsProfile *phys){
    if(!phys)return 0;
    unsigned idx=(unsigned)(phys-sc_phys_profiles);
    if(idx>=sizeof(sc_motion_profiles)/sizeof(sc_motion_profiles[0])||!sc_motion_qualify(phys,idx))return 0;
    const ScMotionProfile *p=&sc_motion_profiles[idx];
    const ScCadenceProfile *c=&sc_cadence_profiles[idx];
    static const ScMotionRotate handlers[]={sc_motion_yaw,sc_motion_avoid_0,sc_motion_avoid_1,
        sc_motion_avoid_2,sc_motion_avoid_3,sc_motion_avoid_4};
    const DWORD image=0x400000u;
    ScCarouselPlan plan={0};
    for(unsigned i=0;i<6;i++){
        DWORD call=i?p->avoid[i-1]:p->yaw;
        plan.patch[plan.count++]=(ScCarouselPatch){call+1u-image,4,p->rotate-call-5u,
                                                (DWORD)(uintptr_t)handlers[i]-call-5u};
    }
    sc_motion_original=(ScMotionRotate)(uintptr_t)p->rotate;
    sc_motion_profile=p;
    sc_motion_clock=(ScMotionClock){
        (const volatile float*)(uintptr_t)(image+phys->delta),
        (const volatile DWORD*)(uintptr_t)(image+c->phase),
        (const volatile DWORD*)(uintptr_t)(image+c->demo),
        (const volatile DWORD*)(uintptr_t)(image+c->record),
        (const volatile unsigned char*)(uintptr_t)(image+c->pause)};
    unsigned char *base=(unsigned char*)(uintptr_t)image;
    return sc_apply_carousel_plan(base,base,p->avoid[4]+5u-image,&plan);
}

static void sc_motion_summary(ScPadReport report,DWORD now,const char *event){
    const ScMotionStats *s=&sc_motion_stats;
    char line[384];
    int n=snprintf(line,sizeof(line),
        "motion_%s ms=%u ground_zero=%u yaw=%u degrees=%u/%u flyers=%u "
        "spiders=%u mammoths=%u triceratops=%u scorpions=%u yetis=%u scaled=%u civilian_hits=%u guided_hits=%u",
        event,(unsigned)(now-sc_motion_start),sc_motion_zero_steps,s->yaw,
        (unsigned)s->applied,(unsigned)s->requested,s->flyers,s->avoid[0],s->avoid[1],
        s->avoid[2],s->avoid[3],s->avoid[4],s->scaled,s->civilians,s->shots);
    if(report&&n>0&&(unsigned)n<sizeof(line))report(line,0,0,0,0);
    sc_motion_last=now;
}
static void sc_motion_finish(ScPadReport report,DWORD now){
    sc_motion_summary(report,now,"end");
    sc_motion_active=0;
}
static void sc_motion_outer(ScPadReport report){
    if(!sc_motion_checked){
        wchar_t value[4]={0};
        sc_motion_checked=1;
        if(!report||GetEnvironmentVariableW(L"SCORCHED_FIX_LOG",value,4)!=1u||value[0]!=L'1')return;
        if((GetEnvironmentVariableW(L"SCORCHED_MOTION_TRIAL",value,4)==1u&&value[0]==L'0')||
           (GetEnvironmentVariableW(L"SCORCHED_PHYSICS_CADENCE",value,4)==1u&&value[0]==L'1')){
            report("motion_trial_disabled",0,0,0,0);return;
        }
        unsigned status=sc_motion_install(sc_phys_bind());
        sc_motion_trial=status==1u||status==3u;
        report(sc_motion_trial?"motion_trial_installed":"motion_trial_unsupported",status,0,0,0);
    }
    if(!sc_motion_trial)return;
    DWORD now=GetTickCount();
    if(*sc_motion_clock.phase!=2u){
        if(sc_motion_active)sc_motion_finish(report,now);
    }else if(!sc_motion_active){
        sc_motion_active=1;sc_motion_start=now;sc_motion_zero_steps=0;
        sc_motion_stats=(ScMotionStats){0};
        sc_motion_summary(report,now,"begin");
    }else if(now-sc_motion_last>=5000u)sc_motion_summary(report,now,"summary");
}
#endif
