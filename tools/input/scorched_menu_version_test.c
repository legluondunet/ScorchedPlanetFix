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
    sc_version_paint(dst,"ScorchedPlanetFix 2.0.2-6627c49e");
    unsigned hits=0;
    for(unsigned i=0;i<640u*400u;i++){
        assert(src[i]==0x1234);
        if(dst[i]!=src[i]){
            assert(dst[i]==SC_VERSION_RGB565);
            assert(i/640u>=SC_VERSION_Y && i/640u<SC_VERSION_Y+7u);
            assert(i%640u>=SC_VERSION_X && i%640u<SC_VERSION_X+6u*SC_VERSION_MAX);
            ++hits;
        }
    }
    assert(hits>100);
    puts("SCORCHED_MENU_VERSION_PASS");
}
