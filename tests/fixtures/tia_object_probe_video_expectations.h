#ifndef TWX_TIA_OBJECT_PROBE_VIDEO_EXPECTATIONS_H
#define TWX_TIA_OBJECT_PROBE_VIDEO_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Literal source/model-derived picture expectations for the authored
 * "object-probe" guest. The rows below are derived from the probe's authored
 * frame kernel (a single P0 block at x=3-10 in COLUP0 over the black
 * background) and the fixed integer palette pinned by the presentation lane
 * (hosts/sdl3/presentation.c twx_palette). They are source/model derived and
 * are never captured pixels: no emulator or SDL readback output was copied
 * into this table. A later disagreement is resolved from the frozen model and
 * the fixed palette, not from a screenshot.
 *
 * The probe publishes a stable 262-line frame (3 VSYNC + 38 VBLANK + 192
 * visible + 29 overscan). The 160x192 software crop takes the 192 visible
 * rows; every row is identical because the visible kernel re-arms P0 at x=3
 * on every line. Palette codes used: COLUBK $00 -> raw 0x00, COLUP0 $1E ->
 * raw 0x0F. twx_palette(0x00)=0xFF000000 and twx_palette(0x0F)=0xFFFFF0A0.
 * The 38-line blanking interval places the fixed crop origin on the first
 * visible row, so all 192 crop rows carry the P0 block (verified against the
 * pure presentation crop policy, not a captured screenshot).
 *
 * The anchor frame is the first frame the production presentation lane
 * publishes after the probe's first complete VSYNC pulse. */

#define TWX_OBJECT_PROBE_VIDEO_CROP_WIDTH 160u
#define TWX_OBJECT_PROBE_VIDEO_CROP_HEIGHT 192u
#define TWX_OBJECT_PROBE_VIDEO_ANCHOR_FRAME 0u
#define TWX_OBJECT_PROBE_VIDEO_ROWS 192u

#define TWX_OBJECT_PROBE_VIDEO_BACKGROUND_ARGB UINT32_C(0xff000000)
#define TWX_OBJECT_PROBE_VIDEO_PLAYER_ARGB UINT32_C(0xfffff0a0)

/* The P0 block occupies the eight visible columns x=3..10 inclusive. */
#define TWX_OBJECT_PROBE_VIDEO_BLOCK_X0 3u
#define TWX_OBJECT_PROBE_VIDEO_BLOCK_X1 10u

typedef struct twx_object_probe_video_run {
    uint16_t first_x; /* inclusive source column */
    uint16_t last_x;  /* inclusive source column */
    uint32_t argb;    /* opaque ARGB through the fixed palette */
} twx_object_probe_video_run;

#if defined(__GNUC__)
#define TWX_OBJECT_PROBE_VIDEO_MAYBE_UNUSED __attribute__((unused))
#else
#define TWX_OBJECT_PROBE_VIDEO_MAYBE_UNUSED
#endif

/* Every one of the 192 crop rows is this same three-run row. */
static const twx_object_probe_video_run
    twx_object_probe_video_row[] TWX_OBJECT_PROBE_VIDEO_MAYBE_UNUSED = {
    {0u, 2u, TWX_OBJECT_PROBE_VIDEO_BACKGROUND_ARGB},
    {TWX_OBJECT_PROBE_VIDEO_BLOCK_X0, TWX_OBJECT_PROBE_VIDEO_BLOCK_X1,
     TWX_OBJECT_PROBE_VIDEO_PLAYER_ARGB},
    {11u, 159u, TWX_OBJECT_PROBE_VIDEO_BACKGROUND_ARGB}
};

_Static_assert(TWX_OBJECT_PROBE_VIDEO_CROP_WIDTH == 160u,
               "the selected crop is the 160-clock visible extent");
_Static_assert(TWX_OBJECT_PROBE_VIDEO_CROP_HEIGHT == 192u,
               "the selected crop is the 192-line visible extent");
_Static_assert(TWX_OBJECT_PROBE_VIDEO_BLOCK_X0 <
                   TWX_OBJECT_PROBE_VIDEO_BLOCK_X1,
               "the player block must span at least one column");
_Static_assert(TWX_OBJECT_PROBE_VIDEO_BLOCK_X1 <
                   TWX_OBJECT_PROBE_VIDEO_CROP_WIDTH,
               "the player block must lie inside the crop");
_Static_assert(sizeof(twx_object_probe_video_row) /
                       sizeof(twx_object_probe_video_row[0]) == 3u,
               "the row is background, player block, background");

#endif
