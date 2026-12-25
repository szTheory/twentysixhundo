/* Region-option harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the real module through harness_common and installs a
 * frontend model that answers the core-option environment calls. It inspects
 * the twx_region registration shape for the v2, v1 and v0 APIs, proves
 * retro_get_region is NTSC before load and after an NTSC load, proves a PAL
 * load reports RETRO_REGION_PAL and publishes a 160x228 frame from the authored
 * frame-probe guest, and proves an unset value falls back to NTSC with exactly
 * one bounded, path-free message.
 *
 * twx_region has exactly two values, ntsc and pal, and no auto value. The
 * machine profile is selected once at load; there is no live change here. */

#define _GNU_SOURCE

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWX_MODEL_MESSAGE_CAPACITY 256
#define TWX_MODEL_MAX_MESSAGES 16

#define TWX_REGION_OPTION_KEY "twx_region"
#define TWX_REGION_DESC "Region"
#define TWX_REGION_INFO \
    "Selects the television region. A change takes effect on the next content load."
#define TWX_REGION_DEFAULT "ntsc"
#define TWX_REGION_FALLBACK_LOG \
    "twentysixhundo: twx_region is unset or unknown; using ntsc."
#define TWX_REGION_RESTART_LOG \
    "twentysixhundo: twx_region changed to pal; restart content for it to take effect."
#define TWX_REGION_MAPPER_RESTART_LOG \
    "twentysixhundo: twx_mapper changed to f8-8k; restart content for it to take effect."

/* The two published video contracts as exact rationals: the pre-load NTSC
 * contract that the pinned .info ABI check also asserts, and the PAL contract
 * the loaded row must report. Neither is a rounded decimal. */
#define TWX_REGION_NTSC_FPS_NUM 3579545u
#define TWX_REGION_NTSC_FPS_DEN 59736u
#define TWX_REGION_PAL_FPS_NUM 3546894u
#define TWX_REGION_PAL_FPS_DEN 71136u
#define TWX_REGION_NTSC_WIDTH 160u
#define TWX_REGION_NTSC_HEIGHT 192u
#define TWX_REGION_PAL_HEIGHT 228u

/* The frozen format-8/9 wire extent. The harness cannot call the hidden native
 * API, so it states the documented size the adapter must serialize. */
#define TWX_REGION_SNAPSHOT_SIZE 692u
#define TWX_REGION_SNAPSHOT_CAPACITY 1024u

/* The authored frame-probe guest is a 4 KiB unbanked image. */
#define TWX_REGION_ROM_SIZE TWX_FIXTURE_ROM_SIZE

typedef struct twx_frontend_model {
    unsigned options_version;
    bool set_v2_result;
    unsigned v2_calls;
    unsigned v1_calls;
    unsigned v0_calls;
    const struct retro_core_option_v2_definition *v2_definitions;
    const struct retro_core_option_v2_category *v2_categories;
    const struct retro_core_option_definition *v1_definitions;
    const struct retro_variable *v0_variables;
    const char *mapper_value;
    const char *region_value;
    const char *palette_value;
    bool update_flag;
    unsigned get_variable_calls;
    unsigned get_variable_update_calls;
    unsigned message_count;
    char messages[TWX_MODEL_MAX_MESSAGES][TWX_MODEL_MESSAGE_CAPACITY];
} twx_frontend_model;

static twx_frontend_model model;

static void record_message(const char *text)
{
    if (model.message_count < TWX_MODEL_MAX_MESSAGES) {
        (void)snprintf(model.messages[model.message_count],
            TWX_MODEL_MESSAGE_CAPACITY, "%s", text);
        ++model.message_count;
    }
}

static void clear_messages(void)
{
    model.message_count = 0;
}

static unsigned count_messages_containing(const char *needle)
{
    unsigned count = 0;
    unsigned i;

    for (i = 0; i < model.message_count; ++i) {
        if (strstr(model.messages[i], needle))
            ++count;
    }
    return count;
}

static bool model_environment(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        return false;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        if (data)
            *(unsigned *)data = model.options_version;
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: {
        const struct retro_core_options_v2 *options =
            (const struct retro_core_options_v2 *)data;

        ++model.v2_calls;
        if (options) {
            model.v2_definitions = options->definitions;
            model.v2_categories = options->categories;
        }
        return model.set_v2_result;
    }
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
        ++model.v1_calls;
        model.v1_definitions =
            (const struct retro_core_option_definition *)data;
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES:
        ++model.v0_calls;
        model.v0_variables = (const struct retro_variable *)data;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *variable = (struct retro_variable *)data;

        ++model.get_variable_calls;
        /* A real frontend clears the update flag inside GET_VARIABLE. */
        model.update_flag = false;
        if (!variable || !variable->key)
            return false;
        if (strcmp(variable->key, "twx_mapper") == 0) {
            variable->value = model.mapper_value;
            return true;
        }
        if (strcmp(variable->key, TWX_REGION_OPTION_KEY) == 0) {
            variable->value = model.region_value;
            return true;
        }
        if (strcmp(variable->key, "twx_palette") == 0) {
            variable->value = model.palette_value;
            return true;
        }
        variable->value = NULL;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        ++model.get_variable_update_calls;
        if (data)
            *(bool *)data = model.update_flag;
        return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: {
        const struct retro_message_ext *message =
            (const struct retro_message_ext *)data;

        if (message && message->msg)
            record_message(message->msg);
        return true;
    }
    case RETRO_ENVIRONMENT_SET_MESSAGE: {
        const struct retro_message *message =
            (const struct retro_message *)data;

        if (message && message->msg)
            record_message(message->msg);
        return true;
    }
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        const enum retro_pixel_format *format =
            (const enum retro_pixel_format *)data;

        /* The harness models a frontend: it must accept the format the core
         * negotiates at load, or every correctly sized load is refused. */
        return format && *format == RETRO_PIXEL_FORMAT_XRGB8888;
    }
    default:
        return false;
    }
}

/* ------------------------------------------------------------------------- */
/* Registration shape                                                        */
/* ------------------------------------------------------------------------- */

static const struct retro_core_option_v2_definition *find_v2_region(
    const struct retro_core_option_v2_definition *definitions)
{
    size_t i;

    if (!definitions)
        return NULL;
    for (i = 0; definitions[i].key != NULL; ++i) {
        if (strcmp(definitions[i].key, TWX_REGION_OPTION_KEY) == 0)
            return &definitions[i];
    }
    return NULL;
}

static const struct retro_core_option_definition *find_v1_region(
    const struct retro_core_option_definition *definitions)
{
    size_t i;

    if (!definitions)
        return NULL;
    for (i = 0; definitions[i].key != NULL; ++i) {
        if (strcmp(definitions[i].key, TWX_REGION_OPTION_KEY) == 0)
            return &definitions[i];
    }
    return NULL;
}

static const struct retro_variable *find_v0_region(
    const struct retro_variable *variables)
{
    size_t i;

    if (!variables)
        return NULL;
    for (i = 0; variables[i].key != NULL; ++i) {
        if (strcmp(variables[i].key, TWX_REGION_OPTION_KEY) == 0)
            return &variables[i];
    }
    return NULL;
}

/* Validate one twx_region v2 definition: key, desc, exact info, exactly the
 * values ntsc then pal, a NULL terminator, the ntsc default and no auto value. */
static bool validate_region_v2(
    const struct retro_core_option_v2_definition *definition)
{
    if (!definition || !definition->key ||
        strcmp(definition->key, TWX_REGION_OPTION_KEY) != 0)
        return false;
    if (!definition->desc || strcmp(definition->desc, TWX_REGION_DESC) != 0)
        return false;
    if (!definition->info || strcmp(definition->info, TWX_REGION_INFO) != 0)
        return false;
    if (definition->desc_categorized || definition->info_categorized ||
        definition->category_key)
        return false;
    if (!definition->default_value ||
        strcmp(definition->default_value, TWX_REGION_DEFAULT) != 0)
        return false;
    if (!definition->values[0].value ||
        strcmp(definition->values[0].value, "ntsc") != 0)
        return false;
    if (definition->values[0].label != NULL)
        return false;
    if (!definition->values[1].value ||
        strcmp(definition->values[1].value, "pal") != 0)
        return false;
    if (definition->values[1].label != NULL)
        return false;
    if (definition->values[2].value != NULL)
        return false;
    return true;
}

static bool validate_v2(
    const struct retro_core_option_v2_definition *definitions)
{
    return validate_region_v2(find_v2_region(definitions));
}

static bool validate_v1(const struct retro_core_option_definition *definitions)
{
    const struct retro_core_option_definition *definition =
        find_v1_region(definitions);

    if (!definition)
        return false;
    if (!definition->key ||
        strcmp(definition->key, TWX_REGION_OPTION_KEY) != 0)
        return false;
    if (!definition->desc || strcmp(definition->desc, TWX_REGION_DESC) != 0)
        return false;
    if (!definition->info || strcmp(definition->info, TWX_REGION_INFO) != 0)
        return false;
    if (!definition->default_value ||
        strcmp(definition->default_value, TWX_REGION_DEFAULT) != 0)
        return false;
    if (!definition->values[0].value ||
        strcmp(definition->values[0].value, "ntsc") != 0)
        return false;
    if (definition->values[0].label != NULL)
        return false;
    if (!definition->values[1].value ||
        strcmp(definition->values[1].value, "pal") != 0)
        return false;
    if (definition->values[1].label != NULL)
        return false;
    if (definition->values[2].value != NULL)
        return false;
    return true;
}

static bool validate_v0(const struct retro_variable *variables)
{
    const struct retro_variable *entry = find_v0_region(variables);
    size_t i;
    bool terminated = false;

    if (!entry || !entry->value)
        return false;
    if (strcmp(entry->value, "Region; ntsc|pal") != 0)
        return false;
    for (i = 0; i < 8; ++i) {
        if (variables[i].key == NULL) {
            terminated = true;
            break;
        }
    }
    return terminated;
}

static void reset_registration_capture(void)
{
    model.v2_calls = 0;
    model.v1_calls = 0;
    model.v0_calls = 0;
    model.v2_definitions = NULL;
    model.v2_categories = NULL;
    model.v1_definitions = NULL;
    model.v0_variables = NULL;
}

static void run_registration_tests(twx_harness_lib *api)
{
    /* v2: exactly one SET_CORE_OPTIONS_V2 with the two-value region entry. */
    reset_registration_capture();
    model.options_version = 2;
    model.set_v2_result = true;
    api->set_environment(model_environment);
    twx_harness_require(model.v2_calls == 1 && model.v1_calls == 0 &&
                        model.v0_calls == 0,
        "v2 registration did not use SET_CORE_OPTIONS_V2 exclusively");
    twx_harness_require(model.v2_categories == NULL,
        "v2 registration supplied a category table");
    twx_harness_require(validate_v2(model.v2_definitions),
        "v2 registration does not expose the two-value twx_region contract");

    /* A false v2 return means "no categories", never a fallback. */
    reset_registration_capture();
    model.options_version = 2;
    model.set_v2_result = false;
    api->set_environment(model_environment);
    twx_harness_require(model.v2_calls == 1 && model.v1_calls == 0 &&
                        model.v0_calls == 0,
        "a false SET_CORE_OPTIONS_V2 return caused a fallback registration");

    /* v1: exactly one SET_CORE_OPTIONS with the same two-value entry. */
    reset_registration_capture();
    model.options_version = 1;
    model.set_v2_result = true;
    api->set_environment(model_environment);
    twx_harness_require(model.v1_calls == 1 && model.v2_calls == 0 &&
                        model.v0_calls == 0,
        "v1 registration did not use SET_CORE_OPTIONS exclusively");
    twx_harness_require(validate_v1(model.v1_definitions),
        "v1 registration does not expose the two-value twx_region contract");

    /* v0: exactly one SET_VARIABLES carrying "Region; ntsc|pal". */
    reset_registration_capture();
    model.options_version = 0;
    api->set_environment(model_environment);
    twx_harness_require(model.v0_calls == 1 && model.v2_calls == 0 &&
                        model.v1_calls == 0,
        "v0 registration did not use SET_VARIABLES exclusively");
    twx_harness_require(validate_v0(model.v0_variables),
        "v0 registration does not expose the two-value twx_region contract");
}

/* ------------------------------------------------------------------------- */
/* Load capture, reporting and geometry                                      */
/* ------------------------------------------------------------------------- */

static void run_calls(twx_harness_lib *api, unsigned count)
{
    unsigned i;

    for (i = 0; i < count; ++i) {
        twx_harness_begin_call();
        api->run();
    }
}

static bool any_nonblank_pal_pixel(void)
{
    size_t i;
    const size_t pixels = TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_MAX_HEIGHT;

    for (i = 0; i < pixels; ++i) {
        if (twx_harness_rec.video_argb_pal[i] != 0xff000000u)
            return true;
    }
    return false;
}

/* The exact-rational comparison the wrong-fps control exercises: equality with
 * the double division, never with a rounded decimal. */
static bool fps_is_exact(double reported, unsigned num, unsigned den)
{
    return reported == (double)num / (double)den;
}

static bool fps_is_rounded(double reported)
{
    return reported == 50.0 || reported == 49.86;
}

/* Before load the NTSC row drives every field. */
static void check_av_info_ntsc(twx_harness_lib *api)
{
    struct retro_system_av_info av;

    memset(&av, 0, sizeof av);
    api->get_system_av_info(&av);
    twx_harness_require(av.geometry.base_width == TWX_REGION_NTSC_WIDTH &&
                        av.geometry.base_height == TWX_REGION_NTSC_HEIGHT &&
                        av.geometry.max_width == TWX_REGION_NTSC_WIDTH &&
                        av.geometry.max_height == TWX_REGION_NTSC_HEIGHT,
        "pre-load av_info did not report the NTSC 160x192 geometry");
    twx_harness_require(av.geometry.aspect_ratio == (float)4 / (float)3,
        "pre-load av_info did not report the 4:3 aspect");
    twx_harness_require(
        fps_is_exact(av.timing.fps, TWX_REGION_NTSC_FPS_NUM,
            TWX_REGION_NTSC_FPS_DEN),
        "pre-load av_info did not report the exact NTSC fps rational");
    twx_harness_require(av.timing.sample_rate == 48000.0,
        "pre-load av_info did not report the 48000 sample rate");
}

/* After a PAL load the same row lookup yields 160x228 and the PAL rational. */
static void check_av_info_pal(twx_harness_lib *api)
{
    struct retro_system_av_info av;

    memset(&av, 0, sizeof av);
    api->get_system_av_info(&av);
    twx_harness_require(av.geometry.base_width == TWX_REGION_NTSC_WIDTH &&
                        av.geometry.base_height == TWX_REGION_PAL_HEIGHT &&
                        av.geometry.max_width == TWX_REGION_NTSC_WIDTH &&
                        av.geometry.max_height == TWX_REGION_PAL_HEIGHT,
        "post-load av_info did not follow the PAL 160x228 row");
    twx_harness_require(av.geometry.aspect_ratio == (float)4 / (float)3,
        "post-load av_info did not report the 4:3 aspect");
    twx_harness_require(
        fps_is_exact(av.timing.fps, TWX_REGION_PAL_FPS_NUM,
            TWX_REGION_PAL_FPS_DEN),
        "post-load av_info did not report the exact PAL fps rational");
    twx_harness_require(!fps_is_rounded(av.timing.fps),
        "post-load av_info reported a rounded PAL fps");
}

static void load_case(twx_harness_lib *api, const struct retro_game_info *game,
                      const char *region_value)
{
    model.mapper_value = "unbanked-4k";
    /* The registered palette default follows the region, so a PAL load keeps
     * the PAL table without an explicit selection or a cross-region warning. */
    model.palette_value = "region";
    model.region_value = region_value;
    model.update_flag = false;
    clear_messages();
    memset(twx_harness_rec.video_argb, 0, sizeof twx_harness_rec.video_argb);
    memset(twx_harness_rec.video_argb_pal, 0,
        sizeof twx_harness_rec.video_argb_pal);
    twx_harness_rec.video_has_frame = false;
    twx_harness_rec.video_has_frame_pal = false;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(game), "the region load was refused");
}

static void run_region_tests(twx_harness_lib *api)
{
    uint8_t image[TWX_REGION_ROM_SIZE];
    uint8_t ntsc[TWX_REGION_SNAPSHOT_SIZE];
    uint8_t pal[TWX_REGION_SNAPSHOT_SIZE];
    uint8_t legacy[TWX_REGION_SNAPSHOT_SIZE];
    uint8_t after[TWX_REGION_SNAPSHOT_SIZE];
    struct retro_game_info game;

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;

    /* Before load the adapter reports NTSC, and av_info is callable with the
     * NTSC row. */
    twx_harness_require(api->get_region() == RETRO_REGION_NTSC,
        "retro_get_region did not report NTSC before load");
    check_av_info_ntsc(api);

    /* An explicit ntsc load reports NTSC and publishes the unchanged 160x192
     * frame. */
    load_case(api, &game, "ntsc");
    twx_harness_require(api->get_region() == RETRO_REGION_NTSC,
        "retro_get_region did not report NTSC after an ntsc load");
    run_calls(api, 4u);
    twx_harness_require(twx_harness_rec.video_has_frame,
        "the ntsc load published no frame");
    twx_harness_require(twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
                        twx_harness_rec.video_height == TWX_HARNESS_FRAME_HEIGHT,
        "the ntsc load did not publish a 160x192 frame");
    twx_harness_require(api->serialize_size() == sizeof ntsc &&
                        api->serialize(ntsc, sizeof ntsc) && ntsc[8] == 8u,
        "the NTSC save is not a 692-byte format-8 record");
    twx_harness_phase = TWX_PHASE_INIT;
    api->unload_game();

    /* A pal load reports PAL and publishes a 160x228 frame. */
    load_case(api, &game, "pal");
    twx_harness_require(api->get_region() == RETRO_REGION_PAL,
        "retro_get_region did not report PAL after a pal load");
    check_av_info_pal(api);
    run_calls(api, 4u);
    twx_harness_require(twx_harness_rec.video_has_frame_pal,
        "the pal load published no 160x228 frame");
    twx_harness_require(twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
                        twx_harness_rec.video_height ==
                            TWX_HARNESS_FRAME_MAX_HEIGHT,
        "the pal load did not publish a 160x228 frame");
    twx_harness_require(any_nonblank_pal_pixel(),
        "the pal frame carried no drawn picture rows");
    twx_harness_require(api->serialize_size() == sizeof pal &&
                        api->serialize(pal, sizeof pal) &&
                        pal[8] == 9u && pal[9] == 0u && pal[16] == 2u &&
                        pal[28] == 0x74u && pal[29] == 0x02u &&
                        pal[30] == 0u && pal[31] == 0u,
        "the PAL save is not a 692-byte format-9 record");
    twx_harness_require(!api->unserialize(ntsc, sizeof ntsc) &&
                        api->serialize(after, sizeof after) &&
                        memcmp(after, pal, sizeof pal) == 0,
        "a wrong-region restore was accepted or changed the PAL machine");

    /* Format 7 has the same 562-byte prefix, with its own header. This
     * unbanked machine's newly added state is zero, so restoring the historical
     * record must reproduce the complete current record byte-for-byte. */
    memcpy(legacy, pal, sizeof legacy);
    legacy[8] = 7u;
    legacy[28] = 0xf2u;
    legacy[29] = 0x01u;
    twx_harness_require(api->unserialize(legacy, 562u) &&
                        api->serialize(after, sizeof after) &&
                        memcmp(after, pal, sizeof pal) == 0 && after[8] == 9u,
        "the legacy PAL record did not re-save identically as format 9");
    (void)printf("LEGACY_PAL_WIRE_PASS\n");
    twx_harness_phase = TWX_PHASE_INIT;
    api->unload_game();

    /* An unset value falls back to NTSC with exactly one bounded message, and
     * the machine still loads and publishes. */
    load_case(api, &game, NULL);
    twx_harness_require(api->get_region() == RETRO_REGION_NTSC,
        "an unset region did not fall back to NTSC");
    twx_harness_require(api->serialize(ntsc, sizeof ntsc) &&
                        !api->unserialize(pal, sizeof pal) &&
                        api->serialize(after, sizeof after) &&
                        memcmp(after, ntsc, sizeof ntsc) == 0,
        "a wrong-region restore was accepted or changed the NTSC machine");
    twx_harness_require(
        count_messages_containing(TWX_REGION_FALLBACK_LOG) == 1u,
        "the unset region value did not emit exactly one bounded fallback message");
    twx_harness_phase = TWX_PHASE_INIT;
    api->unload_game();
}

/* The twx_region values are exactly ntsc and pal: auto is never offered. */
static bool region_values_exclude_auto(
    const struct retro_core_option_v2_definition *definitions)
{
    const struct retro_core_option_v2_definition *region =
        find_v2_region(definitions);
    size_t i;

    if (!region)
        return false;
    for (i = 0; region->values[i].value != NULL; ++i) {
        if (strcmp(region->values[i].value, "auto") == 0)
            return false;
    }
    return true;
}

/* The auto control proves no auto value is offered and that a load requesting
 * one falls back to ntsc with exactly one bounded message. */
static void run_auto_control(twx_harness_lib *api)
{
    uint8_t rom[TWX_REGION_ROM_SIZE];
    struct retro_game_info game;

    reset_registration_capture();
    model.options_version = 2;
    model.set_v2_result = true;
    api->set_environment(model_environment);
    twx_harness_require(region_values_exclude_auto(model.v2_definitions),
        "the twx_region values offer an auto value");

    memset(rom, 0, sizeof rom);
    memset(&game, 0, sizeof game);
    game.data = rom;
    game.size = sizeof rom;

    model.mapper_value = "unbanked-4k";
    model.palette_value = "region";
    model.region_value = "auto";
    model.update_flag = false;
    clear_messages();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "a load with twx_region=auto was refused");
    twx_harness_require(api->get_region() == RETRO_REGION_NTSC,
        "twx_region=auto did not fall back to NTSC");
    twx_harness_require(
        count_messages_containing(TWX_REGION_FALLBACK_LOG) == 1u,
        "twx_region=auto did not emit exactly one bounded fallback message");
    twx_harness_phase = TWX_PHASE_INIT;
    api->unload_game();
}

/* The wrong-fps control proves the exact-rational equality is non-vacuous: it
 * accepts the exact PAL rational and rejects both rounded substitutes. */
static int run_control(const char *case_name)
{
    if (strcmp(case_name, "wrong-fps") == 0) {
        const double exact = (double)TWX_REGION_PAL_FPS_NUM /
            (double)TWX_REGION_PAL_FPS_DEN;

        if (fps_is_exact(exact, TWX_REGION_PAL_FPS_NUM,
                TWX_REGION_PAL_FPS_DEN) &&
            !fps_is_exact(50.0, TWX_REGION_PAL_FPS_NUM,
                TWX_REGION_PAL_FPS_DEN) &&
            !fps_is_exact(49.86, TWX_REGION_PAL_FPS_NUM,
                TWX_REGION_PAL_FPS_DEN)) {
            (void)printf("LIBRETRO_REGION_CONTROL_WRONG_FPS_PASS\n");
            return 0;
        }
        (void)fprintf(stderr,
            "LIBRETRO_REGION_MISMATCH: the exact-rational fps check accepted a rounded value\n");
        return 1;
    }
    (void)fprintf(stderr, "unknown control: %s\n", case_name);
    return 2;
}

static size_t capture_snapshot(twx_harness_lib *api, uint8_t *buffer)
{
    const size_t size = api->serialize_size();

    twx_harness_require(size == TWX_REGION_SNAPSHOT_SIZE,
        "the native snapshot is not the frozen 692-byte extent");
    twx_harness_require(api->serialize(buffer, size),
        "the native snapshot save failed");
    return size;
}

/* A post-load option change is reported once per changed option and never
 * applied: the update flag is read once, all three options are observed in the
 * same call (so a simultaneous region and mapper change reports both, rather
 * than dropping the lower-precedence notice after the frontend clears the
 * flag), retro_get_region stays on the loaded region and the 692-byte snapshot
 * stays byte-identical. */
static void run_post_load_change_tests(twx_harness_lib *api)
{
    static uint8_t before[TWX_REGION_SNAPSHOT_CAPACITY];
    static uint8_t after[TWX_REGION_SNAPSHOT_CAPACITY];
    uint8_t rom[TWX_REGION_ROM_SIZE];
    struct retro_game_info game;
    size_t size;
    unsigned updates_before;
    unsigned variables_before;

    memset(rom, 0, sizeof rom);
    memset(&game, 0, sizeof game);
    game.data = rom;
    game.size = sizeof rom;

    model.mapper_value = "unbanked-4k";
    /* The registered palette default follows the region, so a PAL load keeps
     * the PAL table without an explicit selection or a cross-region warning. */
    model.palette_value = "region";
    model.region_value = "ntsc";
    model.update_flag = false;
    clear_messages();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "the post-load-change setup load failed");

    /* A zero-ROM guest never asserts VSYNC: the first call runs to the
     * presentation bound and enters the stopped state. The following update
     * call therefore exercises the option check without advancing the machine,
     * so the 692-byte snapshot must stay byte-identical. */
    twx_harness_begin_call();
    api->run();
    clear_messages();
    size = capture_snapshot(api, before);

    /* Change the region and the mapper together in one update. The frontend
     * clears its update flag inside the first GET_VARIABLE, so both notices must
     * be emitted in this same call. */
    model.region_value = "pal";
    model.mapper_value = "f8-8k";
    model.update_flag = true;
    updates_before = model.get_variable_update_calls;
    variables_before = model.get_variable_calls;
    clear_messages();
    twx_harness_begin_call();
    api->run();

    twx_harness_require(
        model.get_variable_update_calls == updates_before + 1u,
        "retro_run did not read GET_VARIABLE_UPDATE exactly once");
    twx_harness_require(
        model.get_variable_calls == variables_before + 3u,
        "the simultaneous change did not observe region, mapper and palette exactly once each");
    twx_harness_require(
        count_messages_containing(TWX_REGION_RESTART_LOG) == 1u,
        "the post-load region change did not emit exactly one restart-required message");
    twx_harness_require(
        count_messages_containing(TWX_REGION_MAPPER_RESTART_LOG) == 1u,
        "a simultaneous mapper change was dropped instead of reported once");
    twx_harness_require(api->get_region() == RETRO_REGION_NTSC,
        "the post-load region change was applied to the loaded machine");
    twx_harness_require(capture_snapshot(api, after) == size &&
                        memcmp(before, after, size) == 0,
        "the region update changed the 692-byte snapshot");

    /* The frontend can raise the flag again; the same requested values must not
     * produce duplicate messages. */
    model.update_flag = true;
    clear_messages();
    twx_harness_begin_call();
    api->run();
    twx_harness_require(
        count_messages_containing(TWX_REGION_RESTART_LOG) == 0u,
        "a repeated region update emitted a duplicate restart-required message");
    twx_harness_require(
        count_messages_containing(TWX_REGION_MAPPER_RESTART_LOG) == 0u,
        "a repeated mapper update emitted a duplicate restart-required message");

    twx_harness_phase = TWX_PHASE_INIT;
    api->unload_game();
}

int main(int argc, char **argv)
{
    twx_harness_lib api;
    const char *path = NULL;
    const char *control = NULL;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--control") == 0 && i + 1 < argc) {
            control = argv[++i];
        } else if (!path) {
            path = argv[i];
        } else {
            (void)fprintf(stderr,
                "usage: %s [--control <case>] <twx_libretro.so>\n", argv[0]);
            return 2;
        }
    }
    if (control && strcmp(control, "wrong-fps") == 0)
        return run_control(control);
    if (control && strcmp(control, "post-load-change") != 0 &&
        strcmp(control, "auto") != 0) {
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }
    if (!path) {
        (void)fprintf(stderr,
            "usage: %s [--control <case>] <twx_libretro.so>\n", argv[0]);
        return 2;
    }
    if (twx_harness_open(path, &api) != 0)
        return 1;

    /* Install the recording video/audio/input callbacks, then install the
     * option model as the environment. */
    twx_harness_install(&api);
    if (control) {
        /* The focused control skips the registration sweep, so install the
         * option model here; the full lane leaves it installed from that
         * sweep. */
        api.set_environment(model_environment);
        api.init();
        if (strcmp(control, "auto") == 0) {
            run_auto_control(&api);
        } else {
            run_post_load_change_tests(&api);
        }
        api.deinit();
        if (twx_harness_close(&api) != 0)
            return 1;
        (void)printf("%s\n", strcmp(control, "auto") == 0 ?
            "LIBRETRO_REGION_CONTROL_AUTO_PASS" :
            "LIBRETRO_REGION_CONTROL_POST_LOAD_CHANGE_PASS");
        return 0;
    }
    run_registration_tests(&api);
    api.init();
    run_region_tests(&api);
    run_post_load_change_tests(&api);
    api.deinit();

    if (twx_harness_close(&api) != 0)
        return 1;

    (void)printf("LIBRETRO_REGION_OPTION_PASS: v2 v1 v0 ntsc-pal pre-load-ntsc "
                 "pal-160x228 unset-fallback av-info-exact-rational\n");
    return 0;
}
