/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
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
    assert(sc_save_arrow_hit(-.375f,.2f,640,480)==-1);
    assert(sc_save_arrow_hit(.375f,.2f,640,480)==1);
    assert(sc_save_arrow_hit(-.375f,.24f,320,200)==-1);
    assert(sc_save_arrow_hit(.375f,.24f,320,200)==1);
    assert(sc_save_arrow_hit(-.375f,.24f,640,400)==-1);
    assert(sc_save_arrow_hit(0,.2f,640,480)==0);
    assert(sc_save_arrow_hit(.375f,0,640,480)==0);
    assert(sc_save_arrow_hit(-.34f,.14f,640,480)==-1);
    assert(sc_save_arrow_hit(.34f,.27f,640,480)==1);
    assert(sc_save_arrow_hit(-.33f,.2f,640,480)==-1);
    assert(sc_save_arrow_hit(.33f,.2f,640,480)==1);
    assert(sc_save_arrow_hit(.30f,.2f,640,480)==0);
    assert(sc_save_arrow_hit(.40f,.2f,640,480)==0);
    assert(sc_save_arrow_hit(.36f,.30f,640,480)==0);
    assert(sc_save_arrow_hit(.375f,.2f,800,600)==0);
    ScSaveKeyboard k={0};
    k.active=1;
    assert(!sc_save_vk_step(&k,0,0,SP_SOUTH,SP_SOUTH,0,0)&&!k.armed);
    assert(!sc_save_vk_step(&k,16000,0,0,0,0,1)&&!k.armed);
    assert(!sc_save_vk_step(&k,0,0,0,0,0,2)&&k.armed);
    assert(sc_save_vk_step(&k,0,0,SP_SOUTH,SP_SOUTH,0,3)=='A');
    assert(!sc_save_vk_step(&k,20000,0,0,0,0,4)&&k.selected==1);
    assert(!sc_save_vk_step(&k,20000,0,0,0,0,223)&&k.selected==1);
    assert(!sc_save_vk_step(&k,20000,0,0,0,0,224)&&k.selected==2);
    assert(!sc_save_vk_step(&k,0,0,SP_DOWN,0,0,225)&&k.selected==8);
    assert(!sc_save_vk_step(&k,0,0,0,0,0,226));
    assert(!sc_save_vk_step(&k,0,0,SP_LEFT,0,0,227)&&k.selected==7);
    assert(sc_save_vk_step(&k,0,0,SP_WEST,SP_WEST,0,228)==8);
    assert(sc_save_vk_step(&k,0,0,SP_LB,SP_LB,0,229)==32);
    assert(sc_save_vk_step(&k,0,0,SP_NORTH,SP_NORTH,0,230)==13);
    assert(sc_save_vk_step(&k,0,0,SP_EAST,SP_EAST,0,231)==27);
    assert(sc_save_vk_step(&k,0,0,0,0,1,232)==27);
    k.selected=5;sc_save_vk_move(&k,1);assert(k.selected==0);
    sc_save_vk_move(&k,-2);assert(k.selected==SC_VK_SPACE);
    sc_save_vk_move(&k,-1);assert(k.selected==SC_VK_CANCEL);
    sc_save_vk_move(&k,2);assert(k.selected==3);
    k.selected=35;sc_save_vk_move(&k,2);assert(k.selected==SC_VK_CANCEL);
    for(unsigned i=0;i<36u;i++){
        float tx=24.0f+16.0f*(i%6u),ty=20.0f+11.0f*(i/6u);
        assert(sc_save_vk_hit((tx-64.0f)/160.0f,(ty-64.0f)/120.0f,640,480)==(int)i);
        assert(sc_save_vk_key(i)==(unsigned)(i<26?'A'+i:'0'+i-26));
    }
    for(unsigned i=0;i<4u;i++)
        assert(sc_save_vk_hit((16.0f+32.0f*i-64.0f)/160.0f,(98.0f-64.0f)/120.0f,640,480)==(int)(SC_VK_SPACE+i));
    assert(sc_save_vk_hit(0,(86.0f-64.0f)/120.0f,640,480)==-1);
    assert(sc_save_vk_hit(-.3375f,-.5f,640,480)==SC_VK_CANCEL);
    assert(sc_save_vk_hit(0,0,800,600)==-1);
    /* The results editor reuses the pad's neutral/edge gate but does
     * not send Escape (native results name entry has no cancel action). */
    ScSaveKeyboard score={.active=1};
    assert(!sc_score_vk_step(&score,0,0,SP_SOUTH,SP_SOUTH,0,1)&&!score.armed);
    assert(!sc_score_vk_step(&score,0,0,0,0,0,2)&&score.armed);
    assert(sc_score_vk_step(&score,0,0,SP_SOUTH,SP_SOUTH,0,3)=='A');
    assert(!sc_score_vk_step(&score,-22000,0,0,0,0,4)&&score.selected==17);
    assert(!sc_score_vk_step(&score,0,22000,0,0,0,5)&&score.selected==35);
    assert(sc_score_vk_step(&score,0,0,SP_SOUTH,SP_SOUTH,0,6)=='9');
    assert(!sc_score_vk_step(&score,22000,0,0,0,0,7)&&score.selected==18);
    assert(!sc_score_vk_step(&score,22000,0,0,0,0,226)&&score.selected==18);
    assert(!sc_score_vk_step(&score,22000,0,0,0,0,227)&&score.selected==19);
    assert(sc_score_vk_step(&score,0,0,SP_WEST,SP_WEST,0,228)==8);
    assert(sc_score_vk_step(&score,0,0,SP_LB,SP_LB,0,229)==32);
    assert(sc_score_vk_step(&score,0,0,SP_NORTH,SP_NORTH,0,230)==13);
    assert(!sc_score_vk_step(&score,0,0,SP_EAST,SP_EAST,0,231));
    assert(!sc_score_vk_step(&score,0,0,0,0,1,232));
    puts("SCORCHED_SCORE_KEYBOARD_PASS entry, wrap, repeat, editing and no cancel");
    /* Model native English, French and German tables independently
     * of the host keyboard layout, testing the reverse lookup. */
    const char *rows[][4]={
        {"1234567890","QWERTYUIOP","ASDFGHJKL","ZXCVBNM"},
        {"1234567890","AZERTYUIOP","QSDFGHJKLM","WXCVBN"},
        {"1234567890","QWERTZUIOP","ASDFGHJKL","YXCVBNM"}
    };
    const unsigned starts[]={0x02,0x10,0x1e,0x2c};
    for(unsigned language=0;language<3;language++){
        uint16_t table[256]={0};
        for(unsigned r=0;r<4;r++)
            for(unsigned c=0;rows[language][r][c];c++)
                table[starts[r]+c]=(uint16_t)rows[language][r][c];
        table[0x39]=32;table[0x0e]=8;table[0x1c]=13;table[1]=27;
        for(unsigned i=0;i<SC_VK_COUNT;i++){
            unsigned key=sc_save_vk_key(i),scan=sc_save_vk_scan(table,key);
            assert(scan>0&&scan<128&&table[scan]==key);
        }
        assert(sc_save_vk_scan(table,'Z')==(language==0?0x2c:language==1?0x11:0x15));
        assert(sc_save_vk_scan(table,'W')==(language==1?0x2c:0x11));
        assert(sc_save_vk_scan(table,'M')==(language==1?0x27:0x32));
        assert(sc_save_vk_scan(table,0)==0&&sc_save_vk_scan(table,'z')==0&&
               sc_save_vk_scan(table,0xff)==0&&sc_save_vk_scan(NULL,'A')==0);
    }
    char name[16]={0};unsigned char header[21]={0x56,2,0,0,0,'T','E','S','T',0};
    assert(sc_save_delete_name(3,"4:TEST",name)&&sc_save_delete_header(header,name));
    assert(!sc_save_delete_name(2,"4:TEST",name));
    assert(!sc_save_delete_name(8,"9:TEST",name));
    assert(!sc_save_delete_name(3,"4:",name));
    assert(!sc_save_delete_name(3,"4:1234567890123456",name));
    assert(sc_save_delete_name(3,"4:TEST",name));
    header[0]=0;assert(!sc_save_delete_header(header,name));header[0]=0x56;
    header[5]='X';assert(!sc_save_delete_header(header,name));header[5]='T';
    assert(sc_save_delete_header(header,name));
    assert(sc_save_delete_hit(0,(118.0f-64)/120,640,480,0)==1);
    assert(sc_save_delete_hit(-.1f,(124.0f-64)/120,640,480,1)==1);
    assert(sc_save_delete_hit(.1f,(124.0f-64)/120,640,480,1)==-1);
    assert(sc_save_delete_hit(0,(114.0f-64)/120,640,480,1)==0);
    assert(sc_save_delete_hit(.35f,(124.0f-64)/120,640,480,1)==0);
    unsigned char matrox[21]="TEST";
    assert(sc_save_delete_header_matrox(matrox,name));
    assert(!sc_save_delete_header_matrox(header,name));
    ScSaveDeletePress press={0};
    assert(sc_save_delete_press(&press,1,10));
    assert(!sc_save_delete_press(&press,0,20));
    assert(!sc_save_delete_due(&press,500));
    assert(!sc_save_delete_due(&press,649));
    assert(sc_save_delete_due(&press,650)==SC_DELETE_YES);
    press=(ScSaveDeletePress){0};
    assert(sc_save_delete_press(&press,0,UINT32_MAX-50));
    assert(!sc_save_delete_due(&press,UINT32_MAX-50));
    assert(!sc_save_delete_due(&press,98));
    assert(sc_save_delete_due(&press,99)==SC_DELETE_NO);
    unsigned char atlas[32768],original[32768],tile[8192],modified[8192];
    for(unsigned bpp=8;bpp<=16;bpp+=8){
        unsigned pitch=128u*(bpp/8u),size=pitch*128u,row=64u*(bpp/8u);
        for(unsigned slot=0;slot<8;slot++){
            for(unsigned n=0;n<size;n++)original[n]=(unsigned char)(n*13u+n/128u);
            memcpy(atlas,original,size);
            sc_save_tile_copy(atlas,tile,slot,bpp,pitch,0);
            memset(modified,0x55,sizeof(modified));
            sc_save_tile_copy(atlas,modified,slot,bpp,pitch,1);
            unsigned offset=(slot&1u)*row+((slot&2u)?64u*pitch:0u);
            for(unsigned n=0;n<size;n++){
                unsigned in=n>=offset&&(n-offset)/pitch<64u&&(n-offset)%pitch<row;
                assert(atlas[n]==(in?0x55:original[n]));
            }
            sc_save_tile_copy(atlas,tile,slot,bpp,pitch,1);
            assert(!memcmp(atlas,original,size));
        }
    }
    puts("SCORCHED_SAVE_DELETE_PASS slot/name qualification, header validation, confirmation hit areas");
    puts("SCORCHED_SAVE_KEYBOARD_PASS entry, navigation, repeat, keys, hit targets, layout-independent scan codes");
    puts("SCORCHED_SAVE_NAV_PASS neutral, busy animation, repeat, reversal, wrap, focus, centered name, arrows");
    return 0;
}
