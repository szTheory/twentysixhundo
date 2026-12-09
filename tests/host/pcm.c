#include "host.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_scancode.h>
#include "game2048_video_expectations.h"
#include "game2048_scenario_expectations.h"
#define CHECK(x,m) do { if(!(x)) { fprintf(stderr,"PCM_MISMATCH: %s\n",m); return 1; } } while(0)
static twx_av_sample raw[4096];
static bool close_float(float a,double b) { return fabs((double)a-b)<0.0000001; }
static twx_av_sample source[30000];
static float whole[512],split[512];
/* Independent output-domain overlap integral: enumerate all CC intervals
 * intersecting one output box, rather than repeating the streaming algorithm. */
static double expected(unsigned j)
{
    const uint64_t begin=(uint64_t)j*39375000,end=begin+39375000;
    uint64_t area=0;
    for(uint64_t i=begin/528000;i<(end+527999)/528000;++i) {
        uint64_t lo=i*528000>begin?i*528000:begin;
        uint64_t hi=(i+1)*528000<end?(i+1)*528000:end;
        area+=(hi-lo)*(source[i].audio_channel_0+source[i].audio_channel_1);
    }
    return (double)area/(30.0*39375000);
}
static int compare(const float *out,size_t n,const char *control)
{
    if(control && !strcmp(control,"missing")) n=0;
    if(!n) { fputs("MISSING_OUTPUT: PCM frames\n",stderr); return 1; }
    const size_t wanted=30000*UINT64_C(528000)/39375000;
    if(n!=wanted+(control&&!strcmp(control,"rate")?1:0)) {
        fputs("PCM_MISMATCH: rational rate/count\n",stderr); return 1;
    }
    double xprev=0,zprev=0;
    for(unsigned j=0;j<n;++j) {
        double x=expected(j),z=x-xprev+0.995*zprev;
        xprev=x;zprev=z;
        if(z>1) z=1;
        if(z< -1) z=-1;
        double value=0.5*z;
        if(control&&!strcmp(control,"mix")) value*=0.9;
        if(control&&!strcmp(control,"sample")&&j==3) value+=0.01;
        if(!close_float(out[j],value)) { fputs("PCM_MISMATCH: fractional integral/filter\n",stderr); return 1; }
    }
    return 0;
}
static bool collect(twx_presentation *p,unsigned chunk,float *out,size_t *count)
{
    *count=0;
    for(unsigned pos=0;pos<30000;) {
        unsigned n=30000-pos;if(n>chunk)n=chunk;
        size_t written=0;
        if(!twx_pcm_convert(p,source+pos,n,p->pcm,64,&written))return false;
        memcpy(out+*count,p->pcm,written*sizeof(float)); *count+=written;pos+=n;
    }
    return true;
}
int main(int argc,char **argv)
{
    const char *control=argc==2?argv[1]:NULL;
    struct { uint64_t before; twx_presentation p; uint64_t after; } g={0};
    g.before=g.after=UINT64_C(0xaabbccddeeff0011);
    CHECK(twx_presentation_consume(&g.p,raw,4096),"silence accepted");
    CHECK(g.p.pcm_count==54,"exact 4096CC count");
    for(size_t i=0;i<g.p.pcm_count;++i) CHECK(g.p.pcm[i]==0,"silence output");
    memset(&g.p,0,sizeof g.p);
    for(unsigned i=0;i<4096;++i) raw[i].audio_channel_0=raw[i].audio_channel_1=15;
    CHECK(twx_presentation_consume(&g.p,raw,150),"constant both channels");
    CHECK(g.p.pcm_count==2 && close_float(g.p.pcm[0],0.5) && close_float(g.p.pcm[1],0.4975),"DC and half gain literals");
    CHECK(g.before==g.after && g.after==UINT64_C(0xaabbccddeeff0011),"scratch canaries");
    memset(&g.p,0,sizeof g.p);
    g.p.pcm_phase=UINT64_MAX;
    twx_presentation saved=g.p;
    CHECK(!twx_presentation_consume(&g.p,raw,1) && !memcmp(&saved,&g.p,sizeof saved),"invalid accumulator rejected before writes");
    memset(&g.p,0,sizeof g.p);
    for(unsigned channel=0;channel<3;++channel) {
        twx_pcm_reset(&g.p);
        for(unsigned i=0;i<4096;++i) {
            raw[i].audio_channel_0=channel!=1?15:0;
            raw[i].audio_channel_1=channel!=0?15:0;
        }
        size_t n=99;
        CHECK(twx_pcm_convert(&g.p,raw,75,whole,64,&n)&&n==1,"single box");
        CHECK(close_float(whole[0],channel==2?0.5:0.25),"both channels independently and together");
    }
    twx_pcm_reset(&g.p);g.p.pcm_phase=39374999;
    struct { float frames[55]; uint32_t canary; } scratch={0};scratch.canary=0xabcdef01;
    size_t written=99; saved=g.p;
    CHECK(!twx_pcm_convert(&g.p,raw,4096,scratch.frames,54,&written)&&written==99&&!memcmp(&saved,&g.p,sizeof saved),"one short capacity before writes");
    CHECK(twx_pcm_convert(&g.p,raw,4096,scratch.frames,55,&written)&&written==55&&scratch.canary==0xabcdef01,"exact maximum55 and tail canary");
    CHECK(!twx_pcm_convert(&g.p,raw,4097,whole,512,&written)&&!twx_pcm_convert(&g.p,NULL,1,whole,512,&written),"invalid extents");
    for(unsigned ch=0;ch<2;++ch) {
        raw[4095].audio_channel_0=ch==0?16:0;raw[4095].audio_channel_1=ch==1?16:0;
        saved=g.p;written=99;
        CHECK(!twx_pcm_convert(&g.p,raw,4096,whole,512,&written)&&written==99&&!memcmp(&saved,&g.p,sizeof saved),"invalid last channel before writes");
    }
    twx_pcm_reset(&g.p);g.p.pcm_area=1;
    CHECK(!twx_pcm_convert(&g.p,raw,1,whole,512,&written),"area invariant");
    twx_pcm_reset(&g.p);g.p.previous_z=INFINITY;
    CHECK(!twx_pcm_convert(&g.p,raw,1,whole,512,&written),"nonfinite filter refused");
    /* Source-used intervals/polynomials from independently admitted source
     * expectations: mode1 poly4/3078, mode4 toggle/3078, mode8 poly9/3648.
     * Installed raw-source acceptance remains a separate required lane. */
    size_t n=0,m=0;
    for(unsigned mode=0;mode<3;++mode) {
        for(unsigned i=0;i<30000;++i) {
            unsigned bit=mode==0?TWX_GAME2048_POLY4_BITS[(i/3078)%15]:
                mode==1?(i/3078)%2:SC_POLY9[(i/3648)%511];
            source[i]=(twx_av_sample){0,0,(uint8_t)(bit?15:0),(uint8_t)((i/23)%16)};
        }
        twx_presentation a={0},b={0};
        CHECK(collect(&a,4096,whole,&n)&&collect(&b,31,split,&m),"continuous conversion");
        CHECK(n==m&&!memcmp(whole,split,n*sizeof(float))&&a.pcm_phase==b.pcm_phase&&a.pcm_area==b.pcm_area,"chunk-independent fractional state");
        if(compare(whole,n,control))return 1;
    }
    /* Lifecycle calls clear pending/filter state but retain the completed front. */
    twx_host h={0};h.presentation.frames=7;h.presentation.pixels[0]=0xff123456;
    h.presentation.pcm_phase=10;h.presentation.pcm_area=20;h.presentation.previous_x=h.presentation.previous_z=1;h.presentation.pcm_count=1;
    CHECK(twx_host_key(&h,SDL_SCANCODE_P,true,false,1),"pause");
    CHECK(!h.presentation.pcm_phase&&!h.presentation.pcm_area&&!h.presentation.pcm_count&&!h.presentation.previous_x&&!h.presentation.previous_z,"pause clears PCM epoch");
    h.presentation.pcm_phase=1;h.presentation.previous_z=1;
    twx_host_focus(&h,false,2);
    CHECK(!h.presentation.pcm_phase&&!h.presentation.previous_z&&h.presentation.frames==7&&h.presentation.pixels[0]==0xff123456,"focus clears PCM preserves front");
    puts("SDL3_PCM_PASS: exact fractional source intervals counts split mix DC capacity lifecycle controls");
    return 0;
}
