#ifndef TWX_LATENCY_PROBE_EXPECTATIONS_H
#define TWX_LATENCY_PROBE_EXPECTATIONS_H

#include <stdint.h>

/* Independent source/model-derived expectations for the authored
 * "latency-probe" guest. Every value below is derived from the guest's own
 * authored bytes, the documented active-low switch model (SWCHA D7-D4, INPT4
 * D7 with VBLANK D6 clear, SWCHB D1-D0) and the fixed integer palette pinned
 * by hosts/sdl3/presentation.c. No emulator output or captured screenshot
 * contributed to this table; a later disagreement is resolved from the bytes,
 * the frozen model and the palette.
 *
 * The guest samples the switches on the raster line after the VSYNC fall (a
 * `STA WSYNC` separates the sample from the boundary chunk) and packs the
 * seven observed bits as
 *   code = ((SWCHA>>4) & 0x0F) << 3 | ((SWCHB & 0x03) << 1) | ((INPT4>>7) & 1)
 * then paints the whole 192-line visible region with code << 1 because the TIA
 * publishes COLUBK >> 1. The published seven-bit code is therefore the raw
 * packed value. */

#define TWX_LATENCY_PROBE_PACK(scha, schb, inpt4) \
    (((((uint32_t)(scha)) >> 4) & 0x0fu) << 3 | \
     ((((uint32_t)(schb)) & 0x03u) << 1) | \
     ((((uint32_t)(inpt4)) >> 7) & 0x01u))

/* Released is all three switches at their inactive high level; the fire press
 * pulls INPT4 D7 low. */
#define TWX_LATENCY_PROBE_CODE_RELEASED    0x7fu
#define TWX_LATENCY_PROBE_CODE_FIRE        0x7eu

/* RIOT RAM public offsets (offset 0 is CPU address $80). */
#define TWX_LATENCY_PROBE_OFF_SWCHA        0u
#define TWX_LATENCY_PROBE_OFF_CODE         3u
#define TWX_LATENCY_PROBE_OFF_SENTINEL     10u
#define TWX_LATENCY_PROBE_OFF_FRAME        11u

/* The painted region covers the whole published frame. */
#define TWX_LATENCY_PROBE_CROP_WIDTH       160u
#define TWX_LATENCY_PROBE_CROP_HEIGHT      192u
#define TWX_LATENCY_PROBE_REGION_COUNT     1u
#define TWX_LATENCY_PROBE_REGION_HEIGHT    192u
#define TWX_LATENCY_PROBE_SAMPLE_X         80u
#define TWX_LATENCY_PROBE_SAMPLE_ROW       96u

/* Every code is the packing formula applied to its switch bytes. */
_Static_assert(TWX_LATENCY_PROBE_PACK(0xffu, 0x03u, 0x80u) ==
                   TWX_LATENCY_PROBE_CODE_RELEASED,
               "released code is not the packing identity");
_Static_assert(TWX_LATENCY_PROBE_PACK(0xffu, 0x03u, 0x00u) ==
                   TWX_LATENCY_PROBE_CODE_FIRE,
               "fire code is not the packing identity");
_Static_assert(TWX_LATENCY_PROBE_CODE_RELEASED != TWX_LATENCY_PROBE_CODE_FIRE,
               "the released and pressed codes are not distinct");

/* The single region tiles the published frame exactly. */
_Static_assert(TWX_LATENCY_PROBE_REGION_COUNT *
                   TWX_LATENCY_PROBE_REGION_HEIGHT ==
                   TWX_LATENCY_PROBE_CROP_HEIGHT,
               "the region does not tile the 192 published rows");
_Static_assert(TWX_LATENCY_PROBE_REGION_HEIGHT == 192u,
               "the painted region is not the 192 visible rows");
_Static_assert(TWX_LATENCY_PROBE_SAMPLE_ROW < TWX_LATENCY_PROBE_CROP_HEIGHT,
               "the sample row is outside the published crop");
_Static_assert(TWX_LATENCY_PROBE_SAMPLE_X < TWX_LATENCY_PROBE_CROP_WIDTH,
               "the sample column is outside the published crop");
_Static_assert(TWX_LATENCY_PROBE_CROP_WIDTH == 160u,
               "the published crop width is 160");

#endif
