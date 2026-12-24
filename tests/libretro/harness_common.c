/* Shared dlopen/recording helpers for the libretro harnesses.
 *
 * The harness is a real consumer of the built module: it resolves every API
 * symbol with dlsym and records the frontend callbacks. It links only
 * ${CMAKE_DL_LIBS}; linking the adapter directly would hide export and
 * lifecycle defects. */

#define _GNU_SOURCE

#include "harness_common.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum twx_harness_phase twx_harness_phase = TWX_PHASE_INIT;
twx_harness_recorder twx_harness_rec;
int twx_harness_pixel_format_accept = RETRO_PIXEL_FORMAT_XRGB8888;
const char *twx_harness_option_mapper = NULL;
const char *twx_harness_option_region = "ntsc";
bool twx_harness_option_update = false;
bool twx_harness_savestate_context_present = false;
unsigned twx_harness_savestate_context = 0u;

/* The capture array is derived from the adapter's capacity; pin its extent so
 * a later declaration change cannot silently shrink it below one full batch. */
_Static_assert(sizeof(((twx_harness_recorder *)0)->audio_batch_data) ==
                   2u * TWX_LIBRETRO_AUDIO_CAPACITY * sizeof(int16_t),
               "the audio capture buffer must hold one full adapter batch");

static void callback_after_unload(const char *name)
{
    (void)fprintf(stderr, "CALLBACK_AFTER_UNLOAD: %s\n", name);
    exit(1);
}

static void guard_loaded(const char *name)
{
    if (twx_harness_phase != TWX_PHASE_LOADED)
        callback_after_unload(name);
}

static void record_video(const void *data, unsigned width, unsigned height,
                         size_t pitch)
{
    guard_loaded("video");
    ++twx_harness_rec.video_calls;
    twx_harness_rec.video_data = data;
    twx_harness_rec.video_width = width;
    twx_harness_rec.video_height = height;
    twx_harness_rec.video_pitch = pitch;
    twx_harness_rec.video_has_frame = data != NULL;
    if (data != NULL) {
        ++twx_harness_rec.video_nonnull_calls;
        if (width == TWX_HARNESS_FRAME_WIDTH &&
            height == TWX_HARNESS_FRAME_HEIGHT) {
            if (pitch == TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t)) {
                memcpy(twx_harness_rec.video_argb, data,
                    sizeof twx_harness_rec.video_argb);
            } else if (pitch == TWX_HARNESS_FRAME_WIDTH * sizeof(uint16_t)) {
                memcpy(twx_harness_rec.video_rgb565, data,
                    sizeof twx_harness_rec.video_rgb565);
            }
        } else if (width == TWX_HARNESS_FRAME_WIDTH &&
                   height == TWX_HARNESS_FRAME_MAX_HEIGHT) {
            /* The PAL 160x228 crop copies into the separate PAL buffers so the
             * NTSC capture is untouched and the larger frame is never
             * truncated. */
            if (pitch == TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t)) {
                memcpy(twx_harness_rec.video_argb_pal, data,
                    sizeof twx_harness_rec.video_argb_pal);
                twx_harness_rec.video_has_frame_pal = true;
            } else if (pitch == TWX_HARNESS_FRAME_WIDTH * sizeof(uint16_t)) {
                memcpy(twx_harness_rec.video_rgb565_pal, data,
                    sizeof twx_harness_rec.video_rgb565_pal);
                twx_harness_rec.video_has_frame_pal = true;
            }
        }
    }
}

static void record_audio(int16_t left, int16_t right)
{
    (void)left;
    (void)right;
    guard_loaded("audio_sample");
    ++twx_harness_rec.audio_calls;
}

static size_t record_audio_batch(const int16_t *data, size_t frames)
{
    guard_loaded("audio_sample_batch");
    /* A NULL pointer with a non-zero frame count is an adapter contract
     * violation: without this check the lane would compare stale buffer
     * contents instead of failing closed. */
    if (!data && frames != 0u) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: audio batch has a NULL pointer with %zu frames\n",
            frames);
        exit(1);
    }
    ++twx_harness_rec.audio_batch_calls;
    twx_harness_rec.audio_batch_frames = (unsigned)frames;
    twx_harness_rec.audio_batch_overflow = frames > TWX_LIBRETRO_AUDIO_CAPACITY;
    if (data && frames <= TWX_LIBRETRO_AUDIO_CAPACITY)
        memcpy(twx_harness_rec.audio_batch_data, data,
            frames * 2u * sizeof(int16_t));
    return frames;
}

static void record_input_poll(void)
{
    guard_loaded("input_poll");
    ++twx_harness_rec.input_poll_calls;
    twx_harness_rec.input_state_polled_this_call = true;
}

static int16_t record_input_state(unsigned port, unsigned device,
                                  unsigned index, unsigned id)
{
    unsigned slot = twx_harness_rec.last_state_id_count;
    int16_t value;

    guard_loaded("input_state");
    ++twx_harness_rec.input_state_calls;
    if (!twx_harness_rec.input_state_polled_this_call)
        twx_harness_rec.input_state_without_poll = true;
    if (slot < 16u) {
        twx_harness_rec.last_state_ids[slot] = id;
        ++twx_harness_rec.last_state_id_count;
    }
    ++twx_harness_rec.input_state_reads_this_call;

    /* Only the seven declared port-0 joypad IDs are scripted; any other
     * combination is reported released so an adapter reading elsewhere cannot
     * pick up a scripted value by accident. */
    if (port != 0u || device != RETRO_DEVICE_JOYPAD || index != 0u ||
        id >= 16u)
        return 0;
    value = twx_harness_rec.input_script[id];
    if (twx_harness_rec.input_state_diverges_after_seven &&
        twx_harness_rec.input_state_reads_this_call > 7u)
        return (int16_t)(value != 0 ? 0 : 1);
    return value;
}

void twx_harness_begin_call(void)
{
    twx_harness_rec.input_state_polled_this_call = false;
    twx_harness_rec.input_state_without_poll = false;
    twx_harness_rec.input_state_reads_this_call = 0u;
    twx_harness_rec.last_state_id_count = 0u;
}

static bool record_environment(unsigned cmd, void *data)
{
    ++twx_harness_rec.environment_calls;
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        return false;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        if (data)
            *(unsigned *)data = 0;
        return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: {
        const struct retro_message_ext *message =
            (const struct retro_message_ext *)data;
        if (message && message->msg) {
            (void)snprintf(twx_harness_rec.last_message,
                sizeof twx_harness_rec.last_message, "%s", message->msg);
        }
        ++twx_harness_rec.message_count;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_MESSAGE: {
        const struct retro_message *message =
            (const struct retro_message *)data;
        if (message && message->msg) {
            (void)snprintf(twx_harness_rec.last_message,
                sizeof twx_harness_rec.last_message, "%s", message->msg);
        }
        ++twx_harness_rec.message_count;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        const enum retro_pixel_format *format =
            (const enum retro_pixel_format *)data;
        unsigned index = twx_harness_rec.pixel_format_request_count;

        if (!format)
            return false;
        if (index < TWX_HARNESS_MAX_FORMAT_REQUESTS) {
            twx_harness_rec.pixel_format_requests[index] = (unsigned)*format;
            ++twx_harness_rec.pixel_format_request_count;
        }
        return (int)*format == twx_harness_pixel_format_accept;
    }
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: {
        const struct retro_input_descriptor *descriptors =
            (const struct retro_input_descriptor *)data;
        unsigned i;

        if (!descriptors)
            return false;
        twx_harness_rec.input_descriptor_count = 0u;
        twx_harness_rec.input_descriptor_terminated = false;
        for (i = 0; i < TWX_HARNESS_MAX_DESCRIPTORS; ++i) {
            twx_harness_rec.input_descriptors[i] = descriptors[i];
            if (descriptors[i].description == NULL) {
                twx_harness_rec.input_descriptor_terminated = true;
                break;
            }
            ++twx_harness_rec.input_descriptor_count;
        }
        return true;
    }
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: {
        const struct retro_controller_info *info =
            (const struct retro_controller_info *)data;
        unsigned i;

        if (!info)
            return false;
        twx_harness_rec.controller_info_count = 0u;
        twx_harness_rec.controller_info_terminated = false;
        for (i = 0; i < TWX_HARNESS_MAX_CONTROLLER_PORTS; ++i) {
            twx_harness_rec.controller_info[i] = info[i];
            if (info[i].types == NULL && info[i].num_types == 0u) {
                twx_harness_rec.controller_info_terminated = true;
                break;
            }
            ++twx_harness_rec.controller_info_count;
        }
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *variable = (struct retro_variable *)data;

        /* A real frontend answers the mapper option and reports every other key
         * as unset. Without this case the adapter defaults to unbanked-4k and
         * refuses every Beacon image as a wrong-size load. */
        if (!variable || !variable->key)
            return false;
        if (strcmp(variable->key, "twx_mapper") == 0) {
            variable->value = twx_harness_option_mapper;
            return true;
        }
        /* The region option answers its registered default so an existing lane
         * loads NTSC without the adapter's unset fallback message. */
        if (strcmp(variable->key, "twx_region") == 0) {
            variable->value = twx_harness_option_region;
            return true;
        }
        /* A real frontend that registered the palette option returns its
         * default value, region, so the presentation follows the loaded
         * television region. Reporting it unset would make every load emit the
         * adapter's bounded unset fallback message, which is not what the
         * registered default represents. */
        if (strcmp(variable->key, "twx_palette") == 0) {
            variable->value = "region";
            return true;
        }
        variable->value = NULL;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        if (data)
            *(bool *)data = twx_harness_option_update;
        return true;
    case RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT:
        if (data)
            *(unsigned *)data = twx_harness_savestate_context;
        return twx_harness_savestate_context_present;
    default:
        return false;
    }
}

void twx_harness_install(twx_harness_lib *lib)
{
    lib->set_environment(record_environment);
    lib->set_video_refresh(record_video);
    lib->set_audio_sample(record_audio);
    lib->set_audio_sample_batch(record_audio_batch);
    lib->set_input_poll(record_input_poll);
    lib->set_input_state(record_input_state);
}

static void *resolve_symbol(void *handle, const char *name)
{
    void *symbol;

    dlerror();
    symbol = dlsym(handle, name);
    if (!symbol || dlerror() != NULL) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: missing symbol %s\n", name);
        return NULL;
    }
    return symbol;
}

int twx_harness_open(const char *path, twx_harness_lib *out)
{
    memset(out, 0, sizeof *out);
    out->handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!out->handle) {
        const char *error = dlerror();
        (void)fprintf(stderr, "LIBRETRO_HARNESS_MISMATCH: dlopen: %s\n",
            error ? error : "unknown error");
        return 1;
    }
#define TWX_HARNESS_RESOLVE(name, type, symbol) \
    do { \
        void *resolved = resolve_symbol(out->handle, #symbol); \
        if (!resolved) { \
            (void)dlclose(out->handle); \
            out->handle = NULL; \
            return 1; \
        } \
        out->name = (type)resolved; \
    } while (0);
    TWX_HARNESS_FUNCTIONS(TWX_HARNESS_RESOLVE)
#undef TWX_HARNESS_RESOLVE
    return 0;
}

int twx_harness_close(twx_harness_lib *lib)
{
    if (!lib->handle)
        return 0;
    if (dlclose(lib->handle) != 0) {
        const char *error = dlerror();
        (void)fprintf(stderr, "LIBRETRO_HARNESS_MISMATCH: dlclose: %s\n",
            error ? error : "unknown error");
        lib->handle = NULL;
        return 1;
    }
    lib->handle = NULL;
    return 0;
}

void twx_harness_require(bool condition, const char *message)
{
    if (!condition) {
        (void)fprintf(stderr, "LIBRETRO_HARNESS_MISMATCH: %s\n", message);
        exit(1);
    }
}

int twx_harness_lsan_check(int *present)
{
    int (*check)(void);

    if (present)
        *present = 0;
    check = (int (*)(void))dlsym(RTLD_DEFAULT,
        "__lsan_do_recoverable_leak_check");
    if (!check)
        return 0;
    if (present)
        *present = 1;
    return check();
}
