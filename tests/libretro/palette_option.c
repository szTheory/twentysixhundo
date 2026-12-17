/* Core-option and no-machine-change harness for the twentysixhundo libretro
 * core.
 *
 * The harness dlopens the real module through harness_common and installs a
 * frontend model that answers the core-option environment calls. It inspects
 * the twx_palette registration shape for the v2, v1 and v0 APIs, proves an
 * unset or unknown value falls back to ntsc with one bounded message, proves a
 * post-load change is reported once as requiring a content restart, and proves
 * the option changes no machine state: the 561-byte snapshot and the published
 * frame bytes are byte-identical with the option unset and set to ntsc.
 *
 * twx_palette has exactly one value, ntsc. There is no PAL profile. The
 * palette is presentation-only and never reaches the machine.
 *
 * Two named controls prove the checks are non-vacuous: a substituted or
 * appended pal value must be rejected by the validator, and a one-byte
 * mutation of a snapshot must be detected by the comparison. */

#define _GNU_SOURCE

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWX_MODEL_MESSAGE_CAPACITY 256
#define TWX_MODEL_MAX_MESSAGES 16

#define TWX_PALETTE_OPTION_KEY "twx_palette"
#define TWX_PALETTE_DEFAULT "ntsc"
#define TWX_PALETTE_INFO \
    "Selects the presentation palette. Only the NTSC profile exists; a change affects presented colors only."
#define TWX_PALETTE_UNSET_LOG \
    "twx_palette is unset or unknown; using ntsc."
#define TWX_PALETTE_RESTART_LOG \
    "twentysixhundo: twx_palette selection is applied at load; restart content for a change to take effect."

/* The frozen format-5 wire extent. The harness cannot call the hidden native
 * API, so it states the documented size the adapter must serialize. */
#define TWX_PALETTE_SNAPSHOT_SIZE 561u
#define TWX_PALETTE_SNAPSHOT_CAPACITY 1024u

/* The authored frame-probe guest is a 4 KiB unbanked image. */
#define TWX_PALETTE_ROM_SIZE 4096u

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
        if (strcmp(variable->key, TWX_PALETTE_OPTION_KEY) == 0) {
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

static const struct retro_core_option_v2_definition *find_v2_palette(
    const struct retro_core_option_v2_definition *definitions)
{
    size_t i;

    if (!definitions)
        return NULL;
    for (i = 0; definitions[i].key != NULL; ++i) {
        if (strcmp(definitions[i].key, TWX_PALETTE_OPTION_KEY) == 0)
            return &definitions[i];
    }
    return NULL;
}

static const struct retro_core_option_definition *find_v1_palette(
    const struct retro_core_option_definition *definitions)
{
    size_t i;

    if (!definitions)
        return NULL;
    for (i = 0; definitions[i].key != NULL; ++i) {
        if (strcmp(definitions[i].key, TWX_PALETTE_OPTION_KEY) == 0)
            return &definitions[i];
    }
    return NULL;
}

static const struct retro_variable *find_v0_palette(
    const struct retro_variable *variables)
{
    size_t i;

    if (!variables)
        return NULL;
    for (i = 0; variables[i].key != NULL; ++i) {
        if (strcmp(variables[i].key, TWX_PALETTE_OPTION_KEY) == 0)
            return &variables[i];
    }
    return NULL;
}

/* Validate one twx_palette v2 definition: key, desc, info, exactly one value,
 * a NULL terminator and the ntsc default. The same helper validates the
 * control's mutated definitions, so a pal value is rejected by the same code
 * that accepts the real entry. */
static bool validate_palette_v2(
    const struct retro_core_option_v2_definition *definition)
{
    if (!definition || !definition->key ||
        strcmp(definition->key, TWX_PALETTE_OPTION_KEY) != 0)
        return false;
    if (!definition->desc || strcmp(definition->desc, "Palette") != 0)
        return false;
    if (!definition->info || strcmp(definition->info, TWX_PALETTE_INFO) != 0)
        return false;
    if (definition->desc_categorized || definition->info_categorized ||
        definition->category_key)
        return false;
    if (!definition->default_value ||
        strcmp(definition->default_value, TWX_PALETTE_DEFAULT) != 0)
        return false;
    if (!definition->values[0].value ||
        strcmp(definition->values[0].value, "ntsc") != 0)
        return false;
    if (definition->values[0].label != NULL)
        return false;
    if (definition->values[1].value != NULL)
        return false;
    return true;
}

static bool validate_v2(
    const struct retro_core_option_v2_definition *definitions)
{
    return validate_palette_v2(find_v2_palette(definitions));
}

static bool validate_v1(const struct retro_core_option_definition *definitions)
{
    const struct retro_core_option_definition *definition =
        find_v1_palette(definitions);

    if (!definition)
        return false;
    if (!definition->key ||
        strcmp(definition->key, TWX_PALETTE_OPTION_KEY) != 0)
        return false;
    if (!definition->desc || strcmp(definition->desc, "Palette") != 0)
        return false;
    if (!definition->info || strcmp(definition->info, TWX_PALETTE_INFO) != 0)
        return false;
    if (!definition->default_value ||
        strcmp(definition->default_value, TWX_PALETTE_DEFAULT) != 0)
        return false;
    if (!definition->values[0].value ||
        strcmp(definition->values[0].value, "ntsc") != 0)
        return false;
    if (definition->values[0].label != NULL)
        return false;
    if (definition->values[1].value != NULL)
        return false;
    return true;
}

static bool validate_v0(const struct retro_variable *variables)
{
    const struct retro_variable *entry = find_v0_palette(variables);

    if (!entry || !entry->value)
        return false;
    if (strcmp(entry->value, "Palette; ntsc") != 0)
        return false;
    return true;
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
    /* v2: exactly one SET_CORE_OPTIONS_V2 with the one-value palette entry. */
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
        "v2 registration does not expose the one-value twx_palette contract");

    /* A false v2 return means "no categories", never a fallback. */
    reset_registration_capture();
    model.options_version = 2;
    model.set_v2_result = false;
    api->set_environment(model_environment);
    twx_harness_require(model.v2_calls == 1 && model.v1_calls == 0 &&
                        model.v0_calls == 0,
        "a false SET_CORE_OPTIONS_V2 return caused a fallback registration");

    /* v1: exactly one SET_CORE_OPTIONS with the same one-value entry. */
    reset_registration_capture();
    model.options_version = 1;
    model.set_v2_result = true;
    api->set_environment(model_environment);
    twx_harness_require(model.v1_calls == 1 && model.v2_calls == 0 &&
                        model.v0_calls == 0,
        "v1 registration did not use SET_CORE_OPTIONS exclusively");
    twx_harness_require(validate_v1(model.v1_definitions),
        "v1 registration does not expose the one-value twx_palette contract");

    /* v0: exactly one SET_VARIABLES carrying "Palette; ntsc". */
    reset_registration_capture();
    model.options_version = 0;
    api->set_environment(model_environment);
    twx_harness_require(model.v0_calls == 1 && model.v2_calls == 0 &&
                        model.v1_calls == 0,
        "v0 registration did not use SET_VARIABLES exclusively");
    twx_harness_require(validate_v0(model.v0_variables),
        "v0 registration does not expose the one-value twx_palette contract");
}

/* ------------------------------------------------------------------------- */
/* No machine change across option values                                    */
/* ------------------------------------------------------------------------- */

static bool snapshots_equal(const uint8_t *left, const uint8_t *right,
                            size_t extent)
{
    return memcmp(left, right, extent) == 0;
}

static size_t capture_snapshot(twx_harness_lib *api, uint8_t *buffer)
{
    const size_t size = api->serialize_size();

    twx_harness_require(size == TWX_PALETTE_SNAPSHOT_SIZE,
        "the native snapshot is not the frozen 561-byte extent");
    twx_harness_require(api->serialize(buffer, size),
        "the native snapshot save failed");
    return size;
}

static void run_calls(twx_harness_lib *api, unsigned count)
{
    unsigned i;

    for (i = 0; i < count; ++i) {
        twx_harness_begin_call();
        api->run();
    }
}

static void run_no_machine_change_tests(twx_harness_lib *api)
{
    static uint32_t frames[2][TWX_HARNESS_FRAME_WIDTH *
                            TWX_HARNESS_FRAME_HEIGHT];
    static uint8_t snapshots[2][TWX_PALETTE_SNAPSHOT_CAPACITY];
    static const char *const values[] = {NULL, "ntsc"};
    uint8_t image[TWX_PALETTE_ROM_SIZE];
    struct retro_game_info game;
    size_t sizes[2];
    unsigned i;

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;

    for (i = 0; i < 2; ++i) {
        memset(frames[i], 0, sizeof frames[i]);
        memset(snapshots[i], 0, sizeof snapshots[i]);
        model.mapper_value = "unbanked-4k";
        model.palette_value = values[i];
        model.update_flag = false;
        clear_messages();
        memset(twx_harness_rec.video_argb, 0,
            sizeof twx_harness_rec.video_argb);
        twx_harness_rec.video_has_frame = false;

        twx_harness_phase = TWX_PHASE_LOADED;
        twx_harness_require(api->load_game(&game),
            "frame-probe content load was refused");
        run_calls(api, 4u);
        twx_harness_require(twx_harness_rec.video_has_frame,
            "no frame was published");
        memcpy(frames[i], twx_harness_rec.video_argb, sizeof frames[i]);
        sizes[i] = capture_snapshot(api, snapshots[i]);

        if (i == 0) {
            twx_harness_require(
                count_messages_containing(TWX_PALETTE_UNSET_LOG) == 1,
                "the unset palette value did not emit exactly one bounded fallback message");
        } else {
            twx_harness_require(
                count_messages_containing(TWX_PALETTE_UNSET_LOG) == 0,
                "the ntsc palette value emitted the unset fallback message");
        }

        twx_harness_phase = TWX_PHASE_INIT;
        api->unload_game();
    }

    twx_harness_require(sizes[0] == sizes[1],
        "the snapshot sizes differ across palette values");
    twx_harness_require(snapshots_equal(snapshots[0], snapshots[1], sizes[0]),
        "the 561-byte snapshot changed with the palette option");
    twx_harness_require(memcmp(frames[0], frames[1], sizeof frames[0]) == 0,
        "the published frame bytes changed with the palette option");
}

/* ------------------------------------------------------------------------- */
/* Post-load change is reported, never applied                                */
/* ------------------------------------------------------------------------- */

static void run_update_test(twx_harness_lib *api)
{
    static uint8_t before[TWX_PALETTE_SNAPSHOT_CAPACITY];
    static uint8_t after[TWX_PALETTE_SNAPSHOT_CAPACITY];
    uint8_t rom[TWX_PALETTE_ROM_SIZE];
    struct retro_game_info game;
    size_t size;
    unsigned updates_before;
    unsigned variables_before;

    memset(rom, 0, sizeof rom);
    memset(&game, 0, sizeof game);
    game.data = rom;
    game.size = sizeof rom;

    model.mapper_value = "unbanked-4k";
    model.palette_value = "ntsc";
    model.update_flag = false;
    clear_messages();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game), "the update-test load failed");

    /* A zero-ROM guest never asserts VSYNC: the first call runs to the
     * presentation bound and enters the stopped state. The following update
     * call therefore exercises the option check without advancing the
     * machine, so the 561-byte snapshot must stay byte-identical. */
    twx_harness_begin_call();
    api->run();
    clear_messages();
    size = capture_snapshot(api, before);

    model.palette_value = "bogus";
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
        model.get_variable_calls == variables_before + 2u,
        "retro_run did not read the mapper and palette options exactly once each");
    twx_harness_require(
        count_messages_containing(TWX_PALETTE_RESTART_LOG) == 1u,
        "the post-load palette change did not emit exactly one restart-required message");
    twx_harness_require(capture_snapshot(api, after) == size &&
                        snapshots_equal(before, after, size),
        "the palette update changed the 561-byte snapshot");

    /* The frontend can raise the flag again; the same requested value must not
     * produce a duplicate message. */
    model.update_flag = true;
    clear_messages();
    twx_harness_begin_call();
    api->run();
    twx_harness_require(
        count_messages_containing(TWX_PALETTE_RESTART_LOG) == 0u,
        "a repeated palette update emitted a duplicate restart-required message");

    twx_harness_phase = TWX_PHASE_INIT;
    api->unload_game();
}

/* ------------------------------------------------------------------------- */
/* Named controls                                                            */
/* ------------------------------------------------------------------------- */

/* A pal value must never be accepted. Substituting it in the single slot and
 * appending it as a second value are both rejected by the same validator that
 * accepts the real one-value entry. */
static bool palette_value_is_rejected(void)
{
    static const struct retro_core_option_v2_definition substituted = {
        TWX_PALETTE_OPTION_KEY,
        "Palette",
        NULL,
        TWX_PALETTE_INFO,
        NULL,
        NULL,
        {
            {"pal", NULL},
            {NULL, NULL}
        },
        TWX_PALETTE_DEFAULT
    };
    static const struct retro_core_option_v2_definition appended = {
        TWX_PALETTE_OPTION_KEY,
        "Palette",
        NULL,
        TWX_PALETTE_INFO,
        NULL,
        NULL,
        {
            {"ntsc", NULL},
            {"pal", NULL},
            {NULL, NULL}
        },
        TWX_PALETTE_DEFAULT
    };

    return !validate_palette_v2(&substituted) && !validate_palette_v2(&appended);
}

/* A one-byte mutation must be detected by the comparison the no-machine-change
 * lane uses, so the comparison cannot pass vacuously. */
static bool machine_change_is_detected(void)
{
    uint8_t left[TWX_PALETTE_SNAPSHOT_SIZE];
    uint8_t right[TWX_PALETTE_SNAPSHOT_SIZE];

    memset(left, 0, sizeof left);
    memcpy(right, left, sizeof right);
    right[123] ^= 0x01u;
    return !snapshots_equal(left, right, sizeof left);
}

static int run_control(const char *case_name)
{
    if (strcmp(case_name, "pal-value") == 0) {
        if (palette_value_is_rejected()) {
            (void)printf("LIBRETRO_PALETTE_CONTROL_PAL_VALUE_PASS\n");
            return 0;
        }
        (void)fprintf(stderr,
            "LIBRETRO_PALETTE_MISMATCH: the one-value validator accepted a pal value\n");
        return 1;
    }
    if (strcmp(case_name, "machine-changed") == 0) {
        if (machine_change_is_detected()) {
            (void)printf("LIBRETRO_PALETTE_CONTROL_MACHINE_CHANGED_PASS\n");
            return 0;
        }
        (void)fprintf(stderr,
            "LIBRETRO_PALETTE_MISMATCH: the snapshot comparison missed a one-byte change\n");
        return 1;
    }
    (void)fprintf(stderr, "unknown control: %s\n", case_name);
    return 2;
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
    if (control)
        return run_control(control);
    if (!path) {
        (void)fprintf(stderr,
            "usage: %s [--control <case>] <twx_libretro.so>\n", argv[0]);
        return 2;
    }
    if (twx_harness_open(path, &api) != 0)
        return 1;

    /* Install the recording video/audio/input callbacks, then install the
     * option model as the environment. The model drives option registration
     * and answers GET_VARIABLE for both keys. */
    twx_harness_install(&api);
    run_registration_tests(&api);
    api.init();
    run_no_machine_change_tests(&api);
    run_update_test(&api);
    api.deinit();

    if (twx_harness_close(&api) != 0)
        return 1;

    (void)printf(
        "LIBRETRO_PALETTE_OPTION_PASS: v2 v1 v0 ntsc-only no-machine-change\n");
    return 0;
}
