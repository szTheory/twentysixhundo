/* PAL rendered-alignment lane (Phase 60, PAL-HOST-01).
 *
 * Closes the Phase 58 deferred rendered-alignment obligation on a real signal:
 * the admitted PAL diagnostic is warmed past its short-VSYNC section, a fresh
 * presentation is fed the real raw stream, and the published window is compared
 * cell for cell against a lockstep reference built from that same recorded
 * stream by source-line counting. A second case proves a 262-line NTSC-authored
 * frame-probe on a PAL machine leaves its undrawn tail rows blank.
 *
 * The admitted diagnostic cannot publish from reset: its first eight frames use
 * 1- and 2-line VSYNC pulses (measured; see 60-RESEARCH.md Pitfall 1) while the
 * presentation only qualifies a boundary after three consecutive VSYNC-high h=0
 * samples, so a from-reset presentation refuses at the 80,257-clock no-sync
 * bound during frame 2. That refusal is the bound working as designed. This
 * lane warms the machine 2,400 lines and never re-admits or edits the fixture.
 *
 * Line convention. The presentation anchors on the line on which VSYNC *falls*,
 * i.e. the last line whose h=0 sample still carries VSYNC. A h=0 scan for a run
 * of three VSYNC-high lines followed by a low line therefore finds the rise line
 * one earlier than the first fully-high h=0 line. S is the rise line and F the
 * fall line, so F - S is the number of VSYNC-high lines (3) and window row 0 is
 * source line F + crop_top, measured against the same recorded stream. The
 * fall-relative origin TWX_PAL_CROP_TOP (45) then puts the first drawn line at
 * 48 and the last window row at 275.
 *
 * The published content is not y & 0x7f: the diagnostic holds each colour code
 * for two consecutive rows and the code sequence wraps at 64, so the reference
 * is the recorded raw stream, never a guessed pattern. */

#include "presentation.h"
#include <twentysixhundo/twentysixhundo.h>
#include "diagnostic_recipe_internal.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_CLOCKS 228u
/* Warm past the short-VSYNC section: frames 0-7 use 1- and 2-line VSYNC and the
 * first three-line-VSYNC boundary is measured at absolute line 2,400. */
#define WARM_LINES 2400u
/* Bounded feed after warm-up: a PAL frame is at most 342 lines and the first
 * qualified boundary lands well inside this cap. */
#define MAX_CHUNKS 1200u
#define PLANE_PIXELS (TWX_HOST_WIDTH * TWX_PRESENTATION_MAX_HEIGHT)
#define FIRST_DRAWN_LINE 48u
#define LAST_WINDOW_ROW 275u
#define FRAME_262_PICTURE_ROWS 217u
#define BLANK_RGB 0xff000000u

#define MISMATCH(...) do { \
    fprintf(stderr, "PAL_REGION_ALIGNMENT_MISMATCH: " __VA_ARGS__); \
    fputc('\n', stderr); \
    return 1; \
} while (0)

#define HARNESS_FAILURE(...) do { \
    fprintf(stderr, "HARNESS_FAILURE: " __VA_ARGS__); \
    fputc('\n', stderr); \
    return 1; \
} while (0)

/* Every fed clock of the recorded window, indexed by [line * 228 + h]. The
 * absolute source line of entry (line, h) is warm + line, h clocks in; the warm
 * count is a whole number of lines, so relative and absolute line counting
 * differ only by the constant offset. */
static twx_av_sample g_record[MAX_CHUNKS * LINE_CLOCKS];
/* The expected native-index plane: picture rows from the recorded stream and a
 * blank tail where the frame does not draw. */
static uint8_t g_expected[PLANE_PIXELS];

static int line_has_sync(unsigned line)
{
    return (g_record[(unsigned long)line * LINE_CLOCKS].video_flags &
            TWX_VIDEO_VSYNC) != 0;
}

/* Read exactly TWX_FIXTURE_ROM_SIZE bytes. A short read, an oversized file or a
 * missing file is refused; the caller reports HARNESS_FAILURE. */
static int read_bounded_image(const char *path, uint8_t *out)
{
    FILE *file;
    size_t got;
    int extra;

    if (path == NULL || path[0] == '\0') return 0;
    file = fopen(path, "rb");
    if (file == NULL) return 0;
    got = fread(out, 1, TWX_FIXTURE_ROM_SIZE, file);
    extra = fgetc(file);
    if (ferror(file)) { fclose(file); return 0; }
    fclose(file);
    return got == TWX_FIXTURE_ROM_SIZE && extra == EOF;
}

/* Advance one 228-clock line with video capture into `samples`. Returns false on
 * any core refusal or short/faulted advance. */
static int advance_line(twx_machine *machine, twx_av_sample *samples)
{
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input;

    memset(&input, 0, sizeof input);
    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = LINE_CLOCKS;
    output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
    if (twx_machine_advance(machine, &input, LINE_CLOCKS, &output, &result) !=
        TWX_OK) {
        return 0;
    }
    return result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result.samples_written == LINE_CLOCKS;
}

/* Warm the machine past the short-VSYNC section, discarding the samples. */
static int warm_machine(twx_machine *machine)
{
    twx_av_sample samples[LINE_CLOCKS];

    for (unsigned i = 0; i < WARM_LINES; ++i)
        if (!advance_line(machine, samples)) return 0;
    return 1;
}

/* Feed the presentation line by line until it publishes one frame, recording
 * every fed clock. Returns 1 on publication, 0 on the cap, -1 on refusal. */
static int feed_until_frame(twx_machine *machine, twx_presentation *p,
                            unsigned *lines_out)
{
    twx_av_sample samples[LINE_CLOCKS];
    unsigned lines = 0;

    while (lines < MAX_CHUNKS) {
        if (!advance_line(machine, samples)) { *lines_out = lines; return -1; }
        memcpy(&g_record[(unsigned long)lines * LINE_CLOCKS], samples,
               LINE_CLOCKS * sizeof(twx_av_sample));
        if (!twx_presentation_consume(p, samples, LINE_CLOCKS)) {
            *lines_out = lines;
            return -1;
        }
        ++lines;
        if (p->frames) { *lines_out = lines; return 1; }
    }
    *lines_out = lines;
    return 0;
}

/* Find the first qualified VSYNC fall: a run of at least three VSYNC-high h=0
 * lines followed by a low line. S is the rise line (one before the first fully
 * high line) and F the fall line (the last high line), so F - S counts the
 * VSYNC-high lines. */
static int find_fall(unsigned lines, unsigned *s_out, unsigned *f_out)
{
    for (unsigned first = 1; first + 3 < lines; ++first) {
        unsigned last;
        if (!line_has_sync(first)) continue;
        last = first;
        while (last + 1 < lines && line_has_sync(last + 1)) ++last;
        if (last + 1 >= lines) return 0; /* no low line inside the window */
        if (last - first + 1 < 3) continue;
        *s_out = first - 1;
        *f_out = last;
        return 1;
    }
    return 0;
}

/* Build the expected native-index plane from the recorded stream: window row y,
 * picture column x is the recorded colour code at source line F + crop_top + y,
 * horizontal clock hblank + x. Rows at or past `rows` stay blank (0). */
static void build_expected(unsigned fall, unsigned rows,
                           const twx_presentation_row *row)
{
    memset(g_expected, 0, PLANE_PIXELS);
    for (unsigned y = 0; y < rows; ++y) {
        unsigned long line = (unsigned long)fall + row->crop_top + y;
        for (unsigned x = 0; x < row->crop_width; ++x) {
            g_expected[(unsigned long)y * row->crop_width + x] =
                g_record[line * LINE_CLOCKS + row->hblank_clocks + x].color_code;
        }
    }
}

static int codes_match(const twx_presentation *p,
                       const twx_presentation_row *row,
                       unsigned first, unsigned last)
{
    for (unsigned y = first; y < last; ++y)
        for (unsigned x = 0; x < row->crop_width; ++x) {
            unsigned long at = (unsigned long)y * row->crop_width + x;
            if (p->codes[at] != g_expected[at]) return 0;
        }
    return 1;
}

static int blank_tail_ok(const twx_presentation *p,
                         const twx_presentation_row *row, unsigned first)
{
    for (unsigned y = first; y < row->crop_height; ++y)
        for (unsigned x = 0; x < row->crop_width; ++x) {
            unsigned long at = (unsigned long)y * row->crop_width + x;
            if (p->codes[at] != g_expected[at]) return 0;
            if (p->pixels[at] != BLANK_RGB) return 0;
        }
    return 1;
}

/* Shared alignment invariants: F - S is the documented 3-line fall, the window
 * opens on source line 48 and closes on 275. */
static int check_alignment(unsigned s, unsigned f,
                           const twx_presentation_row *row)
{
    if (f - s != 3u)
        MISMATCH("measured fall line is %u, expected 3", f - s);
    if (f - s + row->crop_top != FIRST_DRAWN_LINE)
        MISMATCH("window row 0 is source line %u, expected %u",
                 f - s + row->crop_top, FIRST_DRAWN_LINE);
    if (f - s + row->crop_top + row->crop_height - 1u != LAST_WINDOW_ROW)
        MISMATCH("last window row is source line %u, expected %u",
                 f - s + row->crop_top + row->crop_height - 1u,
                 LAST_WINDOW_ROW);
    return 0;
}

/* Case 1: warm-machine rendered alignment on the admitted diagnostic. */
static int run_pal_diagnostic(const char *path)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_machine *machine = NULL;
    twx_presentation p;
    const twx_presentation_row *row;
    unsigned lines = 0, s = 0, f = 0;
    int rc;

    if (!read_bounded_image(path, image))
        HARNESS_FAILURE("cannot read exactly %u bytes from the admitted image",
                        TWX_FIXTURE_ROM_SIZE);
    if (twx_machine_create(TWX_PROFILE_PAL_COLOR, &machine) != TWX_OK)
        HARNESS_FAILURE("PAL machine create failed");
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof image) != TWX_OK) {
        twx_machine_destroy(machine);
        HARNESS_FAILURE("PAL machine refused the 4 KiB image");
    }
    if (!warm_machine(machine)) {
        twx_machine_destroy(machine);
        HARNESS_FAILURE("machine advance failed during the 2,400-line warm-up");
    }
    memset(&p, 0, sizeof p);
    twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
    rc = feed_until_frame(machine, &p, &lines);
    twx_machine_destroy(machine);
    if (rc < 0)
        MISMATCH("fresh presentation refused the warmed stream (no-sync bound)");
    if (rc == 0)
        MISMATCH("no frame published within %u lines", MAX_CHUNKS);
    if (!find_fall(lines, &s, &f))
        MISMATCH("no qualified VSYNC fall in the recorded stream");

    row = twx_presentation_row_for_region(TWX_PRESENTATION_PAL);
    if (check_alignment(s, f, row) != 0) return 1;
    if ((unsigned long)f + row->crop_top + row->crop_height > lines)
        MISMATCH("recorded stream is shorter than the published window");

    build_expected(f, row->crop_height, row);
    if (!codes_match(&p, row, 0, row->crop_height))
        MISMATCH("published window differs from the recorded raw stream");

    printf("PAL_REGION_ALIGNMENT_PASS fall=%u first=%u\n", f - s,
           f - s + row->crop_top);
    return 0;
}

/* Run the authored frame-probe from reset through a PAL presentation. Returns
 * 1 on publication, 0 on the cap, -1 on refusal, -2 on build/load failure,
 * -3 when no qualified fall is found. */
static int run_frame_probe(twx_presentation *p, unsigned *s_out,
                           unsigned *f_out, unsigned *lines_out)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_machine *machine = NULL;
    int rc;

    if (twx_fixture_build_frame_probe(image, sizeof image) != sizeof image)
        return -2;
    if (twx_machine_create(TWX_PROFILE_PAL_COLOR, &machine) != TWX_OK)
        return -2;
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof image) != TWX_OK) {
        twx_machine_destroy(machine);
        return -2;
    }
    memset(p, 0, sizeof *p);
    twx_presentation_select_region(p, TWX_PRESENTATION_PAL);
    rc = feed_until_frame(machine, p, lines_out);
    twx_machine_destroy(machine);
    if (rc <= 0) return rc;
    if (!find_fall(*lines_out, s_out, f_out)) return -3;
    return 1;
}

/* Case 2: a 262-line NTSC-authored frame on a PAL machine publishes from reset
 * and leaves its undrawn tail rows blank, not stale. */
static int run_262(const twx_presentation *p, unsigned s, unsigned f,
                   unsigned lines)
{
    const twx_presentation_row *row =
        twx_presentation_row_for_region(TWX_PRESENTATION_PAL);
    unsigned nonzero = 0;

    if (check_alignment(s, f, row) != 0) return 1;
    if ((unsigned long)f + row->crop_top + FRAME_262_PICTURE_ROWS > lines)
        MISMATCH("recorded stream is shorter than the 262 picture rows");

    build_expected(f, FRAME_262_PICTURE_ROWS, row);
    for (unsigned y = 0; y < row->crop_height; ++y) {
        int row_nonzero = 0;
        for (unsigned x = 0; x < row->crop_width; ++x)
            if (p->codes[(unsigned long)y * row->crop_width + x]) {
                row_nonzero = 1;
                break;
            }
        nonzero += (unsigned)row_nonzero;
    }
    if (nonzero != FRAME_262_PICTURE_ROWS)
        MISMATCH("262 frame has %u nonzero rows, expected %u", nonzero,
                 FRAME_262_PICTURE_ROWS);
    if (!codes_match(p, row, 0, FRAME_262_PICTURE_ROWS))
        MISMATCH("262 picture rows differ from the recorded raw stream");
    if (!blank_tail_ok(p, row, FRAME_262_PICTURE_ROWS))
        MISMATCH("262 tail rows 217-227 are not blank");

    printf("PAL_REGION_ALIGNMENT_262_PASS picture=%u blank=%u\n",
           FRAME_262_PICTURE_ROWS, row->crop_height - FRAME_262_PICTURE_ROWS);
    return 0;
}

static int run_positive(const char *path)
{
    twx_presentation p;
    unsigned s = 0, f = 0, lines = 0;
    int rc;

    if (run_pal_diagnostic(path) != 0) return 1;

    rc = run_frame_probe(&p, &s, &f, &lines);
    if (rc == -2) HARNESS_FAILURE("frame-probe build or load failed");
    if (rc == -3) MISMATCH("no qualified VSYNC fall in the 262 stream");
    if (rc < 0) MISMATCH("262 presentation refused the frame-probe stream");
    if (rc == 0) MISMATCH("262 frame did not publish within %u lines", MAX_CHUNKS);
    return run_262(&p, s, f, lines);
}

/* Control: the positive picture and blank-tail comparisons must reject a
 * mutated expectation, so neither can pass vacuously. */
static int run_controls(void)
{
    twx_presentation p;
    const twx_presentation_row *row;
    unsigned s = 0, f = 0, lines = 0;
    int rc;

    rc = run_frame_probe(&p, &s, &f, &lines);
    if (rc == -2) HARNESS_FAILURE("frame-probe build or load failed");
    if (rc == -3) MISMATCH("no qualified VSYNC fall in the control stream");
    if (rc < 0) MISMATCH("control presentation refused the frame-probe stream");
    if (rc == 0) MISMATCH("control frame did not publish within %u lines", MAX_CHUNKS);

    row = twx_presentation_row_for_region(TWX_PRESENTATION_PAL);
    if ((unsigned long)f + row->crop_top + FRAME_262_PICTURE_ROWS > lines)
        MISMATCH("control stream is shorter than the 262 picture rows");
    build_expected(f, FRAME_262_PICTURE_ROWS, row);

    /* Baseline: the unmutated comparisons accept the real plane. */
    if (!codes_match(&p, row, 0, FRAME_262_PICTURE_ROWS))
        MISMATCH("control baseline picture does not match");
    if (!blank_tail_ok(&p, row, FRAME_262_PICTURE_ROWS))
        MISMATCH("control baseline blank tail is not blank");

    /* Mutate one expected picture code; the picture comparison must reject. */
    g_expected[0] ^= 1u;
    if (codes_match(&p, row, 0, FRAME_262_PICTURE_ROWS))
        MISMATCH("control accepted a mutated picture code");
    g_expected[0] ^= 1u;

    /* Mutate one expected blank-tail code to nonzero; the blank-tail check must
     * reject. */
    g_expected[(unsigned long)FRAME_262_PICTURE_ROWS * row->crop_width] = 1u;
    if (blank_tail_ok(&p, row, FRAME_262_PICTURE_ROWS))
        MISMATCH("control accepted a mutated blank-tail code");

    puts("PAL_REGION_ALIGNMENT_CONTROLS_PASS");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--control") == 0 &&
        strcmp(argv[2], "all") == 0) {
        return run_controls();
    }
    if (argc != 2)
        HARNESS_FAILURE("usage: twx_pal_region_alignment <admitted-pal-image> "
                        "| --control all");
    return run_positive(argv[1]);
}
