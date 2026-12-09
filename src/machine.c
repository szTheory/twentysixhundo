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
    machine->guest_color_clock = 0u;
    machine->cpu_divider_phase = 0u;
}

void twx_machine_restart_internal(twx_machine *machine)
{
    start_session(machine);
}

static void capture_requested_sample(const twx_machine *machine,
                                     twx_av_sample *sample,
                                     bool capture_video,
                                     bool capture_audio)
{
    sample->color_code = 0u;
    sample->video_flags = 0u;
    sample->audio_channel_0 = 0u;
    sample->audio_channel_1 = 0u;
    if (capture_video) {
        sample->color_code = machine->profile_id == TWX_PROFILE_NTSC_COLOR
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
        const twx_tia_audio_channel *channel_0 =
            &machine->tia_audio_channels[0];
        const twx_tia_audio_channel *channel_1 =
            &machine->tia_audio_channels[1];

        sample->audio_channel_0 =
            channel_0->waveform ? channel_0->effective_volume : 0u;
        sample->audio_channel_1 =
            channel_1->waveform ? channel_1->effective_volume : 0u;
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

    while (consumed < color_clock_budget) {
        if (capture_samples) {
            capture_requested_sample(machine,
                                     &output->samples[(size_t)consumed],
                                     capture_video, capture_audio);
        }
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
