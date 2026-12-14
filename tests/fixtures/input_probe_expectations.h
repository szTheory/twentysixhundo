#ifndef TWX_INPUT_PROBE_EXPECTATIONS_H
#define TWX_INPUT_PROBE_EXPECTATIONS_H

#include <stdint.h>

/* Independent source/model-derived expectations for the authored "input-probe"
 * guest. Every value below is derived from the guest's own authored bytes, the
 * documented active-low switch model (SWCHA D7-D4, INPT4 D7 with VBLANK D6
 * clear, SWCHB D1-D0) and the fixed integer palette pinned by
 * hosts/sdl3/presentation.c. No emulator output or captured screenshot
 * contributed to this table; a later disagreement is resolved from the bytes,
 * the frozen model and the palette.
 *
 * The guest packs the seven observed bits as
 *   code = ((SWCHA>>4) & 0x0F) << 3 | ((SWCHB & 0x03) << 1) | ((INPT4>>7) & 1)
 * and paints each region with code << 1 because the TIA publishes COLUBK >> 1.
 * The published seven-bit code is therefore the raw packed value. */

#define TWX_INPUT_PROBE_PACK(scha, schb, inpt4) \
    (((((uint32_t)(scha)) >> 4) & 0x0fu) << 3 | \
     ((((uint32_t)(schb)) & 0x03u) << 1) | \
     ((((uint32_t)(inpt4)) >> 7) & 0x01u))

/* The nine observation codes, one per scripted control. Released is all three
 * switches at their inactive high level; the rest set exactly one active-low
 * line (plus the combined START+SELECT pair). */
#define TWX_INPUT_PROBE_CODE_RELEASED      0x7fu
#define TWX_INPUT_PROBE_CODE_UP            0x77u
#define TWX_INPUT_PROBE_CODE_DOWN          0x6fu
#define TWX_INPUT_PROBE_CODE_LEFT          0x5fu
#define TWX_INPUT_PROBE_CODE_RIGHT         0x3fu
#define TWX_INPUT_PROBE_CODE_FIRE          0x7eu
#define TWX_INPUT_PROBE_CODE_START         0x7du
#define TWX_INPUT_PROBE_CODE_SELECT        0x7bu
#define TWX_INPUT_PROBE_CODE_START_SELECT  0x79u

/* RIOT RAM public offsets (offset 0 is CPU address $80). */
#define TWX_INPUT_PROBE_OFF_SWCHA          0u
#define TWX_INPUT_PROBE_OFF_INPT4          1u
#define TWX_INPUT_PROBE_OFF_SWCHB          2u
#define TWX_INPUT_PROBE_OFF_CODE1          3u
#define TWX_INPUT_PROBE_OFF_SENTINEL       10u
#define TWX_INPUT_PROBE_OFF_FRAME          11u
#define TWX_INPUT_PROBE_OFF_POSITION       12u
#define TWX_INPUT_PROBE_OFF_SAMPLE2        16u /* $90..$93 */

/* The frame geometry: four equal regions of the 192 published rows. */
#define TWX_INPUT_PROBE_CROP_WIDTH         160u
#define TWX_INPUT_PROBE_CROP_HEIGHT        192u
#define TWX_INPUT_PROBE_REGION_COUNT       4u
#define TWX_INPUT_PROBE_REGION_HEIGHT      48u
#define TWX_INPUT_PROBE_CENTER_REGION1     24u
#define TWX_INPUT_PROBE_CENTER_REGION2     72u
#define TWX_INPUT_PROBE_CENTER_REGION3     120u
#define TWX_INPUT_PROBE_CENTER_REGION4     168u
#define TWX_INPUT_PROBE_SAMPLE_X           80u

/* Every code is the packing formula applied to its switch bytes. */
_Static_assert(TWX_INPUT_PROBE_PACK(0xffu, 0x03u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_RELEASED,
               "released code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0xefu, 0x03u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_UP,
               "up code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0xdfu, 0x03u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_DOWN,
               "down code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0xbfu, 0x03u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_LEFT,
               "left code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0x7fu, 0x03u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_RIGHT,
               "right code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0xffu, 0x03u, 0x00u) ==
                   TWX_INPUT_PROBE_CODE_FIRE,
               "fire code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0xffu, 0x02u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_START,
               "START code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0xffu, 0x01u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_SELECT,
               "SELECT code is not the packing identity");
_Static_assert(TWX_INPUT_PROBE_PACK(0xffu, 0x00u, 0x80u) ==
                   TWX_INPUT_PROBE_CODE_START_SELECT,
               "START+SELECT code is not the packing identity");

/* The four regions tile the published frame exactly. */
_Static_assert(TWX_INPUT_PROBE_REGION_COUNT * TWX_INPUT_PROBE_REGION_HEIGHT ==
                   TWX_INPUT_PROBE_CROP_HEIGHT,
               "the four regions do not tile the 192 published rows");
_Static_assert(TWX_INPUT_PROBE_REGION_COUNT * TWX_INPUT_PROBE_REGION_HEIGHT ==
                   192u,
               "four 48-line regions are not 192 rows");
_Static_assert(TWX_INPUT_PROBE_CENTER_REGION1 ==
                   TWX_INPUT_PROBE_REGION_HEIGHT / 2u,
               "region 1 center is not half its height");
_Static_assert(TWX_INPUT_PROBE_CENTER_REGION2 ==
                   TWX_INPUT_PROBE_REGION_HEIGHT + TWX_INPUT_PROBE_REGION_HEIGHT / 2u,
               "region 2 center is not one and a half regions");
_Static_assert(TWX_INPUT_PROBE_CENTER_REGION3 ==
                   2u * TWX_INPUT_PROBE_REGION_HEIGHT +
                       TWX_INPUT_PROBE_REGION_HEIGHT / 2u,
               "region 3 center is not two and a half regions");
_Static_assert(TWX_INPUT_PROBE_CENTER_REGION4 ==
                   3u * TWX_INPUT_PROBE_REGION_HEIGHT +
                       TWX_INPUT_PROBE_REGION_HEIGHT / 2u,
               "region 4 center is not three and a half regions");
_Static_assert(TWX_INPUT_PROBE_CROP_WIDTH == 160u,
               "the published crop width is 160");

#endif
