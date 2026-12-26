/* SPDX-License-Identifier: GPL-3.0-or-later
 * Compact original-menu control reference and keyboard editor. The original
 * texture has 16 eight-pixel character columns and 128 rows. */
#ifndef SCORCHED_CONTROL_GUIDE_H
#define SCORCHED_CONTROL_GUIDE_H
#include "scorched_controller_label.h"
#include "scorched_keyboard.h"
typedef struct {const char *en,*fr,*key,*xbox,*ps;unsigned action;} ScGuideRow;
typedef struct {const char *en,*fr;const ScGuideRow *rows;unsigned count;} ScGuidePage;
#define SC_GROW(en,fr,k,x,p) {en,fr,k,x,p,0}
static const ScGuideRow sc_guide_pilot[]={
    SC_GROW("STEER","DIR.","ARROWS","L-STICK","L-STICK"),
    SC_GROW("ACCEL","ACCEL","SHIFT","RT","R2"),
    SC_GROW("BOOST","TURBO","SHIFT X2","RT X2","R2 X2"),
    SC_GROW("180","180","SPACE","Y","TRIANGLE"),
    SC_GROW("FLY/LAND","VOL/SOL","END","RB","R1"),
    SC_GROW("FIRE","TIRER","CTRL","A","CROSS"),
};
static const ScGuideRow sc_guide_combat[]={
    SC_GROW("TARGET","CIBLE","T","R-STICK","R-STICK"),
    SC_GROW("LOCK","VERR.","L","RS","R3"),
    SC_GROW("WEAPON+","ARME +","0-9","DPAD L","DPAD L"),
    SC_GROW("CALL","APPEL","HOME","LB","L1"),
    SC_GROW("ITEM +","OBJET +","]","DPAD R","DPAD R"),
    SC_GROW("DROP","LARGUER","ENTER","X","SQUARE"),
    SC_GROW("MAP","CARTE","TAB","DPAD UP","DPAD UP"),
};
static const ScGuideRow sc_guide_menus[]={
    SC_GROW("CURSOR","CURS.","MOUSE","L-STICK","L-STICK"),
    SC_GROW("SELECT","VALIDER","L-CLICK","A","CROSS"),
    SC_GROW("BACK","RETOUR","ESC","B","CIRCLE"),
    SC_GROW("VIDEO","VIDEO","ENTER","A","CROSS"),
    SC_GROW("BRIEF","BRIEF","ENTER","A","CROSS"),
    SC_GROW("MENU","MENU","ESC","START","OPTIONS"),
};
static const ScGuideRow sc_guide_keyboard_extra[]={
    SC_GROW("TURRET","TOUR.","ALT+ARW","",""),
    SC_GROW("MISSILE","MISSILE","M","",""),
    SC_GROW("ITEM -","OBJET -","[","",""),
    SC_GROW("CAMERA","CAMERA","F1-F10","",""),
    SC_GROW("RADAR -","RADAR -","<","",""),
    SC_GROW("RADAR +","RADAR +",">","",""),
    SC_GROW("PAUSE","PAUSE","P","",""),
};
static const ScGuideRow sc_guide_keyboard_video[]={
    SC_GROW("SHADOW","OMBRES","S","",""),
    SC_GROW("LIGHT -","LUM. -","-","",""),
    SC_GROW("LIGHT +","LUM. +","+","",""),
};
#define SC_GPAGE(en,fr,rows) {en,fr,rows,sizeof(rows)/sizeof((rows)[0])}
static const ScGuidePage sc_guide_pages[]={
    SC_GPAGE("PILOT","PILOTAGE",sc_guide_pilot),
    SC_GPAGE("ACTIONS","ACTIONS",sc_guide_combat),
    SC_GPAGE("MENUS","MENUS",sc_guide_menus),
    SC_GPAGE("OTHER KEYS","AUTRES TOUCHES",sc_guide_keyboard_extra),
    SC_GPAGE("GRAPHICS","AFFICHAGE",sc_guide_keyboard_video),
};
/* Keep the joystick's three pages byte-for-byte unchanged. The keyboard
 * exposes individual steering keys, and identifies the native action IDs. */
#define SC_KROW(en,fr,key,action) {en,fr,key,"","",action}
static const ScGuideRow sc_keyboard_pilot[]={
    SC_KROW("LEFT","GAUCHE","LEFT",SC_K_LEFT),
    SC_KROW("RIGHT","DROITE","RIGHT",SC_K_RIGHT),
    SC_KROW("UP","HAUT","UP",SC_K_UP),
    SC_KROW("DOWN","BAS","DOWN",SC_K_DOWN),
    SC_KROW("ACCEL","ACCEL","SHIFT",SC_K_ACCEL),
    SC_KROW("BOOST","TURBO","SHIFT X2",SC_K_ACCEL),
    SC_KROW("180","180","SPACE",SC_K_TURN),
};
static const ScGuideRow sc_keyboard_combat[]={
    SC_KROW("FLY/LAND","VOL/SOL","END",SC_K_TRANSFORM),
    SC_KROW("FIRE","TIRER","CTRL",SC_K_FIRE),
    SC_KROW("TARGET","CIBLE","T",SC_K_TARGET),
    SC_KROW("LOCK","VERR.","L",SC_K_LOCK),
    SC_KROW("TURR+DIR","TOUR+DIR","ALT",SC_K_TURRET),
    SC_KROW("WEAPONS","ARMES","0-9",0),
};
static const ScGuideRow sc_keyboard_items[]={
    SC_KROW("CALL","APPEL","HOME",SC_K_CALL),
    SC_KROW("ITEM -","OBJET -","[",SC_K_ITEM_PREV),
    SC_KROW("ITEM +","OBJET +","]",SC_K_ITEM_NEXT),
    SC_KROW("DROP","LARGUER","ENTER",SC_K_DROP),
    SC_KROW("MAP","CARTE","TAB",0),
};
static const ScGuideRow sc_keyboard_other[]={
    SC_KROW("MISSILE","MISSILE","M",0),
    SC_KROW("CAMERA","CAMERA","F1-F10",0),
    SC_KROW("RADAR -","RADAR -","<",0),
    SC_KROW("RADAR +","RADAR +",">",0),
    SC_KROW("PAUSE","PAUSE","P",0),
    SC_KROW("SHADOW","OMBRES","S",0),
    SC_KROW("LIGHT -","LUM. -","-",0),
    SC_KROW("LIGHT +","LUM. +","+",0),
};
static const ScGuideRow sc_keyboard_reset[]={
    SC_KROW("RESET","DEFAUT","RESET",SC_K_RESET),
};
static const ScGuidePage sc_keyboard_pages[]={
    SC_GPAGE("PILOT","PILOTAGE",sc_keyboard_pilot),
    SC_GPAGE("COMBAT","COMBAT",sc_keyboard_combat),
    SC_GPAGE("ITEMS","OBJETS",sc_keyboard_items),
    SC_GPAGE("MENUS","MENUS",sc_guide_menus),
    SC_GPAGE("OTHER KEYS","AUTRES TOUCHES",sc_keyboard_other),
    SC_GPAGE("DEFAULT KEYS","TOUCHES DEFAUT",sc_keyboard_reset),
};
#undef SC_KROW
#undef SC_GPAGE
#undef SC_GROW
static inline unsigned sc_guide_count(unsigned device){return device?3u:6u;}
static inline const ScGuidePage *sc_guide_get_page(unsigned device,unsigned page){
    return (device?sc_guide_pages:sc_keyboard_pages)+page;
}
/* Wrap only within the guide, never into the selector. */
static inline unsigned sc_guide_cycle(unsigned device,unsigned page,unsigned forward){
    unsigned n=sc_guide_count(device);
    if(page>=n)page=0;
    return forward?(page+1u==n?0u:page+1u):(page?page-1u:n-1u);
}
/* The native selector preserves its two models, but the joystick is
 * unavailable until a recognized gamepad is actually connected. */
static inline unsigned sc_guide_available_device(unsigned device,unsigned attached){
    return device==1u&&attached?1u:0u;
}
static inline int sc_guide_can_open(unsigned selected,unsigned hit,int rotating,unsigned attached){
    return !rotating&&selected<=1u&&hit==selected&&(!selected||attached);
}
static inline unsigned sc_guide_ps(int type){return type>=4&&type<=6;}
static inline int sc_guide_eq(const char *a,const char *b){
    while(*a&&*a==*b){a++;b++;}
    return *a==*b;
}
static inline const char *sc_guide_button(const ScGuideRow *row,unsigned device,int type,unsigned lang){
    const char *key=!device?row->key:sc_guide_ps(type)?row->ps:row->xbox;
    if(lang==SC_LANG_FR){
        static const char *const pairs[][2]={
            {"ARROWS","FLECHES"},{"SHIFT","MAJ"},{"SHIFT X2","MAJ X2"},{"SPACE","ESPACE"},
            {"END","FIN"},{"HOME","DEBUT"},{"ENTER","ENTREE"},{"MOUSE","SOURIS"},
            {"L-CLICK","CLIC G"},{"ESC","ECHAP"},{"ALT+ARW","ALT+FL."},
            {"L-STICK","STICK G"},{"R-STICK","STICK D"},{"CROSS","CROIX"},
            {"SQUARE","CARRE"},{"CIRCLE","ROND"},{"DPAD L","DPAD G"},{"DPAD R","DPAD D"},
            {"DPAD UP","DPAD H"}
        };
        for(unsigned i=0;i<sizeof(pairs)/sizeof(pairs[0]);i++)
            if(sc_guide_eq(key,pairs[i][0]))return pairs[i][1];
    }
    return key;
}
static inline const char *sc_guide_action(const ScGuideRow *row,unsigned lang){
    return lang==SC_LANG_FR?row->fr:row->en;
}

/* Short keyboard names fit the native 16-column dialog. */
static inline const char *sc_guide_key_name(unsigned k,unsigned lang,char out[8]){
    if((k>='A'&&k<='Z')||(k>='0'&&k<='9')){out[0]=(char)k;out[1]=0;return out;}
    if(k>=0x60&&k<=0x69){out[0]='N';out[1]='U';out[2]='M';out[3]=(char)('0'+k-0x60);out[4]=0;return out;}
    if(k>=0x70&&k<=0x79){out[0]='F';out[1]=k==0x79?'1':(char)('1'+k-0x70);out[2]=k==0x79?'0':0;out[3]=0;return out;}
    switch(k){
    case 0x08:return "BACK";
    case 0x09:return "TAB";
    case 0x0d:return lang==SC_LANG_FR?"ENTREE":"ENTER";
    case 0x10:return lang==SC_LANG_FR?"MAJ":"SHIFT";
    case 0x11:return "CTRL";case 0x12:return "ALT";
    case 0x20:return lang==SC_LANG_FR?"ESPACE":"SPACE";
    case 0x21:return "PGUP";case 0x22:return "PGDN";
    case 0x23:return lang==SC_LANG_FR?"FIN":"END";
    case 0x24:return lang==SC_LANG_FR?"DEBUT":"HOME";
    case 0x25:return lang==SC_LANG_FR?"GAUCHE":"LEFT";
    case 0x26:return lang==SC_LANG_FR?"HAUT":"UP";
    case 0x27:return lang==SC_LANG_FR?"DROITE":"RIGHT";
    case 0x28:return lang==SC_LANG_FR?"BAS":"DOWN";
    case 0x2d:return "INS";case 0x2e:return "DEL";
    case 0xba:return ";";case 0xbb:return "+";case 0xbc:return ",";
    case 0xbd:return "-";case 0xbe:return ".";case 0xbf:return "/";
    case 0xc0:return "`";case 0xdb:return "[";case 0xdc:return "\\";
    case 0xdd:return "]";case 0xde:return "'";case 0xe2:return "<";
    default:return k?"?":"---";
    }
}
#endif
