/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "scorched_controller_label.h"
#include "scorched_controls_status.h"
int main(int argc,char **argv){
    char label[SC_CONTROLLER_LABEL_MAX+1];
    sc_controller_label(label,5,"Sony Interactive Entertainment Wireless Controller");
    assert(!strcmp(label,"DUALSHOCK 4"));
    sc_controller_label(label,2,"Xbox controller");assert(!strcmp(label,"XBOX 360"));
    sc_controller_label(label,0,"EasySMX");assert(!strcmp(label,"EASYSMX"));
    sc_controller_label(label,1,"  Very  long controller name");assert(!strcmp(label,"VERY LONG C."));
    sc_controller_label(label,0,NULL);assert(!strcmp(label,"GAMEPAD"));
    assert(sc_label_language("CLAVIER")==SC_LANG_FR&&!strcmp(sc_label_no_pad(SC_LANG_FR),"SANS MANETTE"));
    assert(sc_label_language("Keyboard")==SC_LANG_EN&&!strcmp(sc_label_no_pad(SC_LANG_EN),"NO GAMEPAD"));
    assert(sc_label_language("TASTATUR")==SC_LANG_DE&&sc_label_language("TECLADO")==SC_LANG_ES&&sc_label_language("TASTIERA")==SC_LANG_IT);
    assert(sc_label_center("DUALSHOCK 4")==20&&sc_label_center("SANS MANETTE")==16);
    /* Offline verification of supplied PE section dumps; no game binaries
     * are in the repository or required by CI. */
    static unsigned char code[0x200000];
    ScStatusPlan plan;
    assert(!sc_status_plan(code,sizeof(code),0x400000,0x1000,0x4c2f8c,0x700000,&plan));
    /* Keep use of shared helpers covered in this translation unit. */
    assert(!sc_carousel_plan(sc_glide_carousel,code,4,0x4c2f8c,code,4,0x4b4000,&plan.edits));
    assert(!sc_carousel_plan(sc_matrox_carousel,code,4,0x4cd1e4,code,4,0x4b5000,&plan.edits));
    sc_carousel_write(code,4,0x12345678u);assert(sc_carousel_read(code,4)==0x12345678u);
    if(argc==3){
        unsigned device;assert(sscanf(argv[2],"%x",&device)==1);
        FILE *f=fopen(argv[1],"rb");assert(f);
        unsigned len=(unsigned)fread(code,1,sizeof(code),f);fclose(f);
        assert(sc_status_plan(code,len,0x400000,0x1000,device,0x700000,&plan));
        assert(plan.edits.count==2);
        ScCarouselPatch a=plan.edits.patch[0],b=plan.edits.patch[1];
        assert(b.length==4);
        if(plan.profile->matrox)assert(a.before==0xa1&&a.after==0xe8);
        else assert(a.before==8&&a.after==20);
        assert(sc_carousel_read(code+a.offset,a.length)==a.before&&sc_carousel_read(code+b.offset,b.length)==b.before);
        assert(0x401000+b.offset+4+b.after==0x700000);
        /* Reject partially modified or mismatched code. */
        code[a.offset]^=1;assert(!sc_status_plan(code,len,0x400000,0x1000,device,0x700000,&plan));
        code[a.offset]^=1;code[b.offset]^=1;
        assert(!sc_status_plan(code,len,0x400000,0x1000,device,0x700000,&plan));
    }
    puts("SCORCHED_CONTROLS_STATUS_PASS");
    return 0;
}
