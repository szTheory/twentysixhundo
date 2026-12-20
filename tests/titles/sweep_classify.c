#include "sweep_classify.h"

#include <stddef.h>

/* The seven diagnostic domains and seven CPU stages form a fixed 7x7 table of
 * static `guest_stopped:<domain>:<stage>` literals. The token is selected from
 * this table, never assembled from caller text, so no title, path, digest or
 * cartridge byte can reach a public report. */
#define TWX_SWEEP_DOMAIN_COUNT 7u
#define TWX_SWEEP_STAGE_COUNT 7u

static const char *const twx_sweep_guest_stopped[TWX_SWEEP_DOMAIN_COUNT]
                                                 [TWX_SWEEP_STAGE_COUNT] = {
    /* TWX_DIAG_DOMAIN_CPU */
    {"guest_stopped:cpu:unknown", "guest_stopped:cpu:fetch",
     "guest_stopped:cpu:decode", "guest_stopped:cpu:execute",
     "guest_stopped:cpu:read", "guest_stopped:cpu:write",
     "guest_stopped:cpu:interrupt"},
    /* TWX_DIAG_DOMAIN_TIA */
    {"guest_stopped:tia:unknown", "guest_stopped:tia:fetch",
     "guest_stopped:tia:decode", "guest_stopped:tia:execute",
     "guest_stopped:tia:read", "guest_stopped:tia:write",
     "guest_stopped:tia:interrupt"},
    /* TWX_DIAG_DOMAIN_RIOT */
    {"guest_stopped:riot:unknown", "guest_stopped:riot:fetch",
     "guest_stopped:riot:decode", "guest_stopped:riot:execute",
     "guest_stopped:riot:read", "guest_stopped:riot:write",
     "guest_stopped:riot:interrupt"},
    /* TWX_DIAG_DOMAIN_CARTRIDGE */
    {"guest_stopped:cartridge:unknown", "guest_stopped:cartridge:fetch",
     "guest_stopped:cartridge:decode", "guest_stopped:cartridge:execute",
     "guest_stopped:cartridge:read", "guest_stopped:cartridge:write",
     "guest_stopped:cartridge:interrupt"},
    /* TWX_DIAG_DOMAIN_AUDIO */
    {"guest_stopped:audio:unknown", "guest_stopped:audio:fetch",
     "guest_stopped:audio:decode", "guest_stopped:audio:execute",
     "guest_stopped:audio:read", "guest_stopped:audio:write",
     "guest_stopped:audio:interrupt"},
    /* TWX_DIAG_DOMAIN_HOST */
    {"guest_stopped:host:unknown", "guest_stopped:host:fetch",
     "guest_stopped:host:decode", "guest_stopped:host:execute",
     "guest_stopped:host:read", "guest_stopped:host:write",
     "guest_stopped:host:interrupt"},
    /* TWX_DIAG_DOMAIN_UNKNOWN */
    {"guest_stopped:unknown:unknown", "guest_stopped:unknown:fetch",
     "guest_stopped:unknown:decode", "guest_stopped:unknown:execute",
     "guest_stopped:unknown:read", "guest_stopped:unknown:write",
     "guest_stopped:unknown:interrupt"}
};

static const char *guest_stopped_token(twx_diagnostic_domain domain,
                                       twx_diagnostic_cpu_stage stage)
{
    unsigned domain_index = (unsigned)domain;
    unsigned stage_index = (unsigned)stage;

    if (domain_index >= TWX_SWEEP_DOMAIN_COUNT) {
        domain_index = (unsigned)TWX_DIAG_DOMAIN_UNKNOWN;
    }
    if (stage_index >= TWX_SWEEP_STAGE_COUNT) {
        stage_index = (unsigned)TWX_DIAG_STAGE_UNKNOWN;
    }
    return twx_sweep_guest_stopped[domain_index][stage_index];
}

const char *twx_sweep_class_token(twx_sweep_class cls)
{
    switch (cls) {
    case TWX_SWEEP_CLASS_REFUSED:
        return "refused";
    case TWX_SWEEP_CLASS_ADMITTED:
        return "admitted";
    case TWX_SWEEP_CLASS_VIDEO:
        return "video";
    case TWX_SWEEP_CLASS_NON_UNIFORM:
        return "non-uniform";
    case TWX_SWEEP_CLASS_AUDIO:
        return "audio";
    case TWX_SWEEP_CLASS_RESPONDS:
        return "responds";
    case TWX_SWEEP_CLASS_PLAYABLE:
        return "playable";
    }
    return "refused";
}

const char *twx_sweep_refusal_token(twx_sweep_refusal refusal)
{
    switch (refusal) {
    case TWX_SWEEP_REFUSAL_NONE:
        return "refused";
    case TWX_SWEEP_REFUSAL_MISSING_MANIFEST:
        return "refused:missing_manifest";
    case TWX_SWEEP_REFUSAL_AMBIGUOUS_MANIFEST:
        return "refused:ambiguous_manifest";
    case TWX_SWEEP_REFUSAL_MALFORMED_MANIFEST:
        return "refused:malformed_manifest";
    case TWX_SWEEP_REFUSAL_UNSAFE_PATH:
        return "refused:unsafe_path";
    case TWX_SWEEP_REFUSAL_EXTENT:
        return "refused:extent";
    case TWX_SWEEP_REFUSAL_DIGEST:
        return "refused:digest";
    case TWX_SWEEP_REFUSAL_MAPPER:
        return "refused:mapper";
    }
    return "refused";
}

bool twx_sweep_progress_delta(const twx_sweep_evidence *neutral,
                              const twx_sweep_evidence *scheduled)
{
    if (neutral == NULL || scheduled == NULL) {
        return false;
    }
    return neutral->boundaries != scheduled->boundaries ||
           neutral->published != scheduled->published ||
           neutral->distinct_codes != scheduled->distinct_codes ||
           neutral->non_background != scheduled->non_background;
}

void twx_sweep_classify(const twx_sweep_evidence *evidence,
                        twx_sweep_verdict *verdict)
{
    bool video;
    bool non_uniform;
    bool audio;
    bool responds;
    bool playable;

    if (verdict == NULL) {
        return;
    }
    verdict->class = TWX_SWEEP_CLASS_REFUSED;
    verdict->fault = "load_refused";
    if (evidence == NULL) {
        return;
    }

    /* Each higher rung requires every lower signal, so an audio-only or
     * video-less program cannot outrank a program that reached a lower rung. */
    video = evidence->admitted && evidence->published > 0u;
    non_uniform = video && evidence->distinct_codes >= 2u;
    audio = non_uniform && evidence->audio_batches > 0u;
    responds = audio && evidence->schedule_present && evidence->progress_delta;
    playable = responds && evidence->stop_call_cap &&
               evidence->diagnostics_count == 0u;

    if (playable) {
        verdict->class = TWX_SWEEP_CLASS_PLAYABLE;
    } else if (responds) {
        verdict->class = TWX_SWEEP_CLASS_RESPONDS;
    } else if (audio) {
        verdict->class = TWX_SWEEP_CLASS_AUDIO;
    } else if (non_uniform) {
        verdict->class = TWX_SWEEP_CLASS_NON_UNIFORM;
    } else if (video) {
        verdict->class = TWX_SWEEP_CLASS_VIDEO;
    } else if (evidence->admitted) {
        verdict->class = TWX_SWEEP_CLASS_ADMITTED;
    } else {
        verdict->class = TWX_SWEEP_CLASS_REFUSED;
    }

    if (evidence->refused) {
        verdict->fault = twx_sweep_refusal_token(evidence->refusal_reason);
    } else if (!evidence->admitted) {
        verdict->fault = "load_refused";
    } else if (evidence->stop_guest_stopped || evidence->fault_present) {
        verdict->fault = guest_stopped_token(evidence->fault_domain,
                                             evidence->fault_stage);
    } else if (evidence->stop_presentation_refused) {
        /* The TIA VSYNC D1 is the sync bit; a value-0 write is a deassert, not
         * a sync. Key the token on the observed frame-boundary count: a
         * completed boundary is the authoritative evidence that an asserted
         * sync pulse ran, so a program that merely wrote the address with a
         * deassert value is not promoted into the gt0 group. */
        verdict->fault = evidence->boundaries > 0u
                             ? "presentation_refused:vsync_writes_gt0"
                             : "presentation_refused:vsync_writes_0";
    } else if (evidence->published == 0u) {
        if (evidence->window_wait) {
            verdict->fault = "no_video:wait";
        } else if (evidence->window_logic) {
            verdict->fault = "no_video:logic";
        } else {
            verdict->fault = "no_video:unclassified";
        }
    } else {
        verdict->fault = "call_cap";
    }
}
