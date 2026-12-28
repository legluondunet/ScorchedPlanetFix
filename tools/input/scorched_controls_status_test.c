/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "scorched_controller_label.h"
#include "scorched_controls_status.h"
#include "scorched_guide_sites.h"
#include "scorched_control_guide.h"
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
    for(unsigned lang=SC_LANG_EN;lang<=SC_LANG_FR;lang++){
        for(unsigned device=0;device<=1;device++){
            for(int type=0;type<=6;type++){
                for(unsigned page=0;page<sc_guide_count(device);page++){
                    const ScGuidePage *g=sc_guide_get_page(device,page);
                    assert(g->count<=(device?7u:8u));
                    for(unsigned i=0;i<g->count;i++){
                        const char *a=sc_guide_action(g->rows+i,lang);
                        const char *k=sc_guide_button(g->rows+i,device,type,lang);
                        assert(*a&&*k&&strlen(a)+strlen(k)<=(device?13u:14u));
                    }
                }
            }
        }
    }
    /* The selector is separate; both directions wrap inside the guide. */
    for(unsigned device=0;device<=1;device++){
        unsigned n=sc_guide_count(device),page=0;
        for(unsigned i=1;i<n;i++){page=sc_guide_cycle(device,page,1);assert(page==i);}
        assert(sc_guide_cycle(device,page,1)==0);
        page=0;
        for(unsigned i=n;i--;){page=sc_guide_cycle(device,page,0);assert(page==i);}
        for(unsigned i=0;i<n;i++){
            assert(sc_guide_cycle(device,sc_guide_cycle(device,i,1),0)==i);
            assert(sc_guide_cycle(device,sc_guide_cycle(device,i,0),1)==i);
        }
        assert(sc_guide_can_open(device,device,0,1));
        assert(!sc_guide_can_open(device,1u-device,0,1));
        assert(!sc_guide_can_open(device,device,1,1));
        assert(!sc_guide_can_open(device,2,0,1));
    }
    /* Start or unplug while joystick is selected, reconnect, and keep
     * keyboard accessible throughout. Native rotation uses the flag. */
    assert(sc_guide_available_device(1,0)==0);
    assert(sc_guide_available_device(1,1)==1);
    assert(sc_guide_available_device(0,0)==0);
    assert(sc_guide_available_device(2,1)==0);
    assert(!sc_guide_can_open(1,1,0,0));
    assert(sc_guide_can_open(0,0,0,0));
    assert(sc_guide_can_open(1,1,0,1));
    assert(!strcmp(sc_guide_button(sc_guide_pilot+1,1,5,SC_LANG_EN),"R2"));
    assert(!strcmp(sc_guide_button(sc_guide_pilot+5,1,5,SC_LANG_FR),"CROIX"));
    assert(!strcmp(sc_guide_button(sc_guide_pilot+5,1,0,SC_LANG_EN),"A"));
    unsigned char keys[SC_K_SIZE]={0};
    keys[0x09]=SC_K_MAP|0x80;keys[0x70]=0xa8;keys[1]=SC_K_FIRE;keys[256]=SC_K_FIRE;keys[257]=SC_K_ACCEL;
    assert(sc_key_reset(keys)==SC_KEY_OK);
    for(unsigned i=0;i<sizeof(sc_key_defaults)/sizeof(sc_key_defaults[0]);i++){
        const ScKeyDefault *d=sc_key_defaults+i;
        assert(sc_key_editable(d->action)&&sc_key_find(keys,d->action)==d->key);
    }
    assert(sc_key_rebind(keys,SC_K_CALL,'G')==SC_KEY_OK);
    assert(!keys[0x24]&&sc_key_find(keys,SC_K_CALL)=='G');
    assert(sc_key_rebind(keys,SC_K_CALL,'T')==SC_KEY_CONFLICT);
    assert(sc_key_rebind(keys,SC_K_CALL,0x70)==SC_KEY_CONFLICT);
    assert(sc_key_rebind(keys,SC_K_CALL,0x1b)==SC_KEY_UNSUPPORTED);
    assert(sc_key_rebind(keys,SC_K_MAP,'H')==SC_KEY_UNSUPPORTED);
    assert(sc_key_find(keys,SC_K_CALL)=='G'&&sc_key_find(keys,SC_K_TARGET)=='T');
    assert(sc_key_rebind(keys,SC_K_FIRE,'H')==SC_KEY_OK);
    assert(keys[1]==SC_K_FIRE&&keys[256]==SC_K_FIRE&&keys[257]==SC_K_ACCEL);
    assert(sc_key_reset(keys)==SC_KEY_OK);
    assert(!keys['G']&&!keys['H']&&sc_key_find(keys,SC_K_CALL)==0x24&&sc_key_find(keys,SC_K_MAP)==0x09);
    assert(keys[0x70]==0xa8&&keys[1]==SC_K_FIRE&&keys[256]==SC_K_FIRE&&keys[257]==SC_K_ACCEL);
    keys[0x24]=0x87;assert(sc_key_reset(keys)==SC_KEY_CONFLICT&&keys[0x24]==0x87);
    assert(sc_key_row(.1f,-.27f,320,200,7)==0);
    assert(sc_key_row(.1f,-.17f,640,400,7)==1);
    assert(sc_key_row(.1f,.33f,640,400,7)==6);
    assert(sc_key_row(.1f,.4f,640,400,7)==-1);
    assert(sc_key_row(-.1f,0,640,400,7)==-1);
    assert(sc_key_row(.1f,-.5f,640,400,7)==-1);
    assert(sc_key_row(.4f,0,640,400,7)==-1);
    /* Offline verification of supplied PE section dumps; no game binaries
     * are in the repository or required by CI. */
    static unsigned char code[0x200000];
    ScStatusPlan plan;ScCarouselPlan editor;
    assert(!sc_keyboard_plan(sc_status_profiles,code,sizeof(code),0x400000,0x1000,0x700900,&editor));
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
        assert(sc_keyboard_plan(plan.profile,code,len,0x400000,0x1000,0x700900,&editor));
        const ScKeyboardSites *ks=sc_keyboard_sites+(plan.profile-sc_status_profiles);
        code[ks->reset-0x1000]^=1;
        assert(!sc_keyboard_plan(plan.profile,code,len,0x400000,0x1000,0x700900,&editor));
        code[ks->reset-0x1000]^=1;
        assert(sc_keyboard_plan(plan.profile,code,len,0x400000,0x1000,0x700900,&editor));
        assert(editor.count==1);
        ScCarouselPatch ep=editor.patch[0];
        sc_carousel_write(code+ep.offset,ep.length,ep.after);
        assert(sc_status_target(code+ks->mouse_call-0x1000,0x400000+ks->mouse_call)==0x700900);
        sc_carousel_write(code+ep.offset,ep.length,ep.before);
        ScCarouselPlan guide;
        assert(sc_guide_patch_plan(plan.profile,code,len,0x400000,0x1000,
                0x700000,0x700100,0x700200,0x700300,0x700400,0x700500,0x700600,0x700700,0x700800,&guide));
        assert(guide.count>=25&&guide.count<SC_CAROUSEL_EDITS-2);
        const ScGuideSites *sites=sc_guide_sites+(plan.profile-sc_status_profiles);
        code[sites->icon-0x1000]^=1;
        assert(!sc_guide_patch_plan(plan.profile,code,len,0x400000,0x1000,
                0x700000,0x700100,0x700200,0x700300,0x700400,0x700500,0x700600,0x700700,0x700800,&guide));
        code[sites->icon-0x1000]^=1;
        /* Also reject a mismatched native arrow press/release site. */
        const unsigned arrow_sites[]={sites->key_call,sites->root_left,sites->icon_open-36u,sites->mouse_close};
        for(unsigned i=0;i<sizeof(arrow_sites)/sizeof(arrow_sites[0]);i++){
            code[arrow_sites[i]-0x1000]^=1;
            assert(!sc_guide_patch_plan(plan.profile,code,len,0x400000,0x1000,
                    0x700000,0x700100,0x700200,0x700300,0x700400,0x700500,0x700600,0x700700,0x700800,&guide));
            code[arrow_sites[i]-0x1000]^=1;
        }
        if(!plan.profile->matrox){
            unsigned mark=plan.profile->call+0x9eu-0x1000;
            code[mark]^=1;
            assert(!sc_guide_patch_plan(plan.profile,code,len,0x400000,0x1000,
                    0x700000,0x700100,0x700200,0x700300,0x700400,0x700500,0x700600,0x700700,0x700800,&guide));
            code[mark]^=1;
        }
        /* Exercise the qualified plan, including the actual hook targets. */
        assert(sc_guide_patch_plan(plan.profile,code,len,0x400000,0x1000,
                0x700000,0x700100,0x700200,0x700300,0x700400,0x700500,0x700600,0x700700,0x700800,&guide));
        for(unsigned i=0;i<guide.count;i++){
            ScCarouselPatch p=guide.patch[i];
            assert(sc_carousel_read(code+p.offset,p.length)==p.before);
            sc_carousel_write(code+p.offset,p.length,p.after);
        }
        const unsigned char *icon=code+sites->icon-0x1000;
        assert(icon[0]==0x57&&icon[1]==0xe8&&icon[6]==0xe9);
        assert(sc_status_target(icon+1,0x400000+sites->icon+1)==0x700000);
        assert(sc_status_target(icon+6,0x400000+sites->icon+6)==0x400000+sites->icon_open+15);
        const unsigned roots[]={sites->root_left,sites->icon_open-36u};
        for(unsigned i=0;i<2;i++){
            const unsigned char *r=code+roots[i]-0x1000;
            assert(r[0]==0xe8&&r[5]==0xe9);
            assert(sc_status_target(r,0x400000+roots[i])==0x700200+0x100*i);
            assert(sc_status_target(r+5,0x400000+roots[i]+5)==0x400000+sites->icon_open+15);
        }
        const unsigned char *key=code+sites->key_call-0x1000;
        assert(key[0]==0xe8&&sc_status_target(key,0x400000+sites->key_call)==0x700700);
        const unsigned char *close=code+sites->mouse_close-0x1000;
        assert(close[0]==0x50&&close[1]==0xe8&&close[6]==0xe9);
        assert(sc_status_target(close+1,0x400000+sites->mouse_close+1)==0x700800);
        assert(sc_status_target(close+6,0x400000+sites->mouse_close+6)==0x400000+sites->mouse_end);
        if(!plan.profile->matrox)
            assert(code[plan.profile->call+0x9eu-0x1000]==0xeb);
        for(unsigned i=guide.count;i--;){
            ScCarouselPatch p=guide.patch[i];sc_carousel_write(code+p.offset,p.length,p.before);
        }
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
