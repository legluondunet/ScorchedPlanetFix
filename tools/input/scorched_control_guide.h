/* SPDX-License-Identifier: GPL-3.0-or-later
 * Compact original-menu reference, not a binding editor. The original
 * texture has 16 eight-pixel character columns and 128 rows. */
#ifndef SCORCHED_CONTROL_GUIDE_H
#define SCORCHED_CONTROL_GUIDE_H
#include "scorched_controller_label.h"
typedef struct {const char *en,*fr,*key,*xbox,*ps;} ScGuideRow;
typedef struct {const char *en,*fr;const ScGuideRow *rows;unsigned count;} ScGuidePage;
#define SC_GROW(en,fr,k,x,p) {en,fr,k,x,p}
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
#undef SC_GPAGE
#undef SC_GROW
static inline unsigned sc_guide_count(unsigned device){return device?3u:5u;}
/* Wrap only within the guide, never into the selector. */
static inline unsigned sc_guide_cycle(unsigned device,unsigned page,unsigned forward){
    unsigned n=sc_guide_count(device);
    if(page>=n)page=0;
    return forward?(page+1u==n?0u:page+1u):(page?page-1u:n-1u);
}
static inline int sc_guide_can_open(unsigned selected,unsigned hit,int rotating){
    return !rotating&&selected<=1u&&hit==selected;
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
/* Only a compact, unambiguous default key reference. No native key or
 * joystick binding is written by the guide. */
#endif
