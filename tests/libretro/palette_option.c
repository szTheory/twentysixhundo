/* Core-option and no-machine-change harness for the twentysixhundo libretro
 * core.
 *
 * The harness dlopens the real module through harness_common and installs a
 * frontend model that answers the core-option environment calls. It inspects
 * the twx_palette registration shape for the v2, v1 and v0 APIs, proves the
 * region/ntsc/pal values with a region default, proves an unknown value follows
 * the loaded region with one bounded message, proves a post-load change is
 * reported once as requiring a content restart, and proves the option changes
 * no machine state: the 692-byte snapshot and the frame boundaries are
 * identical across palette values within a region while only presented RGB
 * differs.
 *
 * The palette is presentation-only and cannot express a region. A cross-region
 * palette on an NTSC load (and the reverse) leaves retro_get_region, the
 * machine profile, the 692-byte snapshot and the frame boundaries unchanged.
 * The presentation-selection reference below drives the same presentation
 * source the adapter links with genuinely different selections over identical
 * machines and the same authored guest; it asserts the 692-byte snapshot, frame
 * boundaries and native-index plane stay identical while only presented RGB
 * differs.
 *
 * Two named controls prove the checks are non-vacuous: a model that changes the
 * region on palette selection must be rejected, and a one-byte mutation of a
 * snapshot must be detected by the comparison. */

#define _GNU_SOURCE

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "presentation.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWX_MODEL_MESSAGE_CAPACITY 256
#define TWX_MODEL_MAX_MESSAGES 16

#define TWX_PALETTE_OPTION_KEY "twx_palette"
#define TWX_PALETTE_DEFAULT "region"
#define TWX_PALETTE_INFO \
    "Selects the presentation palette. region follows the loaded television region; a change affects presented colors only."
#define TWX_PALETTE_UNKNOWN_LOG \
    "twentysixhundo: twx_palette is unset or unknown; following the loaded region."
#define TWX_PALETTE_CROSS_REGION_LOG \
    "twentysixhundo: twx_palette selects a cross-region palette; it applies to presented colors only and does not change the region."
#define TWX_PALETTE_RESTART_LOG \
    "twentysixhundo: twx_palette selection is applied at load; restart content for a change to take effect."

/* The frozen format-8/9 wire extent. The harness cannot call the hidden native
 * API, so it states the documented size the adapter must serialize. */
#define TWX_PALETTE_SNAPSHOT_SIZE 692u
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
        if (strcmp(variable->key, "twx_region") == 0) {
            variable->value = model.region_value;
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

/* Validate one twx_palette v2 definition: key, desc, info, exactly the values
 * region then ntsc then pal, a NULL terminator and the region default. The
 * same helper validates the control's mutated definitions, so a region-changing
 * model is rejected by the same code that accepts the real entry. */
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
        strcmp(definition->values[0].value, "region") != 0)
        return false;
    if (definition->values[0].label != NULL)
        return false;
    if (!definition->values[1].value ||
        strcmp(definition->values[1].value, "ntsc") != 0)
        return false;
    if (definition->values[1].label != NULL)
        return false;
    if (!definition->values[2].value ||
        strcmp(definition->values[2].value, "pal") != 0)
        return false;
    if (definition->values[2].label != NULL)
        return false;
    if (definition->values[3].value != NULL)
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
        strcmp(definition->values[0].value, "region") != 0)
        return false;
    if (definition->values[0].label != NULL)
        return false;
    if (!definition->values[1].value ||
        strcmp(definition->values[1].value, "ntsc") != 0)
        return false;
    if (definition->values[1].label != NULL)
        return false;
    if (!definition->values[2].value ||
        strcmp(definition->values[2].value, "pal") != 0)
        return false;
    if (definition->values[2].label != NULL)
        return false;
    if (definition->values[3].value != NULL)
        return false;
    return true;
}

static bool validate_v0(const struct retro_variable *variables)
{
    const struct retro_variable *entry = find_v0_palette(variables);

    if (!entry || !entry->value)
        return false;
    if (strcmp(entry->value, "Palette; region|ntsc|pal") != 0)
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
    /* v2: exactly one SET_CORE_OPTIONS_V2 with the three-value palette entry. */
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
        "v2 registration does not expose the three-value twx_palette contract");

    /* A false v2 return means "no categories", never a fallback. */
    reset_registration_capture();
    model.options_version = 2;
    model.set_v2_result = false;
    api->set_environment(model_environment);
    twx_harness_require(model.v2_calls == 1 && model.v1_calls == 0 &&
                        model.v0_calls == 0,
        "a false SET_CORE_OPTIONS_V2 return caused a fallback registration");

    /* v1: exactly one SET_CORE_OPTIONS with the same three-value entry. */
    reset_registration_capture();
    model.options_version = 1;
    model.set_v2_result = true;
    api->set_environment(model_environment);
    twx_harness_require(model.v1_calls == 1 && model.v2_calls == 0 &&
                        model.v0_calls == 0,
        "v1 registration did not use SET_CORE_OPTIONS exclusively");
    twx_harness_require(validate_v1(model.v1_definitions),
        "v1 registration does not expose the three-value twx_palette contract");

    /* v0: exactly one SET_VARIABLES carrying "Palette; region|ntsc|pal". */
    reset_registration_capture();
    model.options_version = 0;
    api->set_environment(model_environment);
    twx_harness_require(model.v0_calls == 1 && model.v2_calls == 0 &&
                        model.v1_calls == 0,
        "v0 registration did not use SET_VARIABLES exclusively");
    twx_harness_require(validate_v0(model.v0_variables),
        "v0 registration does not expose the three-value twx_palette contract");
}

/* ------------------------------------------------------------------------- */
/* No machine change across option values                                    */
/* ------------------------------------------------------------------------- */

static bool snapshots_equal(const uint8_t *left, const uint8_t *right,
                            size_t extent)
{
    return memcmp(left, right, extent) == 0;
}

/* ------------------------------------------------------------------------- */
/* Genuinely different selection: presentation-only reference                */
/* ------------------------------------------------------------------------- */

/* The load-time selection is varied through the public libretro option in the
 * invariance tests above. This reference drives the same presentation source
 * the adapter links with three genuinely different selections over identical
 * machines and the same authored guest: the follow-region default, the test-only
 * alternate transform, and the explicit cross-region PAL table. The selection
 * is presentation-only, so the 692-byte snapshot, frame boundaries and
 * native-index plane must stay identical while only presented RGB may differ. */
#define TWX_PALETTE_REFERENCE_CHUNK 228u
#define TWX_PALETTE_REFERENCE_MAX_CHUNKS 352u

typedef struct twx_palette_reference {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
} twx_palette_reference;

static void palette_reference_create(twx_palette_reference *ref, bool select,
                                     twx_palette_id id,
                                     const uint8_t *image, size_t size)
{
    memset(ref, 0, sizeof *ref);
    twx_harness_require(
        twx_machine_create(TWX_PROFILE_NTSC_COLOR, &ref->machine) == TWX_OK,
        "palette reference machine creation failed");
    twx_harness_require(
        twx_machine_load_cartridge(ref->machine, TWX_CART_UNBANKED_4K,
            image, size) == TWX_OK,
        "palette reference cartridge load failed");
    /* A false `select` leaves the presentation on its region default, matching
     * the adapter's follow-region path. */
    if (select)
        twx_presentation_select_palette(&ref->presentation, id);
}

static void palette_reference_destroy(twx_palette_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

static void palette_reference_chunk(twx_palette_reference *ref)
{
    twx_av_sample samples[TWX_PALETTE_REFERENCE_CHUNK];
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input;

    memset(&input, 0, sizeof input);
    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = TWX_PALETTE_REFERENCE_CHUNK;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

    twx_harness_require(
        twx_machine_advance(ref->machine, &input, TWX_PALETTE_REFERENCE_CHUNK,
            &output, &result) == TWX_OK,
        "palette reference advance failed");
    ref->native_boundaries += result.observed_frame_boundaries;
    if (result.samples_written != 0u) {
        twx_harness_require(
            twx_presentation_consume(&ref->presentation, samples,
                result.samples_written),
            "palette reference presentation refused a span");
    }
}

/* One module-equivalent call: advance in bounded chunks and stop on the first
 * increase of frames, presentation boundaries or native boundaries. */
static void palette_reference_run(twx_palette_reference *ref)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    for (chunk = 0; chunk < TWX_PALETTE_REFERENCE_MAX_CHUNKS; ++chunk) {
        palette_reference_chunk(ref);
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
}

static size_t palette_reference_snapshot(twx_palette_reference *ref,
                                         uint8_t *buffer)
{
    size_t size = 0u;
    size_t written = 0u;

    twx_harness_require(
        twx_machine_snapshot_size(ref->machine, &size) == TWX_OK &&
            size == TWX_PALETTE_SNAPSHOT_SIZE,
        "the reference snapshot is not the frozen 692-byte extent");
    twx_harness_require(
        twx_machine_save_snapshot(ref->machine, buffer,
            TWX_PALETTE_SNAPSHOT_CAPACITY, &written) == TWX_OK &&
            written == size,
        "the reference snapshot save failed");
    return size;
}

static void run_presentation_selection_test(void)
{
    static twx_palette_reference follow, alt, pal;
    static uint8_t follow_snapshot[TWX_PALETTE_SNAPSHOT_CAPACITY];
    static uint8_t alt_snapshot[TWX_PALETTE_SNAPSHOT_CAPACITY];
    static uint8_t pal_snapshot[TWX_PALETTE_SNAPSHOT_CAPACITY];
    uint8_t image[TWX_PALETTE_ROM_SIZE];
    size_t follow_size, alt_size, pal_size;
    unsigned call;

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");
    palette_reference_create(&follow, false, TWX_PALETTE_NTSC, image,
        sizeof image);
    palette_reference_create(&alt, true, TWX_PALETTE_TEST_ALT, image,
        sizeof image);
    palette_reference_create(&pal, true, TWX_PALETTE_PAL, image,
        sizeof image);
    for (call = 0; call < 4u; ++call) {
        palette_reference_run(&follow);
        palette_reference_run(&alt);
        palette_reference_run(&pal);
    }
    twx_harness_require(follow.presentation.frames >= 1u,
        "the NTSC reference published no complete frame");
    twx_harness_require(
        follow.presentation.frames == alt.presentation.frames &&
            follow.presentation.frames == pal.presentation.frames &&
            follow.presentation.boundaries == alt.presentation.boundaries &&
            follow.presentation.boundaries == pal.presentation.boundaries &&
            follow.native_boundaries == alt.native_boundaries &&
            follow.native_boundaries == pal.native_boundaries,
        "a palette selection changed machine-side frames or boundaries");
    twx_harness_require(
        memcmp(follow.presentation.codes, alt.presentation.codes,
            sizeof follow.presentation.codes) == 0 &&
            memcmp(follow.presentation.codes, pal.presentation.codes,
                sizeof follow.presentation.codes) == 0,
        "a palette selection changed the native-index plane");
    twx_harness_require(
        memcmp(follow.presentation.pixels, alt.presentation.pixels,
            sizeof follow.presentation.pixels) != 0,
        "the alternate selection did not change presented RGB");
    twx_harness_require(
        memcmp(follow.presentation.pixels, pal.presentation.pixels,
            sizeof follow.presentation.pixels) != 0,
        "the cross-region PAL selection did not change presented RGB");
    follow_size = palette_reference_snapshot(&follow, follow_snapshot);
    alt_size = palette_reference_snapshot(&alt, alt_snapshot);
    pal_size = palette_reference_snapshot(&pal, pal_snapshot);
    twx_harness_require(follow_size == alt_size && follow_size == pal_size &&
            snapshots_equal(follow_snapshot, alt_snapshot, follow_size) &&
            snapshots_equal(follow_snapshot, pal_snapshot, follow_size),
        "a palette selection changed the 692-byte snapshot");
    palette_reference_destroy(&follow);
    palette_reference_destroy(&alt);
    palette_reference_destroy(&pal);
}

static size_t capture_snapshot(twx_harness_lib *api, uint8_t *buffer)
{
    const size_t size = api->serialize_size();

    twx_harness_require(size == TWX_PALETTE_SNAPSHOT_SIZE,
        "the native snapshot is not the frozen 692-byte extent");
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

/* The region-invariance check the lane and the pal-value control share: the
 * region reported after a load equals the region requested through twx_region,
 * whatever the palette value. A model that changed the region on palette
 * selection fails this check. */
static bool palette_leaves_region_unchanged(unsigned requested_region,
                                            unsigned reported_region)
{
    return requested_region == reported_region;
}

/* One observed load: the reported region, the 692-byte snapshot, the captured
 * frame and the bounded messages the load emitted. */
typedef struct twx_palette_observation {
    unsigned region;
    size_t snapshot_size;
    uint8_t snapshot[TWX_PALETTE_SNAPSHOT_CAPACITY];
    uint32_t frame[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_MAX_HEIGHT];
    bool has_frame;
    unsigned cross_region_messages;
    unsigned unknown_messages;
} twx_palette_observation;

static twx_palette_observation observations[5];

static void observe_load(twx_harness_lib *api, const uint8_t *image, size_t size,
                         const char *region, const char *palette,
                         twx_palette_observation *out)
{
    struct retro_game_info game;
    const bool pal_region = region && strcmp(region, "pal") == 0;

    memset(out, 0, sizeof *out);
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = size;

    model.mapper_value = "unbanked-4k";
    model.region_value = region;
    model.palette_value = palette;
    model.update_flag = false;
    clear_messages();
    memset(twx_harness_rec.video_argb, 0, sizeof twx_harness_rec.video_argb);
    memset(twx_harness_rec.video_argb_pal, 0,
        sizeof twx_harness_rec.video_argb_pal);
    twx_harness_rec.video_has_frame = false;
    twx_harness_rec.video_has_frame_pal = false;

    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "the palette observation load was refused");
    out->region = api->get_region();
    run_calls(api, 4u);
    out->cross_region_messages =
        count_messages_containing(TWX_PALETTE_CROSS_REGION_LOG);
    out->unknown_messages = count_messages_containing(TWX_PALETTE_UNKNOWN_LOG);
    if (pal_region) {
        out->has_frame = twx_harness_rec.video_has_frame_pal;
        memcpy(out->frame, twx_harness_rec.video_argb_pal,
            sizeof twx_harness_rec.video_argb_pal);
    } else {
        out->has_frame = twx_harness_rec.video_has_frame;
        memcpy(out->frame, twx_harness_rec.video_argb,
            sizeof twx_harness_rec.video_argb);
    }
    out->snapshot_size = capture_snapshot(api, out->snapshot);
    twx_harness_phase = TWX_PHASE_INIT;
    api->unload_game();
}

/* The palette cannot express a region: within a region every palette value
 * leaves retro_get_region and the 692-byte snapshot unchanged while presented
 * RGB differs. Across regions the snapshot differs, proving the region (not the
 * palette) selects the machine. */
static void run_palette_invariance_tests(twx_harness_lib *api)
{
    uint8_t image[TWX_PALETTE_ROM_SIZE];
    twx_palette_observation *ntsc_follow = &observations[0];
    twx_palette_observation *ntsc_pal = &observations[1];
    twx_palette_observation *ntsc_unknown = &observations[2];
    twx_palette_observation *pal_follow = &observations[3];
    twx_palette_observation *pal_ntsc = &observations[4];
    unsigned i;

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");

    observe_load(api, image, sizeof image, "ntsc", "region", ntsc_follow);
    observe_load(api, image, sizeof image, "ntsc", "pal", ntsc_pal);
    observe_load(api, image, sizeof image, "ntsc", "bogus", ntsc_unknown);
    observe_load(api, image, sizeof image, "pal", "region", pal_follow);
    observe_load(api, image, sizeof image, "pal", "ntsc", pal_ntsc);

    for (i = 0; i < 5u; ++i) {
        twx_harness_require(observations[i].has_frame,
            "a palette observation published no frame");
    }

    /* The region is reported from twx_region, never from the palette value. */
    twx_harness_require(
        ntsc_follow->region == RETRO_REGION_NTSC &&
            ntsc_pal->region == RETRO_REGION_NTSC &&
            ntsc_unknown->region == RETRO_REGION_NTSC,
        "an NTSC load reported a non-NTSC region");
    twx_harness_require(
        pal_follow->region == RETRO_REGION_PAL &&
            pal_ntsc->region == RETRO_REGION_PAL,
        "a PAL load reported a non-PAL region");
    twx_harness_require(
        palette_leaves_region_unchanged(RETRO_REGION_NTSC, ntsc_pal->region) &&
            palette_leaves_region_unchanged(RETRO_REGION_PAL, pal_ntsc->region),
        "a palette value changed the reported region");

    /* An explicit cross-region choice warns exactly once; the region default
     * and the unknown value emit no cross-region warning. */
    twx_harness_require(ntsc_follow->cross_region_messages == 0u &&
                        ntsc_unknown->cross_region_messages == 0u &&
                        pal_follow->cross_region_messages == 0u,
        "a non-cross-region palette value emitted a cross-region warning");
    twx_harness_require(ntsc_pal->cross_region_messages == 1u &&
                        pal_ntsc->cross_region_messages == 1u,
        "an explicit cross-region palette did not emit exactly one warning");
    twx_harness_require(ntsc_unknown->unknown_messages == 1u &&
                        ntsc_follow->unknown_messages == 0u &&
                        ntsc_pal->unknown_messages == 0u,
        "an unknown palette value did not emit exactly one bounded message");

    /* Within NTSC the machine snapshot is identical across palette values, and
     * the explicit cross-region selection changes only presented RGB. */
    twx_harness_require(
        ntsc_follow->snapshot_size == ntsc_pal->snapshot_size &&
            ntsc_follow->snapshot_size == ntsc_unknown->snapshot_size &&
            snapshots_equal(ntsc_follow->snapshot, ntsc_pal->snapshot,
                ntsc_follow->snapshot_size) &&
            snapshots_equal(ntsc_follow->snapshot, ntsc_unknown->snapshot,
                ntsc_follow->snapshot_size),
        "a palette value changed the 692-byte snapshot within NTSC");
    twx_harness_require(
        memcmp(ntsc_follow->frame, ntsc_pal->frame,
            sizeof ntsc_follow->frame) != 0,
        "an explicit cross-region palette did not change presented RGB");

    /* Within PAL the machine snapshot is identical across palette values. */
    twx_harness_require(
        pal_follow->snapshot_size == pal_ntsc->snapshot_size &&
            snapshots_equal(pal_follow->snapshot, pal_ntsc->snapshot,
                pal_follow->snapshot_size),
        "a palette value changed the 692-byte snapshot within PAL");
    twx_harness_require(
        memcmp(pal_follow->frame, pal_ntsc->frame,
            sizeof pal_follow->frame) != 0,
        "an explicit cross-region palette did not change presented RGB within PAL");

    /* The region, not the palette, selects the machine. */
    twx_harness_require(
        !(pal_follow->snapshot_size == ntsc_follow->snapshot_size &&
          snapshots_equal(pal_follow->snapshot, ntsc_follow->snapshot,
              pal_follow->snapshot_size)),
        "a PAL load did not change the machine snapshot");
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
    model.region_value = "ntsc";
    model.palette_value = "region";
    model.update_flag = false;
    clear_messages();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game), "the update-test load failed");

    /* A zero-ROM guest never asserts VSYNC: the first call runs to the
     * presentation bound and enters the stopped state. The following update
     * call therefore exercises the option check without advancing the
     * machine, so the 692-byte snapshot must stay byte-identical. */
    twx_harness_begin_call();
    api->run();
    clear_messages();
    size = capture_snapshot(api, before);

    model.palette_value = "pal";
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
        "retro_run did not read the region, mapper and palette options exactly once each");
    twx_harness_require(
        count_messages_containing(TWX_PALETTE_RESTART_LOG) == 1u,
        "the post-load palette change did not emit exactly one restart-required message");
    twx_harness_require(api->get_region() == RETRO_REGION_NTSC,
        "the post-load palette change was applied to the loaded machine");
    twx_harness_require(capture_snapshot(api, after) == size &&
                        snapshots_equal(before, after, size),
        "the palette update changed the 692-byte snapshot");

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

/* The pal-value control proves the region-invariance check is non-vacuous: a
 * model that changed the region on palette selection (requested NTSC, reported
 * PAL, or the reverse) is rejected, while the real observations are accepted. */
static bool palette_value_changes_region_is_rejected(void)
{
    return palette_leaves_region_unchanged(RETRO_REGION_NTSC,
               RETRO_REGION_NTSC) &&
           palette_leaves_region_unchanged(RETRO_REGION_PAL,
               RETRO_REGION_PAL) &&
           !palette_leaves_region_unchanged(RETRO_REGION_NTSC,
               RETRO_REGION_PAL) &&
           !palette_leaves_region_unchanged(RETRO_REGION_PAL,
               RETRO_REGION_NTSC);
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
        if (palette_value_changes_region_is_rejected()) {
            (void)printf("LIBRETRO_PALETTE_CONTROL_PAL_VALUE_PASS\n");
            return 0;
        }
        (void)fprintf(stderr,
            "LIBRETRO_PALETTE_MISMATCH: the region-invariance check accepted a region-changing palette value\n");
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
    run_palette_invariance_tests(&api);
    run_presentation_selection_test();
    run_update_test(&api);
    api.deinit();

    if (twx_harness_close(&api) != 0)
        return 1;

    (void)printf(
        "LIBRETRO_PALETTE_OPTION_PASS: v2 v1 v0 region-default presentation-only\n");
    return 0;
}
