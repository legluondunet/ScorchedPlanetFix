/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_bird_probe.h"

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
    check_motion();
    puts("SCORCHED_BIRD_PROBE_PASS pools, contacts, motion and resets");
    return 0;
}
