#ifndef TWENTYSIXHUNDO_INTERNAL_H
#define TWENTYSIXHUNDO_INTERNAL_H

#include "twentysixhundo/twentysixhundo.h"

enum {
    TWX_ROM_SIZE = 4096,
    TWX_ROM_2K_SIZE = 2048,
    TWX_MAX_CARTRIDGE_ROM = 32768,
    TWX_RIOT_RAM_SIZE = 128,
    TWX_TIA_REGISTER_COUNT = 64,
    TWX_COLOR_CLOCKS_PER_LINE = 228,
    TWX_HBLANK_COLOR_CLOCKS = 68,
    TWX_MAX_ADVANCE_COLOR_CLOCKS = 65536,
    /* NTSC resampler denominator (528,000 per color clock). The live format-5
     * resample_phase bound is the machine's cached audio_denominator; PAL's is
     * 39,015,834. This enum value is the NTSC row's pair and an assert input. */
    TWX_AUDIO_RESAMPLE_DENOMINATOR = 39375000,
    /* Phase 39 output-stage constants. One authoritative definition site: the
     * core and its tests read these here; no translation unit redefines them. */
    TWX_AUDIO_RESAMPLE_STEP = 528000,
    TWX_AUDIO_RESAMPLE_PHASES = 64,
    TWX_AUDIO_RESAMPLE_TAPS = 16,
    /* Q23 kernel/ring scale and the per-channel level gain. A push level is
     * the sum of the two 4-bit TIA channel levels, so production passes 0..30;
     * the internal clip-control lane drives the seam at 60. push() clamps
     * above TWX_AUDIO_LEVEL_MAX so a future caller cannot overflow int64. */
    TWX_AUDIO_Q23 = 8388608,
    TWX_AUDIO_LEVEL_GAIN = 612,
    TWX_AUDIO_LEVEL_MAX = 60,
    /* Per-call PCM scratch capacity. ceil(65,536 * 528,000 / 39,375,000) is
     * 879 (NTSC) and ceil(65,536 * 528,000 / 39,015,834) is 887 (PAL); 1,024
     * leaves margin and is asserted in src/audio_output.c. */
    TWX_AUDIO_PCM_CAPACITY = 1024
};

/* Ownership canary for caller-supplied diagnostics storage. The core owns the
 * value; a mismatch means the record was not initialized by this build and the
 * core must not write through it. */
enum { TWX_DIAGNOSTICS_CANARY = 0x54575844u };

enum {
    TWX_SNAPSHOT_V1_HEADER_SIZE = 64,
    TWX_SNAPSHOT_V1_PAYLOAD_SIZE = 308,
    TWX_SNAPSHOT_V1_SIZE =
        TWX_SNAPSHOT_V1_HEADER_SIZE + TWX_SNAPSHOT_V1_PAYLOAD_SIZE,
    TWX_SNAPSHOT_V2_HEADER_SIZE = 64,
    TWX_SNAPSHOT_V2_PAYLOAD_SIZE = 310,
    TWX_SNAPSHOT_V2_SIZE =
        TWX_SNAPSHOT_V2_HEADER_SIZE + TWX_SNAPSHOT_V2_PAYLOAD_SIZE,
    TWX_SNAPSHOT_V3_HEADER_SIZE = 64,
    TWX_SNAPSHOT_V3_PAYLOAD_SIZE = 322,
    TWX_SNAPSHOT_V3_SIZE =
        TWX_SNAPSHOT_V3_HEADER_SIZE + TWX_SNAPSHOT_V3_PAYLOAD_SIZE,
    TWX_SNAPSHOT_V4_HEADER_SIZE = 64,
    TWX_SNAPSHOT_V4_PAYLOAD_SIZE = 329,
    TWX_SNAPSHOT_V4_SIZE =
        TWX_SNAPSHOT_V4_HEADER_SIZE + TWX_SNAPSHOT_V4_PAYLOAD_SIZE,
    TWX_SNAPSHOT_V5_HEADER_SIZE = 64,
    TWX_SNAPSHOT_V5_PAYLOAD_SIZE = 497,
    TWX_SNAPSHOT_V5_SIZE =
        TWX_SNAPSHOT_V5_HEADER_SIZE + TWX_SNAPSHOT_V5_PAYLOAD_SIZE,
    TWX_SNAPSHOT_V6_HEADER_SIZE = 64,
    TWX_SNAPSHOT_V6_PAYLOAD_SIZE = 498,
    TWX_SNAPSHOT_V6_SIZE =
        TWX_SNAPSHOT_V6_HEADER_SIZE + TWX_SNAPSHOT_V6_PAYLOAD_SIZE,
    TWX_SNAPSHOT_V8_HEADER_SIZE = 64,
    TWX_SNAPSHOT_V8_PAYLOAD_SIZE = 628,
    TWX_SNAPSHOT_V8_SIZE = TWX_SNAPSHOT_V8_HEADER_SIZE + TWX_SNAPSHOT_V8_PAYLOAD_SIZE,
    /* Current-wire aliases derived from format 8. The legacy names above keep
     * their format-specific meaning; these aliases name the record this build
     * writes and sizes every caller buffer. */
    TWX_SNAPSHOT_HEADER_SIZE = TWX_SNAPSHOT_V8_HEADER_SIZE,
    TWX_SNAPSHOT_PAYLOAD_SIZE = TWX_SNAPSHOT_V8_PAYLOAD_SIZE,
    TWX_SNAPSHOT_SIZE = TWX_SNAPSHOT_V8_SIZE
};
_Static_assert(TWX_SNAPSHOT_V1_SIZE == 372,
               "snapshot format 1 extent is fixed at 372 bytes");
_Static_assert(TWX_SNAPSHOT_V2_SIZE == 374,
               "snapshot format 2 extent is fixed at 374 bytes");
_Static_assert(TWX_SNAPSHOT_V3_SIZE == 386,
               "snapshot format 3 extent is fixed at 386 bytes");
_Static_assert(TWX_SNAPSHOT_V4_SIZE == 393,
               "snapshot format 4 extent is fixed at 393 bytes");
_Static_assert(TWX_SNAPSHOT_V5_SIZE == 561,
               "snapshot format 5 extent is fixed at 561 bytes");
_Static_assert(TWX_SNAPSHOT_V6_SIZE == 562,
               "snapshot format 6 extent is fixed at 562 bytes");
_Static_assert(TWX_SNAPSHOT_V8_SIZE == 692, "snapshot format 8 extent is fixed at 692 bytes");
_Static_assert(TWX_SNAPSHOT_SIZE == TWX_SNAPSHOT_V8_SIZE, "current snapshot extent");

/* Phase 57 profile identity. The capability flags name the behaviour class
 * each former profile-equality site asks about: the full object/colour path
 * or the thin Diagnostic path. The wire constant is an enum constant so the
 * pinning asserts below are constant expressions. */
#define TWX_PROFILE_CAP_COLOR_OBJECTS   (1u << 0)
#define TWX_PROFILE_CAP_DIAGNOSTIC_PATH (1u << 1)

/* Snapshot wire values, one per profile row. The row table in src/profile.c
 * and the version x profile domain table in src/snapshot.c both read these
 * names, so a wire change updates one definition instead of silently
 * desynchronizing the two. */
enum {
    TWX_PROFILE_WIRE_NTSC_DIAGNOSTIC = 0u,
    TWX_PROFILE_WIRE_NTSC_COLOR = 1u,
    TWX_PROFILE_WIRE_PAL_COLOR = 2u
};

/* One row per TWX_PROFILE_LIST entry. This is a table length, never a profile
 * id and never a twx_profile_id value (the public enum has no count sentinel;
 * value 3 is the test sentinel). */
enum {
    TWX_PROFILE_ROW_TABLE_LENGTH = 0
#define TWX_PROFILE_ROW_COUNT_ENTRY(name, value) + 1
    TWX_PROFILE_LIST(TWX_PROFILE_ROW_COUNT_ENTRY)
#undef TWX_PROFILE_ROW_COUNT_ENTRY
};

_Static_assert(TWX_PROFILE_PAL_COLOR == 2,
               "PAL profile id is a published wire identity");
_Static_assert(TWX_PROFILE_WIRE_PAL_COLOR == 2u,
               "PAL wire value is a published contract");
_Static_assert(TWX_PROFILE_WIRE_PAL_COLOR == (uint32_t)TWX_PROFILE_PAL_COLOR,
               "wire value and enumerator must not diverge");
_Static_assert(TWX_PROFILE_WIRE_NTSC_DIAGNOSTIC ==
                   (uint32_t)TWX_PROFILE_NTSC_DIAGNOSTIC,
               "NTSC diagnostic wire value and enumerator must not diverge");
_Static_assert(TWX_PROFILE_WIRE_NTSC_COLOR ==
                   (uint32_t)TWX_PROFILE_NTSC_COLOR,
               "NTSC color wire value and enumerator must not diverge");

typedef enum twx_cpu_stage {
    TWX_CPU_RESET,
    TWX_CPU_FETCH,
    TWX_CPU_EXECUTE,
    TWX_CPU_STOPPED
} twx_cpu_stage;

typedef enum twx_bus_device {
    TWX_BUS_TIA,
    TWX_BUS_RIOT_RAM,
    TWX_BUS_RIOT_IO,
    TWX_BUS_CARTRIDGE
} twx_bus_device;

typedef struct twx_bus_trace_record {
    uint64_t cycle;
    uint16_t address;
    uint8_t value;
    twx_bus_device device;
    bool write;
} twx_bus_trace_record;

/* Phase 41 opt-in PC ring bus trace. This is deliberately a separate switch
 * and record from TWX_TEST_TRACE: the linear 4,096-entry test trace keeps its
 * exact-count semantics and is never modified. The ring retains the newest
 * TWX_PC_TRACE_CAPACITY accesses and returns them oldest-to-newest through the
 * accessors. It is transient test state, never read by emulation logic and
 * never serialized into the format-5 snapshot wire. */
#define TWX_PC_TRACE_CAPACITY 8192u

typedef struct twx_pc_trace_record {
    uint64_t guest_color_clock;
    uint16_t pc;
    uint16_t address;
    uint8_t value;
    twx_bus_device device;
    bool write;
} twx_pc_trace_record;

typedef struct twx_tia_audio_channel {
    uint8_t pending_control;
    uint8_t pending_frequency;
    uint8_t pending_volume;
    uint8_t effective_control;
    uint8_t effective_frequency;
    uint8_t effective_volume;
    /* Format-4 compatibility state. The documented generator no longer drives
     * these; they stay at their reset seeds and are serialized unchanged. */
    uint8_t divider;
    uint16_t poly4_state;
    uint16_t poly9_state;
    bool waveform;
    /* Format-5 documented TIA audio-generator state (Phase 38 populates).
     * Whole-byte domains: 5-bit divider count and noise register, 4-bit pulse
     * register, canonical boolean delay bits and the AUDC-selected latch.
     *
     * divider_count: 5-bit modulo-32 AUDF counter. Updated at phase A:
     *   compare-first; clear on equality with effective_frequency, else
     *   (divider_count + 1) & 31.
     * noise_register: 5-bit poly5 register. Updated at an enabled phase B:
     *   ((noise_register << 1) | noise_input) & 31, inputs read pre-shift.
     * pulse_register: 4-bit poly4 register, output bit 3. Updated at an
     *   enabled phase B: ((pulse_register << 1) | pulse_input) & 15 when
     *   audc_latch is set; otherwise unchanged. Inputs read pre-shift.
     * divider_preres: divider pre-reset latch. Updated at phase A to the
     *   previous divider_res value (a one-A delay).
     * divider_res: divider reset latch and the "following B is enabled" bit.
     *   Updated at phase A to (divider_count == effective_frequency) using the
     *   value before this A's increment.
     * audc_latch: the AUDC-selected pulse gate D1(X). Updated at phase A from
     *   the pre-shift noise/pulse registers and effective_control. */
    uint8_t divider_count;
    uint8_t noise_register;
    uint8_t pulse_register;
    uint8_t divider_preres;
    uint8_t divider_res;
    uint8_t audc_latch;
} twx_tia_audio_channel;

/* Format-5 core-owned presentation output-stage state (Phase 39 populates).
 * Fixed width, integer only, pointer free: the wire encodes these members as
 * named fields and the C struct's alignment padding is not part of the wire. */
typedef struct twx_audio_output_state {
    uint32_t resample_phase;
    int64_t filter_history[16];
    int64_t dc_previous_input;
    int64_t dc_previous_output;
    uint32_t preclamp_peak;
    uint32_t preclamp_clip_count;
} twx_audio_output_state;

typedef struct twx_tia_player {
    uint8_t phase; /* 0..159 visible counter clocks, independent of capture */
    uint8_t new_graphics; /* latch written by GRP0/GRP1 */
    uint8_t old_graphics; /* old latch; written only by the opposite cross-load */
    uint8_t motion_remaining;
    uint8_t motion_delay;
    bool motion_left;
} twx_tia_player;

typedef struct twx_tia_object {
    uint8_t phase; /* 0..159 visible counter clocks */
    uint8_t new_enable; /* ball ENABL new latch; unused by missiles */
    uint8_t old_enable; /* ball old latch; written only by the GRP1 cross-load; unused by missiles */
    uint8_t motion_remaining;
    uint8_t motion_delay;
    bool motion_left;
} twx_tia_object;

/* This is the portable, mutable CPU portion a decoder validates before
 * touching a live machine. It deliberately excludes memory, pointers and
 * derived cartridge data. */
typedef struct twx_cpu_snapshot {
    uint8_t accumulator;
    uint8_t x_register;
    uint8_t y_register;
    uint8_t status;
    uint8_t stack_pointer;
    uint16_t program_counter;
    twx_cpu_stage stage;
    uint8_t reset_phase;
    uint8_t opcode;
    uint8_t micro_op;
    uint8_t operand_low;
    uint8_t data_latch;
    uint16_t address_latch;
    uint16_t base_address;
    uint16_t provisional_address;
    bool page_crossed;
    uint16_t branch_target;
    bool branch_page_crossed;
    uint64_t cycle_count;
} twx_cpu_snapshot;

typedef struct twx_snapshot_candidate {
    uint8_t riot_ram[TWX_RIOT_RAM_SIZE];
    uint8_t riot_port_a_latch;
    uint8_t riot_port_a_ddr;
    uint8_t riot_port_b_latch;
    uint8_t riot_port_b_ddr;
    uint8_t riot_timer_value;
    uint16_t riot_timer_prescale;
    uint16_t riot_timer_phase;
    bool riot_timer_running;
    bool riot_timer_interrupt_flag;
    bool riot_timer_underflow_this_tick;
    uint8_t tia_registers[TWX_TIA_REGISTER_COUNT];
    twx_tia_audio_channel tia_audio_channels[2];
    twx_audio_output_state audio_output;
    twx_tia_player tia_players[2];
    twx_tia_object tia_missiles[2];
    twx_tia_object tia_ball;
    /* Collision latches are serialized in format 4. Formats 1-3 seed them
     * all-clear as policy. */
    uint16_t tia_collisions;
    /* Transient HMOVE comb: 68 normally, 76 after an early HMOVE on the
     * current line. Serialized in format 4; formats 1-3 seed 68. */
    uint8_t tia_hblank_clocks;
    uint8_t tia_audio_reference_phase;
    twx_cpu_snapshot cpu;
    uint64_t guest_color_clock;
    uint8_t cpu_divider_phase;
    uint16_t horizontal_clock;
    bool tia_wsync_wait;
    uint64_t frame_boundaries;
    uint32_t vsync_complete_lines;
    uint32_t vsync_color_line_starts;
    bool vsync_line_high_entire;
    bool unsupported_execution;
    twx_input input_snapshot;
    uint8_t active_bank;
    uint8_t cart_ram[128];
    uint8_t selectors[2];
    /* Format 6 appends the shared bus latch as a single byte at absolute wire
     * offset 561, after the unchanged format-5 prefix. Formats 1-5 carry no
     * latch, so apply_candidate seeds the documented 0xFF reset value; there
     * is no domain rule because every byte 0-255 is encoder-reachable. */
    uint8_t bus_latch;
    bool has_format6_state;
} twx_snapshot_candidate;

typedef enum twx_snapshot_result {
    TWX_SNAPSHOT_RESULT_OK,
    TWX_SNAPSHOT_RESULT_INVALID,
    TWX_SNAPSHOT_RESULT_UNSUPPORTED_VERSION,
    TWX_SNAPSHOT_RESULT_MISMATCH
} twx_snapshot_result;

/* Fixed-width, pointer-free cartridge selector state. Cartridge RAM is held
 * separately in the machine and survives selector restarts. */
typedef struct twx_cart_state {
    uint8_t bank;
    uint8_t bank_count;
    uint8_t bank_shift;
    uint8_t hotspot_count;
    uint8_t selectors[2];
    uint16_t hotspot_first;
    uint16_t bank_offset;
} twx_cart_state;
_Static_assert(sizeof(twx_cart_state) == 10u, "twx_cart_state is ten bytes");

typedef struct twx_cartridge_register {
    uint16_t first;
    uint16_t last;
    uint8_t startup;
} twx_cartridge_register;

typedef struct twx_cartridge_board {
    twx_cartridge_id id;
    const char *name;
    size_t image_size;
    uint8_t bank_count;
    uint16_t ram_bytes;
    bool load_enabled;
    uint8_t bank_shift;
    uint8_t register_count;
    twx_cartridge_register registers[3];
    uint8_t fixed_final_bank;
    uint16_t mirror_mask;
} twx_cartridge_board;

/* One profile row: the public record, the snapshot wire value, the capability
 * flags, the audio resample pair and the timing domain. Built once in
 * src/profile.c from a file-local X-macro list. */
typedef struct twx_profile_row {
    const twx_profile_info *info;
    uint32_t wire;
    uint32_t capabilities;
    uint32_t audio_step;
    uint32_t audio_denominator;
    uint32_t timing_domain;
} twx_profile_row;

struct twx_machine {
    uint8_t riot_ram[TWX_RIOT_RAM_SIZE];
    uint8_t riot_port_a_latch;
    uint8_t riot_port_a_ddr;
    uint8_t riot_port_b_latch;
    uint8_t riot_port_b_ddr;
    uint8_t riot_timer_value;
    uint16_t riot_timer_prescale;
    uint16_t riot_timer_phase;
    bool riot_timer_running;
    bool riot_timer_interrupt_flag;
    bool riot_timer_underflow_this_tick;
    uint8_t tia_registers[TWX_TIA_REGISTER_COUNT];
    twx_tia_audio_channel tia_audio_channels[2];
    twx_audio_output_state audio_output;
    /* Per-profile resampler pair cached from the profile row at creation. The
     * output stage reads these instead of the compile-time NTSC globals, so a
     * PAL machine advances at its own exact-48-kHz ratio. */
    uint32_t audio_step;
    uint32_t audio_denominator;
    /* Per-call PCM scratch produced by the most recent advance. It is never
     * serialized; only the persistent audio_output words are wire state. */
    size_t audio_pcm_count;
    int16_t audio_pcm[TWX_AUDIO_PCM_CAPACITY];
    twx_tia_player tia_players[2];
    twx_tia_object tia_missiles[2];
    twx_tia_object tia_ball;
    /* Fifteen collision latches (P0-P1 .. BL-PF) presented through the eight
     * CX registers. Internal until snapshot format 4 (Phase 23). */
    uint16_t tia_collisions;
    uint8_t tia_audio_reference_phase;
    twx_input input_snapshot;
    /* Last value driven on the guest bus. One field, updated only in
     * twx_bus_read and twx_bus_write; the TIA and RIOT read it and never write
     * it. start_session seeds 0xFF and a legacy restore seeds 0xFF so an
     * unmodeled read is idempotent. It is intentionally not on the format-5
     * wire; Phase 53 adds it as continuation state. */
    uint8_t bus_latch;
    uint8_t cartridge[TWX_MAX_CARTRIDGE_ROM];
    uint8_t cart_ram[128];
    bool cartridge_loaded;
    twx_profile_id profile_id;
    twx_cartridge_id cartridge_board;
    size_t cartridge_size;
    uint8_t cartridge_digest[32];
    uint16_t cartridge_mask;
    twx_cart_state cart_state;

    uint8_t accumulator;
    uint8_t x_register;
    uint8_t y_register;
    uint8_t status;
    uint8_t stack_pointer;
    uint16_t program_counter;
    twx_cpu_stage cpu_stage;
    uint8_t reset_phase;
    uint8_t opcode;
    uint8_t micro_op;
    uint8_t operand_low;
    uint8_t data_latch;
    uint16_t address_latch;
    uint16_t base_address;
    uint16_t provisional_address;
    bool page_crossed;
    uint16_t branch_target;
    bool branch_page_crossed;
    uint64_t cpu_cycle_count;

    uint64_t guest_color_clock;
    uint8_t cpu_divider_phase;
    uint16_t horizontal_clock;
    /* Transient HMOVE comb: 68 normally, 76 after an early HMOVE on this
     * line. It is intentionally not part of snapshot format 3; a restore
     * resets it to 68 and format 4 owns persisting it. */
    uint8_t tia_hblank_clocks;
    bool tia_wsync_wait;
    uint64_t frame_boundaries;
    uint32_t vsync_complete_lines;
    uint32_t vsync_color_line_starts;
    bool vsync_line_high_entire;
    bool unsupported_execution;
    /* Phase 54 INST-01 opt-in unmodelled-I/O instruments. The fields are
     * unconditional so the title-replay core can increment them; only the
     * increments are gated by TWX_ENABLE_IO_COUNTERS. They are test-only
     * state: never serialized and never read by emulation logic. A fresh
     * machine is zero-initialized by calloc, and a reset leaves them intact. */
    uint64_t tia_no_register_reads;
    uint64_t riot_unmodeled_writes;
    /* Caller-owned diagnostics; NULL when detached. The machine never owns or
     * copies the ring. */
    twx_diagnostics *diagnostics;

#ifdef TWX_TEST_TRACE
    twx_bus_trace_record test_trace_records[4096];
    size_t test_trace_count;
    size_t test_trace_capacity;
    bool test_trace_overflow;
    /* Deterministic work counter: every guest bus read and write increments it
     * unconditionally, unlike the bounded 4,096-record trace ring above. It is
     * test-only state, never read by emulation logic and never serialized. */
    uint64_t bus_access_count;
#endif

#ifdef TWX_ENABLE_PC_TRACE
    twx_pc_trace_record pc_trace_records[TWX_PC_TRACE_CAPACITY];
    size_t pc_trace_next;
    size_t pc_trace_count;
    uint64_t pc_trace_overwrites;
#endif
};

void twx_cpu_restart(twx_machine *machine);
void twx_cpu_tick(twx_machine *machine);
uint8_t twx_bus_read(twx_machine *machine, uint16_t address);
void twx_bus_write(twx_machine *machine, uint16_t address, uint8_t value);
void twx_tia_restart(twx_machine *machine);
void twx_tia_tick(twx_machine *machine);
void twx_tia_write(twx_machine *machine, uint8_t address, uint8_t value);
uint8_t twx_tia_read(twx_machine *machine, uint8_t address);
uint8_t twx_tia_color(const twx_machine *machine);
void twx_diagnostics_capture_stop(twx_machine *machine,
                                  twx_diagnostic_domain domain,
                                  twx_stop_reason reason);
void twx_riot_restart(twx_machine *machine);
void twx_riot_tick(twx_machine *machine);
void twx_riot_write(twx_machine *machine, uint16_t address, uint8_t value);
uint8_t twx_riot_read(twx_machine *machine, uint16_t address);

/* Phase 39 core output stage. push() advances the persistent resampler/blocker
 * by one color clock and appends any emitted int16 to the per-call scratch;
 * row() exposes the interpolated Q23 coefficient row for tests; kernel_data()
 * returns the frozen 64x16 table in row-major canonical int32 order. */
void twx_audio_output_push(twx_machine *machine, uint32_t level);
void twx_audio_output_row(uint32_t phase,
                          uint32_t denominator,
                          int32_t out[TWX_AUDIO_RESAMPLE_TAPS]);
const int32_t *twx_audio_output_kernel_data(void);

/* Seams reserved for the next facade/content extraction. */
twx_status twx_cartridge_validate(twx_cartridge_id cartridge,
                                  const uint8_t *bytes,
                                  size_t size);
twx_status twx_cartridge_commit(twx_machine *machine,
                                twx_cartridge_id board,
                                const uint8_t *bytes,
                                size_t size);
const twx_cartridge_board *twx_cartridge_board_find(twx_cartridge_id id);

/* Phase 57 profile identity accessors. find() returns the row for a known
 * profile or NULL; capabilities() returns the row flags or 0; the wire pair
 * replaces the former snapshot switch and stays fail-closed for an unknown
 * id or wire value. */
const twx_profile_row *twx_profile_row_find(twx_profile_id profile);
uint32_t twx_profile_capabilities(twx_profile_id profile);
bool twx_profile_to_wire(twx_profile_id profile, uint32_t *wire);
bool twx_profile_from_wire(uint32_t wire, twx_profile_id *profile);
void twx_cartridge_restart(twx_machine *machine);
void twx_sha256(const uint8_t *bytes, size_t size, uint8_t digest[32]);
bool twx_cpu_snapshot_valid(const twx_cpu_snapshot *cpu,
                            bool unsupported_execution);
bool twx_snapshot_encode(const twx_machine *machine,
                         uint8_t out[TWX_SNAPSHOT_SIZE]);
twx_snapshot_result twx_snapshot_decode(twx_machine *machine,
                                        const uint8_t *bytes,
                                        size_t size);
void twx_machine_restart_internal(twx_machine *machine);
twx_status twx_machine_advance_internal(twx_machine *machine,
                                        const twx_input *input,
                                        uint64_t color_clock_budget,
                                        twx_output_buffers *output,
                                        twx_advance_result *result);

#ifdef TWX_TEST_TRACE
#define TWX_TEST_ALLOCATION_COUNTERS 1
/* Aggregate actual site observations in the private trace artifact. Requested
 * bytes include injected/real failed attempts; only success changes live/peak.
 * Existing trace fields make this extent different from production sizeof. */
typedef struct twx_test_allocation_stats {
    uint64_t attempts, successes, requested_bytes, live_bytes, peak_bytes;
} twx_test_allocation_stats;
twx_test_allocation_stats twx_test_allocation_query(void);

/* Deterministic work accounting for the dated ratchet. Every value comes from
 * existing deterministic machine state: the consumed color clock, the CPU
 * cycle count and the test-only bus-access counter. No host clock or wall time
 * participates, and the query returns zeros for a NULL machine. */
#define TWX_TEST_WORK_COUNTERS 1
typedef struct twx_test_work_stats {
    uint64_t color_clocks, cpu_cycles, bus_accesses;
} twx_test_work_stats;
twx_test_work_stats twx_test_work_query(const twx_machine *machine);

/* Phase 54 INST-01: per-machine opt-in unmodelled-I/O counters. The query is
 * visible in every test core so an option-off build reports zeros; only the
 * increments are gated by TWX_ENABLE_IO_COUNTERS. The counters are never
 * serialized and the query returns zeros for a NULL machine. */
#define TWX_TEST_IO_COUNTERS 1
typedef struct twx_test_io_counter_stats {
    uint64_t tia_no_register_reads, riot_unmodeled_writes;
} twx_test_io_counter_stats;
twx_test_io_counter_stats twx_test_io_counter_query(const twx_machine *machine);
bool twx_test_allocation_reset(void);
void twx_test_fail_next_machine_allocation(void);
bool twx_test_machine_allocation_failure_pending(void);
void twx_test_clear_machine_allocation_failure(void);
void twx_test_fail_next_cartridge_allocation(void);
bool twx_test_cartridge_allocation_failure_pending(void);
void twx_test_clear_cartridge_allocation_failure(void);
uint8_t twx_test_cartridge_bank(const twx_machine *machine);
void twx_test_trace_clear(twx_machine *machine);
size_t twx_test_trace_count(const twx_machine *machine);
bool twx_test_trace_get(const twx_machine *machine,
                        size_t index,
                        twx_bus_trace_record *record);
#endif

#ifdef TWX_ENABLE_PC_TRACE
void twx_pc_trace_clear(twx_machine *machine);
size_t twx_pc_trace_count(const twx_machine *machine);
uint64_t twx_pc_trace_overwrites(const twx_machine *machine);
bool twx_pc_trace_get(const twx_machine *machine,
                      size_t index,
                      twx_pc_trace_record *record);
#endif

#endif
