/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_save_nav.h"

int main(void){
    ScSaveNav n={0};
    assert(sc_save_nav_step(&n,SP_RIGHT,1,1,0)==0); /* held on entry */
    assert(sc_save_nav_step(&n,0,1,1,1)==0);
    assert(sc_save_nav_step(&n,(SP_LEFT|SP_RIGHT),1,1,2)==0);
    assert(sc_save_nav_step(&n,SP_RIGHT,1,0,3)==0); /* animation busy */
    assert(sc_save_nav_step(&n,SP_RIGHT,1,1,4)==1);
    assert(sc_save_nav_step(&n,SP_LEFT|SP_RIGHT,1,1,5)==0);
    assert(sc_save_nav_step(&n,SP_RIGHT,1,1,253)==0);
    assert(sc_save_nav_step(&n,SP_RIGHT,1,0,254)==0);
    assert(sc_save_nav_step(&n,SP_RIGHT,1,1,255)==1);
    assert(sc_save_nav_step(&n,SP_LEFT,1,0,256)==0);
    assert(sc_save_nav_step(&n,SP_LEFT,1,1,257)==-1);
    assert(sc_save_nav_step(&n,0,1,0,258)==0);
    assert(sc_save_nav_step(&n,SP_LEFT,1,1,259)==-1);
    assert(sc_save_nav_step(&n,SP_LEFT,0,1,300)==0); /* closed/edit/focus/owner changed */
    assert(sc_save_nav_step(&n,SP_LEFT,1,1,400)==0);
    assert(sc_save_nav_step(&n,0,1,0,401)==0);
    assert(sc_save_nav_step(&n,SP_LEFT,1,1,UINT32_MAX-100)==-1);
    assert(sc_save_nav_step(&n,SP_LEFT,1,1,100)==0);
    assert(sc_save_nav_step(&n,SP_LEFT,1,1,150)==-1);
    puts("SCORCHED_SAVE_NAV_PASS neutral, busy animation, repeat, reversal, wrap, focus");
    return 0;
}
