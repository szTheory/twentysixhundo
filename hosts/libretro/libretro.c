/* twentysixhundo libretro adapter skeleton.
 *
 * This translation unit owns the 25 libretro API v1 exports and the single
 * core instance. It maps the frontend contract onto the unchanged public
 * native API and never reaches into the core internals. Content admission,
 * lifecycle and diagnostics stay inside this boundary; presentation, audio
 * submission and input descriptors belong to later phases. */

#include "instance.h"
#include "video.h"
#include "audio.h"
#include "presentation.h"

#include <stdio.h>
#include <string.h>

#ifndef TWX_LIBRETRO_VERSION
#define TWX_LIBRETRO_VERSION "0.13.0"
#endif

/* The one non-static definition. */
twx_libretro_instance g_instance;

/* The seven declared controls, all on port 0 with the base JOYPAD device and
 * index 0, followed by a NULL-description terminator. The strings stay valid
 * for the module's lifetime. The set is content-independent and does not change
 * with the accepted port-0 device, so retro_set_controller_port_device never
 * re-registers it. */
static const struct retro_input_descriptor twx_input_descriptors[] = {
    { 0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_UP, "D-Pad Up" },
    { 0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_DOWN, "D-Pad Down" },
    { 0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_LEFT, "D-Pad Left" },
    { 0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_RIGHT,
      "D-Pad Right" },
    { 0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_B, "Fire" },
    { 0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_START, "Reset" },
    { 0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_SELECT, "Select" },
    { 0u, 0u, 0u, 0u, NULL }
};

/* Port 0 is an Atari 2600 joystick. Controller info declares the device type,
 * not the individual buttons (those are the descriptor set), and lists the
 * joypad only; RETRO_DEVICE_NONE is accepted silently as a disconnect. */
static const struct retro_controller_description twx_port0_types[] = {
    { "Atari 2600 Joystick", RETRO_DEVICE_JOYPAD }
};

static const struct retro_controller_info twx_controller_info[] = {
    { twx_port0_types, 1u },
    { NULL, 0u }
};

static void twx_libretro_register_input_descriptors(void)
{
    if (!g_instance.environ_cb)
        return;
    (void)g_instance.environ_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS,
        (void *)twx_input_descriptors);
}

static void twx_libretro_register_controller_info(void)
{
    if (!g_instance.environ_cb)
        return;
    (void)g_instance.environ_cb(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO,
        (void *)twx_controller_info);
}

void twx_libretro_emit_message(const char *text, enum retro_log_level level)
{
    struct retro_message_ext message_ext;
    struct retro_message message;

    if (!text)
        return;

    if (!g_instance.environ_cb) {
        fprintf(stderr, "%s\n", text);
        return;
    }

    memset(&message_ext, 0, sizeof message_ext);
    message_ext.msg = text;
    message_ext.duration = 3000;
    message_ext.priority = 3;
    message_ext.level = level;
    message_ext.target = RETRO_MESSAGE_TARGET_OSD;
    message_ext.type = RETRO_MESSAGE_TYPE_NOTIFICATION;
    message_ext.progress = -1;
    if (g_instance.environ_cb(RETRO_ENVIRONMENT_SET_MESSAGE_EXT, &message_ext))
        return;

    message.msg = text;
    message.frames = 180;
    if (g_instance.environ_cb(RETRO_ENVIRONMENT_SET_MESSAGE, &message))
        return;

    if (g_instance.log_cb) {
        g_instance.log_cb(level, "%s", text);
        return;
    }
    fprintf(stderr, "%s\n", text);
}

const char *twx_libretro_region_value(twx_presentation_region region)
{
    return region == TWX_PRESENTATION_PAL ? "pal" : "ntsc";
}

/* Read twx_region once at load and map it onto the fixed allowlist. An unset,
 * empty or unknown value falls back to NTSC with one bounded, path-free
 * message; the caller value is never echoed. */
twx_presentation_region twx_libretro_resolve_region(void)
{
    struct retro_variable variable;
    const char *value;

    memset(&variable, 0, sizeof variable);
    variable.key = "twx_region";
    variable.value = NULL;
    if (g_instance.environ_cb)
        (void)g_instance.environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &variable);

    value = variable.value;
    if (value && strcmp(value, "pal") == 0)
        return TWX_PRESENTATION_PAL;
    if (value && strcmp(value, "ntsc") == 0)
        return TWX_PRESENTATION_NTSC;
    twx_libretro_emit_message(
        "twentysixhundo: twx_region is unset or unknown; using ntsc.",
        RETRO_LOG_WARN);
    return TWX_PRESENTATION_NTSC;
}

RETRO_API void retro_set_environment(retro_environment_t cb)
{
    g_instance.environ_cb = cb;
    /* Clear the previous frontend's logger first: a later environment that
     * does not provide the log interface must not retain a stale callback. */
    g_instance.log_cb = NULL;
    if (cb) {
        struct retro_log_callback logging;
        memset(&logging, 0, sizeof logging);
        if (cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logging))
            g_instance.log_cb = logging.log;
    }
    twx_libretro_register_options();
    /* Descriptors are registered early so a frontend can present and bind the
     * controls before content loads. */
    twx_libretro_register_input_descriptors();
}

RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb)
{
    g_instance.video_cb = cb;
}

RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb)
{
    g_instance.audio_cb = cb;
}

RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb)
{
    g_instance.audio_batch_cb = cb;
}

RETRO_API void retro_set_input_poll(retro_input_poll_t cb)
{
    g_instance.input_poll_cb = cb;
}

RETRO_API void retro_set_input_state(retro_input_state_t cb)
{
    g_instance.input_state_cb = cb;
}

RETRO_API void retro_init(void)
{
    if (g_instance.initialized)
        return;
    g_instance.machine = NULL;
    g_instance.loaded = false;
    g_instance.loaded_mapper = TWX_CART_UNBANKED_4K;
    g_instance.loaded_mapper_value = NULL;
    g_instance.reported_mapper_value = NULL;
    g_instance.loaded_region = TWX_PRESENTATION_NTSC;
    g_instance.loaded_region_value = NULL;
    g_instance.reported_region_value = NULL;
    g_instance.region_update_reported = false;
    g_instance.loaded_palette_value = NULL;
    g_instance.reported_palette_value = NULL;
    g_instance.palette_update_reported = false;
    memset(&g_instance.input, 0, sizeof g_instance.input);
    g_instance.port0_device = RETRO_DEVICE_JOYPAD;
    g_instance.message[0] = '\0';
    twx_libretro_video_reset(true);
    g_instance.initialized = true;
}

RETRO_API void retro_deinit(void)
{
    if (!g_instance.initialized)
        return;
    if (g_instance.loaded)
        retro_unload_game();
    g_instance.machine = NULL;
    g_instance.loaded = false;
    g_instance.loaded_mapper = TWX_CART_UNBANKED_4K;
    g_instance.loaded_mapper_value = NULL;
    g_instance.reported_mapper_value = NULL;
    g_instance.loaded_region = TWX_PRESENTATION_NTSC;
    g_instance.loaded_region_value = NULL;
    g_instance.reported_region_value = NULL;
    g_instance.region_update_reported = false;
    g_instance.loaded_palette_value = NULL;
    g_instance.reported_palette_value = NULL;
    g_instance.palette_update_reported = false;
    memset(&g_instance.input, 0, sizeof g_instance.input);
    g_instance.port0_device = RETRO_DEVICE_JOYPAD;
    g_instance.message[0] = '\0';
    twx_libretro_video_reset(true);
    g_instance.initialized = false;
}

RETRO_API unsigned retro_api_version(void)
{
    return RETRO_API_VERSION;
}

RETRO_API void retro_get_system_info(struct retro_system_info *info)
{
    if (!info)
        return;
    info->library_name = "twentysixhundo";
    info->library_version = TWX_LIBRETRO_VERSION;
    info->valid_extensions = "a26|bin";
    info->need_fullpath = false;
    info->block_extract = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info *info)
{
    /* The loaded row drives every A/V field, so geometry, aspect and fps
     * cannot disagree. Before load the NTSC row is reported, keeping the
     * pinned NTSC ABI contract; after a PAL load the same row lookup yields
     * the PAL crop and the exact PAL rational. A NULL row fails closed with
     * the struct zeroed rather than reporting a default. */
    const twx_presentation_row *row;

    if (!info)
        return;
    memset(info, 0, sizeof *info);
    row = twx_presentation_row_for_region(g_instance.loaded ?
        g_instance.loaded_region : TWX_PRESENTATION_NTSC);
    if (!row)
        return;
    info->geometry.base_width = row->crop_width;
    info->geometry.base_height = row->crop_height;
    info->geometry.max_width = row->crop_width;
    info->geometry.max_height = row->crop_height;
    info->geometry.aspect_ratio = (float)row->aspect_num /
        (float)row->aspect_den;
    info->timing.fps = (double)row->frame_rate_num /
        (double)row->frame_rate_den;
    info->timing.sample_rate = 48000.0;
}

RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device)
{
    if (port != 0u)
        return;
    /* Accept exactly the base JOYPAD and NONE devices. Every other value,
     * including RETRO_DEVICE_SUBCLASS encodings, is ignored by leaving the
     * stored device unchanged. The device argument is never masked with
     * RETRO_DEVICE_MASK, which would silently accept a subclass. The descriptor
     * set does not depend on the accepted device, so it is not re-registered
     * here. */
    if (device == RETRO_DEVICE_JOYPAD || device == RETRO_DEVICE_NONE)
        g_instance.port0_device = device;
}

RETRO_API void retro_reset(void)
{
    if (!g_instance.loaded || !g_instance.machine)
        return;
    (void)twx_machine_reset(g_instance.machine);
    /* A non-full reset preserves the stable published front so the next run
     * resubmits it until a new frame is produced. */
    twx_libretro_video_reset(false);
}

/* The region observed through the frontend's single update flag. An unset,
 * empty or unknown value resolves silently to ntsc: only the load path reports
 * an unknown region value, so a post-load observation never repeats it. */
static const char *twx_libretro_observed_region_value(const char *value)
{
    if (value && strcmp(value, "pal") == 0)
        return "pal";
    return "ntsc";
}

/* The palette value normalized for the update comparison: an unset, empty or
 * unknown value resolves to the follow-region default, so it compares equal to
 * the loaded region value and never reports a spurious change. */
static const char *twx_libretro_normalized_palette_value(const char *value)
{
    if (value && strcmp(value, "ntsc") == 0)
        return "ntsc";
    if (value && strcmp(value, "pal") == 0)
        return "pal";
    return "region";
}

/* The region, mapper and palette are captured at load. A frontend option change
 * after load is never applied live: it is reported once as requiring a content
 * restart, and the loaded machine, cartridge, board and presentation are left
 * untouched.
 *
 * The three observations share the frontend's single update flag, so this
 * function reads GET_VARIABLE_UPDATE exactly once and then observes the region,
 * the mapper and the presentation-only palette in that same call. Every changed
 * option is reported in the call: a simultaneous region and mapper (or palette)
 * change must not drop the lower-precedence notice, because the next retro_run
 * sees the update flag already cleared. The loaded/reported latches keep each
 * message to at most once per load. */
static void twx_libretro_check_option_updates(void)
{
    struct retro_variable variable;
    const twx_mapper_entry *entry;
    const char *requested;
    bool updated = false;
    char text[TWX_LIBRETRO_MESSAGE_CAPACITY];

    if (!g_instance.environ_cb)
        return;
    /* GET_VARIABLE_UPDATE must be checked first: the first GET_VARIABLE clears
     * the frontend's update flag, so all three observations are made here. */
    if (!g_instance.environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) ||
        !updated)
        return;

    /* The region is observed first. */
    memset(&variable, 0, sizeof variable);
    variable.key = "twx_region";
    variable.value = NULL;
    (void)g_instance.environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &variable);
    requested = twx_libretro_observed_region_value(variable.value);
    if (!((g_instance.loaded_region_value &&
           strcmp(requested, g_instance.loaded_region_value) == 0) ||
          (g_instance.reported_region_value &&
           strcmp(requested, g_instance.reported_region_value) == 0))) {
        snprintf(text, sizeof text,
            "twentysixhundo: twx_region changed to %s; restart content for it to take effect.",
            requested);
        twx_libretro_emit_message(text, RETRO_LOG_WARN);
        g_instance.reported_region_value = requested;
        g_instance.region_update_reported = true;
    }

    /* The mapper is observed second. */
    memset(&variable, 0, sizeof variable);
    variable.key = "twx_mapper";
    variable.value = NULL;
    (void)g_instance.environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &variable);

    entry = twx_libretro_mapper_lookup(variable.value);
    requested = entry ? entry->value : "unbanked-4k";
    if (!((g_instance.loaded_mapper_value &&
           strcmp(requested, g_instance.loaded_mapper_value) == 0) ||
          (g_instance.reported_mapper_value &&
           strcmp(requested, g_instance.reported_mapper_value) == 0))) {
        snprintf(text, sizeof text,
            "twentysixhundo: twx_mapper changed to %s; restart content for it to take effect.",
            requested);
        twx_libretro_emit_message(text, RETRO_LOG_WARN);
        g_instance.reported_mapper_value = requested;
    }

    /* The palette is observed third. The requested value is normalized (unset,
     * empty or unknown resolving to the follow-region default) and compared
     * against the loaded and already-reported values, so a repeated value emits
     * no duplicate and a change is reported once with fixed text. */
    memset(&variable, 0, sizeof variable);
    variable.key = "twx_palette";
    variable.value = NULL;
    (void)g_instance.environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &variable);
    requested = twx_libretro_normalized_palette_value(variable.value);
    if ((g_instance.loaded_palette_value &&
         strcmp(requested, g_instance.loaded_palette_value) == 0) ||
        (g_instance.reported_palette_value &&
         strcmp(requested, g_instance.reported_palette_value) == 0))
        return;
    twx_libretro_emit_message(
        "twentysixhundo: twx_palette selection is applied at load; restart content for a change to take effect.",
        RETRO_LOG_WARN);
    g_instance.reported_palette_value = requested;
    g_instance.palette_update_reported = true;
}

/* Apply the presentation palette once per content load. `region` (and an
 * unset or empty value) selects no explicit palette, so the presentation keeps
 * the loaded region's default. An explicit ntsc or pal selects that table and,
 * when it differs from the region's default, emits one bounded warning because
 * it changes presented colors only. An unknown value follows the region with
 * one bounded, path-free message. The selection never reaches machine state. */
static void twx_libretro_select_palette(void)
{
    struct retro_variable variable;
    const char *value = NULL;
    const char *normalized = "region";
    twx_palette_id selected = TWX_PALETTE_NTSC;
    bool explicit_selection = false;

    if (g_instance.environ_cb) {
        memset(&variable, 0, sizeof variable);
        variable.key = "twx_palette";
        variable.value = NULL;
        (void)g_instance.environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &variable);
        value = variable.value;
    }
    if (value && strcmp(value, "ntsc") == 0) {
        normalized = "ntsc";
        selected = TWX_PALETTE_NTSC;
        explicit_selection = true;
    } else if (value && strcmp(value, "pal") == 0) {
        normalized = "pal";
        selected = TWX_PALETTE_PAL;
        explicit_selection = true;
    } else if (value && value[0] != '\0' && strcmp(value, "region") != 0) {
        twx_libretro_emit_message(
            "twentysixhundo: twx_palette is unset or unknown; following the loaded region.",
            RETRO_LOG_WARN);
    }

    if (explicit_selection) {
        const twx_presentation_row *row =
            twx_presentation_row_for_region(g_instance.loaded_region);

        twx_libretro_video_select_palette(selected);
        if (row && row->default_palette != selected)
            twx_libretro_emit_message(
                "twentysixhundo: twx_palette selects a cross-region palette; it applies to presented colors only and does not change the region.",
                RETRO_LOG_WARN);
    }
    g_instance.loaded_palette_value = normalized;
    g_instance.reported_palette_value = normalized;
    g_instance.palette_update_reported = false;
}

/* Build the one input snapshot for a non-stopped call. The frontend's state
 * callback is consulted only after the poll, only for port 0 with the accepted
 * JOYPAD device, and only for the seven declared IDs; a nonzero return means
 * pressed. A missing callback or a NONE device yields an all-zero snapshot and
 * no state reads. */
static void twx_libretro_sample_input(twx_input *out)
{
    memset(out, 0, sizeof *out);
    if (g_instance.port0_device != RETRO_DEVICE_JOYPAD ||
        !g_instance.input_state_cb)
        return;
    out->joystick_up = g_instance.input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
        RETRO_DEVICE_ID_JOYPAD_UP) != 0;
    out->joystick_down = g_instance.input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
        RETRO_DEVICE_ID_JOYPAD_DOWN) != 0;
    out->joystick_left = g_instance.input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
        RETRO_DEVICE_ID_JOYPAD_LEFT) != 0;
    out->joystick_right = g_instance.input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
        RETRO_DEVICE_ID_JOYPAD_RIGHT) != 0;
    out->joystick_fire = g_instance.input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
        RETRO_DEVICE_ID_JOYPAD_B) != 0;
    out->console_select = g_instance.input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
        RETRO_DEVICE_ID_JOYPAD_SELECT) != 0;
    out->console_reset = g_instance.input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
        RETRO_DEVICE_ID_JOYPAD_START) != 0;
}

RETRO_API void retro_run(void)
{
    if (!g_instance.loaded)
        return;
    twx_libretro_check_option_updates();
    /* Exactly one poll per call, including a stopped call: the libretro header
     * requires at least one poll during retro_run. The poll sits above the
     * stopped guard so the Phase 31/32 stopped-call assertions stay valid. */
    if (g_instance.input_poll_cb)
        g_instance.input_poll_cb();
    if (twx_libretro_video_is_stopped()) {
        /* A stopped call reads no state, advances nothing and publishes
         * nothing; it uses an all-zero snapshot. */
        memset(&g_instance.input, 0, sizeof g_instance.input);
        return;
    }
    twx_libretro_sample_input(&g_instance.input);
    twx_libretro_video_run(&g_instance.input);
}

/* A savestate context the adapter can honor. A missing environment callback or
 * an unset query means an older frontend, which is the normal context. The
 * netplay rollback context and any unknown value are refused with one bounded,
 * path-free literal before the machine is touched. */
static bool twx_libretro_savestate_context_supported(void)
{
    enum retro_savestate_context context = RETRO_SAVESTATE_CONTEXT_NORMAL;

    if (!g_instance.environ_cb)
        return true;
    if (!g_instance.environ_cb(RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT,
            &context))
        return true;
    switch (context) {
    case RETRO_SAVESTATE_CONTEXT_NORMAL:
    case RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE:
    case RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_BINARY:
    case RETRO_SAVESTATE_CONTEXT_SAME_INSTANCE_MANAGED:
        return true;
    case RETRO_SAVESTATE_CONTEXT_ROLLBACK_NETPLAY:
    case RETRO_SAVESTATE_CONTEXT_UNKNOWN:
    default:
        twx_libretro_emit_message(
            "twentysixhundo: this savestate context is unsupported.",
            RETRO_LOG_ERROR);
        return false;
    }
}

/* The native wire extent, asked from the machine rather than restated. Returns
 * 0 before content is loaded, when there is no machine to size. The three
 * serialize callbacks all compare against this one value, so a native format
 * advance cannot leave the adapter carrying a second statement of the extent. */
static size_t twx_libretro_snapshot_size(void)
{
    size_t size = 0u;

    if (!g_instance.loaded || !g_instance.machine)
        return 0u;
    if (twx_machine_snapshot_size(g_instance.machine, &size) != TWX_OK)
        return 0u;
    return size;
}

/* The serialized payload is the native snapshot: format 8 for NTSC and format
 * 9 for PAL. The adapter is a policy shim over the wire, never an encoder. Before content is
 * loaded the size is 0, so a frontend that allocated its buffer at load never
 * sees the size grow. */
RETRO_API size_t retro_serialize_size(void)
{
    return twx_libretro_snapshot_size();
}

RETRO_API bool retro_serialize(void *data, size_t len)
{
    const size_t size = twx_libretro_snapshot_size();
    size_t written = 0u;

    if (size == 0u || !data || len < size)
        return false;
    if (!twx_libretro_savestate_context_supported())
        return false;
    if (twx_machine_save_snapshot(g_instance.machine, data, len, &written) !=
            TWX_OK ||
        written != size)
        return false;
    return true;
}

RETRO_API bool retro_unserialize(const void *data, size_t len)
{
    const size_t size = twx_libretro_snapshot_size();

    if (size == 0u || !data)
        return false;
    if (!twx_libretro_savestate_context_supported())
        return false;
    /* Delegate the extent decision to the core decoder: it accepts exactly the
     * legacy pair ladder plus the current record and refuses anything else
     * before reading a field. A second copy of that ladder here would be a
     * second statement of the wire and could refuse a legacy savestate the
     * native decoder accepts. */
    if (twx_machine_restore_snapshot(g_instance.machine, data, len) != TWX_OK)
        return false;
    /* The machine jumped to the saved guest clock; the presentation stays at
     * its boundary state. Discard speculative audio from the per-call
     * accumulator (keeping the one-shot stop flag) and re-anchor the cached
     * guest clock on the next advance. The caller's input buffer is never
     * written. */
    twx_libretro_audio_discard();
    twx_libretro_video_mark_restored();
    return true;
}

RETRO_API void retro_cheat_reset(void)
{
}

RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char *code)
{
    (void)index;
    (void)enabled;
    (void)code;
}

RETRO_API bool retro_load_game(const struct retro_game_info *game)
{
    twx_cartridge_id board;
    twx_cartridge_info info;
    twx_presentation_region region;
    twx_profile_id profile;
    twx_machine *machine = NULL;

    if (g_instance.loaded) {
        twx_libretro_emit_message(
            "twentysixhundo: content already loaded; unload before loading new content.",
            RETRO_LOG_WARN);
        return false;
    }
    if (!game || !game->data || game->size == 0) {
        twx_libretro_emit_message(
            "twentysixhundo: no content buffer was supplied.",
            RETRO_LOG_ERROR);
        return false;
    }

    board = twx_libretro_resolve_mapper();
    if (twx_cartridge_get_info(board, &info) != TWX_OK) {
        twx_libretro_emit_message(
            "twentysixhundo: the selected mapper is unavailable.",
            RETRO_LOG_ERROR);
        return false;
    }
    if (game->size != info.image_size) {
        snprintf(g_instance.message, sizeof g_instance.message,
            "twentysixhundo: twx_mapper=%s expects %zu bytes; received %zu bytes. Content not loaded.",
            twx_libretro_mapper_value(board), info.image_size, game->size);
        twx_libretro_emit_message(g_instance.message, RETRO_LOG_ERROR);
        return false;
    }

    /* Negotiate the frontend pixel format before creating the machine:
     * XRGB8888 first, then the RGB565 fallback. A frontend that refuses both
     * is refused at load before any machine exists. */
    if (!twx_libretro_video_negotiate_format()) {
        twx_libretro_emit_message(
            "twentysixhundo: no supported pixel format.",
            RETRO_LOG_ERROR);
        return false;
    }

    /* The region is captured once at load, after the wrong-size refusal and the
     * pixel-format negotiation, so a refusal still emits exactly one message.
     * The profile is derived through the single region-to-profile conversion
     * and the machine is created on that profile; an invalid region fails
     * closed before any machine exists. */
    region = twx_libretro_resolve_region();
    profile = twx_presentation_profile_for_region(region);
    if (profile == (twx_profile_id)-1) {
        twx_libretro_emit_message(
            "twentysixhundo: machine creation failed.",
            RETRO_LOG_ERROR);
        return false;
    }
    if (twx_machine_create(profile, &machine) != TWX_OK) {
        twx_libretro_emit_message(
            "twentysixhundo: machine creation failed.",
            RETRO_LOG_ERROR);
        return false;
    }
    if (twx_machine_load_cartridge(machine, board,
            (const uint8_t *)game->data, game->size) != TWX_OK) {
        twx_machine_destroy(machine);
        twx_libretro_emit_message(
            "twentysixhundo: cartridge load failed.",
            RETRO_LOG_ERROR);
        return false;
    }

    g_instance.machine = machine;
    g_instance.loaded = true;
    g_instance.loaded_mapper = board;
    g_instance.loaded_mapper_value = twx_libretro_mapper_value(board);
    g_instance.reported_mapper_value = g_instance.loaded_mapper_value;
    g_instance.loaded_region = region;
    g_instance.loaded_region_value = twx_libretro_region_value(region);
    g_instance.reported_region_value = g_instance.loaded_region_value;
    g_instance.region_update_reported = false;
    /* Select the region's presentation row and stop silence after the machine
     * exists and before the palette selection, so a PAL machine assembles the
     * PAL crop and submits the PAL silence. */
    twx_libretro_video_select_region(region);
    twx_libretro_audio_select_region(region);
    /* The palette is presentation-only and is selected once per content load.
     * It is applied after the machine exists so a load that fails earlier
     * never touches presentation state. */
    twx_libretro_select_palette();
    /* The preceding unload or init already cleared this state through the video
     * reset funnel; this is the explicit reload clear required by AUDIO-02. It
     * deliberately avoids a full video reset here, which would reset the
     * negotiated pixel format back to 0RGB1555. */
    twx_libretro_audio_reset(true);
    /* Controller info is registered on the successful load path, after the
     * device type is known to the frontend. */
    twx_libretro_register_controller_info();
    return true;
}

RETRO_API bool retro_load_game_special(unsigned game_type,
    const struct retro_game_info *info, size_t num_info)
{
    (void)game_type;
    (void)info;
    (void)num_info;
    return false;
}

RETRO_API void retro_unload_game(void)
{
    if (g_instance.machine)
        twx_machine_destroy(g_instance.machine);
    g_instance.machine = NULL;
    g_instance.loaded = false;
    g_instance.loaded_mapper = TWX_CART_UNBANKED_4K;
    g_instance.loaded_mapper_value = NULL;
    g_instance.reported_mapper_value = NULL;
    g_instance.loaded_region = TWX_PRESENTATION_NTSC;
    g_instance.loaded_region_value = NULL;
    g_instance.reported_region_value = NULL;
    g_instance.region_update_reported = false;
    g_instance.loaded_palette_value = NULL;
    g_instance.reported_palette_value = NULL;
    g_instance.palette_update_reported = false;
    twx_libretro_video_reset(true);
}

RETRO_API unsigned retro_get_region(void)
{
    /* The loaded region only: NTSC before load and after unload, PAL only while
     * a PAL machine is loaded. */
    if (g_instance.loaded && g_instance.loaded_region == TWX_PRESENTATION_PAL)
        return RETRO_REGION_PAL;
    return RETRO_REGION_NTSC;
}

RETRO_API void *retro_get_memory_data(unsigned id)
{
    (void)id;
    return NULL;
}

RETRO_API size_t retro_get_memory_size(unsigned id)
{
    (void)id;
    return 0;
}
