#include "internal/twx_internal.h"

#include <string.h>

enum {
    SNAP_OFF_MAGIC = 0,
    SNAP_OFF_VERSION = 8,
    SNAP_OFF_HEADER_SIZE = 10,
    SNAP_OFF_RESERVED = 12,
    SNAP_OFF_PROFILE = 16,
    SNAP_OFF_BOARD = 20,
    SNAP_OFF_IMAGE_SIZE = 24,
    SNAP_OFF_PAYLOAD_SIZE = 28,
    SNAP_OFF_DIGEST = 32,

    SNAP_OFF_RIOT_RAM = 64,
    SNAP_OFF_RIOT_PORT_A_LATCH = 192,
    SNAP_OFF_RIOT_PORT_A_DDR = 193,
    SNAP_OFF_RIOT_PORT_B_LATCH = 194,
    SNAP_OFF_RIOT_PORT_B_DDR = 195,
    SNAP_OFF_RIOT_TIMER_VALUE = 196,
    SNAP_OFF_RIOT_TIMER_PRESCALE = 197,
    SNAP_OFF_RIOT_TIMER_PHASE = 199,
    SNAP_OFF_RIOT_TIMER_RUNNING = 201,
    SNAP_OFF_RIOT_TIMER_INTERRUPT = 202,
    SNAP_OFF_RIOT_TIMER_UNDERFLOW = 203,

    SNAP_OFF_TIA_REGISTERS = 204,
    SNAP_OFF_TIA_AUDIO_0 = 268,
    SNAP_OFF_TIA_AUDIO_1 = 280,
    SNAP_OFF_TIA_PLAYER_0 = 292,
    SNAP_OFF_TIA_PLAYER_1 = 297,
    SNAP_OFF_TIA_AUDIO_PHASE = 302,

    SNAP_OFF_CPU = 303,
    SNAP_OFF_CPU_ACCUMULATOR = 303,
    SNAP_OFF_CPU_X = 304,
    SNAP_OFF_CPU_Y = 305,
    SNAP_OFF_CPU_STATUS = 306,
    SNAP_OFF_CPU_STACK_POINTER = 307,
    SNAP_OFF_CPU_PROGRAM_COUNTER = 308,
    SNAP_OFF_CPU_STAGE = 310,
    SNAP_OFF_CPU_RESET_PHASE = 311,
    SNAP_OFF_CPU_OPCODE = 312,
    SNAP_OFF_CPU_MICRO_OP = 313,
    SNAP_OFF_CPU_OPERAND_LOW = 314,
    SNAP_OFF_CPU_DATA_LATCH = 315,
    SNAP_OFF_CPU_ADDRESS_LATCH = 316,
    SNAP_OFF_CPU_BASE_ADDRESS = 318,
    SNAP_OFF_CPU_PROVISIONAL_ADDRESS = 320,
    SNAP_OFF_CPU_PAGE_CROSSED = 322,
    SNAP_OFF_CPU_BRANCH_TARGET = 323,
    SNAP_OFF_CPU_BRANCH_PAGE_CROSSED = 325,
    SNAP_OFF_CPU_CYCLE_COUNT = 326,

    SNAP_OFF_GUEST_CLOCK = 334,
    SNAP_OFF_CPU_DIVIDER = 342,
    SNAP_OFF_HORIZONTAL_CLOCK = 343,
    SNAP_OFF_WSYNC_WAIT = 345,
    SNAP_OFF_FRAME_BOUNDARIES = 346,
    SNAP_OFF_VSYNC_COMPLETE_LINES = 354,
    SNAP_OFF_VSYNC_COLOR_LINE_STARTS = 358,
    SNAP_OFF_VSYNC_LINE_HIGH = 362,
    SNAP_OFF_UNSUPPORTED_EXECUTION = 363,

    SNAP_OFF_INPUT_UP = 364,
    SNAP_OFF_INPUT_DOWN = 365,
    SNAP_OFF_INPUT_LEFT = 366,
    SNAP_OFF_INPUT_RIGHT = 367,
    SNAP_OFF_INPUT_FIRE = 368,
    SNAP_OFF_INPUT_CONSOLE_RESET = 369,
    SNAP_OFF_INPUT_CONSOLE_SELECT = 370,
    SNAP_OFF_ACTIVE_BANK = 371,
    SNAP_OFF_TIA_GRAPHICS_LATCH_0 = 372,
    SNAP_OFF_TIA_GRAPHICS_LATCH_1 = 373,
    SNAP_OFF_TIA_MISSILE_0 = 374,
    SNAP_OFF_TIA_MISSILE_1 = 378,
    SNAP_OFF_TIA_BALL = 382,

    SNAP_OFF_TIA_NEW_GRAPHICS_0 = 386,
    SNAP_OFF_TIA_NEW_GRAPHICS_1 = 387,
    SNAP_OFF_TIA_BALL_NEW_ENABLE = 388,
    SNAP_OFF_TIA_BALL_OLD_ENABLE = 389,
    SNAP_OFF_TIA_COLLISION_MASK = 390,
    SNAP_OFF_TIA_HBLANK_CLOCKS = 392
};

static const uint8_t snapshot_magic[8] = {
    (uint8_t)'T', (uint8_t)'W', (uint8_t)'X', (uint8_t)'S',
    (uint8_t)'T', (uint8_t)'A', (uint8_t)'T', (uint8_t)'E'
};

_Static_assert(SNAP_OFF_ACTIVE_BANK + 1 == TWX_SNAPSHOT_V1_SIZE,
               "snapshot v1 field extents must fill the fixed wire size");
_Static_assert(SNAP_OFF_TIA_GRAPHICS_LATCH_1 + 1 == TWX_SNAPSHOT_V2_SIZE,
               "snapshot v2 field extents must fill the fixed wire size");
_Static_assert(SNAP_OFF_TIA_BALL + 4 == TWX_SNAPSHOT_V3_SIZE,
               "snapshot v3 field extents must fill the fixed wire size");
_Static_assert(SNAP_OFF_TIA_HBLANK_CLOCKS + 1 == TWX_SNAPSHOT_V4_SIZE,
               "snapshot v4 field extents must fill the fixed wire size");
_Static_assert(SNAP_OFF_TIA_AUDIO_PHASE + 1 == SNAP_OFF_CPU,
               "TIA snapshot group must end at the CPU group");
_Static_assert(SNAP_OFF_CPU_CYCLE_COUNT + 8 == SNAP_OFF_GUEST_CLOCK,
               "CPU snapshot group must end at the scheduler group");
_Static_assert(SNAP_OFF_UNSUPPORTED_EXECUTION + 1 == SNAP_OFF_INPUT_UP,
               "scheduler snapshot group must end at input state");

static void put_u16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8u);
}

static void put_u32(uint8_t *out, uint32_t value)
{
    size_t i;
    for (i = 0u; i < 4u; ++i) {
        out[i] = (uint8_t)(value >> (8u * (unsigned int)i));
    }
}

static void put_u64(uint8_t *out, uint64_t value)
{
    size_t i;
    for (i = 0u; i < 8u; ++i) {
        out[i] = (uint8_t)(value >> (8u * (unsigned int)i));
    }
}

static uint16_t get_u16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] |
                      ((uint16_t)bytes[1] << 8u));
}

static uint32_t get_u32(const uint8_t *bytes)
{
    uint32_t value = 0u;
    size_t i;
    for (i = 0u; i < 4u; ++i) {
        value |= (uint32_t)bytes[i] << (8u * (unsigned int)i);
    }
    return value;
}

static uint64_t get_u64(const uint8_t *bytes)
{
    uint64_t value = 0u;
    size_t i;
    for (i = 0u; i < 8u; ++i) {
        value |= (uint64_t)bytes[i] << (8u * (unsigned int)i);
    }
    return value;
}

static bool profile_to_wire(twx_profile_id profile, uint32_t *wire)
{
    switch (profile) {
    case TWX_PROFILE_NTSC_DIAGNOSTIC:
        *wire = 0u;
        return true;
    case TWX_PROFILE_NTSC_COLOR:
        *wire = 1u;
        return true;
    default:
        return false;
    }
}

static bool profile_from_wire(uint32_t wire, twx_profile_id *profile)
{
    switch (wire) {
    case 0u:
        *profile = TWX_PROFILE_NTSC_DIAGNOSTIC;
        return true;
    case 1u:
        *profile = TWX_PROFILE_NTSC_COLOR;
        return true;
    default:
        return false;
    }
}

static bool board_to_wire(twx_cartridge_id board, uint32_t *wire)
{
    switch (board) {
    case TWX_CART_UNBANKED_4K: *wire = 0u; return true;
    case TWX_CART_UNBANKED_2K: *wire = 1u; return true;
    case TWX_CART_BANKED_F8_8K: *wire = 2u; return true;
    case TWX_CART_BANKED_F6_16K: *wire = 3u; return true;
    case TWX_CART_BANKED_F4_32K: *wire = 4u; return true;
    default: return false;
    }
}

static bool board_from_wire(uint32_t wire, twx_cartridge_id *board)
{
    switch (wire) {
    case 0u: *board = TWX_CART_UNBANKED_4K; return true;
    case 1u: *board = TWX_CART_UNBANKED_2K; return true;
    case 2u: *board = TWX_CART_BANKED_F8_8K; return true;
    case 3u: *board = TWX_CART_BANKED_F6_16K; return true;
    case 4u: *board = TWX_CART_BANKED_F4_32K; return true;
    default: return false;
    }
}

static bool cpu_stage_to_wire(twx_cpu_stage stage, uint8_t *wire)
{
    switch (stage) {
    case TWX_CPU_RESET: *wire = 0u; return true;
    case TWX_CPU_FETCH: *wire = 1u; return true;
    case TWX_CPU_EXECUTE: *wire = 2u; return true;
    case TWX_CPU_STOPPED: *wire = 3u; return true;
    default: return false;
    }
}

static bool cpu_stage_from_wire(uint8_t wire, twx_cpu_stage *stage)
{
    switch (wire) {
    case 0u: *stage = TWX_CPU_RESET; return true;
    case 1u: *stage = TWX_CPU_FETCH; return true;
    case 2u: *stage = TWX_CPU_EXECUTE; return true;
    case 3u: *stage = TWX_CPU_STOPPED; return true;
    default: return false;
    }
}

static void encode_audio(uint8_t *out,
                         const twx_tia_audio_channel *channel)
{
    out[0] = channel->pending_control;
    out[1] = channel->pending_frequency;
    out[2] = channel->pending_volume;
    out[3] = channel->effective_control;
    out[4] = channel->effective_frequency;
    out[5] = channel->effective_volume;
    out[6] = channel->divider;
    put_u16(out + 7u, channel->poly4_state);
    put_u16(out + 9u, channel->poly9_state);
    out[11] = channel->waveform ? 1u : 0u;
}

static void encode_player(uint8_t *out, const twx_tia_player *player)
{
    out[0] = player->phase;
    out[1] = player->old_graphics;
    out[2] = player->motion_remaining;
    out[3] = player->motion_delay;
    out[4] = player->motion_left ? 1u : 0u;
}

static void encode_object(uint8_t *out, const twx_tia_object *object)
{
    out[0] = object->phase;
    out[1] = object->motion_remaining;
    out[2] = object->motion_delay;
    out[3] = object->motion_left ? 1u : 0u;
}

static void decode_object(const uint8_t *bytes, twx_tia_object *object)
{
    object->phase = bytes[0];
    object->motion_remaining = bytes[1];
    object->motion_delay = bytes[2];
    object->motion_left = bytes[3] == 1u;
}

bool twx_snapshot_encode(const twx_machine *machine,
                         uint8_t out[TWX_SNAPSHOT_V4_SIZE])
{
    uint32_t profile_wire;
    uint32_t board_wire;
    uint8_t stage_wire;
    const twx_cpu_snapshot cpu = {
        machine != NULL ? machine->accumulator : 0u,
        machine != NULL ? machine->x_register : 0u,
        machine != NULL ? machine->y_register : 0u,
        machine != NULL ? machine->status : 0u,
        machine != NULL ? machine->stack_pointer : 0u,
        machine != NULL ? machine->program_counter : 0u,
        machine != NULL ? machine->cpu_stage : TWX_CPU_RESET,
        machine != NULL ? machine->reset_phase : 0u,
        machine != NULL ? machine->opcode : 0u,
        machine != NULL ? machine->micro_op : 0u,
        machine != NULL ? machine->operand_low : 0u,
        machine != NULL ? machine->data_latch : 0u,
        machine != NULL ? machine->address_latch : 0u,
        machine != NULL ? machine->base_address : 0u,
        machine != NULL ? machine->provisional_address : 0u,
        machine != NULL ? machine->page_crossed : false,
        machine != NULL ? machine->branch_target : 0u,
        machine != NULL ? machine->branch_page_crossed : false,
        machine != NULL ? machine->cpu_cycle_count : 0u
    };

    if (machine == NULL || out == NULL || !machine->cartridge_loaded ||
        !profile_to_wire(machine->profile_id, &profile_wire) ||
        !board_to_wire(machine->cartridge_board, &board_wire) ||
        twx_cartridge_board_find(machine->cartridge_board) == NULL ||
        machine->cartridge_size > UINT32_MAX ||
        !cpu_stage_to_wire(machine->cpu_stage, &stage_wire)) {
        return false;
    }

    memset(out, 0, TWX_SNAPSHOT_V4_SIZE);
    memcpy(out + SNAP_OFF_MAGIC, snapshot_magic, sizeof(snapshot_magic));
    put_u16(out + SNAP_OFF_VERSION, 4u);
    put_u16(out + SNAP_OFF_HEADER_SIZE, TWX_SNAPSHOT_V4_HEADER_SIZE);
    put_u32(out + SNAP_OFF_PROFILE, profile_wire);
    put_u32(out + SNAP_OFF_BOARD, board_wire);
    put_u32(out + SNAP_OFF_IMAGE_SIZE, (uint32_t)machine->cartridge_size);
    put_u32(out + SNAP_OFF_PAYLOAD_SIZE, TWX_SNAPSHOT_V4_PAYLOAD_SIZE);
    memcpy(out + SNAP_OFF_DIGEST, machine->cartridge_digest, 32u);

    memcpy(out + SNAP_OFF_RIOT_RAM, machine->riot_ram,
           sizeof(machine->riot_ram));
    out[SNAP_OFF_RIOT_PORT_A_LATCH] = machine->riot_port_a_latch;
    out[SNAP_OFF_RIOT_PORT_A_DDR] = machine->riot_port_a_ddr;
    out[SNAP_OFF_RIOT_PORT_B_LATCH] = machine->riot_port_b_latch;
    out[SNAP_OFF_RIOT_PORT_B_DDR] = machine->riot_port_b_ddr;
    out[SNAP_OFF_RIOT_TIMER_VALUE] = machine->riot_timer_value;
    put_u16(out + SNAP_OFF_RIOT_TIMER_PRESCALE,
            machine->riot_timer_prescale);
    put_u16(out + SNAP_OFF_RIOT_TIMER_PHASE, machine->riot_timer_phase);
    out[SNAP_OFF_RIOT_TIMER_RUNNING] =
        machine->riot_timer_running ? 1u : 0u;
    out[SNAP_OFF_RIOT_TIMER_INTERRUPT] =
        machine->riot_timer_interrupt_flag ? 1u : 0u;
    out[SNAP_OFF_RIOT_TIMER_UNDERFLOW] =
        machine->riot_timer_underflow_this_tick ? 1u : 0u;

    memcpy(out + SNAP_OFF_TIA_REGISTERS, machine->tia_registers,
           sizeof(machine->tia_registers));
    encode_audio(out + SNAP_OFF_TIA_AUDIO_0,
                 &machine->tia_audio_channels[0]);
    encode_audio(out + SNAP_OFF_TIA_AUDIO_1,
                 &machine->tia_audio_channels[1]);
    encode_player(out + SNAP_OFF_TIA_PLAYER_0, &machine->tia_players[0]);
    encode_player(out + SNAP_OFF_TIA_PLAYER_1, &machine->tia_players[1]);
    out[SNAP_OFF_TIA_AUDIO_PHASE] = machine->tia_audio_reference_phase;
    out[SNAP_OFF_TIA_GRAPHICS_LATCH_0] =
        machine->tia_players[0].old_graphics;
    out[SNAP_OFF_TIA_GRAPHICS_LATCH_1] =
        machine->tia_players[1].old_graphics;
    encode_object(out + SNAP_OFF_TIA_MISSILE_0,
                  &machine->tia_missiles[0]);
    encode_object(out + SNAP_OFF_TIA_MISSILE_1,
                  &machine->tia_missiles[1]);
    encode_object(out + SNAP_OFF_TIA_BALL, &machine->tia_ball);

    out[SNAP_OFF_TIA_NEW_GRAPHICS_0] = machine->tia_players[0].new_graphics;
    out[SNAP_OFF_TIA_NEW_GRAPHICS_1] = machine->tia_players[1].new_graphics;
    out[SNAP_OFF_TIA_BALL_NEW_ENABLE] = machine->tia_ball.new_enable;
    out[SNAP_OFF_TIA_BALL_OLD_ENABLE] = machine->tia_ball.old_enable;
    put_u16(out + SNAP_OFF_TIA_COLLISION_MASK, machine->tia_collisions);
    out[SNAP_OFF_TIA_HBLANK_CLOCKS] = machine->tia_hblank_clocks;

    out[SNAP_OFF_CPU_ACCUMULATOR] = cpu.accumulator;
    out[SNAP_OFF_CPU_X] = cpu.x_register;
    out[SNAP_OFF_CPU_Y] = cpu.y_register;
    out[SNAP_OFF_CPU_STATUS] = cpu.status;
    out[SNAP_OFF_CPU_STACK_POINTER] = cpu.stack_pointer;
    put_u16(out + SNAP_OFF_CPU_PROGRAM_COUNTER, cpu.program_counter);
    out[SNAP_OFF_CPU_STAGE] = stage_wire;
    out[SNAP_OFF_CPU_RESET_PHASE] = cpu.reset_phase;
    out[SNAP_OFF_CPU_OPCODE] = cpu.opcode;
    out[SNAP_OFF_CPU_MICRO_OP] = cpu.micro_op;
    out[SNAP_OFF_CPU_OPERAND_LOW] = cpu.operand_low;
    out[SNAP_OFF_CPU_DATA_LATCH] = cpu.data_latch;
    put_u16(out + SNAP_OFF_CPU_ADDRESS_LATCH, cpu.address_latch);
    put_u16(out + SNAP_OFF_CPU_BASE_ADDRESS, cpu.base_address);
    put_u16(out + SNAP_OFF_CPU_PROVISIONAL_ADDRESS,
            cpu.provisional_address);
    out[SNAP_OFF_CPU_PAGE_CROSSED] = cpu.page_crossed ? 1u : 0u;
    put_u16(out + SNAP_OFF_CPU_BRANCH_TARGET, cpu.branch_target);
    out[SNAP_OFF_CPU_BRANCH_PAGE_CROSSED] =
        cpu.branch_page_crossed ? 1u : 0u;
    put_u64(out + SNAP_OFF_CPU_CYCLE_COUNT, cpu.cycle_count);

    put_u64(out + SNAP_OFF_GUEST_CLOCK, machine->guest_color_clock);
    out[SNAP_OFF_CPU_DIVIDER] = machine->cpu_divider_phase;
    put_u16(out + SNAP_OFF_HORIZONTAL_CLOCK, machine->horizontal_clock);
    out[SNAP_OFF_WSYNC_WAIT] = machine->tia_wsync_wait ? 1u : 0u;
    put_u64(out + SNAP_OFF_FRAME_BOUNDARIES, machine->frame_boundaries);
    put_u32(out + SNAP_OFF_VSYNC_COMPLETE_LINES,
            machine->vsync_complete_lines);
    put_u32(out + SNAP_OFF_VSYNC_COLOR_LINE_STARTS,
            machine->vsync_color_line_starts);
    out[SNAP_OFF_VSYNC_LINE_HIGH] =
        machine->vsync_line_high_entire ? 1u : 0u;
    out[SNAP_OFF_UNSUPPORTED_EXECUTION] =
        machine->unsupported_execution ? 1u : 0u;

    out[SNAP_OFF_INPUT_UP] = machine->input_snapshot.joystick_up ? 1u : 0u;
    out[SNAP_OFF_INPUT_DOWN] = machine->input_snapshot.joystick_down ? 1u : 0u;
    out[SNAP_OFF_INPUT_LEFT] = machine->input_snapshot.joystick_left ? 1u : 0u;
    out[SNAP_OFF_INPUT_RIGHT] = machine->input_snapshot.joystick_right ? 1u : 0u;
    out[SNAP_OFF_INPUT_FIRE] = machine->input_snapshot.joystick_fire ? 1u : 0u;
    out[SNAP_OFF_INPUT_CONSOLE_RESET] =
        machine->input_snapshot.console_reset ? 1u : 0u;
    out[SNAP_OFF_INPUT_CONSOLE_SELECT] =
        machine->input_snapshot.console_select ? 1u : 0u;
    out[SNAP_OFF_ACTIVE_BANK] = machine->cart_state.bank;

    return true;
}

static bool canonical_boolean_fields(const uint8_t *bytes,
                                    bool has_object_state)
{
    static const uint16_t offsets[] = {
        SNAP_OFF_RIOT_TIMER_RUNNING,
        SNAP_OFF_RIOT_TIMER_INTERRUPT,
        SNAP_OFF_RIOT_TIMER_UNDERFLOW,
        SNAP_OFF_TIA_AUDIO_0 + 11,
        SNAP_OFF_TIA_AUDIO_1 + 11,
        SNAP_OFF_TIA_PLAYER_0 + 4,
        SNAP_OFF_TIA_PLAYER_1 + 4,
        SNAP_OFF_CPU_PAGE_CROSSED,
        SNAP_OFF_CPU_BRANCH_PAGE_CROSSED,
        SNAP_OFF_WSYNC_WAIT,
        SNAP_OFF_VSYNC_LINE_HIGH,
        SNAP_OFF_UNSUPPORTED_EXECUTION,
        SNAP_OFF_INPUT_UP,
        SNAP_OFF_INPUT_DOWN,
        SNAP_OFF_INPUT_LEFT,
        SNAP_OFF_INPUT_RIGHT,
        SNAP_OFF_INPUT_FIRE,
        SNAP_OFF_INPUT_CONSOLE_RESET,
        SNAP_OFF_INPUT_CONSOLE_SELECT
    };
    size_t i;

    for (i = 0u; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        if (bytes[offsets[i]] > 1u) {
            return false;
        }
    }
    if (has_object_state &&
        (bytes[SNAP_OFF_TIA_MISSILE_0 + 3] > 1u ||
         bytes[SNAP_OFF_TIA_MISSILE_1 + 3] > 1u ||
         bytes[SNAP_OFF_TIA_BALL + 3] > 1u)) {
        return false;
    }
    return true;
}

static void decode_audio(const uint8_t *bytes,
                         twx_tia_audio_channel *channel)
{
    channel->pending_control = bytes[0];
    channel->pending_frequency = bytes[1];
    channel->pending_volume = bytes[2];
    channel->effective_control = bytes[3];
    channel->effective_frequency = bytes[4];
    channel->effective_volume = bytes[5];
    channel->divider = bytes[6];
    channel->poly4_state = get_u16(bytes + 7u);
    channel->poly9_state = get_u16(bytes + 9u);
    channel->waveform = bytes[11] == 1u;
}

static void decode_player(const uint8_t *bytes, twx_tia_player *player)
{
    player->phase = bytes[0];
    player->motion_remaining = bytes[2];
    player->motion_delay = bytes[3];
    player->motion_left = bytes[4] == 1u;
}

static bool decode_cpu(const uint8_t *bytes, twx_cpu_snapshot *cpu)
{
    cpu->accumulator = bytes[SNAP_OFF_CPU_ACCUMULATOR];
    cpu->x_register = bytes[SNAP_OFF_CPU_X];
    cpu->y_register = bytes[SNAP_OFF_CPU_Y];
    cpu->status = bytes[SNAP_OFF_CPU_STATUS];
    cpu->stack_pointer = bytes[SNAP_OFF_CPU_STACK_POINTER];
    cpu->program_counter = get_u16(bytes + SNAP_OFF_CPU_PROGRAM_COUNTER);
    if (!cpu_stage_from_wire(bytes[SNAP_OFF_CPU_STAGE], &cpu->stage)) {
        return false;
    }
    cpu->reset_phase = bytes[SNAP_OFF_CPU_RESET_PHASE];
    cpu->opcode = bytes[SNAP_OFF_CPU_OPCODE];
    cpu->micro_op = bytes[SNAP_OFF_CPU_MICRO_OP];
    cpu->operand_low = bytes[SNAP_OFF_CPU_OPERAND_LOW];
    cpu->data_latch = bytes[SNAP_OFF_CPU_DATA_LATCH];
    cpu->address_latch = get_u16(bytes + SNAP_OFF_CPU_ADDRESS_LATCH);
    cpu->base_address = get_u16(bytes + SNAP_OFF_CPU_BASE_ADDRESS);
    cpu->provisional_address =
        get_u16(bytes + SNAP_OFF_CPU_PROVISIONAL_ADDRESS);
    cpu->page_crossed = bytes[SNAP_OFF_CPU_PAGE_CROSSED] == 1u;
    cpu->branch_target = get_u16(bytes + SNAP_OFF_CPU_BRANCH_TARGET);
    cpu->branch_page_crossed =
        bytes[SNAP_OFF_CPU_BRANCH_PAGE_CROSSED] == 1u;
    cpu->cycle_count = get_u64(bytes + SNAP_OFF_CPU_CYCLE_COUNT);
    return true;
}

static bool decode_candidate(const uint8_t *bytes,
                             twx_profile_id profile,
                             bool has_graphics_latches,
                             bool has_object_state,
                             bool has_format4_state,
                             twx_snapshot_candidate *candidate)
{
    if (!canonical_boolean_fields(bytes, has_object_state)) {
        return false;
    }
    memcpy(candidate->riot_ram, bytes + SNAP_OFF_RIOT_RAM,
           sizeof(candidate->riot_ram));
    candidate->riot_port_a_latch = bytes[SNAP_OFF_RIOT_PORT_A_LATCH];
    candidate->riot_port_a_ddr = bytes[SNAP_OFF_RIOT_PORT_A_DDR];
    candidate->riot_port_b_latch = bytes[SNAP_OFF_RIOT_PORT_B_LATCH];
    candidate->riot_port_b_ddr = bytes[SNAP_OFF_RIOT_PORT_B_DDR];
    candidate->riot_timer_value = bytes[SNAP_OFF_RIOT_TIMER_VALUE];
    candidate->riot_timer_prescale =
        get_u16(bytes + SNAP_OFF_RIOT_TIMER_PRESCALE);
    candidate->riot_timer_phase =
        get_u16(bytes + SNAP_OFF_RIOT_TIMER_PHASE);
    candidate->riot_timer_running =
        bytes[SNAP_OFF_RIOT_TIMER_RUNNING] == 1u;
    candidate->riot_timer_interrupt_flag =
        bytes[SNAP_OFF_RIOT_TIMER_INTERRUPT] == 1u;
    candidate->riot_timer_underflow_this_tick =
        bytes[SNAP_OFF_RIOT_TIMER_UNDERFLOW] == 1u;

    memcpy(candidate->tia_registers, bytes + SNAP_OFF_TIA_REGISTERS,
           sizeof(candidate->tia_registers));
    decode_audio(bytes + SNAP_OFF_TIA_AUDIO_0,
                 &candidate->tia_audio_channels[0]);
    decode_audio(bytes + SNAP_OFF_TIA_AUDIO_1,
                 &candidate->tia_audio_channels[1]);
    decode_player(bytes + SNAP_OFF_TIA_PLAYER_0,
                  &candidate->tia_players[0]);
    decode_player(bytes + SNAP_OFF_TIA_PLAYER_1,
                  &candidate->tia_players[1]);
    {
        size_t i;
        for (i = 0u; i < 2u; i++) {
            twx_tia_player *player = &candidate->tia_players[i];
            /* Formats 1-3 never store the new latch: it is the GRP register
             * itself. Format 4 carries it explicitly. Formats 2-4 store the
             * displayed old latch; format 1 has no latch field, so seed it
             * from the delayed byte when VDEL selects old and from GRP
             * otherwise. The Diagnostic profile never displays the player
             * latch, and its GRP writes do not update the latch, so a legacy
             * record can carry a nonzero GRP with an unused latch; seed both
             * latches zero there rather than rejecting a valid diagnostic
             * image. */
            player->new_graphics =
                has_format4_state
                    ? bytes[i == 0u ? SNAP_OFF_TIA_NEW_GRAPHICS_0
                                    : SNAP_OFF_TIA_NEW_GRAPHICS_1]
                    : (profile == TWX_PROFILE_NTSC_DIAGNOSTIC
                           ? 0u
                           : candidate->tia_registers[0x1bu + i]);
            if (has_graphics_latches) {
                player->old_graphics =
                    bytes[i == 0u ? SNAP_OFF_TIA_GRAPHICS_LATCH_0
                                  : SNAP_OFF_TIA_GRAPHICS_LATCH_1];
            } else if (profile == TWX_PROFILE_NTSC_DIAGNOSTIC) {
                player->old_graphics = 0u;
            } else {
                const uint8_t delayed =
                    bytes[SNAP_OFF_TIA_PLAYER_0 + 1u + i * 5u];
                player->old_graphics =
                    (candidate->tia_registers[0x25u + i] & 1u) != 0u
                        ? delayed
                        : candidate->tia_registers[0x1bu + i];
            }
        }
    }
    /* The ball enable pair is not serialized before format 4; formats 1-3
     * seed both latches from ENABL so restore is deterministic. Format 4
     * carries the new and old latches exactly. */
    if (has_format4_state) {
        candidate->tia_ball.new_enable = bytes[SNAP_OFF_TIA_BALL_NEW_ENABLE];
        candidate->tia_ball.old_enable = bytes[SNAP_OFF_TIA_BALL_OLD_ENABLE];
        candidate->tia_collisions = get_u16(bytes + SNAP_OFF_TIA_COLLISION_MASK);
        candidate->tia_hblank_clocks = bytes[SNAP_OFF_TIA_HBLANK_CLOCKS];
    } else {
        candidate->tia_ball.new_enable = candidate->tia_registers[0x1fu];
        candidate->tia_ball.old_enable = candidate->tia_registers[0x1fu];
        /* Collision latches are not serialized before format 4. The single
         * auditable seed is the aggregate zero-initialization of `candidate`
         * in twx_snapshot_decode, which leaves them all-clear as policy. */
        candidate->tia_collisions = 0u;
        candidate->tia_hblank_clocks = (uint8_t)TWX_HBLANK_COLOR_CLOCKS;
    }
    if (has_object_state) {
        decode_object(bytes + SNAP_OFF_TIA_MISSILE_0,
                      &candidate->tia_missiles[0]);
        decode_object(bytes + SNAP_OFF_TIA_MISSILE_1,
                      &candidate->tia_missiles[1]);
        decode_object(bytes + SNAP_OFF_TIA_BALL, &candidate->tia_ball);
    }
    candidate->tia_audio_reference_phase = bytes[SNAP_OFF_TIA_AUDIO_PHASE];

    if (!decode_cpu(bytes, &candidate->cpu)) {
        return false;
    }
    candidate->guest_color_clock = get_u64(bytes + SNAP_OFF_GUEST_CLOCK);
    candidate->cpu_divider_phase = bytes[SNAP_OFF_CPU_DIVIDER];
    candidate->horizontal_clock = get_u16(bytes + SNAP_OFF_HORIZONTAL_CLOCK);
    candidate->tia_wsync_wait = bytes[SNAP_OFF_WSYNC_WAIT] == 1u;
    candidate->frame_boundaries =
        get_u64(bytes + SNAP_OFF_FRAME_BOUNDARIES);
    candidate->vsync_complete_lines =
        get_u32(bytes + SNAP_OFF_VSYNC_COMPLETE_LINES);
    candidate->vsync_color_line_starts =
        get_u32(bytes + SNAP_OFF_VSYNC_COLOR_LINE_STARTS);
    candidate->vsync_line_high_entire =
        bytes[SNAP_OFF_VSYNC_LINE_HIGH] == 1u;
    candidate->unsupported_execution =
        bytes[SNAP_OFF_UNSUPPORTED_EXECUTION] == 1u;

    candidate->input_snapshot.joystick_up = bytes[SNAP_OFF_INPUT_UP] == 1u;
    candidate->input_snapshot.joystick_down = bytes[SNAP_OFF_INPUT_DOWN] == 1u;
    candidate->input_snapshot.joystick_left = bytes[SNAP_OFF_INPUT_LEFT] == 1u;
    candidate->input_snapshot.joystick_right = bytes[SNAP_OFF_INPUT_RIGHT] == 1u;
    candidate->input_snapshot.joystick_fire = bytes[SNAP_OFF_INPUT_FIRE] == 1u;
    candidate->input_snapshot.console_reset =
        bytes[SNAP_OFF_INPUT_CONSOLE_RESET] == 1u;
    candidate->input_snapshot.console_select =
        bytes[SNAP_OFF_INPUT_CONSOLE_SELECT] == 1u;
    candidate->active_bank = bytes[SNAP_OFF_ACTIVE_BANK];

    return true;
}

static bool timer_state_valid(const twx_snapshot_candidate *candidate)
{
    if (!candidate->riot_timer_running) {
        return candidate->riot_timer_value == 0u &&
               candidate->riot_timer_prescale == 0u &&
               candidate->riot_timer_phase == 0u &&
               !candidate->riot_timer_interrupt_flag &&
               !candidate->riot_timer_underflow_this_tick;
    }
    if (candidate->riot_timer_prescale != 1u &&
        candidate->riot_timer_prescale != 8u &&
        candidate->riot_timer_prescale != 64u &&
        candidate->riot_timer_prescale != 1024u) {
        return false;
    }
    if (candidate->riot_timer_phase == 0u ||
        candidate->riot_timer_phase > candidate->riot_timer_prescale) {
        return false;
    }
    if (candidate->riot_timer_interrupt_flag &&
        candidate->riot_timer_prescale != 1u) {
        return false;
    }
    return !candidate->riot_timer_underflow_this_tick ||
           (candidate->riot_timer_interrupt_flag &&
            candidate->riot_timer_value == 0xffu &&
            candidate->riot_timer_phase == 1u);
}

static bool audio_mode_supported(twx_profile_id profile,
                                 uint8_t control,
                                 uint8_t volume)
{
    if (control == 0u) {
        return volume == 0u;
    }
    if (control == 4u) {
        return true;
    }
    return profile == TWX_PROFILE_NTSC_COLOR &&
           (control == 1u || control == 8u);
}

static bool audio_channel_state_valid(twx_profile_id profile,
                                      size_t index,
                                      const twx_snapshot_candidate *candidate)
{
    const twx_tia_audio_channel *channel =
        &candidate->tia_audio_channels[index];
    const uint8_t control_register =
        candidate->tia_registers[0x15u + index];
    const uint8_t frequency_register =
        candidate->tia_registers[0x17u + index];
    const uint8_t volume_register =
        candidate->tia_registers[0x19u + index];

    if (channel->pending_control > 15u ||
        channel->pending_frequency > 31u ||
        channel->pending_volume > 15u ||
        channel->effective_control > 15u ||
        channel->effective_frequency > 31u ||
        channel->effective_volume > 15u || channel->divider > 31u ||
        channel->poly4_state == 0u || channel->poly4_state > 15u ||
        channel->poly9_state == 0u || channel->poly9_state > 511u) {
        return false;
    }
    if (channel->pending_control != (uint8_t)(control_register & 0x0fu) ||
        channel->pending_frequency != (uint8_t)(frequency_register & 0x1fu) ||
        channel->pending_volume != (uint8_t)(volume_register & 0x0fu)) {
        return false;
    }
    if (profile == TWX_PROFILE_NTSC_DIAGNOSTIC &&
        (channel->poly4_state != 15u || channel->poly9_state != 511u)) {
        return false;
    }
    return true;
}

static bool player_state_valid(twx_profile_id profile,
                               const twx_tia_player *player)
{
    if (profile == TWX_PROFILE_NTSC_DIAGNOSTIC) {
        return player->phase == 0u && player->old_graphics == 0u &&
               player->motion_remaining == 0u && player->motion_delay == 0u &&
               !player->motion_left;
    }
    return player->phase < 160u && player->motion_remaining <= 8u &&
           player->motion_delay <= 3u;
}

static bool object_state_valid(twx_profile_id profile,
                               const twx_tia_object *object)
{
    if (profile == TWX_PROFILE_NTSC_DIAGNOSTIC) {
        return object->phase == 0u && object->motion_remaining == 0u &&
               object->motion_delay == 0u && !object->motion_left;
    }
    return object->phase < 160u && object->motion_remaining <= 8u &&
           object->motion_delay <= 3u;
}

static bool observer_state_valid(twx_profile_id profile,
                                 const twx_snapshot_candidate *candidate)
{
    /* CPU bus writes happen after the TIA tick for a color clock. The current
     * register can therefore reflect a VSYNC edge newer than the whole-line
     * latch or the observer counter. Preserve only the profile's inactive
     * counter and saturation bounds; cross-field equality would reject real
     * post-write boundaries. */
    if (profile == TWX_PROFILE_NTSC_DIAGNOSTIC) {
        return candidate->vsync_color_line_starts == 0u &&
               candidate->vsync_complete_lines <= 3u;
    }
    return candidate->vsync_complete_lines == 0u &&
           candidate->vsync_color_line_starts <= 3u;
}

static bool format4_producible_state_valid(
    twx_profile_id profile,
    const twx_snapshot_candidate *candidate)
{
    size_t i;

    /* Formats 1-3 legacy seeding seeds these appended fields within the bounds
     * below, so this call is behaviorally a no-op for them. Only a format-4
     * record can carry an out-of-domain value. */
    if (profile == TWX_PROFILE_NTSC_DIAGNOSTIC) {
        /* Diagnostic never latches collisions, never extends the comb and never
         * updates the new-graphics latch; restart and legacy seeding both leave
         * these fields at their reset values. */
        return candidate->tia_collisions == 0u &&
               candidate->tia_hblank_clocks ==
                   (uint8_t)TWX_HBLANK_COLOR_CLOCKS &&
               candidate->tia_players[0].new_graphics == 0u &&
               candidate->tia_players[1].new_graphics == 0u;
    }

    /* Color writes each new latch and its raw register in the same TIA write;
     * restart and legacy seeding zero or copy them consistently. */
    for (i = 0u; i < 2u; ++i) {
        if (candidate->tia_players[i].new_graphics !=
            candidate->tia_registers[0x1bu + i]) {
            return false;
        }
    }
    return candidate->tia_ball.new_enable ==
           candidate->tia_registers[0x1fu];
}

static bool candidate_state_valid(const twx_machine *machine,
                                  const twx_cartridge_board *board,
                                  const twx_snapshot_candidate *candidate)
{
    const bool audio_stop = candidate->unsupported_execution &&
                            candidate->cpu.stage != TWX_CPU_STOPPED;
    const size_t window_size =
        board->image_size < TWX_ROM_SIZE ? board->image_size : TWX_ROM_SIZE;
    const size_t bank_offset = (size_t)candidate->active_bank * TWX_ROM_SIZE;
    size_t i;
    bool any_unsupported_effective_audio = false;

    if (!timer_state_valid(candidate) ||
        candidate->horizontal_clock >= TWX_COLOR_CLOCKS_PER_LINE ||
        (candidate->tia_collisions & (uint16_t)~0x7fffu) != 0u ||
        (candidate->tia_hblank_clocks != TWX_HBLANK_COLOR_CLOCKS &&
         candidate->tia_hblank_clocks != 76u) ||
        candidate->cpu_divider_phase > 2u ||
        candidate->tia_audio_reference_phase >= 114u ||
        candidate->horizontal_clock !=
            candidate->guest_color_clock % TWX_COLOR_CLOCKS_PER_LINE ||
        candidate->tia_audio_reference_phase !=
            candidate->guest_color_clock % 114u ||
        candidate->frame_boundaries > candidate->guest_color_clock / 456u ||
        candidate->active_bank >= board->bank_count ||
        bank_offset > board->image_size ||
        window_size > board->image_size - bank_offset ||
        !twx_cpu_snapshot_valid(&candidate->cpu,
                                candidate->unsupported_execution) ||
        !observer_state_valid(machine->profile_id, candidate) ||
        !format4_producible_state_valid(machine->profile_id, candidate)) {
        return false;
    }

    for (i = 0u; i < 2u; ++i) {
        const twx_tia_audio_channel *channel =
            &candidate->tia_audio_channels[i];
        if (!audio_channel_state_valid(machine->profile_id, i, candidate) ||
            !player_state_valid(machine->profile_id,
                                &candidate->tia_players[i]) ||
            !object_state_valid(machine->profile_id,
                                &candidate->tia_missiles[i])) {
            return false;
        }
        if (!audio_mode_supported(machine->profile_id,
                                  channel->effective_control,
                                  channel->effective_volume)) {
            any_unsupported_effective_audio = true;
        }
    }
    if (!object_state_valid(machine->profile_id, &candidate->tia_ball)) {
        return false;
    }

    if (audio_stop) {
        if (!any_unsupported_effective_audio ||
            candidate->guest_color_clock < 114u ||
            candidate->guest_color_clock % 114u != 0u ||
            candidate->cpu_divider_phase != 2u ||
            candidate->tia_audio_reference_phase != 0u ||
            candidate->cpu.cycle_count !=
                candidate->guest_color_clock / 3u - 1u) {
            return false;
        }
        for (i = 0u; i < 2u; ++i) {
            const twx_tia_audio_channel *channel =
                &candidate->tia_audio_channels[i];
            if (channel->effective_control != channel->pending_control ||
                channel->effective_frequency != channel->pending_frequency ||
                channel->effective_volume != channel->pending_volume) {
                return false;
            }
        }
    } else {
        if (any_unsupported_effective_audio ||
            candidate->cpu_divider_phase !=
                candidate->guest_color_clock % 3u ||
            candidate->cpu.cycle_count != candidate->guest_color_clock / 3u) {
            return false;
        }
    }

    /* These constants are reset seeds and remain unchanged in Diagnostic;
     * Color advances them only through the production audio edge. */
    if (machine->profile_id == TWX_PROFILE_NTSC_DIAGNOSTIC &&
        (candidate->tia_players[0].phase != 0u ||
         candidate->tia_players[1].phase != 0u ||
         candidate->tia_missiles[0].phase != 0u ||
         candidate->tia_missiles[1].phase != 0u ||
         candidate->tia_ball.phase != 0u)) {
        return false;
    }
    return true;
}

static void apply_candidate(twx_machine *machine,
                            const twx_snapshot_candidate *candidate)
{
    size_t i;

    memcpy(machine->riot_ram, candidate->riot_ram,
           sizeof(machine->riot_ram));
    machine->riot_port_a_latch = candidate->riot_port_a_latch;
    machine->riot_port_a_ddr = candidate->riot_port_a_ddr;
    machine->riot_port_b_latch = candidate->riot_port_b_latch;
    machine->riot_port_b_ddr = candidate->riot_port_b_ddr;
    machine->riot_timer_value = candidate->riot_timer_value;
    machine->riot_timer_prescale = candidate->riot_timer_prescale;
    machine->riot_timer_phase = candidate->riot_timer_phase;
    machine->riot_timer_running = candidate->riot_timer_running;
    machine->riot_timer_interrupt_flag = candidate->riot_timer_interrupt_flag;
    machine->riot_timer_underflow_this_tick =
        candidate->riot_timer_underflow_this_tick;

    memcpy(machine->tia_registers, candidate->tia_registers,
           sizeof(machine->tia_registers));
    for (i = 0u; i < 2u; ++i) {
        machine->tia_audio_channels[i] = candidate->tia_audio_channels[i];
        machine->tia_players[i] = candidate->tia_players[i];
        machine->tia_missiles[i] = candidate->tia_missiles[i];
    }
    machine->tia_ball = candidate->tia_ball;
    machine->tia_collisions = candidate->tia_collisions;
    machine->tia_audio_reference_phase =
        candidate->tia_audio_reference_phase;

    machine->accumulator = candidate->cpu.accumulator;
    machine->x_register = candidate->cpu.x_register;
    machine->y_register = candidate->cpu.y_register;
    machine->status = candidate->cpu.status;
    machine->stack_pointer = candidate->cpu.stack_pointer;
    machine->program_counter = candidate->cpu.program_counter;
    machine->cpu_stage = candidate->cpu.stage;
    machine->reset_phase = candidate->cpu.reset_phase;
    machine->opcode = candidate->cpu.opcode;
    machine->micro_op = candidate->cpu.micro_op;
    machine->operand_low = candidate->cpu.operand_low;
    machine->data_latch = candidate->cpu.data_latch;
    machine->address_latch = candidate->cpu.address_latch;
    machine->base_address = candidate->cpu.base_address;
    machine->provisional_address = candidate->cpu.provisional_address;
    machine->page_crossed = candidate->cpu.page_crossed;
    machine->branch_target = candidate->cpu.branch_target;
    machine->branch_page_crossed = candidate->cpu.branch_page_crossed;
    machine->cpu_cycle_count = candidate->cpu.cycle_count;

    machine->guest_color_clock = candidate->guest_color_clock;
    machine->cpu_divider_phase = candidate->cpu_divider_phase;
    machine->horizontal_clock = candidate->horizontal_clock;
    /* Format 4 carries the transient comb; formats 1-3 seed 68 so a restore
     * cannot inherit a stale comb from the live machine. */
    machine->tia_hblank_clocks = candidate->tia_hblank_clocks;
    machine->tia_wsync_wait = candidate->tia_wsync_wait;
    machine->frame_boundaries = candidate->frame_boundaries;
    machine->vsync_complete_lines = candidate->vsync_complete_lines;
    machine->vsync_color_line_starts = candidate->vsync_color_line_starts;
    machine->vsync_line_high_entire = candidate->vsync_line_high_entire;
    machine->unsupported_execution = candidate->unsupported_execution;
    machine->input_snapshot = candidate->input_snapshot;

    machine->cart_state.bank = candidate->active_bank;
    machine->cart_state.bank_offset =
        (uint16_t)((size_t)candidate->active_bank * TWX_ROM_SIZE);
}

twx_snapshot_result twx_snapshot_decode(twx_machine *machine,
                                        const uint8_t *bytes,
                                        size_t size)
{
    twx_profile_id snapshot_profile;
    twx_cartridge_id snapshot_board;
    const twx_cartridge_board *board;
    twx_snapshot_candidate candidate = {0};
    uint16_t version;
    uint32_t expected_payload;
    bool has_graphics_latches;
    bool has_object_state;
    bool has_format4_state;
    uint32_t wire_profile;
    uint32_t wire_board;

    /* Extent is the first format gate; do not inspect a shorter or longer
     * caller span. */
    if (size != TWX_SNAPSHOT_V1_SIZE && size != TWX_SNAPSHOT_V2_SIZE &&
        size != TWX_SNAPSHOT_V3_SIZE && size != TWX_SNAPSHOT_V4_SIZE) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }
    if (machine == NULL || bytes == NULL) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }
    if (memcmp(bytes + SNAP_OFF_MAGIC, snapshot_magic,
               sizeof(snapshot_magic)) != 0) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }
    version = get_u16(bytes + SNAP_OFF_VERSION);
    if (version == 1u) {
        if (size != TWX_SNAPSHOT_V1_SIZE) {
            return TWX_SNAPSHOT_RESULT_INVALID;
        }
        expected_payload = TWX_SNAPSHOT_V1_PAYLOAD_SIZE;
        has_graphics_latches = false;
        has_object_state = false;
        has_format4_state = false;
    } else if (version == 2u) {
        if (size != TWX_SNAPSHOT_V2_SIZE) {
            return TWX_SNAPSHOT_RESULT_INVALID;
        }
        expected_payload = TWX_SNAPSHOT_V2_PAYLOAD_SIZE;
        has_graphics_latches = true;
        has_object_state = false;
        has_format4_state = false;
    } else if (version == 3u) {
        if (size != TWX_SNAPSHOT_V3_SIZE) {
            return TWX_SNAPSHOT_RESULT_INVALID;
        }
        expected_payload = TWX_SNAPSHOT_V3_PAYLOAD_SIZE;
        has_graphics_latches = true;
        has_object_state = true;
        has_format4_state = false;
    } else if (version == 4u) {
        if (size != TWX_SNAPSHOT_V4_SIZE) {
            return TWX_SNAPSHOT_RESULT_INVALID;
        }
        expected_payload = TWX_SNAPSHOT_V4_PAYLOAD_SIZE;
        has_graphics_latches = true;
        has_object_state = true;
        has_format4_state = true;
    } else {
        return TWX_SNAPSHOT_RESULT_UNSUPPORTED_VERSION;
    }
    if (get_u16(bytes + SNAP_OFF_HEADER_SIZE) !=
            TWX_SNAPSHOT_V4_HEADER_SIZE ||
        get_u32(bytes + SNAP_OFF_RESERVED) != 0u ||
        get_u32(bytes + SNAP_OFF_PAYLOAD_SIZE) !=
            expected_payload) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }
    wire_profile = get_u32(bytes + SNAP_OFF_PROFILE);
    wire_board = get_u32(bytes + SNAP_OFF_BOARD);
    if (!profile_from_wire(wire_profile, &snapshot_profile) ||
        !board_from_wire(wire_board, &snapshot_board)) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }
    board = twx_cartridge_board_find(snapshot_board);
    if (board == NULL) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }
    if (!machine->cartridge_loaded ||
        snapshot_profile != machine->profile_id ||
        snapshot_board != machine->cartridge_board ||
        get_u32(bytes + SNAP_OFF_IMAGE_SIZE) != machine->cartridge_size ||
        memcmp(bytes + SNAP_OFF_DIGEST, machine->cartridge_digest, 32u) != 0) {
        return TWX_SNAPSHOT_RESULT_MISMATCH;
    }
    if (board->image_size != machine->cartridge_size ||
        !decode_candidate(bytes, snapshot_profile, has_graphics_latches,
                          has_object_state, has_format4_state, &candidate)) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }
    if (!candidate_state_valid(machine, board, &candidate)) {
        return TWX_SNAPSHOT_RESULT_INVALID;
    }

    /* No failure path remains after this single validated commit boundary. */
    apply_candidate(machine, &candidate);
    return TWX_SNAPSHOT_RESULT_OK;
}
