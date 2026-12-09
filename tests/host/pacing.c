#include "host.h"
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_scancode.h>
#define CHECK(x,m) do { if(!(x)) { fprintf(stderr,"PACING_MISMATCH: %s\n",m); return 1; } } while(0)
typedef struct fake {
    twx_host *host;
    uint64_t now,freq,slept;
    unsigned polls,outputs,clears,action,mode;
    bool bad_snapshot,bad_budget;
} fake;
static fake *active;
static twx_status advance(twx_machine *m,const twx_input *in,uint64_t n,twx_output_buffers *o,twx_advance_result *r)
{
    (void)m;fake *f=active;twx_host *h=f->host;
    if(n>4096 || !n)f->bad_budget=true;
    if(f->action==1 && in->joystick_fire!=(h->calls>0))f->bad_snapshot=true;
    *r=(twx_advance_result){n,n,h->guest_cc+n,TWX_STOP_BUDGET_EXHAUSTED,3,(size_t)n,0};
    if(f->mode==1 || f->mode==2) {
        r->consumed_color_clocks=n/2;r->samples_written=(size_t)(n/2);
        r->guest_color_clock_after=h->guest_cc+n/2;
        r->stop_reason=f->mode==1?TWX_STOP_UNSUPPORTED_EXECUTION:TWX_STOP_GUEST_FAULT;
    }
    if(f->mode==3)r->consumed_color_clocks=r->samples_written=0,r->guest_color_clock_after=h->guest_cc;
    for(size_t i=0;i<r->samples_written;++i)
        o->samples[i]=(twx_av_sample){0,(uint8_t)((h->guest_cc+i)%228<68?TWX_VIDEO_HBLANK:0),15,0};
    switch(f->mode) {
    case 4:r->requested_color_clocks++;break;
    case 5:r->guest_color_clock_after++;break;
    case 6:r->samples_written++;break;
    case 7:r->valid_channels=1;break;
    case 8:o->samples[n]=(twx_av_sample){0};break;
    case 9:return TWX_INVALID_ARGUMENT;
    case 10:r->observed_frame_boundaries=2;break;
    case 11:r->consumed_color_clocks=n+1;break;
    case 12:o->samples[0].audio_channel_0=16;break;
    case 13:r->stop_reason=(twx_stop_reason)99;break;
    }
    return TWX_OK;
}
static uint64_t now(void *p) { return ((fake *)p)->now; }
static uint64_t freq(void *p) { return ((fake *)p)->freq; }
static bool events(void *p,twx_host *h)
{
    fake *f=p;++f->polls;
    if(f->polls==3) {
        if(f->action==1)h->input.joystick_fire=true;
        if(f->action==2)h->quit=true;
        if(f->action==3)twx_host_key(h,SDL_SCANCODE_P,true,false,f->now);
    }
    return true;
}
static bool audio(void *p,twx_host *h,bool submit)
{
    fake *f=p;if(submit)++f->outputs;
    else if(h->audio_epoch)++f->clears;
    return true;
}
static void sleep_ns(void *p,uint64_t ns) { fake *f=p;f->slept=ns;f->now+=50000000; }
static twx_turn_ops setup(twx_host *h,fake *f)
{
    *h=(twx_host){.advance=advance};*f=(fake){.host=h,.freq=1000000000};active=f;
    twx_host_rebase(h,0);
    return (twx_turn_ops){now,freq,events,audio,sleep_ns,f};
}
int main(void)
{
    twx_host h={0};
    twx_host_rebase(&h,0);
    uint64_t total=0;
    for(unsigned i=1;i<=11;++i) {
        CHECK(twx_host_clock(&h,i*UINT64_C(10000000)),"legal clock slices");
        total+=h.debt;h.debt=0;
    }
    CHECK(total==393750 && !h.remainder&&!h.overruns,"110ms entitlement independently drained before debt policy");
    twx_host_rebase(&h,0);h.remainder=UINT64_MAX;
    CHECK(!twx_host_clock(&h,1),"invalid rational remainder must refuse before arithmetic");
    h=(twx_host){0};twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,279)&&!h.debt&&h.remainder==UINT64_C(10985625000),"one below first CC");
    CHECK(twx_host_clock(&h,280)&&h.debt==1&&h.remainder==25000000,"first CC floor/remainder");
    for(unsigned i=0;i<3;++i) {
        h=(twx_host){0};twx_host_rebase(&h,0);
        uint64_t delta=99999999+i;
        CHECK(twx_host_clock(&h,delta),"100ms threshold slices");
        CHECK((i==2?h.overruns==1&&!h.debt:h.overruns==0&&h.debt==357954),"elapsed threshold minus/exact/plus one");
    }
    for(unsigned i=0;i<3;++i) {
        h=(twx_host){0};twx_host_rebase(&h,0);h.debt=357953+i;
        CHECK(twx_host_clock(&h,0),"debt threshold");
        CHECK(i==2?h.overruns==1&&!h.debt:h.overruns==0&&h.debt==357953+i,"debt threshold minus/exact/plus one");
    }
    h=(twx_host){0};twx_host_rebase(&h,10);h.presentation.pcm_count=1;
    CHECK(!twx_host_clock(&h,9)&&h.error==TWX_HOST_CLOCK_FAILURE&&h.stopped&&!h.presentation.pcm_count,"clock reversal clears and stops");
    h=(twx_host){0};twx_host_rebase(&h,0);h.debt=UINT64_MAX;
    CHECK(!twx_host_clock(&h,280)&&h.stopped,"debt addition overflow");
    h=(twx_host){0};twx_host_rebase(&h,0);h.overruns=UINT64_MAX;
    CHECK(!twx_host_clock(&h,100000001),"overrun counter overflow");
    h=(twx_host){0};twx_host_rebase(&h,0);h.guest_cc=123;
    CHECK(twx_host_clock(&h,UINT64_MAX)&&h.guest_cc==123&&h.overruns==1&&!h.remainder,"large jump never multiplies or skips guest clocks");
    h=(twx_host){0};twx_host_rebase(&h,0);
    for(unsigned i=1;i<=3;++i)CHECK(twx_host_clock(&h,i*UINT64_C(100000001))&&h.overruns==i&&!h.guest_cc&&h.audio_epoch==i,"repeated overload visible with stale PCM invalidation");
    fake f;twx_turn_ops ops=setup(&h,&f);h.debt=20000;f.action=1;
    CHECK(twx_host_turn(&h,&ops)&&h.calls==4&&h.guest_cc==16384&&h.debt==3616&&f.outputs==4&&f.polls==5&&!f.bad_snapshot&&!f.bad_budget&&!f.slept,"four bounded chunks and input arrives between chunks");
    ops=setup(&h,&f);h.debt=20000;f.action=2;
    CHECK(twx_host_turn(&h,&ops)&&h.quit&&h.calls==1&&h.guest_cc==4096,"quit between chunks");
    ops=setup(&h,&f);h.debt=20000;f.action=3;
    CHECK(twx_host_turn(&h,&ops)&&h.paused&&h.calls==1&&!h.debt,"pause between chunks");
    CHECK(twx_host_clock(&h,1000000000)&&!h.debt&&h.guest_cc==4096,"paused wall time never accrues debt");
    CHECK(twx_host_key(&h,SDL_SCANCODE_P,true,false,1000000001)&&twx_host_clock(&h,1000000281)&&h.debt==1,"resume rebases then exact entitlement");
    ops=setup(&h,&f);
    CHECK(twx_host_turn(&h,&ops)&&f.slept==2000000&&!h.calls,"bounded requested sleep");
    CHECK(twx_host_turn(&h,&ops)&&h.calls==4&&h.guest_cc==16384&&h.debt==162593,"oversleep rereads actual time with bounded catchup");
    ops=setup(&h,&f);f.freq=0;
    CHECK(!twx_host_turn(&h,&ops)&&h.error==TWX_HOST_CLOCK_FAILURE&&!h.calls,"zero profiling frequency");
    ops=setup(&h,&f);twx_host_rebase(&h,1);
    CHECK(!twx_host_turn(&h,&ops)&&h.error==TWX_HOST_CLOCK_FAILURE&&!h.calls,"backward injected clock");
    for(unsigned mode=1;mode<=13;++mode) {
        ops=setup(&h,&f);f.mode=mode;h.debt=100;h.presentation.frames=7;h.presentation.pixels[0]=0xff123456;
        twx_host_error error=mode==1?TWX_HOST_UNSUPPORTED:mode==2?TWX_HOST_FAULT:
            mode==3?TWX_HOST_NO_PROGRESS:mode==9?TWX_HOST_HARNESS_FAILURE:TWX_HOST_ORACLE_MISMATCH;
        CHECK(!twx_host_turn(&h,&ops)&&h.stopped&&h.error==error,"native fault or malformed prefix category");
        CHECK(h.presentation.frames==7&&h.presentation.pixels[0]==0xff123456&&!h.presentation.pcm_count&&!h.presentation.pcm_phase&&!h.presentation.previous_z&&f.clears,"fatal PCM cleared complete front preserved");
        if(mode<=2)CHECK(h.guest_cc==50&&h.presentation.clocks_since_sync==50,"truthful stopped prefix consumed exactly once");
    }
    ops=setup(&h,&f);h.guest_cc=UINT64_MAX-99;
    CHECK(!twx_host_advance(&h,100)&&!h.calls,"absolute guest addition overflow before native call");
    puts("SDL3_PACING_PASS: exact thresholds arithmetic faults bounded turns event snapshots oversleep lifecycle");
    return 0;
}
