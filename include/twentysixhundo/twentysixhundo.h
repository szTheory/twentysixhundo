#ifndef TWENTYSIXHUNDO_TWENTYSIXHUNDO_H
#define TWENTYSIXHUNDO_TWENTYSIXHUNDO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TWX_API_VERSION 1u
#define TWX_SNAPSHOT_FORMAT_VERSION 8u
/* The version number names the timing domain of a snapshot record. NTSC
 * writes version 8; PAL writes version 9 at the same 692-byte extent (the
 * version, not the extent, is the domain). A record whose version and profile
 * wire disagree is refused at decode. */
#define TWX_SNAPSHOT_FORMAT_VERSION_PAL 9u

/* Per-domain audio resampler pair. The output stage advances its rational
 * phase by STEP per color clock and emits a sample each time the phase reaches
 * DENOMINATOR. The PAL pair 528000/39015834 reduces to 8000/591149 and is
 * exactly 48 kHz under the PAL color clock: 528000 * 3546894 ==
 * 39015834 * 48000 == 1872760032000. (NTSC uses 528000/39375000, whose
 * denominator is not eleven times its clock, so it sits just under 48 kHz by
 * design.) These are the single public definitions; the libretro adapter reads
 * this pair through instance.h's include of this same header, so no adapter
 * translation unit needs a src/ internal include. */
#define TWX_AUDIO_RESAMPLE_STEP_PAL 528000u
#define TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL 39015834u

#define TWX_VIDEO_HBLANK (1u << 0)
#define TWX_VIDEO_VBLANK (1u << 1)
#define TWX_VIDEO_VSYNC  (1u << 2)

typedef struct twx_machine twx_machine;

typedef enum twx_status {
    TWX_OK,
    TWX_INVALID_ARGUMENT,
    TWX_UNSUPPORTED_PROFILE,
    TWX_UNSUPPORTED_CARTRIDGE,
    TWX_INVALID_IMAGE_SIZE,
    TWX_NO_CARTRIDGE,
    TWX_ADVANCE_LIMIT,
    TWX_OUTPUT_TOO_SMALL,
    TWX_UNSUPPORTED_OUTPUT,
    TWX_OUT_OF_MEMORY,
    TWX_INVALID_SNAPSHOT,
    TWX_UNSUPPORTED_SNAPSHOT_VERSION,
    TWX_SNAPSHOT_MISMATCH
} twx_status;

/* Profile identities are append-only: values 0 and 1 never move, and PAL is
 * appended at 2 with the wire value 2 (a published snapshot contract pinned by
 * static asserts in src/internal/twx_internal.h). This list is the single
 * statement of identity. The enum is generated from it, and the internal
 * header re-invokes it to size the profile row table, so appending an
 * enumerator without adding a row fails the build. Only an enumerator was
 * appended, so TWX_API_VERSION stays 1u. */
#define TWX_PROFILE_LIST(X)             \
    X(TWX_PROFILE_NTSC_DIAGNOSTIC, 0)   \
    X(TWX_PROFILE_NTSC_COLOR, 1)        \
    X(TWX_PROFILE_PAL_COLOR, 2)

typedef enum twx_profile_id {
#define TWX_PROFILE_ENUM_ENTRY(name, value) name = value,
    TWX_PROFILE_LIST(TWX_PROFILE_ENUM_ENTRY)
#undef TWX_PROFILE_ENUM_ENTRY
} twx_profile_id;

typedef enum twx_cartridge_id {
    TWX_CART_UNBANKED_4K = 0,
    TWX_CART_UNBANKED_2K = 1,
    TWX_CART_BANKED_F8_8K = 2,
    TWX_CART_BANKED_F6_16K = 3,
    TWX_CART_BANKED_F4_32K = 4,
    TWX_CART_BANKED_F8SC_8K = 5,
    TWX_CART_BANKED_F6SC_16K = 6,
    TWX_CART_BANKED_F4SC_32K = 7,
    TWX_CART_BANKED_E0_8K = 8
} twx_cartridge_id;

/* Static description of one cartridge board. name has static lifetime;
 * image_size is the exact byte count a load must supply; ram_bytes is the
 * cartridge-resident RAM. Some described boards are not yet loadable. This record is
 * fixed for API layout 1: it carries no size or version member, so any field
 * change requires a new layout number. Callers pass a pointer to a complete
 * layout-1 twx_cartridge_info. */
typedef struct twx_cartridge_info {
    twx_cartridge_id id;
    const char *name;
    size_t image_size;
    uint32_t bank_count;
    uint32_t ram_bytes;
} twx_cartridge_info;

/* Report the static description of a board. Strings and values are static.
 * A null record is TWX_INVALID_ARGUMENT and an unknown id is
 * TWX_UNSUPPORTED_CARTRIDGE; both refusals leave the caller's record
 * unchanged. Only enumerators, one record and this function were appended,
 * so TWX_API_VERSION stays 1u. */
twx_status twx_cartridge_get_info(twx_cartridge_id id, twx_cartridge_info *info);

typedef enum twx_capture_mask {
    TWX_CAPTURE_VIDEO = 1u,
    TWX_CAPTURE_AUDIO = 2u
} twx_capture_mask;

typedef struct twx_profile_info {
    twx_profile_id id;
    const char *name;
    uint32_t color_clocks_per_cpu_cycle_num;
    uint32_t color_clocks_per_cpu_cycle_den;
    uint64_t max_advance_color_clocks;
    const char *board_and_tia;
    const char *raw_video;
    const char *frame_observer;
    const char *controller_topology;
    const char *power_on_reset_policy;
} twx_profile_info;

typedef struct twx_input {
    bool joystick_up;
    bool joystick_down;
    bool joystick_left;
    bool joystick_right;
    bool joystick_fire;
    bool console_reset;
    bool console_select;
} twx_input;

typedef struct twx_av_sample {
    uint8_t color_code;
    uint8_t video_flags;
    uint8_t audio_channel_0;
    uint8_t audio_channel_1;
} twx_av_sample;

typedef struct twx_output_buffers {
    twx_av_sample *samples;
    size_t capacity_color_clocks;
    uint32_t requested_channels;
} twx_output_buffers;

typedef enum twx_stop_reason {
    TWX_STOP_BUDGET_EXHAUSTED,
    TWX_STOP_UNSUPPORTED_EXECUTION,
    TWX_STOP_GUEST_FAULT
} twx_stop_reason;

typedef struct twx_advance_result {
    uint64_t requested_color_clocks;
    uint64_t consumed_color_clocks;
    uint64_t guest_color_clock_after;
    twx_stop_reason stop_reason;
    uint32_t valid_channels;
    size_t samples_written;
    uint64_t observed_frame_boundaries;
} twx_advance_result;

/* Profile records and their strings have static lifetime. A null output is
 * TWX_INVALID_ARGUMENT; an unknown profile is TWX_UNSUPPORTED_PROFILE, and in
 * either refusal the caller's output remains unchanged. */
twx_status twx_profile_get(twx_profile_id profile, twx_profile_info *out);

/* A successful create returns a caller-owned, independently serialized
 * machine handle. The handle retains no caller pointers. Null output is
 * TWX_INVALID_ARGUMENT, an unknown profile is TWX_UNSUPPORTED_PROFILE, and
 * allocation failure is TWX_OUT_OF_MEMORY; all failures preserve *out. */
twx_status twx_machine_create(twx_profile_id profile, twx_machine **out);

/* Destroy accepts null. A non-null handle must not be used after destroy. */
void twx_machine_destroy(twx_machine *machine);

/* Load copies exactly 4096 bytes for TWX_CART_UNBANKED_4K, 2048 for
 * TWX_CART_UNBANKED_2K, 8192 for TWX_CART_BANKED_F8_8K, 16384 for
 * TWX_CART_BANKED_F6_16K or 32768 for TWX_CART_BANKED_F4_32K. F8SC, F6SC and
 * F4SC use the same respective extents; E0 uses 8192 bytes. The size must
 * match the named board exactly; the core never infers a board from a size.
 * Load then resets the machine to a fresh normal
 * reset-vector boot. The input bytes remain owned by the caller and may be
 * changed or freed after return. Null machine/bytes is TWX_INVALID_ARGUMENT,
 * an unknown board is TWX_UNSUPPORTED_CARTRIDGE, and an unsupported length is
 * TWX_INVALID_IMAGE_SIZE. Every refused load preserves the prior cartridge
 * and complete machine session, including the selected bank; accepted
 * replacement performs no allocation after create.
 *
 * An F-series board maps one 4096-byte window of its image at a time into the
 * cartridge address space. The guest chooses the window with bus accesses to
 * hotspot addresses: F8 $1FF8-$1FF9, F6 $1FF6-$1FF9 and F4 $1FF4-$1FFB, the
 * first address selecting bank 0, folded through the 13-bit address so that
 * mirrors reach them. Reads and writes alike switch, including the dummy,
 * indexed and read-modify-write accesses the CPU performs. The host API never
 * changes the window except to establish the starting window on create, load,
 * reset and restart. The starting window is the board's last bank; this is
 * emulator model policy, not a statement about physical power-on behavior. The
 * byte returned on the cycle that touches a hotspot is the byte of the newly
 * selected bank, also model policy. There is deliberately no query that
 * reports the selected bank. SuperChip variants share 128 bytes of RAM across
 * banks: writes at $1000-$107F store RAM; reads there store and return the
 * preceding shared bus latch; $1080-$10FF reads RAM and ignores writes.
 * Addresses fold to 13 bits. Load or replacement clears RAM; reset retains it.
 *
 * E0 has eight 1024-byte banks (shift 10), no RAM and four windows.
 * Three independent selectors start at 4/5/6; the fourth is fixed at 7,
 * including vectors. Reads and writes at $1FE0-$1FE7, $1FE8-$1FEF and
 * $1FF0-$1FF7 select A0-A2, including bank 7, for windows 0, 1 and 2.
 * Addresses fold through 13 bits; neighbors do not switch. A hotspot read
 * returns the fixed bank byte; a write drives its supplied byte. Startup,
 * endpoint and read timing are model policies, not hardware measurements. */
twx_status twx_machine_load_cartridge(
    twx_machine *machine,
    twx_cartridge_id cartridge,
    const uint8_t *bytes,
    size_t size);
/* Host reset retains the cartridge and restarts its normal boot with the
 * named deterministic profile seeds. It does not assert guest Reset/Select.
 * Reset restores the F-series last bank or E0 selectors 4/5/6, as stated at load. Null is TWX_INVALID_ARGUMENT; a machine without
 * content is TWX_NO_CARTRIDGE and remains unchanged. */
twx_status twx_machine_reset(twx_machine *machine);

/* Snapshot formats 1, 2, 3, 4, 5, and 6 are exactly 372, 374, 386, 393, 561,
 * and 562 bytes. Format 2 adds captured player graphics; format 3 adds
 * persistent missile and ball phase/HMOVE state; format 4 appends the player
 * new/old graphics latches, the ball new/old enable latches, the fifteen
 * collision latches, and the transient HBLANK comb length; format 5 appends
 * the per-channel TIA audio generator state (bytes 393-404) and the core-owned
 * output-stage state (bytes 405-560). Format 6 appends the shared bus latch as
 * a single byte at absolute offset 561, after the unchanged format-5 prefix.
 * Formats 6 and 7 share the 562-byte layout. Formats 8 and 9 are 692 bytes:
 * they retain that prefix and append cartridge RAM at 562-689 and the two
 * additional E0 selectors at 690-691. Selector zero remains at 371. The core
 * saves format 8 for NTSC and format 9 for PAL. Restore accepts formats 1-9 for matching
 * identity: format 6 is accepted only with an NTSC profile wire and format 7
 * only with the PAL wire; formats 8 and 9 follow the same respective domains.
 * Formats 1-5 carry the profile wire (which must
 * match the machine's loaded profile) and add no version-domain constraint.
 * Formats 1-5 seed the appended groups at their
 * documented reset values and seed the bus latch to 0xFF, because a legacy
 * restore cannot recover a pre-save latch. The format-1 player
 * new latch is seeded from GRP and the old latch from the captured delayed
 * byte; missing format-1/2 object state starts at its reset value; missing
 * earlier-format fields follow the documented legacy seeding rules. Every release advertising a format continues to read valid
 * matching records for that format. An incompatible wire layout or stored-state
 * meaning requires a new version. This does not promise equal guest behavior
 * across emulator builds. Format version is independent of TWX_API_VERSION.
 *
 * The current field and validation reference is docs/snapshot-format-v8.md;
 * earlier field tables and seeding rules are linked there.
 *
 * The core encodes only deterministic machine state: these calls perform no
 * allocation, file I/O, host-clock reads, or presentation work. Snapshot
 * buffers are caller-owned and must remain valid for the full supplied span.
 * Calls on the same machine handle must be serialized. */
/* Null arguments return TWX_INVALID_ARGUMENT. A machine without content
 * returns TWX_NO_CARTRIDGE and leaves `out_size` unchanged; success reports
 * exactly 692 bytes for format 8 (NTSC) or format 9 (PAL), for every supported board. */
twx_status twx_machine_snapshot_size(const twx_machine *machine,
                                     size_t *out_size);

/* A non-null `written` is set to zero before validation. Null machine, output,
 * or `written` returns TWX_INVALID_ARGUMENT; missing content returns
 * TWX_NO_CARTRIDGE; capacity below 692 returns TWX_OUTPUT_TOO_SMALL. Every
 * refusal leaves `out` unchanged. On success exactly 692 bytes are written
 * and `written` is set to 692; bytes after that prefix remain unchanged.
 * `written` must not overlap the destination span, and the caller must
 * provide valid storage for `capacity` bytes. */
twx_status twx_machine_save_snapshot(const twx_machine *machine,
                                     uint8_t *out,
                                     size_t capacity,
                                     size_t *written);

/* Restore accepts an exact format-1, format-2, format-3, format-4, format-5,
 * format-6, format-7, format-8, or format-9 snapshot bound to the machine's loaded profile and
 * exact cartridge identity. Format 6 requires an NTSC profile wire and format
 * 7 requires the PAL wire; formats 8 and 9 use those respective domains.
 * Formats 1-5 must match the loaded profile wire but
 * carry no version-domain constraint.
 * Malformed data returns
 * TWX_INVALID_SNAPSHOT, an unknown format version returns
 * TWX_UNSUPPORTED_SNAPSHOT_VERSION, and a different loaded identity returns
 * TWX_SNAPSHOT_MISMATCH. Every refusal preserves the complete live machine.
 * Formats 1-7 cannot encode a SuperChip or E0 identity and cannot restore it.
 * The entire candidate is validated before any state is applied. */
twx_status twx_machine_restore_snapshot(twx_machine *machine,
                                        const uint8_t *bytes,
                                        size_t size);

/* Advance consumes an exact positive color-clock budget up to the profile
 * limit. Null arguments, a zero budget, or unknown channel bits return
 * TWX_INVALID_ARGUMENT; an over-limit/unrepresentable budget or guest-clock
 * overflow returns TWX_ADVANCE_LIMIT; absent content returns TWX_NO_CARTRIDGE;
 * requested capture needs a non-null sample span with capacity for the full
 * budget, or returns TWX_INVALID_ARGUMENT/TWX_OUTPUT_TOO_SMALL. Every refused
 * request preserves machine, result, and caller sample bytes. A zero-channel
 * request accepts null samples and zero capacity, advances guest time, and
 * reports zero valid channels/samples. Raw audio is sampled before each guest
 * color-clock tick from the documented 16-control TIA audio generator on both
 * profiles. AUDC and AUDF latch at the documented A phase.
 * AUDV takes effect immediately. Mode 0 is silent at any volume, and volume 0
 * mutes any mode. A legal AUDC value never stops execution, and
 * `unsupported_execution` remains for CPU faults.
 * Captured requests write only the consumed prefix. Unsupported guest
 * execution returns TWX_OK with its stop reason and truthful output extents. */
twx_status twx_machine_advance(
    twx_machine *machine,
    const twx_input *input,
    uint64_t color_clock_budget,
    twx_output_buffers *output,
    twx_advance_result *result);
/* Copy a read-only range of the 128-byte RIOT RAM without bus side effects.
 * Null machine, a nonzero count with null output, or a range outside RAM
 * returns TWX_INVALID_ARGUMENT before copying. Zero count accepts offsets
 * 0..128 and a null output; nonzero ranges must fit wholly within [0, 128).
 * A refused range leaves the destination unchanged. */
twx_status twx_machine_read_riot_ram(
    const twx_machine *machine,
    size_t offset,
    uint8_t *out,
    size_t count);

/* Additive layout-1 audio-output extension: one record and one function were
 * appended, so TWX_API_VERSION stays 1u and every existing symbol is
 * unchanged. The core owns the band-limited output stage; hosts consume its
 * int16 mono stream and never resample or filter audio themselves.
 *
 * preclamp_peak is the running maximum absolute pre-clamp sample since the
 * last reset; preclamp_clip_count counts samples outside int16. Both are u32
 * and are serialized in snapshot format 5. */
typedef struct twx_audio_output_info {
    uint32_t preclamp_peak;
    uint32_t preclamp_clip_count;
} twx_audio_output_info;

/* Copy the int16 mono PCM produced by the most recent advance. The accessor
 * never resets or advances the stage and never allocates. A non-null
 * `written` is set to zero before validation. Null machine, null `out`, or
 * null `written` is TWX_INVALID_ARGUMENT. A capacity below the produced count
 * is TWX_OUTPUT_TOO_SMALL and leaves `out` unchanged. Before any advance the
 * produced count is zero, so the call returns TWX_OK with `written = 0`.
 * On success exactly the produced int16 prefix is copied and `written` is set
 * to that count; bytes after the prefix remain unchanged. `info` may be NULL;
 * when non-null it is filled from the persistent stage counters only after a
 * successful validation. `written` must not overlap the destination span. */
twx_status twx_machine_audio_read(
    const twx_machine *machine,
    int16_t *out,
    size_t capacity,
    size_t *written,
    twx_audio_output_info *info);

/* First-fault diagnostics are an additive layout-1 extension: new enumerators,
 * records and functions only. Existing enumerators keep their numeric values
 * and TWX_API_VERSION stays 1u.
 *
 * Diagnostics are opt-in and caller-owned. The caller supplies a fixed event
 * array and a twx_diagnostics record; twx_diagnostics_init validates and
 * clears the record, and twx_machine_set_diagnostics attaches it. The machine
 * retains only the pointer and never allocates or copies the ring, so both the
 * event array and the record must outlive the attachment. A null pointer
 * detaches. The core performs no heap allocation for diagnostics.
 *
 * When attached, the core appends one event at each unsupported-execution
 * fault stop decision, before the machine overwrites its stop bookkeeping, and
 * writes the first-fault record once per initialized record (until the caller
 * re-initializes it). Later stops never replace
 * it. For a CPU FETCH-stage
 * fault pc is the faulting instruction address (program_counter - 1); for
 * every other fault, including a non-CPU fault that lands in the FETCH
 * interval, it is the current program counter. Reset and cartridge replacement
 * never clear core diagnostics; a host that wants a fresh session
 * re-initializes its own ring. Diagnostics are never serialized into any
 * snapshot format, and attaching them does not change machine output.
 *
 * A successful init stores events and capacity and sets the ownership canary.
 * Null record, null events or zero capacity is TWX_INVALID_ARGUMENT and leaves
 * the record unchanged. count, overwrites and sequence return zero for a null
 * record; corrupt returns true; get_event and first_fault return
 * TWX_INVALID_ARGUMENT. get_event indexes 0 as the oldest retained event.
 * get_event and first_fault return TWX_INVALID_ARGUMENT for a null argument, an
 * out-of-range index or a corrupt record, leaving the output unchanged. */
typedef enum twx_diagnostic_domain {
    TWX_DIAG_DOMAIN_CPU = 0,
    TWX_DIAG_DOMAIN_TIA = 1,
    TWX_DIAG_DOMAIN_RIOT = 2,
    TWX_DIAG_DOMAIN_CARTRIDGE = 3,
    TWX_DIAG_DOMAIN_AUDIO = 4,
    TWX_DIAG_DOMAIN_HOST = 5,
    TWX_DIAG_DOMAIN_UNKNOWN = 6
} twx_diagnostic_domain;

typedef enum twx_diagnostic_cpu_stage {
    TWX_DIAG_STAGE_UNKNOWN = 0,
    TWX_DIAG_STAGE_FETCH = 1,
    TWX_DIAG_STAGE_DECODE = 2,
    TWX_DIAG_STAGE_EXECUTE = 3,
    TWX_DIAG_STAGE_READ = 4,
    TWX_DIAG_STAGE_WRITE = 5,
    TWX_DIAG_STAGE_INTERRUPT = 6
} twx_diagnostic_cpu_stage;

typedef struct twx_diagnostic_event {
    uint64_t sequence;
    uint64_t guest_color_clock;
    uint16_t pc;
    uint8_t opcode;
    uint8_t detail;
    twx_diagnostic_domain domain;
    twx_diagnostic_cpu_stage stage;
    twx_stop_reason stop_reason;
} twx_diagnostic_event;

typedef struct twx_diagnostic_first_fault {
    bool present;
    uint64_t sequence;
    uint64_t guest_color_clock;
    uint16_t pc;
    uint8_t opcode;
    twx_diagnostic_domain domain;
    twx_diagnostic_cpu_stage stage;
    twx_stop_reason stop_reason;
} twx_diagnostic_first_fault;

typedef struct twx_diagnostics {
    twx_diagnostic_event *events; /* caller-owned; outlives the attachment */
    size_t capacity;              /* > 0, fixed at init */
    size_t count;                 /* min(total appended, capacity) */
    size_t next;                  /* next write index */
    uint64_t sequence;            /* total appended, saturating at UINT64_MAX */
    uint64_t overwrites;          /* oldest-event evictions */
    uint32_t canary;              /* set by init; the caller must not change it */
    bool corrupt;                 /* set instead of writing on mismatch */
    twx_diagnostic_first_fault first_fault;
} twx_diagnostics;

twx_status twx_diagnostics_init(twx_diagnostics *diagnostics,
                                twx_diagnostic_event *events,
                                size_t capacity);
void twx_machine_set_diagnostics(twx_machine *machine,
                                 twx_diagnostics *diagnostics);
size_t twx_diagnostics_count(const twx_diagnostics *diagnostics);
uint64_t twx_diagnostics_overwrites(const twx_diagnostics *diagnostics);
uint64_t twx_diagnostics_sequence(const twx_diagnostics *diagnostics);
bool twx_diagnostics_corrupt(const twx_diagnostics *diagnostics);
twx_status twx_diagnostics_get_event(const twx_diagnostics *diagnostics,
                                     size_t index,
                                     twx_diagnostic_event *out);
twx_status twx_diagnostics_first_fault(const twx_diagnostics *diagnostics,
                                       twx_diagnostic_first_fault *out);

#ifdef __cplusplus
}
#endif

#endif
