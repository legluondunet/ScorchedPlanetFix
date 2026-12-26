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
/* Frozen pre-optimization loop from dc60ddb. Shares only unchanged
 * helper primitives. Compare complete color and provenance buffers, not
 * just aggregate checksums or shader tolerance. Test-only. */
static int reference_replay(const MsiGpuDrawBatch *b,unsigned w,unsigned h,
    const uint16_t *before,uint16_t *out,uint8_t *written){
    if(!b||!before||!out||before==out||!written||!w||!h||w>4096u||h>4096u||
       !b->count||b->count>32u||!b->snapshots.decoded||!b->snapshots.count||
       b->snapshots.count>MSI_GPU_SNAPSHOT_MAX||b->snapshots.decoded_used>2097152u)return 0;
    for(unsigned k=0;k<b->count;k++){
        const MsiGpuDraw *d=&b->draws[k];MsiGpuRect r=d->bounds;
        if(d->texture_id>=b->snapshots.count||(d->flags&~127u)||
           r.x0>=r.x1||r.y0>=r.y1||r.x1>w||r.y1>h)return 0;
        const MsiGpuSnapshot *s=&b->snapshots.entries[d->texture_id];
        unsigned tw=s->state.width,th=s->state.height;
        if(!tw||!th||tw>2048u||th>2048u||tw*th>1048576u||
           s->decoded_count!=(size_t)tw*th||s->decoded_offset>b->snapshots.decoded_used||
           s->decoded_count>b->snapshots.decoded_used-s->decoded_offset)return 0;
        for(unsigned i=0;i<3u;i++)if(!msi_gpu_vertex_valid(&b->vertices[3u*k+i],d->flags))return 0;
    }
    for(size_t i=0;i<b->snapshots.decoded_used;i++)if(b->snapshots.decoded[i]&~0x3ffffu)return 0;
    for(size_t j=0;j<(size_t)w*h;j++){out[j]=before[j];written[j]=0;}
    const unsigned bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    for(unsigned k=0;k<b->count;k++){
        const MsiGpuDraw *d=&b->draws[k];MsiGpuRect r=d->bounds;
        unsigned f=d->flags,cu=f&2u,cv=f&4u,key=f&64u;
        const MsiGpuSnapshot *s=&b->snapshots.entries[d->texture_id];
        unsigned tw=s->state.width,th=s->state.height;
        const uint32_t *tex=b->snapshots.decoded+s->decoded_offset;
        const MsiGpuVertex *a=&b->vertices[3u*k],*v=a+1,*c=a+2;
        float bx=mcr_f(v->xy[0]-a->xy[0]),by=mcr_f(v->xy[1]-a->xy[1]);
        float cx=mcr_f(c->xy[0]-a->xy[0]),cy=mcr_f(c->xy[1]-a->xy[1]);
        float den=mcr_cross(bx,by,cx,cy);
        if(den>-.0001f&&den<.0001f)continue;
        float inv=mcr_f(1.f/den),step1=mcr_f(cy*inv),step2=mcr_f(-by*inv);
        float au=mcr_f(a->uv[0]*a->iw),bu=mcr_f(v->uv[0]*v->iw),cu_w=mcr_f(c->uv[0]*c->iw);
        float av=mcr_f(a->uv[1]*a->iw),bv=mcr_f(v->uv[1]*v->iw),cv_w=mcr_f(c->uv[1]*c->iw);
        unsigned constant=1;for(unsigned i=0;i<3u;i++)constant&=a->m[i]==v->m[i]&&a->m[i]==c->m[i];
        /* Constant modulation has no pixel-dependent rounding. Compute
         * its original clamped/rounded values once for this draw. */
        unsigned constant_m[3]={0};
        if((f&16u)&&constant)for(unsigned i=0;i<3u;i++)constant_m[i]=mcr_mod(a->m[i]);
        for(unsigned y=r.y0;y<r.y1;y++){
            float px=mcr_f((float)r.x0+.5f-a->xy[0]),py=mcr_f((float)y+.5f-a->xy[1]);
            float w1=mcr_f(mcr_cross(px,py,cx,cy)*inv),w2=mcr_f(mcr_cross(bx,by,px,py)*inv);
            for(unsigned x=r.x0;x<r.x1;x++){
                float q1=w1,q2=w2,q0=mcr_f(mcr_f(1.f-q1)-q2);
                w1=mcr_f(w1+step1);w2=mcr_f(w2+step2);
                if(q0<-.00001f||q1<-.00001f||q2<-.00001f)continue;
                float u=mcr_interp(q0,q1,q2,a->uv[0],v->uv[0],c->uv[0]);
                float tv=mcr_interp(q0,q1,q2,a->uv[1],v->uv[1],c->uv[1]);
                if(f&1u){
                    float iw=mcr_interp(q0,q1,q2,a->iw,v->iw,c->iw);
                    if(iw>1e-8f&&iw<1e8f){
                        u=mcr_f(mcr_interp(q0,q1,q2,au,bu,cu_w)/iw);
                        tv=mcr_f(mcr_interp(q0,q1,q2,av,bv,cv_w)/iw);
                    }
                }
                /* Reject unbounded/NaN coordinates before any integer cast. */
                if(!(u>=-1000000.f&&u<=1000000.f&&tv>=-1000000.f&&tv<=1000000.f))return 0;
                if(cu)u=u<0.f?0.f:u>1.f?1.f:u;else u=mcr_f(u-(float)mcr_floor(u));
                if(cv)tv=tv<0.f?0.f:tv>1.f?1.f:tv;else tv=mcr_f(tv-(float)mcr_floor(tv));
                unsigned tx=(unsigned)mcr_f(u*tw),ty=(unsigned)mcr_f(tv*th);
                if(tx>=tw)tx=tw-1u;if(ty>=th)ty=th-1u;
                unsigned center=tex[ty*tw+tx],color=center&65535u;
                if(key&&(center&65536u))continue;
                if(f&8u){
                    float sx=mcr_f(mcr_f(u*tw)-.5f),sy=mcr_f(mcr_f(tv*th)-.5f);
                    int ix=mcr_floor(sx),iy=mcr_floor(sy);
                    unsigned wx=(unsigned)mcr_f(mcr_f(mcr_f(sx-ix)*256.f)+.5f);
                    unsigned wy=(unsigned)mcr_f(mcr_f(mcr_f(sy-iy)*256.f)+.5f);
                    unsigned x0=mcr_address(ix,tw,cu),x1=mcr_address(ix+1,tw,cu);
                    unsigned y0=mcr_address(iy,th,cv),y1=mcr_address(iy+1,th,cv);
                    unsigned t0=tex[y0*tw+x0],t1=tex[y0*tw+x1],t2=tex[y1*tw+x0],t3=tex[y1*tw+x1];
                    if(!key||!((t0|t1|t2|t3)&0x30000u))
                        color=msi_bilinear_mix_rgb565(t0&65535u,t1&65535u,t2&65535u,t3&65535u,wx,wy);
                }
                if(f&16u){
                    unsigned m[3];
                    if(constant){m[0]=constant_m[0];m[1]=constant_m[1];m[2]=constant_m[2];}
                    else for(unsigned i=0;i<3u;i++)m[i]=mcr_mod(mcr_interp(q0,q1,q2,a->m[i],v->m[i],c->m[i]));
                    unsigned threshold=(2u*bayer[(y&3u)*4u+(x&3u)]+1u)*255u/32u;
                    color=(mcr_light(color>>11,m[0],31u,f&32u,threshold)<<11)|
                        (mcr_light((color>>5)&63u,m[1],63u,f&32u,threshold)<<5)|
                        mcr_light(color&31u,m[2],31u,f&32u,threshold);
                }
                size_t j=(size_t)y*w+x;out[j]=(uint16_t)color;written[j]=key?2u:1u;
            }
        }
    }
    return 1;
}

static void test_replay_exact_equivalence(void){
    enum {W=64,H=48,N=W*H};
    static MsiGpuDrawBatch b;
    static uint16_t before[N],expected[N],actual[N];
    static uint8_t expected_mask[N],actual_mask[N];
    static uint32_t decoded[64];
    unsigned cases=0,writes=0;
    for(unsigned j=0;j<N;j++)before[j]=(uint16_t)(j*7919u+31337u);
    b.count=1;b.snapshots.count=1;b.snapshots.decoded=decoded;
    b.draws[0].texture_id=0;b.draws[0].bounds=(MsiGpuRect){0,0,W,H};
    for(unsigned shape=0;shape<2;shape++){
        const unsigned tw=shape?3u:8u,th=shape?5u:8u;
        b.snapshots.entries[0].state.width=tw;b.snapshots.entries[0].state.height=th;
        b.snapshots.entries[0].decoded_count=b.snapshots.decoded_used=tw*th;
        for(unsigned pattern=0;pattern<4;pattern++){
            for(unsigned j=0;j<tw*th;j++){
                unsigned color=pattern&1u?(j*7919u+317u)&65535u:0x7befu;
                decoded[j]=color|((pattern&2u)&&j%5u==0u?65536u:0u)|
                            ((pattern&2u)&&j%7u==0u?131072u:0u);
            }
            for(unsigned vary=0;vary<2;vary++){
                MsiGpuVertex v[3]={
                    {{-3.25f,2.5f},{-1.25f,-.5f},.2f,{256.f,127.5f,-1.f}},
                    {{62.75f,-2.f},{2.25f,.125f},3.f,{256.f,127.5f,-1.f}},
                    {{11.5f,47.5f},{.5f,2.125f},1.5f,{256.f,127.5f,-1.f}}
                };
                if(vary){v[1].m[0]=33.5f;v[1].m[1]=300.f;v[2].m[2]=250.5f;}
                for(unsigned j=0;j<3;j++)b.vertices[j]=v[j];
                for(unsigned flags=0;flags<128;flags++){
                    b.draws[0].flags=flags;
                    assert(reference_replay(&b,W,H,before,expected,expected_mask));
                    assert(msi_gpu_cpu_replay(&b,W,H,before,actual,actual_mask));
                    for(unsigned j=0;j<N;j++){
                        assert(actual[j]==expected[j]&&actual_mask[j]==expected_mask[j]);
                        writes+=actual_mask[j]!=0;
                    }
                    cases++;
                }
            }
        }
    }
    assert(writes>0);
    printf("MSI_GPU_REPLAY_EXACT_PASS cases=%u pixels=%u writes=%u\n",cases,cases*N,writes);
}
int main(void){
    test_replay_exact_equivalence();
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
