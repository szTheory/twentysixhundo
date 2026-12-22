#ifndef TWX_SWEEP_EXPECTED_RUNGS_H
#define TWX_SWEEP_EXPECTED_RUNGS_H

#include "sweep_classify.h"

/* Phase 45 SWEEP-02 frozen authored expected-rung table.
 *
 * This is independent authored data derived from the diagnostic recipe source
 * (tests/fixtures/diagnostic_recipe.c) and the fixed monotone ladder. The
 * source reading is the authority; a run is only a cross-check. The first
 * authored observe run in Plan 03 flagged one row that disagreed with its
 * authored value (latency-probe); it was corrected from the source reading,
 * with the one-line reason below, before the first strict grading run. No row
 * is copied from a run's answer.
 *
 * Rows:
 *   frame-probe    writes VSYNC, loops the frame kernel and paints a playfield
 *                  with two codes, so it reaches non-uniform and runs to the
 *                  call cap.
 *   frame-stall    writes COLUBK and parks, never writing VSYNC, so the real
 *                  presentation refuses it with no VSYNC write.
 *   audio-probe    prepends audible AUDC0/AUDF0/AUDV0 writes to the same
 *                  playfield frame, so it reaches audio and runs to the cap.
 *   input-probe    re-samples the switches and paints a multi-code picture but
 *                  writes no audio, so the highest neutral rung is non-uniform.
 *   latency-probe  paints one packed COLUBK code over the entire visible
 *                  region and writes no audio, so its neutral pass publishes a
 *                  single distinct code and the highest neutral rung is video.
 *   console        writes one COLUBK marker and polls the switches without
 *                  VSYNC, so the presentation refuses it with no VSYNC write.
 *   openbus-frame  performs one unmodeled TIA read (`LDA $0E`) through the
 *                  guest bus and then paints the frame-probe playfield, so it
 *                  publishes two codes and reaches non-uniform at the cap.
 *   openbus-input  re-samples SWCHA and INPT4 every frame and paints the fixed
 *                  playfield, so its neutral pass is non-uniform at the cap.
 *   openbus-rmw-frame runs an `INC $80` read-modify-write in the frame loop
 *                  over the playfield, so it is non-uniform at the cap.
 *   openbus-audio  prepends audible AUDC0/AUDF0/AUDV0 writes to the playfield,
 *                  so it reaches audio at the cap.
 *   openbus-read-mask reads $30/$70 over the playfield, so it is non-uniform.
 *   openbus-alias  reads the TIA aliases and the cartridge fold, so it is
 *                  non-uniform at the cap.
 *   openbus-riot-decode writes a known timer then reads the RIOT aliases, so
 *                  it is non-uniform at the cap.
 *   openbus-cart-chain runs a page-cross dummy cartridge read before the TIA
 *                  and RIOT reads, so it is non-uniform at the cap.
 *
 * Corrected before the first strict run: latency-probe was authored as
 * non-uniform, but its source paints a single COLUBK code for all 192 visible
 * lines, so the neutral pass has one distinct code and lands on video. The
 * source reading is the authority; the Plan 03 observe run was the cross-check
 * that surfaced the mismatch. Every other row matched its source reading. */

typedef struct twx_sweep_expected_rung {
    const char *name;
    twx_sweep_class class;
    const char *fault;
} twx_sweep_expected_rung;

static const twx_sweep_expected_rung twx_sweep_expected_rungs[] = {
    {"frame-probe", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"frame-stall", TWX_SWEEP_CLASS_ADMITTED,
     "presentation_refused:vsync_writes_0"},
    {"audio-probe", TWX_SWEEP_CLASS_AUDIO, "call_cap"},
    {"input-probe", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"latency-probe", TWX_SWEEP_CLASS_VIDEO, "call_cap"},
    {"openbus-frame", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"openbus-input", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"openbus-rmw-frame", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"openbus-audio", TWX_SWEEP_CLASS_AUDIO, "call_cap"},
    {"openbus-read-mask", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"openbus-alias", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"openbus-riot-decode", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"openbus-cart-chain", TWX_SWEEP_CLASS_NON_UNIFORM, "call_cap"},
    {"console", TWX_SWEEP_CLASS_ADMITTED, "presentation_refused:vsync_writes_0"}
};

#define TWX_SWEEP_EXPECTED_RUNG_COUNT \
    (sizeof twx_sweep_expected_rungs / sizeof twx_sweep_expected_rungs[0])

_Static_assert(TWX_SWEEP_EXPECTED_RUNG_COUNT == 14u,
               "the frozen authored rung table must have fourteen rows");

#endif
