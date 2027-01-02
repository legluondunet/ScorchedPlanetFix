/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "scorched_bird_probe.h"
#include "scorched_motion.h"

static void check_slots(void){
    const uint32_t w=0x10000,s=0x20000;
    for(unsigned pool=0;pool<2;pool++){
        uint32_t base=pool?s:w;
        unsigned count=pool?12:24,offset=pool?24:0;
        assert(sc_bird_slot(base-0x160,w,s)==SC_FLYERS);
        for(unsigned i=0;i<count;i++){
            uint32_t actor=base+i*0x160;
            assert(sc_bird_slot(actor,w,s)==offset+i);
            assert(sc_bird_slot(actor+1,w,s)==SC_FLYERS);
        }
        assert(sc_bird_slot(base+count*0x160,w,s)==SC_FLYERS);
    }
}

static void check_contacts(void){
    ScBirdTrack t={0};
    ScBirdContacts *c=&t.contact;
    for(unsigned i=0;i<7;i++)sc_bird_contact(c,1,0x10);
    sc_bird_contact(c,2,0x80);
    assert(c->run==1&&c->peak==7&&c->mask==0x10&&!sc_bird_repeated(&t));
    sc_bird_contact(c,2,0x40);
    assert(!c->run&&!c->last);
    sc_bird_contact(c,2,0x100);
    sc_bird_contact(c,0,0x100);
    assert(c->calls==11&&c->turns==9&&!c->run&&!c->last);
    for(unsigned i=0;i<6;i++)sc_bird_contact(c,1+i%2,0x200);
    assert(c->turns==15&&!sc_bird_repeated(&t));
    sc_bird_contact(c,1,0x1000);
    assert(c->peak==7&&sc_bird_repeated(&t));
    *c=(ScBirdContacts){0};
    for(unsigned i=0;i<8;i++)sc_bird_contact(c,3,0x80);
    assert(c->peak==8&&c->mask==0x80&&sc_bird_repeated(&t));
}

static void check_streak(void){
    ScBirdStreak s={0};
    for(unsigned i=0;i<7;i++)assert(!sc_bird_stuck(&s,1,0x80,0.2f));
    assert(!sc_bird_stuck(&s,2,0x80,0.2f)&&s.obstacle==2&&s.run==1);
    for(unsigned i=1;i<7;i++)assert(!sc_bird_stuck(&s,2,0x80,0.2f));
    assert(sc_bird_stuck(&s,2,0x80,0.2f));
    assert(sc_bird_stuck(&s,2,0x80,0.2f));
    assert(!sc_bird_stuck(&s,0,0x80,0.2f)&&!s.obstacle&&!s.run);
    /* A combined mask can count as a diagnostic turn but must never
     * qualify this obstacle for a correction. */
    const uint32_t invalid[]={0,0x10,0x81,0x90,0x1080};
    for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++){
        for(unsigned j=0;j<7;j++)assert(!sc_bird_stuck(&s,3,0x80,0.2f));
        assert(!sc_bird_stuck(&s,3,invalid[i],0.2f)&&!s.obstacle&&!s.run);
    }
}

static void check_timing(void){
    const unsigned rates[]={30,48,60,120,240};
    for(unsigned i=0;i<sizeof(rates)/sizeof(rates[0]);i++){
        ScBirdStreak streak={0};
        unsigned hz=rates[i],first=0;
        float dt=12.f/hz,angle=0.f;
        for(unsigned n=1;n<=hz;n++){
            angle+=sc_motion_angle(10.f,dt);
            int stuck=sc_bird_stuck(&streak,9,0x80,dt);
            if(stuck&&!first)first=n;
        }
        assert(angle>299.999f&&angle<300.001f);
        assert(first==(hz*8u+59u)/60u);
        assert(!sc_bird_stuck(&streak,10,0x80,dt));
        assert(streak.run==1);
        assert(!sc_bird_stuck(&streak,10,0x80,NAN)&&streak.run==0);
    }
    ScBirdStreak s={0};
    for(unsigned i=0;i<8;i++){
        assert(!sc_bird_stuck(&s,9,0x80,0.f));
        assert(sc_bird_stuck(&s,9,0x80,i%2?.34f:.06f)==(i==7));
    }
    assert(!sc_bird_stuck(&s,5,0x80,4.f));
    assert(sc_motion_angle(4.f,0.f)==0.f);
    assert(sc_motion_angle(4.f,4.f)==4.f);
    assert(sc_motion_angle(4.f,NAN)==4.f);
}

static void check_lift(void){
    float m[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 8,1.075f,8,1};
    float center[3]={0};
    float lift=sc_bird_lift(m,center,.1f,1.f);
    assert(lift>.029999f&&lift<.030001f);
    m[13]+=lift;
    assert(sc_bird_lift(m,center,.1f,1.f)==0);
    m[13]=1.075f;
    center[1]=.04f;
    assert(sc_bird_lift(m,center,.1f,1.f)==0);
    center[1]=-.044f;
    lift=sc_bird_lift(m,center,.1f,1.f);
    assert(lift>.073999f&&lift<.074001f);
    center[1]=-.046f;
    assert(sc_bird_lift(m,center,.1f,1.f)==0);

    /* Rotating the local center projects all three coordinates onto Y. */
    const float tilted[16]={.8f,.36f,-.48f,0, 0,.8f,.6f,0,
                            .6f,-.48f,.64f,0, 8,1.075f,8,1};
    const float offset[3]={.03f,-.01f,.02f};
    lift=sc_bird_lift(tilted,offset,.1f,1.f);
    assert(lift>.036799f&&lift<.036801f);
    center[1]=0;
    for(int sign=-1;sign<=1;sign+=2){
        m[13]=1.075f+sign*.00005f;
        assert(sc_bird_lift(m,center,.1f,1.f)>0);
        m[13]=1.075f+sign*.0002f;
        assert(sc_bird_lift(m,center,.1f,1.f)==0);
        float top=sign*129.f;
        m[13]=top+.075f;
        assert(sc_bird_lift(m,center,.1f,top)==0);
    }
    m[13]=1.075f;
    center[0]=.101f;
    assert(sc_bird_lift(m,center,.1f,1.f)==0);
    center[0]=0;
    m[1]=1.02f;
    assert(sc_bird_lift(m,center,.1f,1.f)==0);
    m[1]=0;
    assert(sc_bird_lift(m,center,.09f,1.f)==0);
    assert(sc_bird_lift(m,center,.11f,1.f)==0);
    const float invalid[]={NAN,INFINITY,-INFINITY};
    for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++){
        float bad=invalid[i];
        assert(sc_bird_lift(m,center,bad,1.f)==0);
        assert(sc_bird_lift(m,center,.1f,bad)==0);
        center[1]=bad;
        assert(sc_bird_lift(m,center,.1f,1.f)==0);
        center[1]=0;
        m[5]=bad;
        assert(sc_bird_lift(m,center,.1f,1.f)==0);
        m[5]=1;
        m[13]=bad;
        assert(sc_bird_lift(m,center,.1f,1.f)==0);
        m[13]=1.075f;
    }
}

static void check_motion(void){
    ScBirdTrack pivot={0},orbit={0},edge={0},still={0};
    const ScBirdSample start={8,2,8,1,0};
    const int dx[]={0,1,2,2,2,1,0,0,0},dz[]={0,0,0,1,2,2,2,1,0};
    for(unsigned i=0;i<9;i++){
        ScBirdSample p=start;
        unsigned now=i*150;
        sc_bird_sample(&still,now,1,2,p);
        unsigned j=(i+1)%8;
        p.fx=dx[j]-dx[i];p.fz=dz[j]-dz[i];
        sc_bird_sample(&pivot,now,1,2,p);
        if(i==6)assert(!sc_bird_tight(&pivot));
        if(i==7)assert(sc_bird_tight(&pivot));
        p.x+=dx[i];p.z+=dz[i];
        sc_bird_sample(&orbit,now,1,2,p);
        p.x=i?0.0625f:63.9375f;p.z=64.f-p.x;
        sc_bird_sample(&edge,now,1,2,p);
    }
    assert(sc_bird_tight(&pivot)&&!sc_bird_repeated(&pivot));
    assert(!sc_bird_tight(&still)&&!sc_bird_tight(&orbit)&&orbit.max_r2==8.f);
    assert(sc_bird_tight(&edge)&&edge.max_r2==0.03125f);
    sc_bird_sample(&pivot,1300,1,2,(ScBirdSample){8,1.5f,8,1,0});
    assert(!sc_bird_tight(&pivot)&&pivot.max_dy==0.5f);

    sc_bird_contact(&edge.contact,3,0x10);
    sc_bird_sample(&edge,1400,4,2,start);
    assert(edge.samples==1&&edge.begin==1400&&!edge.contact.calls&&!edge.max_r2);
    sc_bird_sample(&edge,1500,4,3,start);
    assert(edge.samples==1&&edge.begin==1500&&edge.min_dot==1.f);
    sc_bird_sample(&edge,1600,4,3,(ScBirdSample){65,2,8,1,0});
    assert(!edge.samples&&!edge.matrix);
    sc_bird_sample(&edge,1700,4,3,start);
    sc_bird_sample(&edge,1800,0,3,start);
    assert(!edge.samples&&!edge.model);
}

int main(void){
    check_slots();
    check_contacts();
    check_streak();
    check_timing();
    check_lift();
    check_motion();
    puts("SCORCHED_BIRD_PROBE_PASS pools, contacts, streaks, clearance, motion and resets");
    return 0;
}
