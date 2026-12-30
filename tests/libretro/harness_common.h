#ifndef TWX_LIBRETRO_HARNESS_COMMON_H
#define TWX_LIBRETRO_HARNESS_COMMON_H

#include "libretro.h"
#include "audio.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Lifecycle phase recorded by the harness. Video, audio and input callbacks
 * are only legal in TWX_PHASE_LOADED; any invocation in another phase is a
 * CALLBACK_AFTER_UNLOAD defect. */
enum twx_harness_phase {
    TWX_PHASE_INIT,
    TWX_PHASE_LOADED,
    TWX_PHASE_UNLOADING,
    TWX_PHASE_DEINITING,
    TWX_PHASE_DEINIT
};

typedef void (*twx_fn_set_environment)(retro_environment_t);
typedef void (*twx_fn_set_video_refresh)(retro_video_refresh_t);
typedef void (*twx_fn_set_audio_sample)(retro_audio_sample_t);
typedef void (*twx_fn_set_audio_sample_batch)(retro_audio_sample_batch_t);
typedef void (*twx_fn_set_input_poll)(retro_input_poll_t);
typedef void (*twx_fn_set_input_state)(retro_input_state_t);
typedef void (*twx_fn_void)(void);
typedef unsigned (*twx_fn_unsigned)(void);
typedef void (*twx_fn_get_system_info)(struct retro_system_info *);
typedef void (*twx_fn_get_system_av_info)(struct retro_system_av_info *);
typedef void (*twx_fn_set_controller_port_device)(unsigned, unsigned);
typedef size_t (*twx_fn_serialize_size)(void);
typedef bool (*twx_fn_serialize)(void *, size_t);
typedef bool (*twx_fn_unserialize)(const void *, size_t);
typedef void (*twx_fn_cheat_set)(unsigned, bool, const char *);
typedef bool (*twx_fn_load_game)(const struct retro_game_info *);
typedef bool (*twx_fn_load_game_special)(unsigned,
    const struct retro_game_info *, size_t);
typedef unsigned (*twx_fn_get_region)(void);
typedef void *(*twx_fn_get_memory_data)(unsigned);
typedef size_t (*twx_fn_get_memory_size)(unsigned);

/* The 25 API v1 names are resolved from this single list. The macro expands to
 * the struct fields below and to the dlsym loop in harness_common.c. */
#define TWX_HARNESS_FUNCTIONS(X) \
    X(set_environment, twx_fn_set_environment, retro_set_environment) \
    X(set_video_refresh, twx_fn_set_video_refresh, retro_set_video_refresh) \
    X(set_audio_sample, twx_fn_set_audio_sample, retro_set_audio_sample) \
    X(set_audio_sample_batch, twx_fn_set_audio_sample_batch, \
        retro_set_audio_sample_batch) \
    X(set_input_poll, twx_fn_set_input_poll, retro_set_input_poll) \
    X(set_input_state, twx_fn_set_input_state, retro_set_input_state) \
    X(init, twx_fn_void, retro_init) \
    X(deinit, twx_fn_void, retro_deinit) \
    X(api_version, twx_fn_unsigned, retro_api_version) \
    X(get_system_info, twx_fn_get_system_info, retro_get_system_info) \
    X(get_system_av_info, twx_fn_get_system_av_info, retro_get_system_av_info) \
    X(set_controller_port_device, twx_fn_set_controller_port_device, \
        retro_set_controller_port_device) \
    X(reset, twx_fn_void, retro_reset) \
    X(run, twx_fn_void, retro_run) \
    X(serialize_size, twx_fn_serialize_size, retro_serialize_size) \
    X(serialize, twx_fn_serialize, retro_serialize) \
    X(unserialize, twx_fn_unserialize, retro_unserialize) \
    X(cheat_reset, twx_fn_void, retro_cheat_reset) \
    X(cheat_set, twx_fn_cheat_set, retro_cheat_set) \
    X(load_game, twx_fn_load_game, retro_load_game) \
    X(load_game_special, twx_fn_load_game_special, retro_load_game_special) \
    X(unload_game, twx_fn_void, retro_unload_game) \
    X(get_region, twx_fn_get_region, retro_get_region) \
    X(get_memory_data, twx_fn_get_memory_data, retro_get_memory_data) \
    X(get_memory_size, twx_fn_get_memory_size, retro_get_memory_size)

typedef struct twx_harness_lib {
    void *handle;
#define TWX_HARNESS_FIELD(name, type, symbol) type name;
    TWX_HARNESS_FUNCTIONS(TWX_HARNESS_FIELD)
#undef TWX_HARNESS_FIELD
} twx_harness_lib;

#define TWX_HARNESS_FRAME_WIDTH 160u
#define TWX_HARNESS_FRAME_HEIGHT 192u
#define TWX_HARNESS_FRAME_MAX_HEIGHT 228u
#define TWX_HARNESS_MAX_FORMAT_REQUESTS 8u
#define TWX_HARNESS_MAX_DESCRIPTORS 8u
#define TWX_HARNESS_MAX_CONTROLLER_PORTS 2u

/* The recorder captures the most recent video submission across the ABI
 * boundary: the submitted pointer (for stability checks), the geometry and
 * pitch, and a copied buffer. A 160x192 submission is copied into the existing
 * NTSC buffers; a 160x228 submission is copied into the separate PAL buffers,
 * so the NTSC assertions are unchanged and the PAL frame is never truncated.
 * A copy happens only when the pointer is non-NULL, the dimensions match one of
 * those two crops and the pitch matches the format. */
typedef struct twx_harness_recorder {
    unsigned video_calls;
    unsigned audio_calls;
    unsigned audio_batch_calls;
    /* The most recent audio batch across the ABI boundary: its frame count
     * (mono samples, i.e. L/R pairs), a copy of at most
     * TWX_LIBRETRO_AUDIO_CAPACITY interleaved int16 frames, and an overflow
     * flag when a batch exceeds the capture buffer. The bound is the adapter's
     * own TWX_LIBRETRO_AUDIO_CAPACITY (1152), not a harness copy, so a full PAL
     * call at the chunk cap (1,090 samples) is never truncated and the harness
     * cannot lag a future adapter capacity change. */
    unsigned audio_batch_frames;
    int16_t audio_batch_data[2u * TWX_LIBRETRO_AUDIO_CAPACITY];
    bool audio_batch_overflow;
    unsigned input_poll_calls;
    unsigned input_state_calls;
    /* Scripted RetroPad state, indexed by the RetroPad joypad id. A lane sets
     * an entry to a nonzero value to report that button pressed; every other
     * (port, device, index, id) combination reads as zero. */
    int16_t input_script[16];
    /* Per-call input ordering and read-count state. The lane calls
     * twx_harness_begin_call before each retro_run; the poll recorder sets the
     * polled flag, and the state recorder fails closed when a read precedes it
     * and records the id sequence. When input_state_diverges_after_seven is
     * set, reads beyond the first seven of a call return a deliberately
     * different value so an adapter that re-reads mid-frame diverges visibly. */
    bool input_state_polled_this_call;
    bool input_state_without_poll;
    bool input_state_diverges_after_seven;
    unsigned input_state_reads_this_call;
    unsigned last_state_ids[16];
    unsigned last_state_id_count;
    /* The most recent SET_INPUT_DESCRIPTORS table: the entries before the
     * NULL-description terminator, the count, and whether the terminator was
     * seen within the capture bound. */
    unsigned input_descriptor_count;
    bool input_descriptor_terminated;
    struct retro_input_descriptor input_descriptors[TWX_HARNESS_MAX_DESCRIPTORS];
    /* The most recent SET_CONTROLLER_INFO table: the port entries before the
     * zeroed terminator, the count and the terminator flag. */
    unsigned controller_info_count;
    bool controller_info_terminated;
    struct retro_controller_info controller_info[TWX_HARNESS_MAX_CONTROLLER_PORTS];
    unsigned environment_calls;
    char last_message[256];
    const void *video_data;
    unsigned video_width;
    unsigned video_height;
    size_t video_pitch;
    bool video_has_frame;
    uint32_t video_argb[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint16_t video_rgb565[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    /* The PAL 160x228 capture, kept separate so the existing NTSC 160x192
     * assertions are untouched. */
    uint32_t video_argb_pal[TWX_HARNESS_FRAME_WIDTH *
                            TWX_HARNESS_FRAME_MAX_HEIGHT];
    uint16_t video_rgb565_pal[TWX_HARNESS_FRAME_WIDTH *
                              TWX_HARNESS_FRAME_MAX_HEIGHT];
    bool video_has_frame_pal;
    unsigned video_nonnull_calls;
    unsigned pixel_format_requests[TWX_HARNESS_MAX_FORMAT_REQUESTS];
    unsigned pixel_format_request_count;
    unsigned message_count;
} twx_harness_recorder;

extern enum twx_harness_phase twx_harness_phase;
extern twx_harness_recorder twx_harness_rec;

/* The pixel format the recording frontend accepts. Defaults to XRGB8888; a
 * lane proving the RGB565 fallback sets it before load. */
extern int twx_harness_pixel_format_accept;

/* The value the recording frontend answers for the twx_mapper core option.
 * NULL means the option is unset, which makes the adapter fall back to
 * unbanked-4k. A Beacon route lane sets the board's canonical value before
 * load_game. */
extern const char *twx_harness_option_mapper;

/* The value the recording frontend answers for the twx_region core option.
 * Defined as "ntsc" so existing lanes load the NTSC default without an unset
 * message; a PAL lane sets it to "pal" before load_game. */
extern const char *twx_harness_option_region;

/* The answer for RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE. Defaults to false so
 * the adapter's post-load mapper-change check never fires in a route lane. */
extern bool twx_harness_option_update;

/* The scripted answer for RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT. A real
 * frontend may omit the callback; a false presence makes the adapter see the
 * query fail and treat the context as NORMAL. When present, the value is
 * returned through the environment data pointer. */
extern bool twx_harness_savestate_context_present;
extern unsigned twx_harness_savestate_context;

/* Open the real module with RTLD_NOW | RTLD_LOCAL and resolve all 25 names.
 * Returns 0 on success; prints LIBRETRO_HARNESS_MISMATCH and returns 1 on the
 * first missing symbol or dlopen failure. */
int twx_harness_open(const char *path, twx_harness_lib *out);

/* dlclose the module. Returns 0 on success; prints LIBRETRO_HARNESS_MISMATCH
 * and returns 1 on failure. */
int twx_harness_close(twx_harness_lib *lib);

/* Install the recording environment, video, audio, audio-batch, input-poll and
 * input-state callbacks. */
void twx_harness_install(twx_harness_lib *lib);

/* Reset the per-call input ordering and read-count state. Call this before each
 * retro_run so a state read before the call's poll is detected. */
void twx_harness_begin_call(void);

/* Abort with LIBRETRO_HARNESS_MISMATCH: <message> when the condition is false. */
void twx_harness_require(bool condition, const char *message);

/* Run the LeakSanitizer recoverable leak check when the runtime is present.
 * Returns 0 when the sanitizer is absent (release build) or the check is clean.
 * When present is non-NULL, *present is set to 1 if the symbol was found. */
int twx_harness_lsan_check(int *present);

#endif
