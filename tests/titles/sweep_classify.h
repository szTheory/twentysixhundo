#ifndef TWX_SWEEP_CLASSIFY_H
#define TWX_SWEEP_CLASSIFY_H

#include "twentysixhundo/twentysixhundo.h"

#include <stdbool.h>
#include <stdint.h>

/* Phase 45 SWEEP-02 ladder classifier. This is a test-only, allocation-free,
 * I/O-free reduction over receipt-shaped evidence: it never drives the machine,
 * never reads the run's own class and never changes default behavior. It is a
 * thin judge separate from the core stop decision.
 *
 * The ladder is monotone and fixed:
 *   refused < admitted < video < non-uniform < audio < responds < playable
 * A program lands on the highest rung whose lower signals all hold. REFUSED is
 * the zero value, so a caller that forgets to check a status sees the
 * fail-closed answer. The fault token is always a static literal: no title,
 * path, image digest, receipt line or cartridge byte is ever interpolated. */

typedef enum twx_sweep_class {
    TWX_SWEEP_CLASS_REFUSED = 0,
    TWX_SWEEP_CLASS_ADMITTED = 1,
    TWX_SWEEP_CLASS_VIDEO = 2,
    TWX_SWEEP_CLASS_NON_UNIFORM = 3,
    TWX_SWEEP_CLASS_AUDIO = 4,
    TWX_SWEEP_CLASS_RESPONDS = 5,
    TWX_SWEEP_CLASS_PLAYABLE = 6
} twx_sweep_class;

/* Admission refusal reasons. NONE is the zero value; a refused program with no
 * reason fails closed to the generic `refused` token. */
typedef enum twx_sweep_refusal {
    TWX_SWEEP_REFUSAL_NONE = 0,
    TWX_SWEEP_REFUSAL_MISSING_MANIFEST = 1,
    TWX_SWEEP_REFUSAL_AMBIGUOUS_MANIFEST = 2,
    TWX_SWEEP_REFUSAL_MALFORMED_MANIFEST = 3,
    TWX_SWEEP_REFUSAL_UNSAFE_PATH = 4,
    TWX_SWEEP_REFUSAL_EXTENT = 5,
    TWX_SWEEP_REFUSAL_DIGEST = 6,
    TWX_SWEEP_REFUSAL_MAPPER = 7
} twx_sweep_refusal;

/* Receipt-shaped evidence. The neutral/scheduled pairs are recorded separately
 * so an absent schedule leaves the responds rung unreachable and the highest
 * neutral rung stands. progress_delta is the caller's defined nonzero delta,
 * never inferred by this classifier. */
typedef struct twx_sweep_evidence {
    /* admission */
    bool refused;
    twx_sweep_refusal refusal_reason;
    bool admitted;
    /* video */
    uint64_t published;
    uint64_t boundaries;
    uint32_t distinct_codes;      /* last published frame; 0 when none */
    uint32_t non_background;      /* last published frame, code != 0 */
    /* audio */
    uint64_t audio_batches;
    /* input response: neutral vs scheduled */
    bool schedule_present;
    bool progress_delta;
    uint64_t neutral_published;
    uint64_t scheduled_published;
    uint64_t neutral_boundaries;
    uint64_t scheduled_boundaries;
    uint32_t neutral_distinct_codes;
    uint32_t scheduled_distinct_codes;
    uint32_t neutral_non_background;
    uint32_t scheduled_non_background;
    /* diagnostics and register evidence */
    bool fault_present;
    twx_diagnostic_domain fault_domain;
    twx_diagnostic_cpu_stage fault_stage;
    uint64_t diagnostics_count;
    uint64_t vsync_writes;
    bool window_wait;
    bool window_logic;
    bool window_unclassified;
    /* stop */
    bool stop_call_cap;
    bool stop_presentation_refused;
    bool stop_guest_stopped;
} twx_sweep_evidence;

typedef struct twx_sweep_verdict {
    twx_sweep_class class;
    const char *fault;            /* static literal; never interpolated */
} twx_sweep_verdict;

/* Classify one receipt-shaped evidence into exactly one class and one fault
 * token. A null verdict is a no-op. A null evidence sets REFUSED and
 * `load_refused`. The verdict is zeroed first so a forgotten check sees the
 * fail-closed answer.
 *
 * Fault token priority (exactly one): refused reason, load_refused when neither
 * refused nor admitted, guest_stopped:<domain>:<stage>, presentation_refused:
 * vsync_writes_0|vsync_writes_gt0, no_video:wait|logic|unclassified, then
 * call_cap. The harness_failure:* tokens are assigned by the sweep before
 * classification, not by this pure classifier. */
void twx_sweep_classify(const twx_sweep_evidence *evidence,
                        twx_sweep_verdict *verdict);

/* True when the scheduled pass changes any of the four measured counters
 * (boundaries, published frames, distinct codes, non-background pixels)
 * relative to the neutral pass. A null operand is fail-closed false, so a
 * missing pass never reports progress. This is the pure helper the driver
 * calls; the classifier never infers progress on its own. */
bool twx_sweep_progress_delta(const twx_sweep_evidence *neutral,
                              const twx_sweep_evidence *scheduled);

/* Static report tokens for a class and a refusal reason. Unknown values fail
 * closed to the REFUSED token. */
const char *twx_sweep_class_token(twx_sweep_class cls);
const char *twx_sweep_refusal_token(twx_sweep_refusal refusal);

#endif
