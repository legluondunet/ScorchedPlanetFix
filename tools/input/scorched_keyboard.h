/* SPDX-License-Identifier: GPL-3.0-or-later
 * The native 260-byte Windows-key-to-action table. Only the fifteen
 * original configurable keyboard actions are edited. Mouse/joystick
 * slots, protected keys and all other native actions remain intact. */
#ifndef SCORCHED_KEYBOARD_H
#define SCORCHED_KEYBOARD_H
enum {
    SC_K_FIRE=0x1d, SC_K_ACCEL=0x25, SC_K_TURN=0x16,
    SC_K_LEFT=0x23, SC_K_RIGHT=0x24, SC_K_UP=0x21, SC_K_DOWN=0x22,
    SC_K_TRANSFORM=0x13, SC_K_CALL=0x12, SC_K_TARGET=0x0e,
    SC_K_LOCK=0x06, SC_K_ITEM_PREV=0x19, SC_K_ITEM_NEXT=0x1a,
    SC_K_DROP=0x18, SC_K_TURRET=0x1f, SC_K_MAP=0x17,
    SC_K_RESET=0xff, SC_K_SIZE=260
};
typedef struct {unsigned char action,key;} ScKeyDefault;
static const ScKeyDefault sc_key_defaults[]={
    {SC_K_FIRE,0x11},{SC_K_ACCEL,0x10},{SC_K_TURN,0x20},
    {SC_K_LEFT,0x25},{SC_K_RIGHT,0x27},{SC_K_UP,0x26},{SC_K_DOWN,0x28},
    {SC_K_TRANSFORM,0x23},{SC_K_CALL,0x24},{SC_K_TARGET,'T'},
    {SC_K_LOCK,'L'},{SC_K_ITEM_PREV,0xdb},{SC_K_ITEM_NEXT,0xdd},
    {SC_K_DROP,0x0d},{SC_K_TURRET,0x12}
};
static inline unsigned sc_key_editable(unsigned action){
    for(unsigned i=0;i<sizeof(sc_key_defaults)/sizeof(sc_key_defaults[0]);i++)
        if(action==sc_key_defaults[i].action)return 1;
    return 0;
}
static inline unsigned sc_key_find(const volatile unsigned char *map,unsigned action){
    if(!map||!action)return 0;
    for(unsigned i=5;i<256;i++)if((map[i]&0x7fu)==action)return i;
    return 0;
}
/* Only keys with useful native Windows key events and labels are offered.
 * Escape is always cancel, F11/F12 are reserved, system keys are excluded. */
static inline unsigned sc_key_supported(unsigned k){
    return (k>='A'&&k<='Z')||(k>='0'&&k<='9')||
        (k>=0x60u&&k<=0x69u)||(k>=0x70u&&k<=0x79u)||
        k==0x08||k==0x09||k==0x0d||k==0x10||k==0x11||k==0x12||
        k==0x20||(k>=0x21u&&k<=0x28u)||k==0x2d||k==0x2e||
        (k>=0xbau&&k<=0xc0u)||(k>=0xdbu&&k<=0xdeu)||k==0xe2;
}
enum {SC_KEY_OK,SC_KEY_CONFLICT,SC_KEY_UNSUPPORTED};
static inline unsigned sc_key_rebind(volatile unsigned char *map,unsigned action,unsigned key){
    if(!map||!sc_key_editable(action)||!sc_key_supported(key))return SC_KEY_UNSUPPORTED;
    if((map[key]&0x80u)||(map[key]&&map[key]!=action))return SC_KEY_CONFLICT;
    /* Native editable actions are unique within the keyboard range, not
     * across controllers. Never clear a protected mapping. */
    for(unsigned i=5;i<256;i++)if(map[i]==action)map[i]=0;
    map[key]=(unsigned char)action;
    return SC_KEY_OK;
}
static inline unsigned sc_key_reset(volatile unsigned char *map){
    if(!map)return SC_KEY_UNSUPPORTED;
    for(unsigned i=0;i<sizeof(sc_key_defaults)/sizeof(sc_key_defaults[0]);i++){
        unsigned v=map[sc_key_defaults[i].key];
        if(v&&(!sc_key_editable(v)||(v&0x80u)))return SC_KEY_CONFLICT;
    }
    for(unsigned i=5;i<256;i++)if(sc_key_editable(map[i]))map[i]=0;
    for(unsigned i=0;i<sizeof(sc_key_defaults)/sizeof(sc_key_defaults[0]);i++)
        map[sc_key_defaults[i].key]=sc_key_defaults[i].action;
    return SC_KEY_OK;
}
/* Given the native -1..1 menu coordinates, hit only the interior rows.
 * The centered 128px texture is displayed at 1x or 2x in the native menu. */
static inline int sc_key_row(float x,float y,unsigned w,unsigned h,unsigned count){
    if((w!=320&&w!=640)||(h!=200&&h!=400&&h!=480)||!(x>=-1&&x<=1&&y>=-1&&y<=1))return -1;
    unsigned scale=w/320u;
    float tx=64.0f+x*(float)w/(2.0f*scale),ty=64.0f+y*(float)h/(2.0f*scale);
    if(tx<64.0f||tx>=120.0f||ty<32.0f||ty>=32.0f+10.0f*count)return -1;
    return (int)((ty-32.0f)/10.0f);
}
#endif
