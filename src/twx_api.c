#include "internal/twx_internal.h"

#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(twx_av_sample) <= 4u,
               "twx_av_sample must remain no larger than four bytes");
_Static_assert(SIZE_MAX >= (size_t)TWX_MAX_ADVANCE_COLOR_CLOCKS,
               "the advance budget must fit in size_t");

#ifdef TWX_TEST_TRACE
static bool fail_next_machine_allocation;
static twx_test_allocation_stats allocation_stats;

twx_test_allocation_stats twx_test_allocation_query(void)
{
    return allocation_stats;
}

bool twx_test_allocation_reset(void)
{
    if (allocation_stats.live_bytes != 0u) {
        return false;
    }
    memset(&allocation_stats, 0, sizeof(allocation_stats));
    return true;
}

void twx_test_fail_next_machine_allocation(void)
{
    fail_next_machine_allocation = true;
}

bool twx_test_machine_allocation_failure_pending(void)
{
    return fail_next_machine_allocation;
}

void twx_test_clear_machine_allocation_failure(void)
{
    fail_next_machine_allocation = false;
}

twx_test_work_stats twx_test_work_query(const twx_machine *machine)
{
    twx_test_work_stats stats;

    if (machine == NULL) {
        stats.color_clocks = 0u;
        stats.cpu_cycles = 0u;
        stats.bus_accesses = 0u;
        return stats;
    }
    stats.color_clocks = machine->guest_color_clock;
    stats.cpu_cycles = machine->cpu_cycle_count;
    stats.bus_accesses = machine->bus_access_count;
    return stats;
}

twx_test_io_counter_stats twx_test_io_counter_query(const twx_machine *machine)
{
    twx_test_io_counter_stats stats;

    if (machine == NULL) {
        stats.tia_no_register_reads = 0u;
        stats.riot_unmodeled_writes = 0u;
        return stats;
    }
    stats.tia_no_register_reads = machine->tia_no_register_reads;
    stats.riot_unmodeled_writes = machine->riot_unmodeled_writes;
    return stats;
}
#endif

static const twx_profile_info diagnostic_profile = {
    TWX_PROFILE_NTSC_DIAGNOSTIC,
    "2600-ntsc-linear4k-joystick-p0",
    3u,
    1u,
    TWX_MAX_ADVANCE_COLOR_CLOCKS,
    "NTSC TIA color-clock model; cartridge board is selected separately by "
    "load_cartridge; both profiles run the "
    "documented 16-control TIA audio generator; "
    "this profile's verified claim is mode 4 plus silent mode 0",
    "228 clocks per line; 68 blank and 160 picture clocks; raw seven-bit "
    "background color code with separate HBLANK, VBLANK, and VSYNC flags",
    "Counts a VSYNC falling edge only after at least three complete lines "
    "were high; does not require a fixed frame length",
    "P0 directions are active-low on SWCHA D7-D4; P0 fire is INPT4 D7 when "
    "VBLANK D6 latching is disabled; P1 is disconnected; active-low guest "
    "Reset/Select are SWCHB D0/D1; other console switch lines are seeded high",
    "A=X=Y=00, P=24, SP=00 before seven reset bus cycles; reset leaves "
    "SP=FD, clears 128-byte RIOT RAM, RIOT port latches/DDRs, and TIA "
    "registers, and starts guest time and CPU divider at zero; zeroed seeds "
    "are deterministic emulator policy, not physical power-on claims"
};

static const twx_profile_info ntsc_color_profile = {
    TWX_PROFILE_NTSC_COLOR,
    "2600-ntsc-color-joystick-p0",
    3u,
    1u,
    TWX_MAX_ADVANCE_COLOR_CLOCKS,
    "NTSC TIA color-clock model; cartridge board is selected separately by "
    "load_cartridge; both profiles run the "
    "documented 16-control TIA audio generator; legacy poly4/poly9 seeds "
    "remain deterministic compatibility state",
    "228 clocks per line; 68 blank and 160 picture clocks; raw seven-bit "
    "winning playfield/player/background compositor color code with separate "
    "HBLANK, VBLANK, and VSYNC flags",
    "Counts a VSYNC falling edge after three consecutive VSYNC-high h=0 "
    "samples within one uninterrupted pulse; does not require a fixed frame "
    "length",
    "P0 directions are active-low on SWCHA D7-D4; P0 fire is INPT4 D7 when "
    "VBLANK D6 latching is disabled; P1 is disconnected; active-low guest "
    "Reset/Select are SWCHB D0/D1; other console switch lines are seeded high",
    "A=X=Y=00, P=24, SP=00 before seven reset bus cycles; reset leaves "
    "SP=FD, clears 128-byte RIOT RAM, RIOT port latches/DDRs, and TIA "
    "registers, and starts guest time and CPU divider at zero; zeroed seeds "
    "are deterministic emulator policy, not physical power-on claims"
};

static const twx_profile_info *profile_for_id(twx_profile_id profile)
{
    switch (profile) {
    case TWX_PROFILE_NTSC_DIAGNOSTIC:
        return &diagnostic_profile;
    case TWX_PROFILE_NTSC_COLOR:
        return &ntsc_color_profile;
    default:
        return NULL;
    }
}

twx_status twx_profile_get(twx_profile_id profile, twx_profile_info *out)
{
    const twx_profile_info *info;

    if (out == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    info = profile_for_id(profile);
    if (info == NULL) {
        return TWX_UNSUPPORTED_PROFILE;
    }
    *out = *info;
    return TWX_OK;
}

twx_status twx_machine_create(twx_profile_id profile, twx_machine **out)
{
    twx_machine *machine;

    if (out == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (profile_for_id(profile) == NULL) {
        return TWX_UNSUPPORTED_PROFILE;
    }
#ifdef TWX_TEST_TRACE
    ++allocation_stats.attempts;
    allocation_stats.requested_bytes += sizeof(*machine);
    if (fail_next_machine_allocation) {
        fail_next_machine_allocation = false;
        machine = NULL;
    } else {
        machine = (twx_machine *)calloc(1u, sizeof(*machine));
    }
#else
    machine = (twx_machine *)calloc(1u, sizeof(*machine));
#endif
    if (machine == NULL) {
        return TWX_OUT_OF_MEMORY;
    }
#ifdef TWX_TEST_TRACE
    ++allocation_stats.successes;
    allocation_stats.live_bytes += sizeof(*machine);
    if (allocation_stats.live_bytes > allocation_stats.peak_bytes) {
        allocation_stats.peak_bytes = allocation_stats.live_bytes;
    }
#endif
    machine->profile_id = profile;
    twx_machine_restart_internal(machine);
    *out = machine;
    return TWX_OK;
}

void twx_machine_destroy(twx_machine *machine)
{
#ifdef TWX_TEST_TRACE
    if (machine != NULL) {
        allocation_stats.live_bytes -= sizeof(*machine);
    }
#endif
    free(machine);
}

twx_status twx_machine_load_cartridge(twx_machine *machine,
                                      twx_cartridge_id cartridge,
                                      const uint8_t *bytes,
                                      size_t size)
{
    twx_status status;

    if (machine == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    status = twx_cartridge_validate(cartridge, bytes, size);
    if (status != TWX_OK) {
        return status;
    }
    return twx_cartridge_commit(machine, cartridge, bytes, size);
}

twx_status twx_cartridge_get_info(twx_cartridge_id id, twx_cartridge_info *info)
{
    const twx_cartridge_board *board;

    if (info == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    board = twx_cartridge_board_find(id);
    if (board == NULL) {
        return TWX_UNSUPPORTED_CARTRIDGE;
    }
    info->id = board->id;
    info->name = board->name;
    info->image_size = board->image_size;
    info->bank_count = (uint32_t)board->bank_count;
    info->ram_bytes = 0u;
    return TWX_OK;
}

twx_status twx_machine_reset(twx_machine *machine)
{
    if (machine == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (!machine->cartridge_loaded) {
        return TWX_NO_CARTRIDGE;
    }
    twx_machine_restart_internal(machine);
    return TWX_OK;
}

twx_status twx_machine_advance(twx_machine *machine,
                               const twx_input *input,
                               uint64_t color_clock_budget,
                               twx_output_buffers *output,
                               twx_advance_result *result)
{
    const uint32_t accepted_channels =
        (uint32_t)TWX_CAPTURE_VIDEO | (uint32_t)TWX_CAPTURE_AUDIO;

    if (machine == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    /* Every refusal below must leave no PCM readable: the accessor documents
     * the samples produced by the most recent advance, and this call did not
     * advance. */
    machine->audio_pcm_count = 0u;
    if (input == NULL || output == NULL || result == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (color_clock_budget == 0u) {
        return TWX_INVALID_ARGUMENT;
    }
    if (color_clock_budget > TWX_MAX_ADVANCE_COLOR_CLOCKS) {
        return TWX_ADVANCE_LIMIT;
    }
    if (!machine->cartridge_loaded) {
        return TWX_NO_CARTRIDGE;
    }
    if ((output->requested_channels & ~accepted_channels) != 0u) {
        return TWX_INVALID_ARGUMENT;
    }
    if (output->requested_channels != 0u) {
        if (output->samples == NULL) {
            return TWX_INVALID_ARGUMENT;
        }
        if (output->capacity_color_clocks < (size_t)color_clock_budget) {
            return TWX_OUTPUT_TOO_SMALL;
        }
    }
    if (machine->guest_color_clock > UINT64_MAX - color_clock_budget) {
        return TWX_ADVANCE_LIMIT;
    }
    return twx_machine_advance_internal(machine, input, color_clock_budget,
                                        output, result);
}

twx_status twx_machine_read_riot_ram(const twx_machine *machine,
                                     size_t offset,
                                     uint8_t *out,
                                     size_t count)
{
    if (machine == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (offset > TWX_RIOT_RAM_SIZE ||
        count > TWX_RIOT_RAM_SIZE - offset ||
        (count != 0u && out == NULL)) {
        return TWX_INVALID_ARGUMENT;
    }
    if (count != 0u) {
        memcpy(out, &machine->riot_ram[offset], count);
    }
    return TWX_OK;
}

twx_status twx_machine_audio_read(const twx_machine *machine,
                                  int16_t *out,
                                  size_t capacity,
                                  size_t *written,
                                  twx_audio_output_info *info)
{
    size_t count;

    /* The header promises a non-null `written` is zeroed before validation,
     * including when the machine or destination is null. */
    if (written != NULL) {
        *written = 0u;
    }
    if (machine == NULL || out == NULL || written == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    count = machine->audio_pcm_count;
    if (capacity < count) {
        return TWX_OUTPUT_TOO_SMALL;
    }
    if (count != 0u) {
        memcpy(out, machine->audio_pcm, count * sizeof(int16_t));
    }
    *written = count;
    if (info != NULL) {
        info->preclamp_peak = machine->audio_output.preclamp_peak;
        info->preclamp_clip_count = machine->audio_output.preclamp_clip_count;
    }
    return TWX_OK;
}

static twx_status snapshot_status_to_public(twx_snapshot_result result)
{
    switch (result) {
    case TWX_SNAPSHOT_RESULT_OK:
        return TWX_OK;
    case TWX_SNAPSHOT_RESULT_UNSUPPORTED_VERSION:
        return TWX_UNSUPPORTED_SNAPSHOT_VERSION;
    case TWX_SNAPSHOT_RESULT_MISMATCH:
        return TWX_SNAPSHOT_MISMATCH;
    case TWX_SNAPSHOT_RESULT_INVALID:
    default:
        return TWX_INVALID_SNAPSHOT;
    }
}

twx_status twx_machine_snapshot_size(const twx_machine *machine,
                                     size_t *out_size)
{
    if (machine == NULL || out_size == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (!machine->cartridge_loaded) {
        return TWX_NO_CARTRIDGE;
    }
    *out_size = (size_t)TWX_SNAPSHOT_SIZE;
    return TWX_OK;
}

twx_status twx_machine_save_snapshot(const twx_machine *machine,
                                     uint8_t *out,
                                     size_t capacity,
                                     size_t *written)
{
    if (written != NULL) {
        *written = 0u;
    }
    if (machine == NULL || out == NULL || written == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (!machine->cartridge_loaded) {
        return TWX_NO_CARTRIDGE;
    }
    if (capacity < (size_t)TWX_SNAPSHOT_SIZE) {
        return TWX_OUTPUT_TOO_SMALL;
    }
    if (!twx_snapshot_encode(machine, out)) {
        return TWX_INVALID_SNAPSHOT;
    }
    *written = (size_t)TWX_SNAPSHOT_SIZE;
    return TWX_OK;
}

twx_status twx_machine_restore_snapshot(twx_machine *machine,
                                        const uint8_t *bytes,
                                        size_t size)
{
    if (machine == NULL || bytes == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (!machine->cartridge_loaded) {
        return TWX_NO_CARTRIDGE;
    }
    return snapshot_status_to_public(twx_snapshot_decode(machine, bytes, size));
}
