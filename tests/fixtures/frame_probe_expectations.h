#ifndef TWX_FRAME_PROBE_EXPECTATIONS_H
#define TWX_FRAME_PROBE_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Independent source/model-derived picture expectations for the authored
 * "frame-probe" guest. The single row below is derived from the guest's own
 * written registers and the fixed integer palette pinned by the presentation
 * lane (hosts/sdl3/presentation.c twx_palette). It is not a captured image: no
 * emulator or SDL readback output contributed to this table. A later
 * disagreement is resolved from the authored bytes, the frozen TIA playfield
 * model and the fixed palette, never from a screenshot.
 *
 * The guest writes COLUPF $3E, COLUBK $00, CTRLPF $00 (repeat, no reflect),
 * PF0 $10, PF1 $00 and PF2 $00, then runs a stable 262-line frame
 * (3 VSYNC + 38 VBLANK + 192 visible + 29 overscan). The 160x192 software crop
 * takes the 192 visible rows and picture clocks 68..227. Every visible row is
 * identical because the visible loop writes only STA WSYNC.
 *
 * Playfield layout: PF0 bit 4 is the leftmost playfield bit and spans four
 * pixels; PF1 and PF2 each contribute eight bits, four pixels per bit. With
 * PF0 $10, PF1 $00 and PF2 $00 the first half (x 0..79) is four playfield
 * pixels then background, and CTRLPF bit 0 = 0 repeats the same block in the
 * right half (x 80..83 playfield, x 84..159 background).
 *
 * Palette codes stored here are raw seven-bit TIA colors, not ARGB: COLUPF $3E
 * has an unused bit 0, so its raw code is $1F; COLUBK $00 has raw code $00. The
 * consumer resolves each code through twx_palette, so the picture is derived
 * independently of any captured pixel. */

#define TWX_FRAME_PROBE_CROP_WIDTH 160u
#define TWX_FRAME_PROBE_CROP_HEIGHT 192u
#define TWX_FRAME_PROBE_ROWS 192u

#define TWX_FRAME_PROBE_COLUPF_RAW 0x1fu  /* COLUPF $3E: bit 0 unused */
#define TWX_FRAME_PROBE_COLUBK_RAW 0x00u

/* Named run boundaries. Each run is inclusive on both ends. */
#define TWX_FRAME_PROBE_PF0_X0 0u
#define TWX_FRAME_PROBE_PF0_X1 3u
#define TWX_FRAME_PROBE_BK_LEFT_X0 4u
#define TWX_FRAME_PROBE_BK_LEFT_X1 79u
#define TWX_FRAME_PROBE_PF0_RIGHT_X0 80u
#define TWX_FRAME_PROBE_PF0_RIGHT_X1 83u
#define TWX_FRAME_PROBE_BK_RIGHT_X0 84u
#define TWX_FRAME_PROBE_BK_RIGHT_X1 159u

typedef struct twx_frame_probe_video_run {
    uint16_t first_x;  /* inclusive source column */
    uint16_t last_x;   /* inclusive source column */
    uint8_t color_code; /* raw seven-bit TIA color, resolved by twx_palette */
} twx_frame_probe_video_run;

#if defined(__GNUC__)
#define TWX_FRAME_PROBE_MAYBE_UNUSED __attribute__((unused))
#else
#define TWX_FRAME_PROBE_MAYBE_UNUSED
#endif

/* Every one of the 192 crop rows is this same four-run row. */
static const twx_frame_probe_video_run
    twx_frame_probe_video_row[] TWX_FRAME_PROBE_MAYBE_UNUSED = {
    {TWX_FRAME_PROBE_PF0_X0, TWX_FRAME_PROBE_PF0_X1,
     TWX_FRAME_PROBE_COLUPF_RAW},
    {TWX_FRAME_PROBE_BK_LEFT_X0, TWX_FRAME_PROBE_BK_LEFT_X1,
     TWX_FRAME_PROBE_COLUBK_RAW},
    {TWX_FRAME_PROBE_PF0_RIGHT_X0, TWX_FRAME_PROBE_PF0_RIGHT_X1,
     TWX_FRAME_PROBE_COLUPF_RAW},
    {TWX_FRAME_PROBE_BK_RIGHT_X0, TWX_FRAME_PROBE_BK_RIGHT_X1,
     TWX_FRAME_PROBE_COLUBK_RAW}
};

/* Contiguity is proven with named boundary macros, not array-element access, so
 * every assertion is a valid C17 integer constant expression. Each run starts
 * where the previous ends, and the last ends at the crop width. */
_Static_assert(TWX_FRAME_PROBE_CROP_WIDTH == 160u,
               "the selected crop is the 160-clock visible extent");
_Static_assert(TWX_FRAME_PROBE_CROP_HEIGHT == 192u,
               "the selected crop is the 192-line visible extent");
_Static_assert(TWX_FRAME_PROBE_PF0_X0 == 0u,
               "the first run starts at column zero");
_Static_assert(TWX_FRAME_PROBE_PF0_X1 + 1u == TWX_FRAME_PROBE_BK_LEFT_X0,
               "the left playfield run ends where the background run starts");
_Static_assert(TWX_FRAME_PROBE_BK_LEFT_X1 + 1u ==
                   TWX_FRAME_PROBE_PF0_RIGHT_X0,
               "the left background run ends where the right playfield starts");
_Static_assert(TWX_FRAME_PROBE_PF0_RIGHT_X1 + 1u ==
                   TWX_FRAME_PROBE_BK_RIGHT_X0,
               "the right playfield run ends where the right background starts");
_Static_assert(TWX_FRAME_PROBE_BK_RIGHT_X1 + 1u == TWX_FRAME_PROBE_CROP_WIDTH,
               "the last run ends at the crop width");
_Static_assert(sizeof(twx_frame_probe_video_row) /
                       sizeof(twx_frame_probe_video_row[0]) == 4u,
               "the row is two playfield runs and two background runs");

#endif
