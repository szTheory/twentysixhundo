#include "app.h"
#include "host.h"

#ifndef TWX_HOST_TEST
#error "the paced lane requires the TWX_HOST_TEST event-clock seam"
#endif

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>

#define CHECK(x,m) do { if(!(x)) { fprintf(stderr,"PACED_LANE_MISMATCH: %s\n",(m)); return 1; } } while(0)

enum { PACED_FRAMES = 600, PACED_RUNS = 3 };

/* The measured interval runs from frame 1 to frame PACED_FRAMES, i.e.
 * PACED_FRAMES-1 frame boundaries. Derive the fps bounds from the frame count
 * so a change to PACED_FRAMES cannot silently leave the gate at 599 intervals. */
#define PACED_INTERVALS ((uint64_t)PACED_FRAMES - 1u)
_Static_assert(PACED_FRAMES > 1, "PACED_FRAMES must exceed one measured interval");
#define PACED_MAX_TURNS UINT64_C(2000000)
#define PACED_MAX_SAMPLES 262144u

typedef struct paced_sample {
    uint64_t ns;
    uint64_t frames;
    uint64_t guest_cc;
    uint64_t submitted;
    bool valid;
} paced_sample;

typedef struct paced_metrics {
    uint64_t frames_delta;
    uint64_t elapsed_ns;
    uint64_t cc_delta;
    uint64_t pcm_delta;
    uint64_t overruns;
    uint64_t underflows;
    uint64_t wakeups;
    uint64_t input_p99_ns;
} paced_metrics;

typedef struct paced_gate {
    bool fps;
    bool cc;
    bool pcm;
    bool overruns;
    bool underflows;
    bool wakeups;
    bool input;
} paced_gate;

typedef struct paced_run {
    twx_host host;
    twx_app app;
    bool host_open;
    bool app_attempted;
    uint64_t turns;
    paced_sample start;
    paced_sample end;
    twx_status (*real_advance)(twx_machine *, const twx_input *, uint64_t,
        twx_output_buffers *, twx_advance_result *);
    uint64_t last_events_ns;
    bool events_pending;
    bool sample_overflow;
    size_t sample_count;
} paced_run;

/* Advance-seam input-to-consume samples. A fixed cap keeps the measurement
 * bounded; filling it is a harness failure, never a silent truncation. */
static uint64_t paced_samples[PACED_MAX_SAMPLES];
static paced_run *active_run;

/* The starved-clock control scales only the injected host clock. The base is
 * captured after each rebase so the first control turn is never earlier than
 * the rebased host.now_ns; the gate still measures with measure_ns. */
static unsigned paced_starve_divisor = 1;
static uint64_t paced_starve_base;

/* The gate always reads this independent monotonic clock. The host deadline
 * and event timestamps both come from the injected now_ns op, which a control
 * may scale; measure_ns stays unscaled so the gate measures real elapsed time. */
static uint64_t measure_ns(void)
{
    return SDL_GetTicksNS();
}

static uint64_t now_ns_op(void *context)
{
    (void)context;
    uint64_t real = SDL_GetTicksNS();
    if(paced_starve_divisor == 1) return real;
    if(real <= paced_starve_base) return paced_starve_base;
    return paced_starve_base + (real - paced_starve_base) / paced_starve_divisor;
}

static uint64_t frequency_op(void *context)
{
    (void)context;
    return SDL_GetPerformanceFrequency();
}

/* Zero-argument adapter for the event-clock seam. */
static uint64_t paced_now(void)
{
    return now_ns_op(NULL);
}

static bool events_op(void *context, twx_host *host)
{
    paced_run *run = context;
    run->last_events_ns = measure_ns();
    run->events_pending = true;
    return twx_sdl_events(host, &run->app, NULL);
}

static bool audio_op(void *context, twx_host *host, bool submit)
{
    paced_run *run = context;
    return twx_app_audio(&run->app, host, submit);
}

static void sleep_ns_op(void *context, uint64_t nanoseconds)
{
    (void)context;
    SDL_DelayNS(nanoseconds);
}

static twx_status timed_advance(twx_machine *machine, const twx_input *input,
    uint64_t budget, twx_output_buffers *outputs, twx_advance_result *result)
{
    paced_run *run = active_run;
    if(run->events_pending) {
        run->events_pending = false;
        uint64_t now = measure_ns();
        uint64_t latency = now >= run->last_events_ns ? now - run->last_events_ns : 0;
        if(run->sample_count >= PACED_MAX_SAMPLES) run->sample_overflow = true;
        else paced_samples[run->sample_count++] = latency;
    }
    return run->real_advance(machine, input, budget, outputs, result);
}

static int compare_u64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

/* Nearest-rank percentile using the repo's existing formula. */
static uint64_t nearest_rank(uint64_t *values, size_t count, unsigned percentile)
{
    qsort(values, count, sizeof values[0], compare_u64);
    size_t index = (count * percentile + 99u) / 100u - 1u;
    return values[index];
}

static void record_sample(paced_sample *sample, const paced_run *run)
{
    *sample = (paced_sample){
        measure_ns(), run->host.presentation.frames,
        run->host.guest_cc, run->app.submitted, true
    };
}

static int drive(paced_run *run)
{
    const twx_turn_ops operations = {
        now_ns_op, frequency_op, events_op, audio_op, sleep_ns_op, run
    };
    twx_host_rebase(&run->host, measure_ns());
    paced_starve_base = measure_ns();
    while(run->host.presentation.frames < (uint64_t)PACED_FRAMES) {
        if(++run->turns > PACED_MAX_TURNS) return 1;
        if(!twx_host_turn(&run->host, &operations)) return 1;
        if(run->host.stopped) return 1;
        if(!run->start.valid && run->host.presentation.frames >= 1)
            record_sample(&run->start, run);
        if(run->host.presentation.frames >= (uint64_t)PACED_FRAMES)
            record_sample(&run->end, run);
    }
    return 0;
}

static int compute_metrics(const paced_run *run, paced_metrics *metrics)
{
    CHECK(run->start.valid && run->end.valid, "missing start or end sample");
    CHECK(run->end.frames - run->start.frames == PACED_INTERVALS,
          "frame interval does not match PACED_FRAMES-1");
    CHECK(run->end.ns > run->start.ns, "non-positive elapsed interval");
    CHECK(run->end.guest_cc > run->start.guest_cc, "non-positive color-clock delta");
    CHECK(run->end.submitted > run->start.submitted, "non-positive PCM delta");
    CHECK(!run->sample_overflow, "advance-seam sample buffer overflow");
    CHECK(run->sample_count > 0, "no advance-seam latency samples");
    metrics->frames_delta = run->end.frames - run->start.frames;
    metrics->elapsed_ns = run->end.ns - run->start.ns;
    metrics->cc_delta = run->end.guest_cc - run->start.guest_cc;
    metrics->pcm_delta = run->end.submitted - run->start.submitted;
    metrics->overruns = run->host.overruns;
    metrics->underflows = run->host.underflows;
    metrics->wakeups = run->host.wakeups;
    metrics->input_p99_ns = nearest_rank(paced_samples, run->sample_count, 99);
    return 0;
}

/* Exact integer cross-multiplied bounds. No boundary compares a float. */
static paced_gate evaluate_gate(const paced_metrics *m)
{
    paced_gate gate = {false, false, false, false, false, false, false};
    if(m->elapsed_ns == 0 || m->cc_delta >= UINT64_C(1000000000) ||
       m->pcm_delta >= UINT64_C(1000000000)) return gate;
    gate.fps = (m->elapsed_ns * 59u <= PACED_INTERVALS * UINT64_C(1000000000)) &&
               (m->elapsed_ns * 121u >=
                UINT64_C(2) * PACED_INTERVALS * UINT64_C(1000000000));
    gate.cc = (m->cc_delta * UINT64_C(1000000000) >= UINT64_C(3520000) * m->elapsed_ns) &&
              (m->cc_delta * UINT64_C(1000000000) <= UINT64_C(3610000) * m->elapsed_ns);
    gate.pcm = (m->pcm_delta * UINT64_C(1000000000) >= UINT64_C(47520) * m->elapsed_ns) &&
               (m->pcm_delta * UINT64_C(1000000000) <= UINT64_C(48480) * m->elapsed_ns);
    gate.overruns = m->overruns <= 1;
    gate.underflows = m->underflows == 0;
    gate.wakeups = m->wakeups > 0;
    gate.input = m->input_p99_ns <= UINT64_C(8000000);
    return gate;
}

static bool gate_passes(const paced_gate *gate)
{
    return gate->fps && gate->cc && gate->pcm && gate->overruns &&
        gate->underflows && gate->wakeups && gate->input;
}

static double rate_per_second(uint64_t delta, uint64_t elapsed_ns)
{
    return (double)delta * 1e9 / (double)elapsed_ns;
}

static void add_failure(char *out, size_t capacity, const char *name)
{
    if(out[0]) {
        size_t used = strlen(out);
        snprintf(out + used, capacity - used, ",%s", name);
    } else {
        snprintf(out, capacity, "%s", name);
    }
}

static void failing_bounds(const paced_gate *gate, char *out, size_t capacity)
{
    out[0] = '\0';
    if(!gate->fps) add_failure(out, capacity, "fps");
    if(!gate->cc) add_failure(out, capacity, "cc_per_s");
    if(!gate->pcm) add_failure(out, capacity, "pcm_per_s");
    if(!gate->overruns) add_failure(out, capacity, "overruns");
    if(!gate->underflows) add_failure(out, capacity, "underflows");
    if(!gate->wakeups) add_failure(out, capacity, "wakeups");
    if(!gate->input) add_failure(out, capacity, "input_p99");
}

static int close_run(paced_run *run)
{
    int result = 0;
    active_run = NULL;
    if(run->app_attempted) {
        if(run->app.audio && !twx_app_audio_stop(&run->app, &run->host)) result = 1;
        if(!twx_app_close(&run->app)) result = 1;
        run->app_attempted = false;
    }
    if(run->host_open) {
        twx_host_close(&run->host);
        run->host_open = false;
    }
    if(SDL_WasInit(0) != 0) {
        SDL_Quit();
        result = 1;
    }
    return result;
}

static int run_once(paced_run *run, const twx_cli *cli, paced_metrics *metrics)
{
    memset(run, 0, sizeof *run);
    int result = 1;
    if(!twx_host_open(&run->host, cli->rom, cli->board)) {
        fprintf(stderr, "%s\n", twx_rom_message(run->host.rom_result, cli->board));
        goto done;
    }
    run->host_open = true;
    run->real_advance = run->host.advance;
    run->host.advance = timed_advance;
    active_run = run;
    if(!twx_app_open(&run->app, true, "dummy", "dummy", NULL)) {
        fprintf(stderr, "PACED_LANE_MISMATCH: dummy/software app open failed\n");
        goto done;
    }
    run->app_attempted = true;
    if(drive(run)) {
        fprintf(stderr, "PACED_LANE_MISMATCH: run did not reach 600 complete frames\n");
        goto done;
    }
    if(compute_metrics(run, metrics)) goto done;
    result = 0;
done:
    if(close_run(run)) result = 1;
    return result;
}

static void print_run(unsigned index, const paced_metrics *m)
{
    printf("PACED_RUN: run=%u frames=%" PRIu64 " intervals=%" PRIu64
           " elapsed_ns=%" PRIu64 " cc=%" PRIu64 " pcm=%" PRIu64
           " overruns=%" PRIu64 " underflows=%" PRIu64 " wakeups=%" PRIu64
           " input_p99_ns=%" PRIu64 "\n",
           index, m->frames_delta + 1, m->frames_delta, m->elapsed_ns,
           m->cc_delta, m->pcm_delta, m->overruns, m->underflows, m->wakeups,
           m->input_p99_ns);
}

static void print_host(void)
{
    printf("PACED_HOST: platform=%s logical_cpus=%d sdl=%d.%d.%d "
           "caveat=single named host; load-sensitive observation; not a threshold or other-host claim\n",
           SDL_GetPlatform(), SDL_GetNumLogicalCPUCores(),
           SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
           SDL_VERSIONNUM_MINOR(SDL_GetVersion()),
           SDL_VERSIONNUM_MICRO(SDL_GetVersion()));
}

/* Test-only bounded base-10 divisor. Any malformed or out-of-range value fails
 * with a fixed diagnostic that never echoes the value or a path. */
static bool parse_starve_divisor(unsigned *out)
{
    const char *value = getenv("TWX_PACED_STARVE");
    if(!value) { *out = 1; return true; }
    if(value[0] < '0' || value[0] > '9') return false;
    char *end = NULL;
    errno = 0;
    unsigned long parsed = strtoul(value, &end, 10);
    if(errno != 0 || end == value || *end != '\0' || parsed < 1 || parsed > 1000)
        return false;
    *out = (unsigned)parsed;
    return true;
}

static bool strip_expect_fail(int *argc, char **argv)
{
    bool expect_fail = false;
    int write = 1;
    for(int read = 1; read < *argc; ++read) {
        if(strcmp(argv[read], "--expect-fail") == 0) { expect_fail = true; continue; }
        argv[write++] = argv[read];
    }
    *argc = write;
    return expect_fail;
}

static int run_control(const twx_cli *cli, paced_run *run)
{
    paced_metrics metrics;
    if(run_once(run, cli, &metrics)) {
        fputs("HARNESS_FAILURE: starved control incomplete\n", stderr);
        return 1;
    }
    printf("PACED_STARVE_RUN: frames=%" PRIu64 " intervals=%" PRIu64
           " elapsed_ns=%" PRIu64 " cc=%" PRIu64 " pcm=%" PRIu64
           " overruns=%" PRIu64 " underflows=%" PRIu64 " wakeups=%" PRIu64
           " input_p99_ns=%" PRIu64 "\n",
           metrics.frames_delta + 1, metrics.frames_delta, metrics.elapsed_ns,
           metrics.cc_delta, metrics.pcm_delta, metrics.overruns,
           metrics.underflows, metrics.wakeups, metrics.input_p99_ns);
    paced_gate gate = evaluate_gate(&metrics);
    if(gate_passes(&gate)) {
        fputs("HARNESS_FAILURE: starved control passed\n", stderr);
        return 1;
    }
    if(gate.fps || gate.cc || gate.pcm) {
        fputs("HARNESS_FAILURE: starved control did not fail all three rate bounds\n",
              stderr);
        return 1;
    }
    char failing[64];
    failing_bounds(&gate, failing, sizeof failing);
    printf("SDL3_PACED_STARVE_PASS: frames=%" PRIu64 " elapsed_ns=%" PRIu64
           " fps=%.2f cc_per_s=%.0f pcm_per_s=%.0f overruns=%" PRIu64
           " input_p99_ns=%" PRIu64 " failing=%s\n",
           metrics.frames_delta + 1, metrics.elapsed_ns,
           rate_per_second(metrics.frames_delta, metrics.elapsed_ns),
           rate_per_second(metrics.cc_delta, metrics.elapsed_ns),
           rate_per_second(metrics.pcm_delta, metrics.elapsed_ns),
           metrics.overruns, metrics.input_p99_ns, failing);
    return 0;
}

int main(int argc, char **argv)
{
    bool expect_fail = strip_expect_fail(&argc, argv);
    unsigned divisor = 1;
    if(!parse_starve_divisor(&divisor)) {
        fputs("HARNESS_FAILURE: invalid TWX_PACED_STARVE\n", stderr);
        return 2;
    }
    paced_starve_divisor = divisor;
    /* Event handling must read the same injected clock as the host deadline.
     * Otherwise a rebasing event (P, F5, F7, focus loss) sets h->now_ns to the
     * real time while the next clock sample is scaled below it, and the host
     * stops on clock reversal (or the control stalls on focus loss). */
    twx_sdl_test_now = paced_now;
    twx_cli cli;
    if(!twx_cli_parse(argc, argv, &cli, stderr)) return 2;
    if(cli.help) return 2;

    paced_run run;
    if(expect_fail) {
        if(divisor < 2) {
            fputs("HARNESS_FAILURE: starved control requires TWX_PACED_STARVE >= 2\n", stderr);
            return 1;
        }
        return run_control(&cli, &run);
    }
    if(divisor != 1) {
        fputs("HARNESS_FAILURE: TWX_PACED_STARVE is test-only and requires --expect-fail\n",
              stderr);
        return 1;
    }

    paced_metrics metrics[PACED_RUNS];
    for(unsigned i = 0; i < PACED_RUNS; ++i) {
        if(run_once(&run, &cli, &metrics[i])) return 1;
        print_run(i + 1, &metrics[i]);
    }
    /* Evaluate the whole gate on every run and choose the fastest run that
     * passes all five bounds. Selecting by elapsed alone would let a transient
     * spike fail the lane even when another run passed every bound, and would
     * never bound overruns/input on the unexamined runs. */
    paced_gate gates[PACED_RUNS];
    size_t chosen = SIZE_MAX;
    for(size_t i = 0; i < PACED_RUNS; ++i) {
        gates[i] = evaluate_gate(&metrics[i]);
        if(gate_passes(&gates[i]) &&
           (chosen == SIZE_MAX || metrics[i].elapsed_ns < metrics[chosen].elapsed_ns))
            chosen = i;
    }
    print_host();
    if(chosen != SIZE_MAX) {
        const paced_metrics *c = &metrics[chosen];
        printf("SDL3_PACED_PASS: chosen_run=%zu fps=%.2f fps_bounds=59.0-60.5 "
               "cc_per_s=%.0f cc_bounds=3520000-3610000 "
               "pcm_per_s=%.0f pcm_bounds=47520-48480 overruns=%" PRIu64
               " max_overruns=1 underflows=%" PRIu64 " max_underflows=0"
               " wakeups=%" PRIu64 " min_wakeups=1"
               " input_p99_ns=%" PRIu64 " max_input_p99_ns=8000000\n",
               chosen + 1, rate_per_second(c->frames_delta, c->elapsed_ns),
               rate_per_second(c->cc_delta, c->elapsed_ns),
               rate_per_second(c->pcm_delta, c->elapsed_ns),
               c->overruns, c->underflows, c->wakeups, c->input_p99_ns);
        return 0;
    }
    /* No run passed. Report the fastest run's failing bounds as the
     * representative diagnostic; every run's metrics were already printed. */
    size_t fastest = 0;
    for(size_t i = 1; i < PACED_RUNS; ++i)
        if(metrics[i].elapsed_ns < metrics[fastest].elapsed_ns) fastest = i;
    char failing[64];
    failing_bounds(&gates[fastest], failing, sizeof failing);
    printf("PACED_GATE_FAIL: chosen_run=%zu failing=%s\n", fastest + 1, failing);
    return 1;
}
