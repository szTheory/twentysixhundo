#include "host.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <SDL3/SDL_scancode.h>
#define CHECK(x,m) do { if(!(x)) { fprintf(stderr,"PACING_MISMATCH: %s\n",m); return 1; } } while(0)
typedef struct fake {
    twx_host *host;
    uint64_t now,freq,slept,adopt;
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
    /* A restored machine reports an absolute guest clock, not an increment. */
    if(f->adopt && h->guest_clock_pending)r->guest_color_clock_after=f->adopt+n;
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
static void sleep_ns(void *p,uint64_t ns) { fake *f=p;f->slept=ns;f->now+=5000000; }
static void frozen_sleep(void *p,uint64_t ns) { (void)p;(void)ns; }
static twx_turn_ops setup(twx_host *h,fake *f)
{
    *h=(twx_host){.advance=advance};*f=(fake){.host=h,.freq=1000000000};active=f;
    twx_host_rebase(h,0);
    return (twx_turn_ops){now,freq,events,audio,sleep_ns,f};
}
/* A pinned clock never advances and the sleep is a no-op, so every turn after
 * the first sleeps and wakes with no work owed. The underflow counter must
 * move and the gate predicate must reject the run. */
static int starved_clock(void)
{
    twx_host h={0};fake f;
    twx_turn_ops ops=setup(&h,&f);
    ops.sleep_ns=frozen_sleep;
    f.action=0;
    for(unsigned turn=0;turn<8;++turn)
        CHECK(twx_host_turn(&h,&ops),"starved clock turn");
    const bool gate=h.underflows==0 && h.overruns<=1 && h.debt==0;
    CHECK(h.underflows>0 && h.wakeups==0 && !gate,
        "starved clock increments underflow and fails the gate");
    printf("SDL3_PACING_STARVED_CLOCK_PASS: underflows=%llu wakeups=%llu turns=8\n",
        (unsigned long long)h.underflows,(unsigned long long)h.wakeups);
    return 0;
}
/* F7 resume seeds guest_clock_pending and restarts the host pacing epoch. The
 * restored native machine reports an absolute guest clock, so the first
 * accepted advance must re-anchor. Without that re-base the anchored target
 * stays a whole saved session behind, and the following turns sleep without
 * advancing until wall time catches up: the production turn loop freezes after
 * resume. This is a turn-level regression test (twx_host_turn, not a direct
 * advance), so it exercises the same path as the installed host. */
static int resumed_absolute_clock(void)
{
    twx_host h={0};fake f;
    twx_turn_ops ops=setup(&h,&f);
    f.now=UINT64_C(1000000);
    f.adopt=UINT64_C(35841600); /* ten seconds of play in the saved session */
    h.guest_clock_pending=true;
    h.clock_initialized=false;
    h.guest_cc=h.calls=h.native_boundaries=h.debt=h.now_ns=0;
    unsigned turns=0;
    while(!h.calls && turns++<8) {
        CHECK(twx_host_turn(&h,&ops),"resume turn before adoption");
        /* The fake sample stream carries no VSYNC, so clear the presentation
         * sync budget between turns; it does not touch host pacing. */
        twx_presentation_reset(&h.presentation);
    }
    CHECK(h.calls>0 && h.guest_cc>=f.adopt,
        "first post-resume advance adopts the saved absolute clock");
    CHECK(h.anchor_cc>=f.adopt,
        "adopted absolute clock re-anchors the host pacing epoch");
    const uint64_t adopted_calls=h.calls,adopted_cc=h.guest_cc;
    unsigned extra=0;
    while(h.guest_cc-adopted_cc<UINT64_C(59736) && extra++<16) {
        CHECK(twx_host_turn(&h,&ops),"resume turn after adoption");
        twx_presentation_reset(&h.presentation);
    }
    CHECK(h.calls>adopted_calls && h.guest_cc-adopted_cc>=UINT64_C(59736),
        "resumed session keeps advancing within one frame period");
    printf("SDL3_PACING_RESUMED_CLOCK_PASS: adopted_cc=%llu turns=%u\n",
        (unsigned long long)adopted_cc,extra);
    return 0;
}
int main(int argc,char **argv)
{
    if(argc==3 && !strcmp(argv[1],"--control") && !strcmp(argv[2],"starved-clock"))
        return starved_clock();
    if(argc!=1) { fprintf(stderr,"PACING_MISMATCH: unknown arguments\n"); return 1; }
    twx_host h={0};
    twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,UINT64_C(10000000))&&h.debt==35795&&!h.overruns,"10ms anchored target");
    CHECK(twx_host_clock(&h,UINT64_C(110000000))&&h.overruns==1&&!h.debt&&
        h.anchor_ns==UINT64_C(110000000)&&!h.anchor_cc&&!h.guest_cc,
        "110ms elapsed beyond one frame rebases the anchor");
    twx_host_rebase(&h,0);h.remainder=UINT64_MAX;
    CHECK(!twx_host_clock(&h,1),"invalid rational remainder must refuse before arithmetic");
    h=(twx_host){0};twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,279)&&!h.debt,"one below first CC");
    h=(twx_host){0};twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,280)&&h.debt==1,"first CC floor");
    for(unsigned i=0;i<3;++i) {
        h=(twx_host){0};twx_host_rebase(&h,0);
        uint64_t delta=99999999+i;
        CHECK(twx_host_clock(&h,delta),"100ms threshold slices");
        CHECK(h.overruns==1&&!h.debt,"every near-100ms slice exceeds one frame and rebases");
    }
    h=(twx_host){0};twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,UINT64_C(16688000))&&h.debt==59735&&!h.overruns,"one clock below one frame");
    h=(twx_host){0};twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,UINT64_C(16688200))&&h.debt==59736&&!h.overruns,"exactly one frame of lag");
    h=(twx_host){0};twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,UINT64_C(16688500))&&h.overruns==1&&!h.debt,"one clock beyond one frame overruns");
    /* PAL: 3,546,894 cc/s over a 71,136-clock frame. The row-driven clock must
     * produce the exact debt at the frame boundary and rebase one clock beyond
     * it, while every NTSC case above stays byte-identical. */
    uint64_t pal_first=0,pal_twenty_ms=0,pal_frame=0,pal_overrun=0;
    h=(twx_host){0};h.presentation.region=TWX_PRESENTATION_PAL;twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,282)&&h.debt==1&&!h.overruns,"PAL first color clock");
    pal_first=h.debt;
    h=(twx_host){0};h.presentation.region=TWX_PRESENTATION_PAL;twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,UINT64_C(20000000))&&h.debt==70937&&!h.overruns,"PAL 20ms debt");
    pal_twenty_ms=h.debt;
    h=(twx_host){0};h.presentation.region=TWX_PRESENTATION_PAL;twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,UINT64_C(20055858))&&h.debt==71136&&!h.overruns,"PAL exactly one frame of lag");
    pal_frame=h.debt;
    h=(twx_host){0};h.presentation.region=TWX_PRESENTATION_PAL;twx_host_rebase(&h,0);
    CHECK(twx_host_clock(&h,UINT64_C(20056140))&&h.overruns==1&&!h.debt,"PAL one clock beyond one frame overruns");
    pal_overrun=h.overruns;
    h=(twx_host){0};twx_host_rebase(&h,10);h.audio_pcm_count=1;h.audio_float[0]=0.25f;
    CHECK(!twx_host_clock(&h,9)&&h.error==TWX_HOST_CLOCK_FAILURE&&h.stopped&&!h.audio_pcm_count,"clock reversal clears and stops");
    h=(twx_host){0};twx_host_rebase(&h,0);
    h.anchor_ns=0;h.anchor_cc=UINT64_MAX-1000;h.now_ns=UINT64_C(11000000000);
    h.guest_cc=UINT64_MAX-1000;
    CHECK(!twx_host_clock(&h,UINT64_C(11000000000))&&h.stopped,"anchor addition overflow");
    h=(twx_host){0};twx_host_rebase(&h,0);h.overruns=UINT64_MAX;
    CHECK(!twx_host_clock(&h,100000001),"overrun counter overflow");
    h=(twx_host){0};twx_host_rebase(&h,0);h.guest_cc=123;
    CHECK(twx_host_clock(&h,UINT64_MAX)&&h.guest_cc==123&&h.overruns==1&&!h.remainder,"large jump never multiplies or skips guest clocks");
    h=(twx_host){0};twx_host_rebase(&h,0);
    for(unsigned i=1;i<=3;++i)CHECK(twx_host_clock(&h,i*UINT64_C(100000001))&&h.overruns==i&&!h.guest_cc&&h.audio_epoch==i,"repeated overload visible with stale PCM invalidation");
    fake f;twx_turn_ops ops=setup(&h,&f);f.now=5587302;f.action=1;
    CHECK(twx_host_turn(&h,&ops)&&h.calls==4&&h.guest_cc==16384&&h.debt==3616&&f.outputs==4&&f.polls==5&&!f.bad_snapshot&&!f.bad_budget&&!f.slept,"four bounded chunks and input arrives between chunks");
    ops=setup(&h,&f);f.now=5587302;f.action=2;
    CHECK(twx_host_turn(&h,&ops)&&h.quit&&h.calls==1&&h.guest_cc==4096,"quit between chunks");
    ops=setup(&h,&f);f.now=5587302;f.action=3;
    CHECK(twx_host_turn(&h,&ops)&&h.paused&&h.calls==1&&!h.debt,"pause between chunks");
    CHECK(twx_host_clock(&h,1000000000)&&!h.debt&&h.guest_cc==4096,"paused wall time never accrues debt");
    CHECK(twx_host_key(&h,SDL_SCANCODE_P,true,false,1000000001)&&twx_host_clock(&h,1000000281)&&h.debt==1,"resume rebases then exact entitlement");
    clock_t cpu_start=clock();
    ops=setup(&h,&f);
    CHECK(twx_host_turn(&h,&ops)&&f.slept==4000000&&!h.calls,"deadline remainder clamped to the bounded sleep");
    CHECK(twx_host_turn(&h,&ops)&&h.calls==4&&h.guest_cc==16384&&h.debt==1513&&h.wakeups==1&&!h.underflows&&!h.overruns,"bounded wake reads the anchored deadline");
    clock_t cpu_end=clock();
    ops=setup(&h,&f);f.freq=0;
    CHECK(!twx_host_turn(&h,&ops)&&h.error==TWX_HOST_CLOCK_FAILURE&&!h.calls,"zero profiling frequency");
    ops=setup(&h,&f);twx_host_rebase(&h,1);
    CHECK(!twx_host_turn(&h,&ops)&&h.error==TWX_HOST_CLOCK_FAILURE&&!h.calls,"backward injected clock");
    for(unsigned mode=1;mode<=13;++mode) {
        ops=setup(&h,&f);f.mode=mode;f.now=27937;h.presentation.frames=7;h.presentation.pixels[0]=0xff123456;
        twx_host_error error=mode==1?TWX_HOST_UNSUPPORTED:mode==2?TWX_HOST_FAULT:
            mode==3?TWX_HOST_NO_PROGRESS:mode==9?TWX_HOST_HARNESS_FAILURE:TWX_HOST_ORACLE_MISMATCH;
        CHECK(!twx_host_turn(&h,&ops)&&h.stopped&&h.error==error,"native fault or malformed prefix category");
        CHECK(h.presentation.frames==7&&h.presentation.pixels[0]==0xff123456&&!h.audio_pcm_count&&f.clears,"fatal PCM cleared complete front preserved");
        if(mode<=2)CHECK(h.guest_cc==50&&h.presentation.clocks_since_sync==50,"truthful stopped prefix consumed exactly once");
    }
    ops=setup(&h,&f);h.guest_cc=UINT64_MAX-99;
    CHECK(!twx_host_advance(&h,100)&&!h.calls,"absolute guest addition overflow before native call");
    CHECK(!resumed_absolute_clock(),"resumed absolute clock keeps the turn loop advancing");
    /* Observation only: no threshold, gate field or pass/fail comparison reads
     * the measured CPU time. */
    uint64_t cpu_ns=0;
    if(cpu_start!=(clock_t)-1 && cpu_end!=(clock_t)-1 && cpu_end>=cpu_start)
        cpu_ns=(uint64_t)(cpu_end-cpu_start)*UINT64_C(1000000000)/(uint64_t)CLOCKS_PER_SEC;
    printf("PACING_CPU_TIME_OBSERVATION: cpu_ns=%llu turns=2 note=observation-not-threshold\n",
        (unsigned long long)cpu_ns);
    printf("SDL3_PACING_PASS: anchored deadline underflow wakeup bounded turns event snapshots lifecycle pal_first=%llu pal_20ms=%llu pal_frame=%llu pal_overrun=%llu\n",
        (unsigned long long)pal_first,(unsigned long long)pal_twenty_ms,
        (unsigned long long)pal_frame,(unsigned long long)pal_overrun);
    return 0;
}
