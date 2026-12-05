/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "scorched_winmm.h"
int main(void){
    ScWinmmPort port={0};JOYCAPSA caps={0};
    JOYINFOEX j={0};j.dwSize=sizeof(j);j.dwFlags=0x83;
    assert(sc_winmm_poll(&port,0,&j)==JOYERR_PARMS);
    assert(!sc_winmm_reserve(&port,32));
    assert(sc_winmm_reserve(&port,0)&&!sc_winmm_reserve(&port,1));
    assert(sc_winmm_caps(&port,0,&caps,sizeof(caps))==JOYERR_NOERROR);
    assert(caps.wXmin==0&&caps.wYmin==0&&caps.wXmax==65534&&caps.wYmax==65534);
    assert(caps.wNumAxes==2&&caps.wMaxAxes==2&&caps.wNumButtons==4&&caps.wMaxButtons==4);
    assert(!strcmp(caps.szPname,"ScorchedPlanetFix SDL3"));
    JOYCAPSA saved=caps;
    assert(sc_winmm_caps(&port,1,&caps,sizeof(caps))==JOYERR_PARMS);
    assert(sc_winmm_caps(&port,0,&caps,sizeof(caps)-1)==JOYERR_PARMS);
    assert(!memcmp(&saved,&caps,sizeof(caps)));
    j.dwFlags=0;assert(sc_winmm_poll(&port,0,&j)==JOYERR_UNPLUGGED);
    j.dwFlags=0x83;j.dwZpos=0x12345678;j.dwPOV=0x11223344;
    assert(sc_winmm_poll(&port,0,&j)==JOYERR_NOERROR);
    assert(j.dwXpos==32767&&j.dwYpos==32767&&!j.dwButtons&&!j.dwButtonNumber);
    assert(j.dwZpos==0x12345678&&j.dwPOV==0x11223344);
    ScPadState s={0};ScPadSample p={.id=1};
    ScLegacyButtonMap map={{SP_RT,SP_LT,SP_SOUTH,SP_WEST}};
    sc_pad_step(&s,1,&p);
    p.lx=32767;p.ly=-32768;p.rt=16000;p.buttons=SP_WEST;
    sc_pad_step(&s,1,&p);
    assert(sc_winmm_update(&port,1,&s,&map));
    j.dwFlags=0;assert(sc_winmm_poll(&port,0,&j)==JOYERR_NOERROR);
    j.dwFlags=0x83;assert(sc_winmm_poll(&port,0,&j)==JOYERR_NOERROR);
    assert(j.dwXpos==65534&&j.dwYpos==0&&j.dwButtons==9&&j.dwButtonNumber==1);
    JOYINFOEX prior=j;j.dwFlags=0xff;prior.dwFlags=0xff;
    assert(sc_winmm_poll(&port,0,&j)==JOYERR_PARMS&&!memcmp(&j,&prior,sizeof(j)));
    j.dwFlags=0x83;j.dwSize=51;prior=j;
    assert(sc_winmm_poll(&port,0,&j)==JOYERR_PARMS&&!memcmp(&j,&prior,sizeof(j)));
    j.dwSize=sizeof(j);
    sc_pad_step(&s,0,&p);
    assert(sc_winmm_update(&port,1,&s,&map));
    assert(sc_winmm_poll(&port,0,&j)==JOYERR_NOERROR&&j.dwXpos==32767&&!j.dwButtons);
    assert(sc_winmm_update(&port,0,&s,&map));
    j.dwFlags=0;assert(sc_winmm_poll(&port,0,&j)==JOYERR_UNPLUGGED);
    j.dwFlags=0x83;assert(sc_winmm_poll(&port,0,&j)==JOYERR_NOERROR&&j.dwYpos==32767&&!j.dwButtons);
    assert(sc_winmm_caps(&port,0,&caps,sizeof(caps))==JOYERR_NOERROR&&!memcmp(&saved,&caps,sizeof(caps)));
    sc_winmm_release(&port);
    assert(sc_winmm_poll(&port,0,&j)==JOYERR_PARMS);
    assert(sc_winmm_reserve(&port,2));
    assert(sc_winmm_poll(&port,0,&j)==JOYERR_PARMS);
    assert(sc_winmm_poll(&port,2,&j)==JOYERR_NOERROR&&!j.dwButtons);
    puts("SCORCHED_WINMM_ABI_PASS caps=404 info=52");return 0;
}
