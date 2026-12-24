#include "internal/twx_internal.h"

#define TWX_VSYNC_MASK 0x02u
#define TWX_VBLANK_MASK 0x02u

static void start_session(twx_machine *machine)
{
    twx_cartridge_restart(machine);
    twx_riot_restart(machine);
    twx_tia_restart(machine);
    twx_cpu_restart(machine);
    machine->input_snapshot = (twx_input){0};
    /* Deterministic reset seed for the shared bus latch. Only start_session
     * writes it; the chip restarts deliberately leave it alone so a machine
     * allocated with calloc and restarted per chip keeps a zero latch. */
    machine->bus_latch = 0xffu;
    machine->guest_color_clock = 0u;
    machine->cpu_divider_phase = 0u;
#ifdef TWX_TEST_TRACE
    /* A reset or cartridge commit starts a fresh deterministic work window. */
    machine->bus_access_count = 0u;
#endif
    machine->audio_output = (twx_audio_output_state){0};
    machine->audio_pcm_count = 0u;
}

void twx_machine_restart_internal(twx_machine *machine)
{
    start_session(machine);
#ifdef TWX_ENABLE_PC_TRACE
    /* A reset or cartridge commit starts a fresh deterministic capture. The
     * production library without the option has no ring state to clear. */
    twx_pc_trace_clear(machine);
#endif
}

/* The documented per-channel level predicate: mode 0 is silent at any volume,
 * volume 0 mutes any mode, AUDV is read live, AUDC/AUDF were latched at phase
 * A, and the documented output bit is the pulse register's top stage. */
static void current_audio_channels(const twx_machine *machine,
                                   uint8_t *channel_0,
                                   uint8_t *channel_1)
{
    const twx_tia_audio_channel *audio_0 = &machine->tia_audio_channels[0];
    const twx_tia_audio_channel *audio_1 = &machine->tia_audio_channels[1];

    *channel_0 =
        (audio_0->effective_control == 0u || audio_0->pending_volume == 0u)
            ? 0u
            : (uint8_t)(audio_0->pending_volume *
                        ((audio_0->pulse_register >> 3u) & 1u));
    *channel_1 =
        (audio_1->effective_control == 0u || audio_1->pending_volume == 0u)
            ? 0u
            : (uint8_t)(audio_1->pending_volume *
                        ((audio_1->pulse_register >> 3u) & 1u));
}

static void capture_requested_sample(const twx_machine *machine,
                                     twx_av_sample *sample,
                                     bool capture_video,
                                     bool capture_audio,
                                     uint8_t channel_0,
                                     uint8_t channel_1)
{
    sample->color_code = 0u;
    sample->video_flags = 0u;
    sample->audio_channel_0 = 0u;
    sample->audio_channel_1 = 0u;
    if (capture_video) {
        sample->color_code =
            (twx_profile_capabilities(machine->profile_id) &
             TWX_PROFILE_CAP_COLOR_OBJECTS) != 0u
                ? twx_tia_color(machine)
                : (uint8_t)((machine->tia_registers[0x09u] >> 1) & 0x7fu);
        /* The public HBLANK flag follows the same blank end the color path
         * uses, so an early HMOVE's comb flags clocks 68-75 too. */
        if (machine->horizontal_clock < machine->tia_hblank_clocks) {
            sample->video_flags =
                (uint8_t)(sample->video_flags | TWX_VIDEO_HBLANK);
        }
        if ((machine->tia_registers[0x01u] & TWX_VBLANK_MASK) != 0u) {
            sample->video_flags =
                (uint8_t)(sample->video_flags | TWX_VIDEO_VBLANK);
        }
        if ((machine->tia_registers[0x00u] & TWX_VSYNC_MASK) != 0u) {
            sample->video_flags =
                (uint8_t)(sample->video_flags | TWX_VIDEO_VSYNC);
        }
    }
    if (capture_audio) {
        sample->audio_channel_0 = channel_0;
        sample->audio_channel_1 = channel_1;
    }
}

twx_status twx_machine_advance_internal(twx_machine *machine,
                                        const twx_input *input,
                                        uint64_t color_clock_budget,
                                        twx_output_buffers *output,
                                        twx_advance_result *result)
{
    uint64_t consumed = 0u;
    uint64_t starting_boundaries = machine->frame_boundaries;
    const uint32_t requested_channels = output->requested_channels;
    const bool capture_video =
        (requested_channels & (uint32_t)TWX_CAPTURE_VIDEO) != 0u;
    const bool capture_audio =
        (requested_channels & (uint32_t)TWX_CAPTURE_AUDIO) != 0u;
    const bool capture_samples = requested_channels != 0u;
    twx_advance_result completed;

    /* The public facade validates the complete request before entering this
     * function. Copy values only: the machine must never retain caller memory. */
    machine->input_snapshot = *input;
    /* Only the per-call scratch is reset. Clear it on every entry path, before
     * the unsupported-execution return, so a successful advance that produces
     * no samples never exposes the previous call's PCM. The persistent resample
     * phase, ring, DC words and counters carry across calls and snapshots. */
    machine->audio_pcm_count = 0u;
    if (machine->unsupported_execution) {
        completed.requested_color_clocks = color_clock_budget;
        completed.consumed_color_clocks = 0u;
        completed.guest_color_clock_after = machine->guest_color_clock;
        completed.stop_reason = TWX_STOP_UNSUPPORTED_EXECUTION;
        completed.valid_channels = capture_samples ? requested_channels : 0u;
        completed.samples_written = 0u;
        completed.observed_frame_boundaries = 0u;
        *result = completed;
        return TWX_OK;
    }

    /* The per-call scratch was reset above; the persistent resample phase,
     * ring, DC words and counters carry across calls and snapshots. */
    while (consumed < color_clock_budget) {
        uint8_t channel_0;
        uint8_t channel_1;

        current_audio_channels(machine, &channel_0, &channel_1);
        if (capture_samples) {
            capture_requested_sample(machine,
                                     &output->samples[(size_t)consumed],
                                     capture_video, capture_audio,
                                     channel_0, channel_1);
        }
        /* The output stage advances on every color clock, capture requested or
         * not, at the same sample-before-tick point as the raw capture. */
        twx_audio_output_push(machine, (uint32_t)channel_0 + channel_1);
        machine->guest_color_clock++;
        consumed++;
        twx_tia_tick(machine);
        if (machine->unsupported_execution) {
            break;
        }
        machine->cpu_divider_phase++;
        if (machine->cpu_divider_phase == 3u) {
            machine->cpu_divider_phase = 0u;
            twx_riot_tick(machine);
            twx_cpu_tick(machine);
            if (machine->unsupported_execution) {
                break;
            }
        }
    }

    completed.requested_color_clocks = color_clock_budget;
    completed.consumed_color_clocks = consumed;
    completed.guest_color_clock_after = machine->guest_color_clock;
    completed.stop_reason = machine->unsupported_execution
                                ? TWX_STOP_UNSUPPORTED_EXECUTION
                                : TWX_STOP_BUDGET_EXHAUSTED;
    completed.valid_channels = capture_samples ? requested_channels : 0u;
    completed.samples_written = capture_samples ? (size_t)consumed : 0u;
    completed.observed_frame_boundaries =
        machine->frame_boundaries - starting_boundaries;
    *result = completed;
    return TWX_OK;
}
