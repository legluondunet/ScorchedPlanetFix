/* SPDX-License-Identifier: GPL-3.0-or-later
 * The native selector is a 128x128 texture with an 8x8 character grid.
 * Reserve one character column at either side of the status line. */
#ifndef SCORCHED_CONTROLLER_LABEL_H
#define SCORCHED_CONTROLLER_LABEL_H
#include <stddef.h>
#define SC_CONTROLLER_LABEL_MAX 12u
static inline unsigned sc_label_length(const char *s,unsigned max){
    unsigned n=0;if(s)while(n<max&&s[n])++n;return n;
}
static inline char sc_label_upper(unsigned char c){
    return c>='a'&&c<='z'?(char)(c-'a'+'A'):(char)c;
}
static inline unsigned sc_label_prefix(const char *text,const char *prefix){
    if(!text)return 0;
    for(unsigned i=0;prefix[i];i++)if(!text[i]||sc_label_upper((unsigned char)text[i])!=prefix[i])return 0;
    return 1;
}
enum {SC_LANG_EN,SC_LANG_FR,SC_LANG_DE,SC_LANG_ES,SC_LANG_IT};
static inline unsigned sc_label_language(const char *keyboard){
    if(sc_label_prefix(keyboard,"CLAV")||sc_label_prefix(keyboard,"REREGL")||sc_label_prefix(keyboard,"REGL")||sc_label_prefix(keyboard,"REINIT"))return SC_LANG_FR;
    if(sc_label_prefix(keyboard,"TASTATUR"))return SC_LANG_DE;
    if(sc_label_prefix(keyboard,"TECL"))return SC_LANG_ES;
    if(sc_label_prefix(keyboard,"TASTIER"))return SC_LANG_IT;
    return SC_LANG_EN;
}
static inline const char *sc_label_no_pad(unsigned lang){
    switch(lang){
    case SC_LANG_FR:return "SANS MANETTE";
    case SC_LANG_DE:return "KEIN GAMEPAD";
    case SC_LANG_ES:return "SIN MANDO";
    case SC_LANG_IT:return "NESSUN PAD";
    default:return "NO GAMEPAD";
    }
}
static inline const char *sc_label_keyboard(unsigned lang){
    switch(lang){
    case SC_LANG_FR:return "CLAVIER";
    case SC_LANG_DE:return "TASTATUR";
    case SC_LANG_ES:return "TECLADO";
    case SC_LANG_IT:return "TASTIERA";
    default:return "KEYBOARD";
    }
}
static inline const char *sc_label_gamepad(unsigned lang){
    switch(lang){
    case SC_LANG_FR:return "MANETTE";
    case SC_LANG_ES:return "MANDO";
    default:return "GAMEPAD";
    }
}
/* SDL_GamepadType public enum (SDL3); prefer a short recognizable family
 * for known types. Unknown/standard pads keep their reported name, with
 * unsupported UTF-8 bytes skipped and no unbounded copy or drawing. */
static inline void sc_controller_label(char out[SC_CONTROLLER_LABEL_MAX+1],int type,const char *name){
    const char *family=NULL;
    switch(type){
    case 2:family="XBOX 360";break;
    case 3:family="XBOX ONE";break;
    case 4:family="DUALSHOCK 3";break;
    case 5:family="DUALSHOCK 4";break;
    case 6:family="DUALSENSE";break;
    case 7:family="SWITCH PRO";break;
    case 8:family="JOY-CON L";break;
    case 9:family="JOY-CON R";break;
    case 10:family="JOY-CON";break;
    case 11:family="GAMECUBE";break;
    case 12:family="STEAM PAD";break;
    }
    const char *s=family?family:name;
    unsigned n=0,more=0;
    if(s)for(unsigned i=0;i<128u&&s[i];i++){
        char c=sc_label_upper((unsigned char)s[i]);
        if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='.'||c==' '))continue;
        if(c==' '&&(!n||out[n-1]==' '))continue;
        if(n==SC_CONTROLLER_LABEL_MAX){more=1;break;}
        out[n++]=c;
    }
    while(n&&out[n-1]==' ')--n;
    if(!n){const char *fallback="GAMEPAD";while(*fallback)out[n++]=*fallback++;}
    if(more&&n==SC_CONTROLLER_LABEL_MAX)out[n-1]='.';
    out[n]=0;
}
static inline unsigned sc_label_center(const char *text){
    return 64u-4u*sc_label_length(text,16u);
}
#endif
