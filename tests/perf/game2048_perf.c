#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#include "app.h"
#include "game2048_play_oracle.h"
#include "game2048_host_expectations.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__APPLE__)
#include <mach/mach_time.h>
#include <sys/resource.h>
#elif defined(__linux__)
#include <time.h>
#include <sys/resource.h>
#else
#error "performance receipt requires a qualified monotonic timer and RSS API"
#endif

enum {
    CHUNK=4096,
    MAX_CALLS=10000,
    AV=TWX_CAPTURE_VIDEO|TWX_CAPTURE_AUDIO,
    SNAPSHOT_BATCHES=20,
    SNAPSHOT_BATCH_CALLS=256
};
static const char *control;
static uint64_t durations[MAX_CALLS], calls, core_ns, conversion_ns, pcm_ns, oracle_ns;
static uint64_t snapshot_save_durations[SNAPSHOT_BATCHES];
static uint64_t snapshot_restore_durations[SNAPSHOT_BATCHES];
static uint64_t captured, pcm_frames, pixel_checks, audio_checks, fold, measured_boundaries;
static twx_av_sample samples[CHUNK+1];
static twx_host host;
static twx_app app;
static int fake_bytes;
static int fake_queued(SDL_AudioStream *s) { (void)s;return fake_bytes; }
static bool fake_put(SDL_AudioStream *s,const void *p,int n)
{ (void)s;if(!p || n<=0 || n>256 || fake_bytes>19200-n)return false;fake_bytes+=n;return true; }
static bool fake_clear(SDL_AudioStream *s) { (void)s;fake_bytes=0;return true; }
static bool fake_ok(SDL_AudioStream *s) { (void)s;return true; }
static void fake_destroy(SDL_AudioStream *s) { (void)s; }
static bool selected(const char *s) { return control && !strcmp(control,s); }
static int fail(const char *category,const char *detail)
{ fprintf(stderr,"%s: %s\n",category,detail);return 1; }
/* Phase 21 documented comb: an early HMOVE extends HBLANK from 68 to 76
 * clocks on the line that issues it. The admitted 2048 kernel's only two
 * `sta HMOVE` sites ($FBD2 in the score setup, run for P0 and P1; $FCAC in the
 * grid separator) follow a WSYNC and commit at h=6, so all three executions
 * are early and comb visible lines 40, 54 and 144. Derived from
 * docs/hardware-timing.md Motion and docs/game2048-replay.md. */
static unsigned game2048_blank_end(unsigned line)
{
    return (line == 40u || line == 54u || line == 144u) ? 76u : 68u;
}
static uint64_t ns(void)
{
#if defined(__APPLE__)
    mach_timebase_info_data_t t;
    if(mach_timebase_info(&t)!=KERN_SUCCESS || !t.denom) exit(2);
    uint64_t ticks=mach_absolute_time();
    return ticks/t.denom*t.numer+(ticks%t.denom)*t.numer/t.denom;
#else
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)) exit(2);
    return (uint64_t)t.tv_sec*1000000000+(uint64_t)t.tv_nsec;
#endif
}
static int elapsed(uint64_t start,uint64_t *total)
{ uint64_t end=ns();if(end<start)return fail("HARNESS_FAILURE","monotonic reversal");*total+=end-start;return 0; }
static int checkpoint(const twx_game2048_source_state *s,bool controls)
{
    uint8_t ram[128];
    if(twx_machine_read_riot_ram(host.machine,0,ram,sizeof ram)!=TWX_OK)
        return fail("HARNESS_FAILURE","RAM copy");
    for(unsigned i=0;i<TWX_GAME2048_CELL_TABLE_SIZE;++i)
        if(ram[i]!=(uint8_t)(s->cells[i]+(controls && selected("wrong-board") && i==5)))
            return fail("BOARD_MISMATCH","source board and sentinels");
    if(ram[0x1e]!=(uint8_t)(s->random_number+(controls && selected("wrong-rng"))) ||
       ram[0x1f]!=s->animation_counter || ram[0x28]!=s->game_state)
        return fail("STATE_MISMATCH","source RNG animation game state");
    for(unsigned i=0;i<3;++i)
        if(ram[0x40+i]!=(uint8_t)(s->p0_score_bcd[i]+(controls && selected("wrong-score") && i==2)) ||
           ram[0x43+i]!=s->p1_score_bcd[i]) return fail("SCORE_MISMATCH","source P0/P1 BCD");
    return 0;
}
/* Source glyphs/positions and raw PF backdrop, independent of host conversion.
 * The settled neutral workload has silent channels and an unchanging board. */
static int raw(uint64_t start,size_t count,const twx_game2048_source_state *s)
{
    for(size_t i=0;i<count;++i) {
        const twx_av_sample *v=&samples[i];
        if(v->audio_channel_0 || v->audio_channel_1 || (selected("wrong-audio") && !audio_checks))
            return fail("AUDIO_MISMATCH","settled source volume zero");
        ++audio_checks;
        uint64_t local=(start+i-16416)%59736;
        unsigned line=(unsigned)(local/228),h=(unsigned)(local%228);
        if(line>=191)continue;
        if(v->video_flags!=(h<game2048_blank_end(line)?TWX_VIDEO_HBLANK:0))
            return fail("PIXEL_MISMATCH","source visible blank mask");
        for(unsigned row=0;row<4;++row) for(unsigned col=0;col<4;++col) {
            unsigned top=62+21*row,x=TWX_GAME2048_TILE_H[col];
            if(line<top || line>=top+11 || h<x || h>=x+(col?8:6))continue;
            uint8_t tile=s->cells[twx_game2048_cell_offset(row,col)];
            uint8_t bits=TWX_GAME2048_TILE_ROWS[tile][top+10-line];
            bool pf=(h>=112&&h<120)||(h>=128&&h<136)||(h>=144&&h<152)||(h>=160&&h<168)||(h>=176&&h<184);
            uint8_t want=(bits&(128>>(h-x)))?(tile?(uint8_t)((tile*16+8)>>1):0):(pf?127:0);
            if(selected("wrong-pixel") && !pixel_checks)want^=1;
            if(v->color_code!=want)return fail("PIXEL_MISMATCH","source tile glyph");
            ++pixel_checks;
        }
        fold=(fold*33)^v->color_code^v->video_flags;
    }
    return 0;
}
static int front(const twx_game2048_source_state *s)
{
    if(!host.presentation.frames)return fail("MISSING_OUTPUT","complete raster");
    for(unsigned player=0;player<2;++player) for(unsigned d=0;d<6;++d)
        for(unsigned row=0;row<5;++row) for(unsigned bit=0;bit<8;++bit) {
            const uint8_t *score=player?s->p1_score_bcd:s->p0_score_bcd;
            unsigned digit=(score[d/2]>>(d%2?0:4))&15;
            uint8_t glyph=SC_DIGITS[digit][4-row];
            uint32_t want=(glyph&(128>>bit))?(player?TWX_HOST_BLACK:TWX_HOST_TILE4):TWX_HOST_BLACK;
            unsigned x=TWX_HOST_SCORE_X+8*d+bit,y=(player?TWX_HOST_P1_Y:TWX_HOST_P0_Y)+row;
            if(host.presentation.pixels[y*160+x]!=want)return fail("PIXEL_MISMATCH","converted P0/P1 BCD glyph");
        }
    for(unsigned row=0;row<4;++row) for(unsigned col=0;col<4;++col)
        for(unsigned y=0;y<11;++y) for(unsigned bit=0;bit<(col?8:6);++bit) {
            unsigned x=TWX_HOST_TILE_X[col]+bit,h=x+68;
            uint8_t tile=s->cells[twx_game2048_cell_offset(row,col)];
            uint8_t bits=TWX_GAME2048_TILE_ROWS[tile][10-y];
            bool pf=(h>=112&&h<120)||(h>=128&&h<136)||(h>=144&&h<152)||(h>=160&&h<168)||(h>=176&&h<184);
            uint32_t want=(bits&(128>>bit))?(tile==0?TWX_HOST_BLACK:tile==1?TWX_HOST_TILE2:TWX_HOST_TILE4):(pf?TWX_HOST_BACKDROP:TWX_HOST_BLACK);
            if(host.presentation.pixels[(62+21*row+y)*160+x]!=want)return fail("PIXEL_MISMATCH","converted board");
        }
    return 0;
}
static int until(uint64_t end,unsigned channels,bool measured,const twx_game2048_source_state *s)
{
    const uint64_t edges[]={6200,6400,89925,149661,866493,926229};
    while(host.guest_cc<end) {
        uint64_t next=end,start=host.guest_cc;
        for(unsigned i=0;i<6;++i)if(edges[i]>start&&edges[i]<next)next=edges[i];
        if(next-start>CHUNK)next=start+CHUNK;
        uint64_t count=next-start;
        twx_input in={0};
        in.joystick_fire=start>=edges[0]&&start<edges[1];
        in.joystick_right=start>=edges[2]&&start<edges[3];
        in.joystick_up=start>=edges[4]&&start<edges[5];
        if(selected("no-progress"))memset(&in,0,sizeof in);
        memset(samples,0xa5,sizeof samples);
        twx_output_buffers out={samples,channels?CHUNK:0,channels};twx_advance_result r;
        uint64_t begin=ns();
        twx_status status=twx_machine_advance(host.machine,&in,count,&out,&r);
        uint64_t duration=0;
        if(elapsed(begin,&duration))return 1;
        if(measured) { if(calls==MAX_CALLS)return fail("HARNESS_FAILURE","call capacity");durations[calls++]=duration;core_ns+=duration; }
        begin=ns();
        if(status!=TWX_OK)return fail("HARNESS_FAILURE","advance status");
        if(r.stop_reason!=TWX_STOP_BUDGET_EXHAUSTED)return fail("GUEST_STOP","unsupported or fault");
        if(!r.consumed_color_clocks)return fail("NO_PROGRESS","zero consumed clocks");
        if(r.consumed_color_clocks!=count || r.requested_color_clocks!=count || r.guest_color_clock_after!=next)
            return fail("TIME_MISMATCH","exact extent");
        if(r.valid_channels!=channels || r.samples_written!=(channels?count:0))return fail("MISSING_OUTPUT","sample extent");
        if(measured)measured_boundaries+=r.observed_frame_boundaries;
        for(size_t i=(size_t)r.samples_written*sizeof samples[0];i<sizeof samples;++i)
            if(((unsigned char *)samples)[i]!=0xa5)return fail("TAIL_MISMATCH","unwritten canary");
        if(measured && channels && raw(start,(size_t)count,s))return 1;
        if(elapsed(begin,&oracle_ns))return 1;
        if(channels) {
            begin=ns();
            if(!twx_presentation_consume(&host.presentation,samples,(size_t)count))return fail("PIXEL_MISMATCH","production raster conversion");
            if(elapsed(begin,&conversion_ns))return 1;
            begin=ns();
            if(twx_machine_audio_read(host.machine,host.audio_pcm,TWX_HOST_AUDIO_CAPACITY,
                &host.audio_pcm_count,NULL)!=TWX_OK)return fail("PCM_MISMATCH","core int16 accessor");
            for(size_t i=0;i<host.audio_pcm_count;++i)
                host.audio_float[i]=(float)host.audio_pcm[i]/32768.0f;
            if(elapsed(begin,&pcm_ns))return 1;
            begin=ns();
            uint64_t expected=next*UINT64_C(528000)/39375000-start*UINT64_C(528000)/39375000;
            if(host.audio_pcm_count!=expected)
                return fail("PCM_MISMATCH","exact rational accessor count");
            if(measured) { captured+=count;pcm_frames+=host.audio_pcm_count; }
            if(elapsed(begin,&oracle_ns))return 1;
            if(!twx_app_audio(&app,&host,true))return fail("HARNESS_FAILURE","dummy PCM submission");
        }
        host.guest_cc=next;
    }
    return 0;
}
static int compare(const void *a,const void *b)
{uint64_t x=*(const uint64_t *)a,y=*(const uint64_t *)b;return (x>y)-(x<y);}
static int snapshot_observations(void)
{
    uint8_t snapshot[TWX_HOST_STATE_SIZE_CURRENT];
    uint8_t saved[TWX_HOST_STATE_SIZE_CURRENT];
    uint8_t after[TWX_HOST_STATE_SIZE_CURRENT];
    uint8_t save_buffer[TWX_HOST_STATE_SIZE_CURRENT+8];
    const twx_input neutral={0};
    twx_output_buffers no_capture={NULL,0u,0u};
    twx_status save_status[SNAPSHOT_BATCH_CALLS];
    size_t save_written[SNAPSHOT_BATCH_CALLS];
    twx_status restore_status[SNAPSHOT_BATCH_CALLS];
    size_t snapshot_size=0u,written=0u;

    memset(save_buffer,0xa5,sizeof save_buffer);
    if(twx_machine_snapshot_size(host.machine,&snapshot_size)!=TWX_OK ||
       snapshot_size!=TWX_HOST_STATE_SIZE_CURRENT ||
       twx_machine_save_snapshot(host.machine,snapshot,snapshot_size,&written)!=TWX_OK ||
       written!=snapshot_size)
        return fail("SNAPSHOT_MISMATCH","exact snapshot size and initial save");
    memcpy(saved,snapshot,snapshot_size);

    /* Warm both paths before collecting per-call observations. */
    for(unsigned i=0;i<4;++i) {
        twx_advance_result advance={0};
        if(twx_machine_save_snapshot(host.machine,save_buffer,snapshot_size,&written)!=TWX_OK ||
           written!=snapshot_size || memcmp(save_buffer,saved,snapshot_size) ||
           twx_machine_advance(host.machine,&neutral,1u,&no_capture,&advance)!=TWX_OK ||
           advance.consumed_color_clocks!=1u ||
           twx_machine_restore_snapshot(host.machine,saved,snapshot_size)!=TWX_OK)
            return fail("SNAPSHOT_MISMATCH","snapshot warm-up and continuation");
    }

    for(unsigned batch=0;batch<SNAPSHOT_BATCHES;++batch) {
        for(unsigned call=0;call<SNAPSHOT_BATCH_CALLS;++call)
            save_written[call]=(size_t)-1u;
        uint64_t begin=ns();
        for(unsigned call=0;call<SNAPSHOT_BATCH_CALLS;++call) {
            save_status[call]=twx_machine_save_snapshot(
                host.machine,save_buffer,snapshot_size,&save_written[call]);
        }
        uint64_t end=ns();
        if(end<begin)return fail("HARNESS_FAILURE","snapshot save timer reversed");
        snapshot_save_durations[batch]=end-begin;
        for(unsigned call=0;call<SNAPSHOT_BATCH_CALLS;++call)
            if(save_status[call]!=TWX_OK || save_written[call]!=snapshot_size)
                return fail("SNAPSHOT_MISMATCH","measured save status or extent");
        if(memcmp(save_buffer,saved,snapshot_size) ||
           memcmp(save_buffer+snapshot_size,"\xa5\xa5\xa5\xa5\xa5\xa5\xa5\xa5",8u))
            return fail("SNAPSHOT_MISMATCH","save bytes or untouched tail");
    }

    for(unsigned batch=0;batch<SNAPSHOT_BATCHES;++batch) {
        twx_advance_result advance={0};
        if(twx_machine_advance(host.machine,&neutral,1u,&no_capture,&advance)!=TWX_OK ||
           advance.consumed_color_clocks!=1u ||
           advance.stop_reason!=TWX_STOP_BUDGET_EXHAUSTED)
            return fail("SNAPSHOT_MISMATCH","restore timing divergence step");
        uint64_t begin=ns();
        for(unsigned call=0;call<SNAPSHOT_BATCH_CALLS;++call) {
            restore_status[call]=twx_machine_restore_snapshot(
                host.machine,saved,snapshot_size);
        }
        uint64_t end=ns();
        if(end<begin)return fail("HARNESS_FAILURE","snapshot restore timer reversed");
        snapshot_restore_durations[batch]=end-begin;
        for(unsigned call=0;call<SNAPSHOT_BATCH_CALLS;++call)
            if(restore_status[call]!=TWX_OK)
                return fail("SNAPSHOT_MISMATCH","measured restore status");
        if(twx_machine_save_snapshot(host.machine,after,sizeof after,&written)!=TWX_OK ||
           written!=snapshot_size || memcmp(after,saved,snapshot_size))
            return fail("SNAPSHOT_MISMATCH","restored state differs from saved state");
    }

    qsort(snapshot_save_durations,SNAPSHOT_BATCHES,
          sizeof(snapshot_save_durations[0]),compare);
    qsort(snapshot_restore_durations,SNAPSHOT_BATCHES,
          sizeof(snapshot_restore_durations[0]),compare);
    const size_t p50=(SNAPSHOT_BATCHES*50u+99u)/100u-1u;
    const size_t p95=(SNAPSHOT_BATCHES*95u+99u)/100u-1u;
    printf("SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR board=UNBANKED_2K "
           "snapshot_size_bytes=%zu batches=%u calls_per_batch=%u "
           "save_p50_ns_per_call=%.2f save_p95_ns_per_call=%.2f "
           "save_min_ns_per_call=%.2f save_max_ns_per_call=%.2f "
           "save_p50_batch_ns=%llu save_p95_batch_ns=%llu "
           "restore_p50_ns_per_call=%.2f restore_p95_ns_per_call=%.2f "
           "restore_min_ns_per_call=%.2f restore_max_ns_per_call=%.2f "
           "restore_p50_batch_ns=%llu restore_p95_batch_ns=%llu "
           "restore_source=matching_saved_state restore_diverged_by_one_clock_per_batch=yes\n",
           snapshot_size,(unsigned int)SNAPSHOT_BATCHES,
           (unsigned int)SNAPSHOT_BATCH_CALLS,
           (double)snapshot_save_durations[p50]/SNAPSHOT_BATCH_CALLS,
           (double)snapshot_save_durations[p95]/SNAPSHOT_BATCH_CALLS,
           (double)snapshot_save_durations[0]/SNAPSHOT_BATCH_CALLS,
           (double)snapshot_save_durations[SNAPSHOT_BATCHES-1u]/SNAPSHOT_BATCH_CALLS,
           (unsigned long long)snapshot_save_durations[p50],
           (unsigned long long)snapshot_save_durations[p95],
           (double)snapshot_restore_durations[p50]/SNAPSHOT_BATCH_CALLS,
           (double)snapshot_restore_durations[p95]/SNAPSHOT_BATCH_CALLS,
           (double)snapshot_restore_durations[0]/SNAPSHOT_BATCH_CALLS,
           (double)snapshot_restore_durations[SNAPSHOT_BATCHES-1u]/SNAPSHOT_BATCH_CALLS,
           (unsigned long long)snapshot_restore_durations[p50],
           (unsigned long long)snapshot_restore_durations[p95]);
    return 0;
}
static int mode(const char *path,unsigned channels,bool short_run)
{
    memset(&host,0,sizeof host);calls=core_ns=conversion_ns=pcm_ns=oracle_ns=0;
    captured=pcm_frames=pixel_checks=audio_checks=fold=measured_boundaries=0;
    if(!twx_host_open(&host,path,TWX_CART_UNBANKED_2K))return fail("CONTENT_INPUT_FAILURE","admitted image");
    int bad=0;
    twx_game2048_source_state s={0};twx_game2048_init_board(s.cells);
    s.random_number=1;s.game_state=TWX_GAME2048_ADDING_RANDOM_TILE;
    /* Replay and settle for40 source frames; these calls are never timed. */
    for(unsigned g=0;g<40&&!bad;++g) {
        twx_game2048_direction d;
        (void)twx_game2048_start_frame(&s);
        uint8_t swcha=g==1?TWX_GAME2048_SWCHA_RIGHT:g==14?TWX_GAME2048_SWCHA_UP:TWX_GAME2048_SWCHA_NEUTRAL;
        if(twx_game2048_poll_joystick(&s,swcha,&d))(void)twx_game2048_apply_direction(&s,d);
        bad=until(60057+g*UINT64_C(59736)+4236,channels,false,&s);
        if(!bad&&selected("no-progress")) {
            uint8_t state;
            if(twx_machine_read_riot_ram(host.machine,0x28,&state,1)!=TWX_OK)bad=fail("HARNESS_FAILURE","state read");
            else if(!state)bad=fail("NO_PROGRESS","Fire replay left title unchanged");
        }
        if(!bad)bad=checkpoint(&s,false);
    }
    if(!bad && (s.game_state!=TWX_GAME2048_WAITING_JOY_PRESS || s.p0_score_bcd[2]!=4))bad=fail("STATE_MISMATCH","settled scored replay");
    calls=core_ns=conversion_ns=pcm_ns=oracle_ns=0;
    uint64_t start=host.guest_cc,submitted=app.submitted;
    unsigned batches=short_run?1:5,frames=short_run?2:120;
    for(unsigned batch=0;batch<batches&&!bad;++batch) {
        for(unsigned f=0;f<frames;++f) {twx_game2048_direction d;(void)twx_game2048_start_frame(&s);(void)twx_game2048_poll_joystick(&s,TWX_GAME2048_SWCHA_NEUTRAL,&d);}
        bad=until(start+(batch+1)*frames*UINT64_C(59736),channels,true,&s);
        uint64_t begin=ns();
        if(!bad)bad=checkpoint(&s,true);
        if(!bad&&channels)bad=front(&s);
        if(elapsed(begin,&oracle_ns))bad=1;
        if(!bad)printf("PERF_BATCH: mode=%s batch=%u frames=%u cc=%llu RNG=%u score=000004 animation=%u state=%u board=source-checked\n",channels?"av":"none",batch+1,frames,(unsigned long long)(host.guest_cc-start),s.random_number,s.animation_counter,s.game_state);
    }
    if(!bad&&measured_boundaries!=frames*batches)bad=fail("TIME_MISMATCH","native frame boundaries");
    if(!bad&&channels && (captured!=host.guest_cc-start || !pixel_checks || audio_checks!=captured || app.submitted-submitted!=pcm_frames))bad=fail("MISSING_OUTPUT","measured raw/PCM/submitted counts");
    if(!bad) {
        printf("PERF_EXTENT: mode=%s native_boundaries=%llu max_call_cc=4096 unwritten_tail=unchanged\n",channels?"av":"none",(unsigned long long)measured_boundaries);
        qsort(durations,(size_t)calls,sizeof durations[0],compare);
        printf("%s: mode=%s frames=%u batches=%u cc=%llu calls=%llu core_ns=%llu cc_per_s=%.0f p50_ns=%llu nearest_rank_p95_ns=%llu max_ns=%llu raster_plus_pcm_ns=%llu separate_pcm_ns=%llu oracle_ns=%llu samples=%llu pcm_frames=%llu source_tile_pixels=%llu source_audio=%llu fold=%llu\n",
            short_run?"PERF_CONTROLS_BASELINE":"PERF_REPORT",channels?"av":"none",frames*batches,batches,(unsigned long long)(host.guest_cc-start),(unsigned long long)calls,(unsigned long long)core_ns,(double)(host.guest_cc-start)*1e9/(double)core_ns,
            (unsigned long long)durations[(calls-1)/2],(unsigned long long)durations[(calls*95+99)/100-1],(unsigned long long)durations[calls-1],(unsigned long long)conversion_ns,(unsigned long long)pcm_ns,(unsigned long long)oracle_ns,(unsigned long long)captured,(unsigned long long)pcm_frames,(unsigned long long)pixel_checks,(unsigned long long)audio_checks,(unsigned long long)fold);
    }
    if(!bad&&!short_run&&!channels)bad=snapshot_observations();
    twx_host_close(&host);return bad;
}
static int host_observations(void)
{
    twx_host h={0};
    /* Anchored pacing: the deadline target comes from the absolute anchor, so
     * the one-frame (59736-clock) lag is the overrun threshold and a 100 ms
     * elapsed interval rebases instead of accumulating 357954 clocks of debt. */
    if(!twx_host_clock(&h,0)||!twx_host_clock(&h,16688200)||h.debt!=59736||h.overruns)
        return fail("PACING_MISMATCH","exact one-frame anchored lag");
    uint64_t lag=h.debt;
    if(!twx_host_clock(&h,100000000)||h.overruns!=1||h.debt ||
       !twx_host_clock(&h,100000280)||h.overruns!=1||h.debt!=1 ||
       !twx_host_clock(&h,200000281)||h.overruns!=2||h.debt)
        return fail("PACING_MISMATCH","anchored overrun and jump rebase");
    printf("PERF_HOST: fake_lag_cc=%llu fake_overruns=%llu final_debt_cc=%llu dummy_queue_highwater_input_bytes=%llu dummy_overflows=%llu actual_submitted_pcm=%llu\n",(unsigned long long)lag,(unsigned long long)h.overruns,(unsigned long long)h.debt,(unsigned long long)app.queue_highwater,(unsigned long long)app.queue_overflows,(unsigned long long)app.submitted);
    twx_app fake={0};fake.ops=twx_app_defaults();fake.audio=(SDL_AudioStream *)&fake;
    fake.ops.queued_audio=fake_queued;fake.ops.put_audio=fake_put;fake.ops.clear_audio=fake_clear;fake.ops.resume_audio=fake_ok;
    fake.ops.pause_audio=fake_ok;fake.ops.destroy_audio=fake_destroy;fake.audio_epoch=h.audio_epoch;
    fake_bytes=19196;h.audio_pcm_count=1;h.audio_float[0]=0.0f;
    if(!twx_app_audio(&fake,&h,true)||fake_bytes!=19200)return fail("QUEUE_MISMATCH","fake cap exact");
    h.audio_pcm_count=1;
    if(!twx_app_audio(&fake,&h,true)||fake_bytes!=4||fake.queue_overflows!=1||fake.submitted!=2)
        return fail("QUEUE_MISMATCH","fake overflow drops stale queue only");
    printf("PERF_FAKE_QUEUE: highwater_input_bytes=%llu overflows=%llu submitted_pcm=%llu\n",(unsigned long long)fake.queue_highwater,(unsigned long long)fake.queue_overflows,(unsigned long long)fake.submitted);
    return 0;
}
int main(int argc,char **argv)
{
    if(argc!=3&&argc!=4)return fail("HARNESS_FAILURE","image --short/--measure [control]");
    bool short_run=!strcmp(argv[2],"--short");
    if(!short_run&&strcmp(argv[2],"--measure"))return fail("HARNESS_FAILURE","unknown mode");
    if(argc==4) {
        control=argv[3];
        if(!selected("wrong-board")&&!selected("wrong-score")&&!selected("wrong-rng")&&!selected("no-progress")&&!selected("wrong-pixel")&&!selected("wrong-audio"))return fail("HARNESS_FAILURE","unknown control");
    }
    if(!twx_app_open(&app,true,"dummy","dummy",NULL))return fail("HARNESS_FAILURE","verified dummy hidden/software app");
    int bad=mode(argv[1],control?AV:0,short_run);
    if(!bad&&!control)bad=mode(argv[1],AV,short_run);
    if(!bad)bad=host_observations();
    if(!twx_app_close(&app)||SDL_WasInit(0))bad=fail("HARNESS_FAILURE","SDL teardown");
    struct rusage usage;
    if(!bad && getrusage(RUSAGE_SELF,&usage)==0) {
#if defined(__APPLE__)
        printf("PERF_PROCESS_RSS: highwater_bytes=%ld includes=runtime-SDL-harness\n",usage.ru_maxrss);
#else
        printf("PERF_PROCESS_RSS: highwater_bytes=%llu includes=runtime-SDL-harness\n",(unsigned long long)usage.ru_maxrss*1024);
#endif
    }
    if(!bad&&short_run)puts("PERF_SHORT_PASS: source replay neutral workload dummy hidden software cleanup");
    return bad?1:0;
}
