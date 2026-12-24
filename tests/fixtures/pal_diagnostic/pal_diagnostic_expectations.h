#ifndef TWX_PAL_DIAG_EXPECTATIONS_H
#define TWX_PAL_DIAG_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Hand-derived contract for the project-authored PAL diagnostic guest.
 *
 * Every value below is derived from the authored instruction schedule and from
 * the cited public standards: the Stella Programmer's Guide line and VSYNC
 * timing, the TIA hardware notes that document 228 color clocks per line, the
 * 2k6specs vertical timing tables, and the R6532 data sheet for the interval
 * timer. No cell in this header was produced by running the emulator. A later
 * disagreement is resolved from the derivation and the cited standards, never
 * by copying machine output into this table.
 *
 * The derivation deliberately does not cite the shared presentation descriptor
 * or any profile constant. The diagnostic pins the model from the authored
 * bytes and the public documents, so it can disagree with a wrong constant
 * instead of restating it.
 *
 * The guest is assembled only after this header exists. This header was
 * committed before any guest source in the same fixture directory, and the
 * guest must satisfy it. The header is never refreshed from a run.
 *
 * Public sources:
 *   Stella Programmer's Guide (Atari, 1979): line and VSYNC timing.
 *   TIA hardware notes (Andrew Towers): 57 x 4 = 228 clocks per line.
 *   Atari 2600 specifications (Martin Korth, 2k6specs): vertical timing and the
 *     312-line PAL field.
 *   R6532 RAM-I/O-Timer data sheet (Rockwell): interval timer and write phase.
 */

/* ===========================================================================
 * 1. Frame geometry
 * ===========================================================================
 * One frame is 312 lines of 228 color clocks: 3 VSYNC lines, 45 VBLANK lines,
 * 228 visible lines and 36 overscan lines. The 312-line layout is the
 * recommended layout; real software sweeps the 284 to 342 line range, so the
 * sweep ends are authored as their own variants rather than interpolated.
 *
 * The color clock is the single root for the timing figures. It is written as
 * the measured TIA crystal designation, not as a value derived from a frame
 * rate or a broadcast line rate.
 */
#define TWX_PAL_DIAG_COLOR_CLOCK 3546894u
#define TWX_PAL_DIAG_FRAME_LINES 312u
#define TWX_PAL_DIAG_VSYNC_LINES 3u
#define TWX_PAL_DIAG_VBLANK_LINES 45u
#define TWX_PAL_DIAG_VISIBLE_LINES 228u
#define TWX_PAL_DIAG_OVERSCAN_LINES 36u
/* The 45-line VBLANK region (lines 3-47) carries the VBLANK signal high for its
 * first 44 complete lines (3-46). The guest clears VBLANK in line 47, the
 * region's last line, which is not drawn; the kernel's first drawn line is 48.
 * A later behaviour lane must count 44 VBLANK-asserted lines, not 45. */
#define TWX_PAL_DIAG_VBLANK_ASSERTED_LINES 44u
#define TWX_PAL_DIAG_LINE_CLOCKS 228u
#define TWX_PAL_DIAG_FRAME_CLOCKS 71136u
#define TWX_PAL_DIAG_HBLANK_CLOCKS 68u
#define TWX_PAL_DIAG_PICTURE_CLOCKS 160u

/* CPU clocks are the color clock divided by three. The CPU clock is named
 * separately because the RIOT interval timer is counted in CPU clocks, never
 * in color clocks. */
#define TWX_PAL_DIAG_CPU_CLOCK 1182298u

/* The kernel reads one input sample on every visible line, so the frozen
 * cadence is 228 input samples per frame. This is a per-frame sample count,
 * not a pixel-row count, and it is one sample per line by construction. The
 * guest retains the last read in INPUT_LAST and accumulates a per-frame count
 * in INPUT_COUNT, which is reset at the frame boundary and reaches 228 after
 * the 228 visible lines, so a later behaviour lane can observe the cadence
 * rather than only the last value. */
#define TWX_PAL_DIAG_INPUT_SAMPLES_PER_LINE 1u
#define TWX_PAL_DIAG_INPUT_SAMPLES_PER_FRAME 228u

/* ===========================================================================
 * 2. Line-count sweep and the no-sync bound
 * ===========================================================================
 * The four authored variants are 284, 312, 336 and 342 lines. The no-sync
 * bound admits at least 352 lines, which is above the surveyed range, so a
 * real 342-line frame is inside the bound with margin.
 */
#define TWX_PAL_DIAG_SWEEP_MIN_LINES 284u
#define TWX_PAL_DIAG_SWEEP_MAX_LINES 342u
#define TWX_PAL_DIAG_NO_SYNC_BOUND_LINES 352u
#define TWX_PAL_DIAG_NO_SYNC_BOUND_CLOCKS 80256u

/* ===========================================================================
 * 3. Audio sample schedule
 * ===========================================================================
 * The resampler step is 528000 output samples per unit and the denominator is
 * eleven times the color clock. The ratio 8000/591149 is exactly 48000 Hz
 * under that clock, because the ratio denominator times six is the clock.
 * Per-frame output samples use the ceiling, because a stop-silence literal
 * must cover the widest frame rather than truncate it. The per-call scratch
 * count is the same ceiling at the 65536-clock advance cap.
 */
#define TWX_PAL_DIAG_AUDIO_STEP 528000u
#define TWX_PAL_DIAG_AUDIO_DENOMINATOR 39015834u
#define TWX_PAL_DIAG_AUDIO_RATIO_NUMERATOR 8000u
#define TWX_PAL_DIAG_AUDIO_RATIO_DENOMINATOR 591149u
#define TWX_PAL_DIAG_FRAME_SAMPLES 963u
#define TWX_PAL_DIAG_CALL_SCRATCH_CLOCKS 65536u
#define TWX_PAL_DIAG_CALL_SCRATCH_SAMPLES 887u

/* ===========================================================================
 * 4. RIOT interval timer schedule
 * ===========================================================================
 * The 312-line frame is 71136 color clocks, which is 23712 CPU clocks. Under
 * the divide-by-64 prescale that is 370 whole intervals with a division
 * remainder of 32 CPU clocks (23712 - 370 * 64). The R6532 underflow rule is
 * 1 + N * P clocks after the write edge, so an ideal 370-tick divide-by-64
 * load would underflow at 23681 CPU clocks and leave 31 of the frame's 23712
 * clocks. TWX_PAL_DIAG_RIOT_TIMER_REMAINDER_CLOCKS is the division remainder
 * (32) and TWX_PAL_DIAG_RIOT_UNDERFLOW_REMAINDER_CLOCKS is the underflow
 * remainder (31); the one-clock delta is the write-edge phase, and a reader
 * must not conflate the two conventions.
 *
 * The R6532 count is an eight-bit load, so a 370-interval frame cannot be one
 * write. The guest therefore programs the schedule as two divide-by-64 loads at
 * the frame start: 255 intervals first, then 115 when the first load underflows,
 * which totals the frozen 370 intervals. The second write edge cannot occur at
 * the instant of the first underflow: the guest detects that underflow with
 * `bit TIMINT`, which it executes once per kernel line, so the second write is up
 * to one 76-clock line late, plus the few cycles between the poll and the second
 * write. The second underflow therefore lands at 23682 + d clocks with
 * 0 <= d <= 88: the bound is one kernel line (76) plus the poll-to-write latency
 * (12), and the authored schedule takes d = 55. For d > 30 that is at or past the
 * 23712-clock frame boundary, and the next frame's first `sta TIM64T` reloads the
 * timer and cancels it. This header freezes the two-load sum and the ideal arithmetic; it does not
 * assert that the chain underflows inside the frame, and the guest stores the
 * observed INTIM rather than a literal.
 *
 * Named limit: first-underflow detection granularity is one kernel line (76 CPU
 * clocks), so a second interval started from that poll can be cancelled by the
 * frame boundary. A later behaviour lane must treat the frame-boundary INTIM as
 * an observation, not as proof of a frame-spanning expiry.
 */
#define TWX_PAL_DIAG_RIOT_CPU_CLOCKS 23712u
#define TWX_PAL_DIAG_RIOT_PRESCALER 64u
#define TWX_PAL_DIAG_RIOT_TIMER_TICKS 370u
#define TWX_PAL_DIAG_RIOT_TIMER_REMAINDER_CLOCKS 32u
#define TWX_PAL_DIAG_RIOT_UNDERFLOW_CLOCKS 23681u
#define TWX_PAL_DIAG_RIOT_UNDERFLOW_REMAINDER_CLOCKS 31u
#define TWX_PAL_DIAG_RIOT_FIRST_LOAD 255u
#define TWX_PAL_DIAG_RIOT_SECOND_LOAD 115u

/* The guest's obligations for these defines are concrete. It programs the timer
 * with the divide-by-64 prescale and the two-load 370-interval schedule at the
 * frame start, which is the VSYNC boundary. It ends the 45-line VBLANK with a
 * WSYNC-count loop rather than with the timer, so the timer schedule stays
 * observable. It reads INTIM at the next frame boundary and stores it. Because
 * the first underflow is detected once per line, the chain is not proven to
 * underflow inside the frame (see the named limit above); a later behaviour lane
 * may observe a partial or cancelled second interval. This differs from the
 * f8game guest, which ends VBLANK by polling INTIM and whose #44 load covers 37
 * VBLANK lines only. */

/* ===========================================================================
 * 5. Colour coverage
 * ===========================================================================
 * Every one of the 128 TIA color codes is exercised. The guest writes one
 * entry of a 128-byte table per kernel line, so the table byte at index i is
 * i and the sweep is complete after the first 128 visible lines. The header
 * carries the same table so the verifier can prove it is complete before the
 * guest exists.
 */
#define TWX_PAL_DIAG_COLOR_CODES 128u

/* ===========================================================================
 * 6. Snapshot wire expectations
 * ===========================================================================
 * The snapshot decision is version-by-timing-domain. The NTSC profile keeps
 * writing version 6 byte-identically, the PAL profile writes version 7 at the
 * same 562-byte extent, and the profile byte carries the region identity. A
 * version-6 record carrying the PAL profile wire and a version-7 record
 * carrying an NTSC profile wire are both refused as an invalid snapshot at the
 * identity gate, before any field is read. These are round-trip and refusal
 * expectations only: the header cannot assert machine behaviour until the
 * later phases register the lanes.
 */
#define TWX_PAL_DIAG_SNAPSHOT_EXTENT 562u
#define TWX_PAL_DIAG_SNAPSHOT_VERSION_NTSC 6u
#define TWX_PAL_DIAG_SNAPSHOT_VERSION_PAL 7u
#define TWX_PAL_DIAG_SNAPSHOT_PROFILE_WIRE_PAL 2u
#define TWX_PAL_DIAG_SNAPSHOT_REFUSAL "TWX_INVALID_SNAPSHOT"
#define TWX_PAL_DIAG_REFUSAL_V6_PAL_WIRE "TWX_INVALID_SNAPSHOT"
#define TWX_PAL_DIAG_REFUSAL_V7_NTSC_WIRE "TWX_INVALID_SNAPSHOT"

/* ===========================================================================
 * 7. Authored tables
 * ===========================================================================
 * The VSYNC width table begins at one. A zero-value VSYNC write is a
 * deassert, not a sync, so a zero-length VSYNC is not a boundary and is
 * recorded as an out-of-table value rather than as an expectation. Every width
 * in this table completes exactly one boundary; colour loss on a short or odd
 * VSYNC is a separate presentation policy and has no expectation here. A
 * 262-line NTSC-authored kernel on a PAL machine is a later-phase case that
 * this header does not assert.
 *
 * The frame line count is the selected variant for the three-line VSYNC case.
 * A wider or narrower VSYNC changes the total by that width difference; the
 * VSYNC, VBLANK and kernel counts themselves stay fixed, and only the overscan
 * loop count follows the selected line-count variant.
 */
#define TWX_PAL_DIAG_VSYNC_WIDTH_COUNT 4u
static const uint8_t twx_pal_diag_vsync_widths[TWX_PAL_DIAG_VSYNC_WIDTH_COUNT] = {
    1u, 2u, 3u, 4u};

#define TWX_PAL_DIAG_VARIANT_COUNT 4u
static const uint16_t twx_pal_diag_line_counts[TWX_PAL_DIAG_VARIANT_COUNT] = {
    284u, 312u, 336u, 342u};

/* Per-frame output samples at 8000/591149, rounded up for each variant. */
static const uint16_t twx_pal_diag_frame_samples[TWX_PAL_DIAG_VARIANT_COUNT] = {
    877u, 963u, 1037u, 1056u};

#define TWX_PAL_DIAG_REGION_VSYNC 1u
#define TWX_PAL_DIAG_REGION_VBLANK 2u
#define TWX_PAL_DIAG_REGION_KERNEL 3u
#define TWX_PAL_DIAG_REGION_OVERSCAN 4u
#define TWX_PAL_DIAG_REGION_COUNT 4u
/* The four region markers in order: VSYNC, VBLANK, kernel, overscan. */
static const uint8_t twx_pal_diag_region_markers[TWX_PAL_DIAG_REGION_COUNT] = {
    1u, 2u, 3u, 4u};

/* The complete 128-code sweep: the byte at index i is i. */
static const uint8_t twx_pal_diag_color_codes[TWX_PAL_DIAG_COLOR_CODES] = {
    0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u,
    16u, 17u, 18u, 19u, 20u, 21u, 22u, 23u, 24u, 25u, 26u, 27u, 28u, 29u, 30u, 31u,
    32u, 33u, 34u, 35u, 36u, 37u, 38u, 39u, 40u, 41u, 42u, 43u, 44u, 45u, 46u, 47u,
    48u, 49u, 50u, 51u, 52u, 53u, 54u, 55u, 56u, 57u, 58u, 59u, 60u, 61u, 62u, 63u,
    64u, 65u, 66u, 67u, 68u, 69u, 70u, 71u, 72u, 73u, 74u, 75u, 76u, 77u, 78u, 79u,
    80u, 81u, 82u, 83u, 84u, 85u, 86u, 87u, 88u, 89u, 90u, 91u, 92u, 93u, 94u, 95u,
    96u, 97u, 98u, 99u, 100u, 101u, 102u, 103u, 104u, 105u, 106u, 107u, 108u, 109u, 110u, 111u,
    112u, 113u, 114u, 115u, 116u, 117u, 118u, 119u, 120u, 121u, 122u, 123u, 124u, 125u, 126u, 127u};

/* ===========================================================================
 * 8. Static assertions
 * =========================================================================== */
_Static_assert(TWX_PAL_DIAG_VSYNC_LINES + TWX_PAL_DIAG_VBLANK_LINES +
                       TWX_PAL_DIAG_VISIBLE_LINES + TWX_PAL_DIAG_OVERSCAN_LINES ==
                   TWX_PAL_DIAG_FRAME_LINES,
               "3 + 45 + 228 + 36 = 312");
_Static_assert(TWX_PAL_DIAG_VBLANK_ASSERTED_LINES + 1u ==
                   TWX_PAL_DIAG_VBLANK_LINES,
               "the 45-line VBLANK region has 44 VBLANK-asserted lines");
_Static_assert(TWX_PAL_DIAG_LINE_CLOCKS * TWX_PAL_DIAG_FRAME_LINES ==
                   TWX_PAL_DIAG_FRAME_CLOCKS,
               "228 clocks times 312 lines = 71136");
_Static_assert(TWX_PAL_DIAG_HBLANK_CLOCKS + TWX_PAL_DIAG_PICTURE_CLOCKS ==
                   TWX_PAL_DIAG_LINE_CLOCKS,
               "68 HBLANK plus 160 picture clocks = 228");
_Static_assert(TWX_PAL_DIAG_INPUT_SAMPLES_PER_LINE *
                       TWX_PAL_DIAG_VISIBLE_LINES ==
                   TWX_PAL_DIAG_INPUT_SAMPLES_PER_FRAME,
               "one input sample per visible line is 228 per frame");
_Static_assert(TWX_PAL_DIAG_SWEEP_MIN_LINES == 284u &&
                   TWX_PAL_DIAG_SWEEP_MAX_LINES == 342u,
               "the sweep ends are the surveyed 284 and 342");
_Static_assert(TWX_PAL_DIAG_SWEEP_MIN_LINES < TWX_PAL_DIAG_SWEEP_MAX_LINES,
               "the sweep minimum is below its maximum");
_Static_assert(TWX_PAL_DIAG_NO_SYNC_BOUND_LINES * TWX_PAL_DIAG_LINE_CLOCKS ==
                   TWX_PAL_DIAG_NO_SYNC_BOUND_CLOCKS,
               "228 clocks times 352 lines = 80256");
_Static_assert(TWX_PAL_DIAG_NO_SYNC_BOUND_LINES >=
                   TWX_PAL_DIAG_SWEEP_MAX_LINES,
               "the no-sync bound admits the 342-line sweep end");
_Static_assert(TWX_PAL_DIAG_AUDIO_DENOMINATOR ==
                   11u * TWX_PAL_DIAG_COLOR_CLOCK,
               "the audio denominator is eleven times the clock");
_Static_assert(TWX_PAL_DIAG_AUDIO_RATIO_DENOMINATOR * 6u ==
                   TWX_PAL_DIAG_COLOR_CLOCK,
               "the ratio denominator times six is the clock");
_Static_assert(TWX_PAL_DIAG_AUDIO_STEP ==
                   TWX_PAL_DIAG_AUDIO_RATIO_NUMERATOR * 66u,
               "the step reduces to 8000/591149 by 66");
_Static_assert(TWX_PAL_DIAG_AUDIO_DENOMINATOR ==
                   TWX_PAL_DIAG_AUDIO_RATIO_DENOMINATOR * 66u,
               "the denominator reduces to 8000/591149 by 66");
_Static_assert(TWX_PAL_DIAG_FRAME_SAMPLES ==
                   (TWX_PAL_DIAG_FRAME_CLOCKS *
                        TWX_PAL_DIAG_AUDIO_RATIO_NUMERATOR +
                    TWX_PAL_DIAG_AUDIO_RATIO_DENOMINATOR - 1u) /
                       TWX_PAL_DIAG_AUDIO_RATIO_DENOMINATOR,
               "the 312-line ceiling is 963 samples");
_Static_assert(TWX_PAL_DIAG_CALL_SCRATCH_SAMPLES ==
                   (TWX_PAL_DIAG_CALL_SCRATCH_CLOCKS *
                        TWX_PAL_DIAG_AUDIO_RATIO_NUMERATOR +
                    TWX_PAL_DIAG_AUDIO_RATIO_DENOMINATOR - 1u) /
                       TWX_PAL_DIAG_AUDIO_RATIO_DENOMINATOR,
               "the 65536-clock ceiling is 887 samples");
_Static_assert(TWX_PAL_DIAG_RIOT_CPU_CLOCKS == TWX_PAL_DIAG_FRAME_CLOCKS / 3u,
               "the frame is 23712 CPU clocks");
_Static_assert(TWX_PAL_DIAG_RIOT_TIMER_TICKS ==
                   TWX_PAL_DIAG_RIOT_CPU_CLOCKS / TWX_PAL_DIAG_RIOT_PRESCALER,
               "23712 divided by 64 is 370");
_Static_assert(TWX_PAL_DIAG_RIOT_TIMER_REMAINDER_CLOCKS ==
                   TWX_PAL_DIAG_RIOT_CPU_CLOCKS -
                       TWX_PAL_DIAG_RIOT_TIMER_TICKS *
                           TWX_PAL_DIAG_RIOT_PRESCALER,
               "the division remainder is 32 CPU clocks");
_Static_assert(TWX_PAL_DIAG_RIOT_UNDERFLOW_CLOCKS ==
                   1u + TWX_PAL_DIAG_RIOT_TIMER_TICKS *
                            TWX_PAL_DIAG_RIOT_PRESCALER,
               "1 + 370 * 64 = 23681");
_Static_assert(TWX_PAL_DIAG_RIOT_UNDERFLOW_REMAINDER_CLOCKS ==
                   TWX_PAL_DIAG_RIOT_CPU_CLOCKS -
                       TWX_PAL_DIAG_RIOT_UNDERFLOW_CLOCKS,
               "the underflow leaves 31 clocks");
_Static_assert(TWX_PAL_DIAG_RIOT_TIMER_REMAINDER_CLOCKS ==
                   TWX_PAL_DIAG_RIOT_UNDERFLOW_REMAINDER_CLOCKS + 1u,
               "the division remainder is one clock above the underflow remainder");
_Static_assert(TWX_PAL_DIAG_RIOT_FIRST_LOAD + TWX_PAL_DIAG_RIOT_SECOND_LOAD ==
                   TWX_PAL_DIAG_RIOT_TIMER_TICKS,
               "255 + 115 is the 370-interval schedule");
_Static_assert(TWX_PAL_DIAG_COLOR_CODES == 128u,
               "the TIA colour space has 128 codes");
_Static_assert(TWX_PAL_DIAG_SNAPSHOT_EXTENT == 562u,
               "the snapshot extent is 562 bytes");
_Static_assert(TWX_PAL_DIAG_SNAPSHOT_VERSION_NTSC == 6u &&
                   TWX_PAL_DIAG_SNAPSHOT_VERSION_PAL == 7u,
               "NTSC writes version 6 and PAL writes version 7");
_Static_assert(TWX_PAL_DIAG_SNAPSHOT_PROFILE_WIRE_PAL == 2u,
               "the PAL profile wire is 2");
_Static_assert(sizeof(twx_pal_diag_vsync_widths) /
                       sizeof(twx_pal_diag_vsync_widths[0]) ==
                   TWX_PAL_DIAG_VSYNC_WIDTH_COUNT,
               "the VSYNC width table length matches its count");
_Static_assert(sizeof(twx_pal_diag_line_counts) /
                       sizeof(twx_pal_diag_line_counts[0]) ==
                   TWX_PAL_DIAG_VARIANT_COUNT,
               "the line-count table length matches its count");
_Static_assert(sizeof(twx_pal_diag_frame_samples) /
                       sizeof(twx_pal_diag_frame_samples[0]) ==
                   TWX_PAL_DIAG_VARIANT_COUNT,
               "the frame-sample table length matches its count");
_Static_assert(sizeof(twx_pal_diag_region_markers) /
                       sizeof(twx_pal_diag_region_markers[0]) ==
                   TWX_PAL_DIAG_REGION_COUNT,
               "the region marker table length matches its count");
_Static_assert(sizeof(twx_pal_diag_color_codes) /
                       sizeof(twx_pal_diag_color_codes[0]) ==
                   TWX_PAL_DIAG_COLOR_CODES,
               "the colour table has exactly 128 entries");

#endif
