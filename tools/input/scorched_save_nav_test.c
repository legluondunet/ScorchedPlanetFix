/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_save_nav.h"

int main(void){
    ScSaveNav n={0};
    assert(sc_save_nav_step(&n,32767,1,1,0)==0);
    assert(sc_save_nav_step(&n,0,1,1,1)==0);
    assert(sc_save_nav_step(&n,12000,1,1,2)==0);
    assert(sc_save_nav_step(&n,20000,1,0,3)==0);
    assert(sc_save_nav_step(&n,20000,1,1,4)==1);
    assert(sc_save_nav_step(&n,10000,1,1,5)==0);
    assert(sc_save_nav_step(&n,32767,1,1,253)==0);
    assert(sc_save_nav_step(&n,32767,1,0,254)==0);
    assert(sc_save_nav_step(&n,32767,1,1,255)==1);
    assert(sc_save_nav_step(&n,-32768,1,0,256)==0);
    assert(sc_save_nav_step(&n,-32768,1,1,257)==-1);
    assert(sc_save_nav_step(&n,0,1,0,258)==0);
    assert(sc_save_nav_step(&n,-32768,1,1,259)==-1);
    assert(sc_save_nav_step(&n,-32768,0,1,300)==0);
    assert(sc_save_nav_step(&n,-32768,1,1,400)==0);
    assert(sc_save_nav_step(&n,0,1,0,401)==0);
    assert(sc_save_nav_step(&n,-32768,1,1,UINT32_MAX-100)==-1);
    assert(sc_save_nav_step(&n,-32768,1,1,100)==0);
    assert(sc_save_nav_step(&n,-32768,1,1,150)==-1);
    assert(sc_save_name_x("7:TESTX")==36);
    assert(sc_save_name_x("1:123456789012")==8);
    assert(sc_save_name_x("1:")==56);
    uint16_t pixels[128u*128u]={0};
    sc_save_arrow_pixels(pixels);
    unsigned count=0;
    for(unsigned y=0;y<128u;y++)for(unsigned x=0;x<128u;x++){
        uint16_t color=pixels[y*128u+x];
        if(color){
            assert(y>=84u&&y<92u&&(x<7u||x>=121u));
            assert(color==pixels[y*128u+127u-x]);
            ++count;
        }
    }
    assert(count==64u);
    assert(sc_save_arrow_hit(-.375f,.2f,640,480)==-1);
    assert(sc_save_arrow_hit(.375f,.2f,640,480)==1);
    assert(sc_save_arrow_hit(-.375f,.24f,320,200)==-1);
    assert(sc_save_arrow_hit(.375f,.24f,320,200)==1);
    assert(sc_save_arrow_hit(-.375f,.24f,640,400)==-1);
    assert(sc_save_arrow_hit(0,.2f,640,480)==0);
    assert(sc_save_arrow_hit(.375f,0,640,480)==0);
    assert(sc_save_arrow_hit(.375f,.2f,800,600)==0);
    puts("SCORCHED_SAVE_NAV_PASS neutral, busy animation, repeat, reversal, wrap, focus, centered name, arrows");
    return 0;
}
