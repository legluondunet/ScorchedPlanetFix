#include "scorched_menu_version.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    ScVersionVisibility s={0};
    assert(!sc_version_visible(&s,0,1));
    assert(!sc_version_visible(&s,0,2));
    assert(sc_version_visible(&s,0,2));
    assert(sc_version_visible(&s,0,1));
    assert(!sc_version_visible(&s,2,3));
    assert(!sc_version_visible(&s,0,2));
    assert(sc_version_visible(&s,0,2));
    for(unsigned i=0;i<3;i++)assert(sc_version_visible(&s,0,0));
    assert(!sc_version_visible(&s,0,0));
    assert(!sc_version_visible(&s,4,3));
    static uint16_t src[640*400],dst[640*400];
    for(unsigned i=0;i<640u*400u;i++)src[i]=0x1234;
    memcpy(dst,src,sizeof(dst));
    const char *label="ScorchedPlanetFix 2.0.2-6627c49e - Matrox";
    unsigned left=640u-SC_VERSION_MARGIN_X-(unsigned)strlen(label)*6u;
    sc_version_paint(dst,label);
    unsigned hits=0;
    for(unsigned i=0;i<640u*400u;i++){
        assert(src[i]==0x1234);
        if(dst[i]!=src[i]){
            assert(dst[i]==SC_VERSION_RGB565);
            assert(i/640u>=SC_VERSION_Y && i/640u<SC_VERSION_Y+7u);
            assert(i%640u>=left && i%640u<640u-SC_VERSION_MARGIN_X);
            ++hits;
        }
    }
    assert(hits>100);
    for(const char *p="3DFXMatrox";*p;p++)assert(sc_version_glyph(*p)!=sc_version_glyph('?'));
    assert(SC_VERSION_Y+7u==396u);
    puts("SCORCHED_MENU_VERSION_PASS");
}
