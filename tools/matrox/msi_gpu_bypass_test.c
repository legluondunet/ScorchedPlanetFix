/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "msi_gpu_bypass.h"
#include "msi_gpu_cpu_replay.h"
#include <limits.h>
static void test_pilot_oracle(void){
    static uint16_t cpu[640u*400u];
    static uint8_t mask[640u*400u];
    MsiGpuDrawBatch b={0};b.count=1;b.draws[0].flags=73;
    b.draws[0].bounds=(MsiGpuRect){10,10,20,20};
    b.vertices[0].xy[0]=10.f;b.vertices[0].xy[1]=10.f;
    b.vertices[1].xy[0]=20.f;b.vertices[1].xy[1]=10.f;
    b.vertices[2].xy[0]=10.f;b.vertices[2].xy[1]=20.f;
    for(unsigned i=0;i<3;i++)b.vertices[i].iw=1.f;
    MsiGpuRect roi;assert(msi_gpu_native_tagged_region(&b,&roi));
    assert(roi.x0==9&&roi.y0==9&&roi.x1==21&&roi.y1==21);
    uint32_t tags[144];for(unsigned i=0;i<144;i++)tags[i]=65536u;
    size_t a=11u*640u+11u,z=12u*640u+12u,edge=15u*640u+14u;
    mask[a]=mask[z]=mask[edge]=2;cpu[a]=0;cpu[z]=0xffff;cpu[edge]=0x1234;
    tags[2u*12u+2u]=0;tags[3u*12u+3u]=0xfffe;
    MsiGpuPilotOracle r;
    assert(msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi));
    assert(r.cpu_written==3&&r.gpu_written==2&&r.exact==1&&r.one==1&&r.edge_coverage==1);
    tags[3u*12u+3u]=0;
    assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi)&&r.bad==1);
    tags[3u*12u+3u]=0xfffe;tags[0]=1;
    assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi)&&r.outside==1);
    tags[0]=65537u;
    assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi)&&r.invalid==1);
    tags[0]=65536u;mask[a]=1;
    assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi)&&r.invalid==1);
    mask[a]=2;assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,143,roi));
    /* Guard-exterior CPU mask must still be inspected, with exactly
     * the original invalid/category/coverage accounting. */
    const unsigned exterior[]={0u,639u,10u*640u+8u,10u*640u+21u,399u*640u+639u};
    for(unsigned k=0;k<sizeof(exterior)/sizeof(exterior[0]);k++){
        unsigned j=exterior[k];mask[j]=2;
        assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi));
        assert(r.outside==1&&r.invalid==0&&r.cpu_written==4&&r.cpu_only==2&&r.gpu_written==2);
        mask[j]=1;
        assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi));
        assert(r.invalid==1&&r.outside==0&&r.cpu_written==3&&r.cpu_only==1&&r.gpu_written==2);
        mask[j]=0;
    }
    /* Full-width ROI and both native boundaries. */
    b.draws[0].bounds=(MsiGpuRect){0,0,640,400};
    static uint32_t full[640u*400u];
    for(unsigned j=0;j<640u*400u;j++)full[j]=65536u;
    assert(msi_gpu_native_tagged_region(&b,&roi));
    assert(roi.x0==0&&roi.y0==0&&roi.x1==640&&roi.y1==400);
    mask[a]=mask[z]=mask[edge]=0;
    mask[0]=mask[640u*400u-1u]=2;
    cpu[0]=0;cpu[640u*400u-1u]=65535u;
    full[0]=0;full[640u*400u-1u]=65535u;
    assert(msi_gpu_pilot_oracle(&r,&b,cpu,mask,full,640u*400u,roi));
    assert(r.exact==2&&r.cpu_written==2&&r.gpu_written==2);
    mask[0]=mask[640u*400u-1u]=0;
    mask[a]=mask[z]=mask[edge]=2;
    b.draws[0].bounds=(MsiGpuRect){10,10,20,20};
    assert(msi_gpu_native_tagged_region(&b,&roi));
    puts("MSI_GPU_PILOT_ORACLE_EXTERIOR_PASS");
    tags[2u*12u+2u]=65536u;
    assert(!msi_gpu_pilot_oracle(&r,&b,cpu,mask,tags,144,roi)&&r.bad==1);
    puts("MSI_GPU_PILOT_ORACLE_PASS color=1 edge=1 outside=1 invalid=1");
}
static void test_packed_union(void){
    enum {N=640*400};
    static uint16_t before[N],live[N],reference[N];
    static uint8_t under[N],ref_under[N];
    static uint32_t full[N],packed[N];
    MsiGpuDrawBatch b={0};MsiGpuBypass a,z;
    for(unsigned trial=0;trial<8;trial++){
        b.count=trial?32u:2u;
        for(unsigned k=0;k<b.count;k++){
            unsigned x=(k*137u+trial*19u)%600u,y=(k*71u+trial*29u)%360u;
            if(!trial){x=k?450u:30u;y=30u;}
            MsiGpuRect q={x,y,x+1u+(k*7u+trial)%40u,y+1u+(k*3u+trial)%40u};
            b.draws[k].bounds=q;b.draws[k].flags=73;
            MsiGpuVertex *v=&b.vertices[3u*k];
            v[0].xy[0]=(float)q.x0;v[0].xy[1]=(float)q.y0;
            v[1].xy[0]=(float)q.x1;v[1].xy[1]=(float)q.y0;
            v[2].xy[0]=(float)q.x0;v[2].xy[1]=(float)q.y1;
            for(unsigned j=0;j<3;j++)v[j].iw=1.f;
        }
        MsiGpuRect roi;assert(msi_gpu_native_tagged_region(&b,&roi));
        unsigned rw=roi.x1-roi.x0,rh=roi.y1-roi.y0;
        for(unsigned j=0;j<N;j++){before[j]=live[j]=reference[j]=(uint16_t)j;under[j]=ref_under[j]=3;full[j]=65536u;}
        for(unsigned k=0;k<b.count;k++){
            MsiGpuRect q=b.draws[k].bounds;
            for(unsigned y=q.y0;y<q.y1;y++)for(unsigned x=q.x0;x<q.x1;x++){
                unsigned j=y*640u+x;full[j]=j&1u?before[j]:0x5555u;
            }
        }
        for(unsigned y=roi.y0;y<roi.y1;y++)for(unsigned x=roi.x0;x<roi.x1;x++)
            packed[(y-roi.y0)*rw+x-roi.x0]=full[y*640u+x];
        assert(msi_gpu_bypass_tagged_batch_commit(&a,640,400,&b,reference,ref_under,before,full));
        assert(msi_gpu_packed_batch_commit(&z,&b,live,under,before,packed,(size_t)rw*rh,roi));
        assert(a.written==z.written&&a.changed==z.changed);
        for(unsigned j=0;j<N;j++){assert(live[j]==reference[j]&&under[j]==ref_under[j]);live[j]=before[j];under[j]=3;}
        /* Guard ring and an interior hole in the two-rectangle fixture. */
        size_t bad=trial?0u:(size_t)(30u-roi.y0)*rw+200u-roi.x0;
        assert(packed[bad]==65536u);packed[bad]=42u;
        assert(!msi_gpu_packed_batch_commit(&z,&b,live,under,before,packed,(size_t)rw*rh,roi));
        for(unsigned j=0;j<N;j++)assert(live[j]==before[j]&&under[j]==3);
    }
    puts("MSI_GPU_PACKED_UNION_PASS cases=8 exact=2048000 holes=8");
}
static void test_single_roi_exact_baseline(void){
    enum {N=640*400};
    static uint16_t before[N],live[N];
    static uint8_t under[N];
    MsiGpuDrawBatch b={0};b.count=1;b.draws[0].flags=73;
    b.draws[0].bounds=(MsiGpuRect){10,10,20,20};
    b.vertices[0].xy[0]=10.f;b.vertices[0].xy[1]=10.f;
    b.vertices[1].xy[0]=20.f;b.vertices[1].xy[1]=10.f;
    b.vertices[2].xy[0]=10.f;b.vertices[2].xy[1]=20.f;
    for(unsigned i=0;i<3;i++)b.vertices[i].iw=1.f;
    MsiGpuRect roi;assert(msi_gpu_native_tagged_region(&b,&roi));
    assert(roi.x0==9&&roi.y0==9&&roi.x1==21&&roi.y1==21);
    uint32_t tags[144];
    for(unsigned i=0;i<144;i++)tags[i]=65536u;
    tags[2u*12u+2u]=0x1234;tags[3u*12u+3u]=0xffff;
    for(unsigned i=0;i<N;i++){live[i]=before[i]=0x1234;under[i]=3;}
    const unsigned stale[]={0,1,640u*11u+11u,N-2,N-1};
    MsiGpuBypass r;
    for(unsigned i=0;i<sizeof(stale)/sizeof(stale[0]);i++){
        live[stale[i]]^=0x8000;
        assert(!msi_gpu_bypass_tagged_roi_commit(&r,&b,live,under,before,tags,144,roi));
        for(unsigned j=0;j<N;j++){
            assert(live[j]==(uint16_t)(before[j]^(j==stale[i]?0x8000u:0u)));
            assert(under[j]==3);
        }
        live[stale[i]]=before[stale[i]];
    }
    assert(msi_gpu_bypass_tagged_roi_commit(&r,&b,live,under,before,tags,144,roi));
    assert(r.written==2&&r.changed==1&&under[11u*640u+11u]==2&&under[12u*640u+12u]==2);
    puts("MSI_GPU_SINGLE_ROI_BASELINE_PASS stale=5");
}
static void test_pilot_calibration(void){
    MsiGpuPilotCalibration s={0};
    assert(msi_gpu_pilot_area_bin(4095)==0&&msi_gpu_pilot_area_bin(4096)==1);
    assert(msi_gpu_pilot_area_bin(16383)==1&&msi_gpu_pilot_area_bin(16384)==2);
    assert(!msi_gpu_pilot_recommend(&s,8000));
    for(unsigned i=0;i<3;i++){
        assert(!msi_gpu_pilot_recommend(&s,8000));
        msi_gpu_pilot_observe(&s,8000,1,100,80);
    }
    assert(msi_gpu_pilot_recommend(&s,8000)&&!msi_gpu_pilot_recommend(&s,3000));
    assert(!msi_gpu_pilot_recommend(&s,20000)&&!msi_gpu_pilot_recommend(&s,256001));
    msi_gpu_pilot_observe(&s,8000,1,100,80);
    assert(s.streak[1]==3);
    msi_gpu_pilot_observe(&s,8000,1,100,81);
    assert(!msi_gpu_pilot_recommend(&s,8000)&&s.streak[1]==0);
    for(unsigned i=0;i<3;i++)msi_gpu_pilot_observe(&s,20000,1,UINT32_MAX-1u,UINT32_MAX/2u);
    assert(msi_gpu_pilot_recommend(&s,20000));
    msi_gpu_pilot_observe(&s,20000,0,100,1);
    assert(!msi_gpu_pilot_recommend(&s,20000));
    msi_gpu_pilot_observe(&s,20000,1,UINT32_MAX,1);
    msi_gpu_pilot_observe(&s,20000,1,100,0);
    assert(!s.streak[2]);
    MsiGpuVertex v[3]={0};
    v[1].xy[0]=100.f;v[2].xy[1]=100.f;
    assert(msi_gpu_pilot_area(v,10000)==5000);
    assert(msi_gpu_pilot_area(v,2000)==2000);
    v[2].xy[1]=-100.f;assert(msi_gpu_pilot_area(v,10000)==5000);
    puts("MSI_GPU_PILOT_CALIBRATION_PASS");
}
static unsigned old_replay_address(int i,unsigned n,unsigned clamp){
    if(clamp)return i<0?0u:(unsigned)i>=n?n-1u:(unsigned)i;
    int r=i%(int)n;return (unsigned)(r<0?r+(int)n:r);
}
static void test_replay_address(void){
    unsigned cases=0;
    const unsigned dims[]={1,2,3,4,5,8,15,16,31,32,63,64,127,128,255,256,511,512,1023,1024,2047,2048};
    for(unsigned k=0;k<sizeof(dims)/sizeof(dims[0]);k++){
        for(int i=-4097;i<=4097;i++)for(unsigned clamp=0;clamp<=1;clamp++){
            assert(mcr_address(i,dims[k],clamp)==old_replay_address(i,dims[k],clamp));cases++;
        }
        const int edge[]={INT_MIN,INT_MIN+1,INT_MAX-1,INT_MAX};
        for(unsigned j=0;j<sizeof(edge)/sizeof(edge[0]);j++){
            assert(mcr_address(edge[j],dims[k],0)==old_replay_address(edge[j],dims[k],0));cases++;
        }
    }
    printf("MSI_GPU_REPLAY_ADDRESS_PASS cases=%u\n",cases);
}
int main(void){
    test_replay_address();
    test_pilot_calibration();
    test_single_roi_exact_baseline();
    test_packed_union();
    test_pilot_oracle();
    MsiGpuDrawBatch b={0};b.count=1;b.draws[0].flags=73;
    b.draws[0].bounds=(MsiGpuRect){0,0,3,3};
    uint16_t before[16],gpu[16],alt[16],live[16];
    uint8_t under[16];MsiGpuBypass r;
    for(unsigned i=0;i<16;i++){live[i]=before[i]=gpu[i]=0x1234;alt[i]=0xedcb;under[i]=3;}
    gpu[0]=alt[0]=0x1234;gpu[1]=alt[1]=0x5555;
    live[15]=7;
    assert(!msi_gpu_bypass_commit(&r,4,4,&b,live,under,before,gpu,alt));
    assert(live[1]==0x1234&&under[0]==3&&under[1]==3);
    live[15]=before[15];gpu[15]=alt[15]=0x1111;
    assert(!msi_gpu_bypass_commit(&r,4,4,&b,live,under,before,gpu,alt)&&under[1]==3);
    gpu[15]=before[15];alt[15]=1;
    assert(!msi_gpu_bypass_commit(&r,4,4,&b,live,under,before,gpu,alt)&&under[1]==3);
    alt[15]=0xedcb;
    assert(msi_gpu_bypass_commit(&r,4,4,&b,live,under,before,gpu,alt));
    assert(r.written==2&&r.changed==1&&live[1]==0x5555&&under[0]==2&&under[1]==2&&under[2]==3);
    for(unsigned i=0;i<16;i++){live[i]=before[i];under[i]=3;}
    b.draws[0].flags=9;
    assert(msi_gpu_bypass_commit(&r,4,4,&b,live,under,before,gpu,alt)&&under[0]==1);
    b.count=2;
    assert(!msi_gpu_bypass_commit(&r,4,4,&b,live,under,before,gpu,alt));
    b.count=1;b.draws[0].flags=73;
    uint32_t tagged[16];
    for(unsigned i=0;i<16;i++){live[i]=before[i];under[i]=3;tagged[i]=65536u;}
    tagged[0]=0x1234;tagged[1]=0;tagged[2]=65535u;
    live[15]=7;
    assert(!msi_gpu_bypass_tagged_commit(&r,4,4,&b,live,under,before,tagged)&&under[0]==3);
    live[15]=before[15];tagged[15]=0;
    assert(!msi_gpu_bypass_tagged_commit(&r,4,4,&b,live,under,before,tagged)&&under[0]==3);
    tagged[15]=65536u;tagged[3]=65537u;
    assert(!msi_gpu_bypass_tagged_commit(&r,4,4,&b,live,under,before,tagged)&&under[0]==3);
    tagged[3]=65536u;
    assert(msi_gpu_bypass_tagged_commit(&r,4,4,&b,live,under,before,tagged));
    assert(r.written==3&&r.changed==2&&live[1]==0&&live[2]==65535u&&under[0]==2&&under[3]==3);
    /* Two disjoint bounds: the gap lies inside the enclosing AABB,
     * but is not in either rectangle. Reject it transactionally. */
    b.count=2;b.draws[0].bounds=(MsiGpuRect){0,0,1,2};
    b.draws[1].bounds=(MsiGpuRect){3,0,4,2};b.draws[1].flags=73;
    for(unsigned i=0;i<16;i++){live[i]=before[i];under[i]=3;tagged[i]=65536u;}
    tagged[0]=before[0];tagged[3]=0;tagged[1]=42;
    assert(!msi_gpu_bypass_tagged_batch_commit(&r,4,4,&b,live,under,before,tagged)&&under[0]==3);
    tagged[1]=65536u;b.draws[1].flags=9;
    assert(!msi_gpu_bypass_tagged_batch_commit(&r,4,4,&b,live,under,before,tagged)&&under[0]==3);
    b.draws[1].flags=73;live[15]=7;
    assert(!msi_gpu_bypass_tagged_batch_commit(&r,4,4,&b,live,under,before,tagged)&&under[0]==3);
    live[15]=before[15];
    assert(msi_gpu_bypass_tagged_batch_commit(&r,4,4,&b,live,under,before,tagged));
    assert(r.written==2&&r.changed==1&&live[3]==0&&under[0]==2&&under[3]==2&&under[1]==3);
    puts("MSI_GPU_BYPASS_BATCH_PASS");
    puts("MSI_GPU_BYPASS_TAGGED_PASS");
    puts("MSI_GPU_BYPASS_PASS");return 0;
}
