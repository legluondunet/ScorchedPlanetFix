/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_GUIDE_SITES_H
#define SCORCHED_GUIDE_SITES_H
#include "scorched_controls_status.h"
typedef struct {
    uint32_t init,entry,mode,available,icon,icon_open,prev,next,reset_key,enter,rebind_end,row_click,row_end;
    uint32_t root_left,key_call,key_handler,rotation_count,rotation_delta;
    uint32_t mouse_close,mouse_end,transition_duration,transition_count;
    uint32_t save[3], rebuild[13];
    unsigned rebuild_count;
} ScGuideSites;
/* Each address is an RVA. Call targets and instruction forms are qualified
 * before writing. The guide does not alter the game's persistent bindings. */
static const ScGuideSites sc_guide_sites[]={
    {0x272c0,0x270cc,0x12db9c,0x270c3,0x28d1b,0x28e1f,0x28e74,0x28eb7,0x2b5d4,0x2b9ca,0x2bbef,0x28ed0,0x2994b,
     0x28dba,0x35fe7,0x2a250,0xc3580,0xc2d48,
     0x28875,0x2994b,0xc356c,0xc3574,
     {0x27c70,0x29a2b,0x29c85},
     {0x28e29,0x28e79,0x28ec1,0x28f42,0x29eb4,0x29f47,0x29f58,0x2aeb9,0x2afe7,0x2b56d,0x2b586,0x2b5d9,0x2e79f},13},
    {0x27170,0x26f7c,0x12db6c,0x26f73,0x28bbc,0x28cbe,0x28d12,0x28d58,0x2b375,0x2b76b,0x2b990,0,0,
     0x28c5a,0x35d57,0x29ff0,0xc3550,0xc2d58,
     0x2871b,0x29718,0xc353c,0xc3544,
     {0x27b20,0x297fb,0x29a55},
     {0x28cc8,0x28d17,0x28d62,0x29c84,0x2ac5a,0x2ad88,0x2b30e,0x2b327,0x2b37a,0x2e549},10},
    {0x45130,0x44f44,0x24b43c,0x44f3b,0x465a6,0x466b3,0x4670c,0x46756,0x48cc3,0x48f17,0x49101,0,0,
     0x4664b,0x34b57,0x47990,0xcd78c,0xccfb8,
     0x4615b,0x47149,0xcd778,0xcd780,
     {0x45631,0x471ea,0x4741f},
     {0x466bd,0x46711,0x46760,0x47644,0x485b4,0x486e3,0x48c58,0x48c70,0x48cc8,0x4bc1e},10},
};
static int sc_guide_add(ScCarouselPlan *plan,const unsigned char *code,unsigned len,
                         uint32_t crva,uint32_t rva,const unsigned char *bytes,unsigned n){
    const unsigned char *p=sc_status_code(code,len,crva,rva,n);
    if(!p)return 0;
    for(unsigned i=0;i<n;){
        unsigned size=n-i>4u?4u:n-i;
        if(plan->count>=SC_CAROUSEL_EDITS)return 0;
        plan->patch[plan->count++]=(ScCarouselPatch){rva-crva+i,size,sc_carousel_read(p+i,size),sc_carousel_read(bytes+i,size)};
        i+=size;
    }
    return 1;
}
static int sc_guide_call(ScCarouselPlan *plan,const unsigned char *code,unsigned len,uint32_t base,uint32_t crva,
                          uint32_t at,uint32_t expected,uint32_t target){
    const unsigned char *p=sc_status_code(code,len,crva,at,5);
    if(!p||p[0]!=0xe8||sc_status_target(p,base+at)!=base+expected)return 0;
    unsigned char b[4];sc_carousel_write(b,4,target-(base+at+5u));
    return sc_guide_add(plan,code,len,crva,at+1u,b,4);
}
static int sc_guide_load(ScCarouselPlan *plan,const unsigned char *code,unsigned len,uint32_t base,uint32_t crva,
                          uint32_t at,uint32_t from,uint32_t target){
    const unsigned char *p=sc_status_code(code,len,crva,at,5);
    if(!p||p[0]!=0xa1||sc_carousel_read(p+1,4)!=base+from)return 0;
    unsigned char b[5];b[0]=0xe8;sc_carousel_write(b+1,4,target-(base+at+5u));
    return sc_guide_add(plan,code,len,crva,at,b,5);
}
static int sc_guide_page_store(const unsigned char *code,unsigned len,uint32_t base,uint32_t crva,
                               uint32_t at,uint32_t page,unsigned old){
    const unsigned char *p=sc_status_code(code,len,crva,at,10);
    return p&&p[0]==0xc7&&p[1]==0x05&&sc_carousel_read(p+2,4)==base+page&&sc_carousel_read(p+6,4)==old;
}
/* Route the tested graphical arrows to the native rotation handler, not
 * to the old RESET/CONFIG action. Native keyboard rotation is untouched. */
static int sc_guide_root_arrows(ScCarouselPlan *plan,const ScGuideSites *s,const ScStatusProfile *status,
                              const unsigned char *code,unsigned len,uint32_t base,uint32_t crva,
                              uint32_t previous,uint32_t next){
    unsigned prefix=status->matrox?14u:11u;
    uint32_t at_right=s->icon_open-36u;
    const unsigned char *ref=sc_status_code(code,len,crva,s->prev-36u,7);
    if(!ref)return 0;
    for(unsigned i=0;i<2;i++){
        uint32_t at=i?at_right:s->root_left;
        unsigned n=prefix+(i?4u:0u);
        const unsigned char *p=sc_status_code(code,len,crva,at-n,n+10u);
        if(!p)return 0;
        uint32_t model=base+status->device+(i?0x18u:0x14u);
        unsigned branch=status->matrox?12u:9u;
        if(status->matrox){
            if(p[0]!=0x8b||p[1]!=0x44||p[2]!=0x24||p[3]!=0x14||
               p[4]!=0x8b||p[5]!=0x0d||sc_carousel_read(p+6,4)!=model||
               p[10]!=0x3b||p[11]!=0xc8)return 0;
        }else if(p[0]!=0xa1||sc_carousel_read(p+1,4)!=model||
               p[5]!=0x39||p[6]!=0x44||p[7]!=0x24||p[8]!=(s->row_click?0x14:0x10))return 0;
        if(i?(p[branch]!=0x0f||p[branch+1]!=0x85):p[branch]!=0x75)return 0;
        for(unsigned j=0;j<7;j++)if(p[n+j]!=ref[j])return 0;
        unsigned char b[10];b[0]=0xe8;sc_carousel_write(b+1,4,(i?next:previous)-(base+at+5u));
        b[5]=0xe9;sc_carousel_write(b+6,4,s->icon_open+15u-(at+10u));
        if(!sc_guide_add(plan,code,len,crva,at,b,10))return 0;
    }
    return 1;
}
/* Glide still draws the original RESET prohibition over the left arrow
 * for non-joystick devices. With a read-only cyclic guide that action is
 * valid for both devices. Matrox has no corresponding overlay branch. */
static int sc_guide_remove_reset_mark(ScCarouselPlan *plan,const ScStatusProfile *status,
                                      const unsigned char *code,unsigned len,uint32_t base,uint32_t crva){
    if(status->matrox)return 1;
    uint32_t at=status->call+0x97u; /* native CMP device,1 after warning blit */
    const unsigned char *p=sc_status_code(code,len,crva,at,0x6bu+13u);
    if(!p||p[0]!=0x83||p[1]!=0x3d||sc_carousel_read(p+2,4)!=base+status->device||
       p[6]!=1||p[7]!=0x74||p[8]!=0x62||
       p[0x66]!=0xe8||sc_status_target(p+0x66,base+at+0x66u)!=base+status->blit||
       p[0x6b]!=0x83||p[0x6c]!=0x3d||sc_carousel_read(p+0x6d,4)!=base+status->device+0x1cu||
       p[0x71]!=2||p[0x72]!=0x0f||p[0x73]!=0x85)return 0;
    /* Change only JE to JMP: bypass the native disabled-action marker. */
    unsigned char jump=0xeb;
    return sc_guide_add(plan,code,len,crva,at+7u,&jump,1);
}
/* The native red X resolves its hit and plays the click sound before
 * computing its close-animation duration. Intercept only that matched
 * close path; other submenus retain precisely the two native stores. */
static int sc_guide_mouse_close_plan(ScCarouselPlan *plan,const ScGuideSites *s,
                                     const unsigned char *code,unsigned len,uint32_t base,uint32_t crva,
                                     uint32_t close){
    const unsigned char *p=sc_status_code(code,len,crva,s->mouse_close,27);
    const unsigned char *end=sc_status_code(code,len,crva,s->mouse_end,10);
    if(!p||!end||!sc_status_bytes(p,"\x85\xc0\x75\x05\xb8\x01\x00\x00\x00","xxxxxxxxx",9))return 0;
    unsigned first=(s->row_click||s->mouse_close==0x4615bu)?0x5d:0x5f;
    if(p[9]!=first||p[10]!=0xa3||sc_carousel_read(p+11,4)!=base+s->transition_duration||
       p[15]!=(first==0x5d?0x5f:0x5e)||p[16]!=0xa3||
       sc_carousel_read(p+17,4)!=base+s->transition_count||end[0]!=first)return 0;
    const unsigned char *ep=end+(first==0x5d?1u:0u);
    if(!sc_status_bytes(ep,"\x5f\x5e\x5b\x83\xc4\x2c\xc2\x10\x00","xxxxxxxxx",9))return 0;
    unsigned char b[15];b[0]=0x50;b[1]=0xe8;sc_carousel_write(b+2,4,close-(base+s->mouse_close+6u));
    b[6]=0xe9;sc_carousel_write(b+7,4,s->mouse_end-(s->mouse_close+11u));
    for(unsigned i=11;i<15;i++)b[i]=0x90;
    return sc_guide_add(plan,code,len,crva,s->mouse_close,b,15);
}
static int sc_guide_patch_plan(const ScStatusProfile *status,const unsigned char *code,unsigned len,
                               uint32_t base,uint32_t crva,uint32_t select,uint32_t rebuild,uint32_t previous,
                               uint32_t next,uint32_t no_op,uint32_t capture_mode,uint32_t save_mode,uint32_t key,uint32_t mouse_close,
                               ScCarouselPlan *plan){
    plan->count=plan->matched=0;
    /* sc_status_plan has already verified the profile. */
    unsigned index=(unsigned)(status-sc_status_profiles);
    if(index>=sizeof(sc_guide_sites)/sizeof(sc_guide_sites[0]))return 0;
    const ScGuideSites *s=sc_guide_sites+index;
    uint32_t page=status->device+0x1cu;
    const unsigned char *icon=sc_status_code(code,len,crva,s->icon,status->matrox?13:12);
    const unsigned char *hit=sc_status_code(code,len,crva,s->icon-8u,8);
    if(!icon||!hit||hit[0]!=0x85||hit[1]!=0xff||hit[2]!=0x0f||hit[3]!=0x8c)return 0;
    if(status->matrox){
        if(icon[0]!=0xa1||sc_carousel_read(icon+1,4)!=base+status->device||
           icon[5]!=0x3b||icon[6]!=0xc7||icon[7]!=0x0f||icon[8]!=0x84)return 0;
    }else if(icon[0]!=0x39||icon[1]!=0x3d||sc_carousel_read(icon+2,4)!=base+status->device||
             icon[6]!=0x0f||icon[7]!=0x84)return 0;
    if(!sc_guide_page_store(code,len,base,crva,s->icon_open,page,1)||
       !sc_guide_page_store(code,len,base,crva,s->next,page,0)||
       !sc_guide_page_store(code,len,base,crva,s->enter,page,2))return 0;
    /* Only the front icon opens the guide. Jump to the mouse epilogue. */
    unsigned char buf[13];
    unsigned count=status->matrox?13:12;
    buf[0]=0x57;buf[1]=0xe8;sc_carousel_write(buf+2,4,select-(base+s->icon+6u));
    buf[6]=0xe9;sc_carousel_write(buf+7,4,s->icon_open+15u-(s->icon+11u));
    for(unsigned i=11;i<count;i++)buf[i]=0x90;
    if(!sc_guide_add(plan,code,len,crva,s->icon,buf,count))return 0;
    if(!sc_guide_root_arrows(plan,s,status,code,len,base,crva,previous,next)||
       !sc_guide_remove_reset_mark(plan,status,code,len,base,crva)||
       !sc_guide_mouse_close_plan(plan,s,code,len,base,crva,mouse_close))return 0;
    /* Qualify the menu-key dispatch call, argument pushes and epilogue. */
    const unsigned char *key_site=sc_status_code(code,len,crva,s->key_call-15u,26);
    static const unsigned char key_before[]={0x8b,0x44,0x24,0x18,0x8b,0x4c,0x24,0x14,0x8b,0x54,0x24,0x10,0x50,0x51,0x52};
    static const unsigned char key_after[]={0x5f,0x5e,0x5b,0xc2,0x0c,0x00};
    if(!key_site)return 0;
    for(unsigned i=0;i<sizeof(key_before);i++)if(key_site[i]!=key_before[i])return 0;
    for(unsigned i=0;i<sizeof(key_after);i++)if(key_site[20u+i]!=key_after[i])return 0;
    if(!sc_guide_call(plan,code,len,base,crva,s->key_call,s->key_handler,key))return 0;
    const unsigned char *rot=sc_status_code(code,len,crva,(status->matrox?status->call:status->clear-13u)-60u,60);
    if(!rot)return 0;
    /* The native selector renderer applies its own model rotation using
     * these exact globals, even while the reference page is active. */
    unsigned count_ok=0,delta_ok=0;
    for(unsigned i=0;i+6u<=60u;i++){
        if((rot[i]==0xa1&&sc_carousel_read(rot+i+1,4)==base+s->rotation_count)||
           (rot[i]==0xff&&rot[i+1]==0x0d&&sc_carousel_read(rot+i+2,4)==base+s->rotation_count))count_ok=1;
        if(rot[i]==0xa1&&sc_carousel_read(rot+i+1,4)==base+s->rotation_delta)delta_ok=1;
    }
    if(!count_ok||!delta_ok)return 0;
    buf[0]=0xe8;sc_carousel_write(buf+1,4,next-(base+s->next+5u));
    for(unsigned i=5;i<10;i++)buf[i]=0x90;
    if(!sc_guide_add(plan,code,len,crva,s->next,buf,10))return 0;
    /* The old reset command must never change keys in this reference. */
    const unsigned char *r=sc_status_code(code,len,crva,s->prev,5);
    const unsigned char *k=sc_status_code(code,len,crva,s->reset_key,5);
    if(!r||!k||r[0]!=0xe8||k[0]!=0xe8||sc_status_target(r,base+s->prev)!=sc_status_target(k,base+s->reset_key))return 0;
    uint32_t reset=sc_status_target(r,base+s->prev)-base;
    if(!sc_guide_call(plan,code,len,base,crva,s->prev,reset,previous)||
       !sc_guide_call(plan,code,len,base,crva,s->reset_key,reset,no_op))return 0;
    /* Skip native rebind state entirely. FR/DE also has direct row clicks. */
    buf[0]=0xe9;sc_carousel_write(buf+1,4,s->rebind_end-(s->enter+5u));
    for(unsigned i=5;i<10;i++)buf[i]=0x90;
    if(!sc_guide_add(plan,code,len,crva,s->enter,buf,10))return 0;
    if(s->row_click){
        const unsigned char *p=sc_status_code(code,len,crva,s->row_click,6);
        if(!p||p[0]!=0x8b||p[1]!=0x3d||sc_carousel_read(p+2,4)!=base+page+4u)return 0;
        buf[0]=0xe9;sc_carousel_write(buf+1,4,s->row_end-(s->row_click+5u));buf[5]=0x90;
        if(!sc_guide_add(plan,code,len,crva,s->row_click,buf,6))return 0;
    }
    /* Always permit the joystick reference even without hardware. The
     * native availability flag is local to the selector. Preserve the
     * input mode from before menu entry across all save/exit paths. */
    const unsigned char *a=sc_status_code(code,len,crva,s->available,9);
    if(!a||a[0]!=0x75||a[1]!=0x07||a[2]!=0xc6||a[3]!=0x05||
       sc_carousel_read(a+4,4)!=base+status->device+4u||a[8]!=0)return 0;
    const unsigned char *entry=sc_status_code(code,len,crva,s->entry+5u,15);
    if(!entry||entry[0]!=0xc7||entry[1]!=0x05||sc_carousel_read(entry+2,4)!=base+s->mode||
       sc_carousel_read(entry+6,4)!=2||entry[10]!=0xa3||sc_carousel_read(entry+11,4)!=base+status->device)return 0;
    buf[0]=0xeb;
    if(!sc_guide_add(plan,code,len,crva,s->available,buf,1)||
       !sc_guide_load(plan,code,len,base,crva,s->entry,s->mode,capture_mode))return 0;
    for(unsigned i=0;i<3;i++){
        const unsigned offsets[]={5,29,17};
        const unsigned char *store=sc_status_code(code,len,crva,s->save[i]+offsets[i],5);
        if(!store||store[0]!=0xa3||sc_carousel_read(store+1,4)!=base+s->mode||
           !sc_guide_load(plan,code,len,base,crva,s->save[i],status->device,save_mode))return 0;
    }
    for(unsigned i=0;i<s->rebuild_count;i++)
        if(!sc_guide_call(plan,code,len,base,crva,s->rebuild[i],s->init,rebuild))return 0;
    plan->matched=1;return 1;
}
/* Independent qualification of the native keyboard storage and preference
 * writer. The mouse dispatch wrapper only handles editable texture rows. */
#include "scorched_keyboard.h"
typedef struct {
    uint32_t table,reset,save,save_loop,mouse_call,mouse_handler,mouse_coords,width,height;
} ScKeyboardSites;
static const ScKeyboardSites sc_keyboard_sites[]={
    {0x12c080,0x17eb0,0x7a8b0,0x7a954,0x35afc,0x28670,0x28703,0x1746d4,0x128f2c},
    {0x12c050,0x17d70,0x7a600,0x7a6a4,0x3586c,0x28520,0x285b0,0x1746a4,0x128efc},
    {0x249930,0x2c370,0x7b330,0x7b3cd,0x3466c,0x45f60,0x45fe6,0x291b24,0x2460e8},
};
static int sc_keyboard_plan(const ScStatusProfile *status,const unsigned char *code,unsigned len,
                            uint32_t base,uint32_t crva,uint32_t hook,ScCarouselPlan *plan){
    plan->count=plan->matched=0;
    unsigned index=(unsigned)(status-sc_status_profiles);
    if(index>=sizeof(sc_keyboard_sites)/sizeof(sc_keyboard_sites[0]))return 0;
    const ScKeyboardSites *k=sc_keyboard_sites+index;
    uint32_t table=base+k->table;
    const unsigned char *p=sc_status_code(code,len,crva,k->reset,0x1e0);
    if(!p||!sc_status_bytes(p,"\x57\x33\xc0\xbf","xxxx",4)||sc_carousel_read(p+4,4)!=table||
       !sc_status_bytes(p+8,"\xb9\x41\x00\x00\x00\xf3\xab","xxxxxxx",7))return 0;
    unsigned registers_found=0;
    for(unsigned j=15;j+21<=0x1e0;j++)
        if(sc_status_bytes(p+j,"\xb8\x1d\x00\x00\x00\xb9\x25\x00\x00\x00\xa2","xxxxxxxxxxx",11)&&
           sc_carousel_read(p+j+11,4)==table+0x11u&&p[j+15]==0x88&&p[j+16]==0x0d&&
           sc_carousel_read(p+j+17,4)==table+0x10u)registers_found=1;
    if(!registers_found)return 0;
    /* Check every editable default against the actual reset code, including
     * the two register stores used for Ctrl and Shift. */
    for(unsigned i=0;i<sizeof(sc_key_defaults)/sizeof(sc_key_defaults[0]);i++){
        const ScKeyDefault *d=sc_key_defaults+i;unsigned found=0;
        for(unsigned j=15;j+7<=0x1e0;j++){
            if(p[j]==0xc6&&p[j+1]==0x05&&sc_carousel_read(p+j+2,4)==table+d->key&&p[j+6]==d->action)found=1;
            if(d->action==SC_K_FIRE&&p[j]==0xa2&&sc_carousel_read(p+j+1,4)==table+d->key)found=1;
            if(d->action==SC_K_ACCEL&&p[j]==0x88&&p[j+1]==0x0d&&sc_carousel_read(p+j+2,4)==table+d->key)found=1;
        }
        if(!found)return 0;
    }
    const unsigned char *save=sc_status_code(code,len,crva,k->save,6);
    const unsigned char *loop=sc_status_code(code,len,crva,k->save_loop,41);
    if(!save||!loop||!(status->matrox?sc_status_bytes(save,"\x56\x57\x68","xxx",3):
        sc_status_bytes(save,"\x83\xec\x20\x56\x57\x68","xxxxxx",6))||
       loop[0]!=0x8a||loop[1]!=0x87||sc_carousel_read(loop+2,4)!=table||
       loop[6]!=0x50||loop[32]!=0x47||loop[33]!=0x81||loop[34]!=0xff||
       sc_carousel_read(loop+35,4)!=SC_K_SIZE||loop[39]!=0x7c)return 0;
    const unsigned char *mouse=sc_status_code(code,len,crva,k->mouse_call-20u,33);
    static const unsigned char before[]={0x8b,0x44,0x24,0x1c,0x8b,0x4c,0x24,0x18,0x8b,0x54,0x24,0x14,0x50,0x8b,0x44,0x24,0x14,0x51,0x52,0x50};
    if(!mouse)return 0;
    for(unsigned i=0;i<sizeof(before);i++)if(mouse[i]!=before[i])return 0;
    if(!sc_status_bytes(mouse+25,"\x5f\x5e\x5b\xc2\x10\x00","xxxxxx",6))return 0;
    const unsigned char *coords=sc_status_code(code,len,crva,k->mouse_coords,55);
    if(!coords||coords[0]!=0x8b||coords[1]!=0x35||sc_carousel_read(coords+2,4)!=base+k->width)return 0;
    unsigned h=0;
    for(unsigned i=6;i+6<=55;i++)if(coords[i]==0x8b&&(coords[i+1]==0x35||coords[i+1]==0x3d)&&
        sc_carousel_read(coords+i+2,4)==base+k->height)h=1;
    if(!h||!sc_guide_call(plan,code,len,base,crva,k->mouse_call,k->mouse_handler,hook))return 0;
    plan->matched=1;return 1;
}
#endif
