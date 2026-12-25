/* Core-option and mapper-contract harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the real module through harness_common and installs a
 * frontend model that answers the core-option environment calls. It inspects
 * the registration shape for the v2, v1 and v0 APIs, drives load-time mapper
 * resolution for absent, empty and unknown values, and later exercises the
 * wrong-size refusal and the restart-required live change.
 *
 * The nine value strings and their order are a public contract. There is no
 * auto value and no size inference. */

#define _GNU_SOURCE

#include "harness_common.h"
#include "libretro.h"
#include "../host/board_reference.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWX_MODEL_MESSAGE_CAPACITY 256
#define TWX_MODEL_MAX_MESSAGES 16

#define TWX_MAPPER_OPTION_KEY "twx_mapper"
#define TWX_MAPPER_DEFAULT "unbanked-4k"
#define TWX_MAPPER_INFO \
    "Selects the cartridge board. A change takes effect on the next content load."
#define TWX_MAPPER_UNKNOWN_LOG \
    "twx_mapper is unset or unknown; using unbanked-4k."

static const char *const twx_mapper_values[] = {
    "unbanked-4k", "unbanked-2k", "f8-8k", "f6-16k", "f4-32k",
    "f8sc-8k", "f6sc-16k", "f4sc-32k", "e0-8k"
};
#define TWX_MAPPER_VALUE_COUNT \
    (sizeof twx_mapper_values / sizeof twx_mapper_values[0])

/* Independent expected values, sizes, and native identities. */
typedef struct twx_mapper_case {
    const char *value;
    size_t size;
    twx_cartridge_id id;
} twx_mapper_case;

static const twx_mapper_case twx_mapper_cases[] = {
    {"unbanked-4k", 4096, TWX_CART_UNBANKED_4K},
    {"unbanked-2k", 2048, TWX_CART_UNBANKED_2K},
    {"f8-8k", 8192, TWX_CART_BANKED_F8_8K},
    {"f6-16k", 16384, TWX_CART_BANKED_F6_16K},
    {"f4-32k", 32768, TWX_CART_BANKED_F4_32K},
    {"f8sc-8k", 8192, TWX_CART_BANKED_F8SC_8K},
    {"f6sc-16k", 16384, TWX_CART_BANKED_F6SC_16K},
    {"f4sc-32k", 32768, TWX_CART_BANKED_F4SC_32K},
    {"e0-8k", 8192, TWX_CART_BANKED_E0_8K}
};
#define TWX_MAPPER_CASE_COUNT \
    (sizeof twx_mapper_cases / sizeof twx_mapper_cases[0])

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
        if (strcmp(variable->key, TWX_MAPPER_OPTION_KEY) == 0) {
            variable->value = model.mapper_value;
            return true;
        }
        if (strcmp(variable->key, "twx_region") == 0) {
            /* Answer the registered default so the mapper lane's loads do not
             * emit the region fallback message. */
            variable->value = "ntsc";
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

        /* The mapper harness models a frontend: it must accept the format the
         * core negotiates at load, or every correctly sized load is refused. */
        return format && *format == RETRO_PIXEL_FORMAT_XRGB8888;
    }
    default:
        return false;
    }
}

/* Locate the twx_mapper entry by key in each captured shape. Phase 60 adds the
 * twx_region option before the mapper, so the mapper is no longer first; these
 * helpers scan to the NULL-key terminator instead of pinning a position. */
static const struct retro_core_option_v2_definition *find_v2_mapper(
    const struct retro_core_option_v2_definition *definitions)
{
    size_t i;

    if (!definitions)
        return NULL;
    for (i = 0; definitions[i].key != NULL; ++i) {
        if (strcmp(definitions[i].key, TWX_MAPPER_OPTION_KEY) == 0)
            return &definitions[i];
    }
    return NULL;
}

static const struct retro_core_option_definition *find_v1_mapper(
    const struct retro_core_option_definition *definitions)
{
    size_t i;

    if (!definitions)
        return NULL;
    for (i = 0; definitions[i].key != NULL; ++i) {
        if (strcmp(definitions[i].key, TWX_MAPPER_OPTION_KEY) == 0)
            return &definitions[i];
    }
    return NULL;
}

static const struct retro_variable *find_v0_mapper(
    const struct retro_variable *variables)
{
    size_t i;

    if (!variables)
        return NULL;
    for (i = 0; variables[i].key != NULL; ++i) {
        if (strcmp(variables[i].key, TWX_MAPPER_OPTION_KEY) == 0)
            return &variables[i];
    }
    return NULL;
}

static bool validate_v2(const struct retro_core_option_v2_definition *def)
{
    size_t i;

    if (!def || !def->key || strcmp(def->key, TWX_MAPPER_OPTION_KEY) != 0)
        return false;
    if (!def->desc || strcmp(def->desc, "Cartridge Mapper") != 0)
        return false;
    if (!def->info || strcmp(def->info, TWX_MAPPER_INFO) != 0)
        return false;
    if (def->desc_categorized || def->info_categorized || def->category_key)
        return false;
    if (!def->default_value || strcmp(def->default_value, TWX_MAPPER_DEFAULT) != 0)
        return false;
    for (i = 0; i < TWX_MAPPER_VALUE_COUNT; ++i) {
        if (!def->values[i].value)
            return false;
        if (strcmp(def->values[i].value, twx_mapper_values[i]) != 0)
            return false;
        if (def->values[i].label != NULL)
            return false;
    }
    if (def->values[TWX_MAPPER_VALUE_COUNT].value != NULL ||
        def->values[TWX_MAPPER_VALUE_COUNT].label != NULL)
        return false;
    return true;
}

static bool validate_v1(const struct retro_core_option_definition *def)
{
    size_t i;

    if (!def || !def->key || strcmp(def->key, TWX_MAPPER_OPTION_KEY) != 0)
        return false;
    if (!def->desc || strcmp(def->desc, "Cartridge Mapper") != 0)
        return false;
    if (!def->info || strcmp(def->info, TWX_MAPPER_INFO) != 0)
        return false;
    if (!def->default_value || strcmp(def->default_value, TWX_MAPPER_DEFAULT) != 0)
        return false;
    for (i = 0; i < TWX_MAPPER_VALUE_COUNT; ++i) {
        if (!def->values[i].value)
            return false;
        if (strcmp(def->values[i].value, twx_mapper_values[i]) != 0)
            return false;
        if (def->values[i].label != NULL)
            return false;
    }
    if (def->values[TWX_MAPPER_VALUE_COUNT].value != NULL ||
        def->values[TWX_MAPPER_VALUE_COUNT].label != NULL)
        return false;
    return true;
}

static bool validate_v0(const struct retro_variable *variables)
{
    const struct retro_variable *entry = find_v0_mapper(variables);
    size_t i;
    bool terminated = false;

    if (!entry || !entry->key || !entry->value)
        return false;
    if (strcmp(entry->key, TWX_MAPPER_OPTION_KEY) != 0)
        return false;
    if (strcmp(entry->value,
            "Cartridge Mapper; unbanked-4k|unbanked-2k|f8-8k|f6-16k|f4-32k|f8sc-8k|f6sc-16k|f4sc-32k|e0-8k") != 0)
        return false;
    /* Phase 60 inserts the twx_region option before the mapper, so the mapper
     * is located by key and its position is no longer pinned. The table must
     * still terminate with a NULL key within a small fixed bound. */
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
    struct retro_core_option_v2_definition v2_copy;
    struct retro_core_option_definition v1_copy;
    struct retro_variable v0_copy[2];
    size_t i, count;

    /* v2: exactly one SET_CORE_OPTIONS_V2 with the nine-value table. */
    reset_registration_capture();
    model.options_version = 2;
    model.set_v2_result = true;
    api->set_environment(model_environment);
    twx_harness_require(model.v2_calls == 1 && model.v1_calls == 0 &&
                        model.v0_calls == 0,
        "v2 registration did not use SET_CORE_OPTIONS_V2 exclusively");
    twx_harness_require(model.v2_categories == NULL,
        "v2 registration supplied a category table");
    twx_harness_require(validate_v2(find_v2_mapper(model.v2_definitions)),
        "v2 registration does not expose the nine-value twx_mapper contract");
    count = 0;
    for (i = 0; model.v2_definitions[i].key; ++i)
        count += strcmp(model.v2_definitions[i].key, TWX_MAPPER_OPTION_KEY) == 0;
    twx_harness_require(count == 1, "v2 mapper key is duplicated");
    v2_copy = *find_v2_mapper(model.v2_definitions);
    v2_copy.values[5].value = NULL;
    twx_harness_require(!validate_v2(&v2_copy), "v2 omission was accepted");

    /* A false v2 return means "no categories", never a fallback. */
    reset_registration_capture();
    model.options_version = 2;
    model.set_v2_result = false;
    api->set_environment(model_environment);
    twx_harness_require(model.v2_calls == 1 && model.v1_calls == 0 &&
                        model.v0_calls == 0,
        "a false SET_CORE_OPTIONS_V2 return caused a fallback registration");

    /* v1: exactly one SET_CORE_OPTIONS with the same nine-value table. */
    reset_registration_capture();
    model.options_version = 1;
    model.set_v2_result = true;
    api->set_environment(model_environment);
    twx_harness_require(model.v1_calls == 1 && model.v2_calls == 0 &&
                        model.v0_calls == 0,
        "v1 registration did not use SET_CORE_OPTIONS exclusively");
    twx_harness_require(validate_v1(find_v1_mapper(model.v1_definitions)),
        "v1 registration does not expose the nine-value twx_mapper contract");
    count = 0;
    for (i = 0; model.v1_definitions[i].key; ++i)
        count += strcmp(model.v1_definitions[i].key, TWX_MAPPER_OPTION_KEY) == 0;
    twx_harness_require(count == 1, "v1 mapper key is duplicated");
    v1_copy = *find_v1_mapper(model.v1_definitions);
    v1_copy.values[5].value = NULL;
    twx_harness_require(!validate_v1(&v1_copy), "v1 omission was accepted");

    /* v0: exactly one SET_VARIABLES whose first value is the default. */
    reset_registration_capture();
    model.options_version = 0;
    api->set_environment(model_environment);
    twx_harness_require(model.v0_calls == 1 && model.v2_calls == 0 &&
                        model.v1_calls == 0,
        "v0 registration did not use SET_VARIABLES exclusively");
    twx_harness_require(validate_v0(model.v0_variables),
        "v0 registration does not expose the nine-value twx_mapper contract");
    count = 0;
    for (i = 0; model.v0_variables[i].key; ++i)
        count += strcmp(model.v0_variables[i].key, TWX_MAPPER_OPTION_KEY) == 0;
    twx_harness_require(count == 1, "v0 mapper key is duplicated");
    v0_copy[0] = *find_v0_mapper(model.v0_variables);
    v0_copy[0].value = "Cartridge Mapper; unbanked-4k|unbanked-2k|f8-8k|f6-16k|f4-32k";
    v0_copy[1].key = NULL;
    v0_copy[1].value = NULL;
    twx_harness_require(!validate_v0(v0_copy), "v0 omission was accepted");
}

static void run_resolve_tests(twx_harness_lib *api)
{
    static const char *const unknown_values[] = {NULL, "", "bogus"};
    uint8_t rom[4096];
    struct retro_game_info game;
    size_t i;

    memset(rom, 0, sizeof rom);
    memset(&game, 0, sizeof game);
    game.data = rom;
    game.size = sizeof rom;

    for (i = 0; i < sizeof unknown_values / sizeof unknown_values[0]; ++i) {
        unsigned load;

        model.mapper_value = unknown_values[i];
        model.update_flag = false;
        /* Two consecutive loads in one init: twx_libretro_resolve_mapper()
         * emits the unknown-mapper warning unconditionally, so each load logs
         * exactly once. */
        for (load = 0; load < 2; ++load) {
            clear_messages();
            twx_harness_require(api->load_game(&game),
                "an unknown twx_mapper value was not resolved to unbanked-4k");
            {
                uint8_t snapshot[692];
                twx_harness_require(api->serialize(snapshot, sizeof snapshot) &&
                    twx_test_le32(snapshot + 20) == 0,
                    "unknown mapper did not retain unbanked-4k identity");
            }
            twx_harness_require(
                count_messages_containing(TWX_MAPPER_UNKNOWN_LOG) == 1,
                "the unknown-mapper log was not emitted exactly once per load");
            api->unload_game();
        }
    }

    /* A recognized value loads without the unknown-value log. */
    model.mapper_value = TWX_MAPPER_DEFAULT;
    clear_messages();
    twx_harness_require(api->load_game(&game),
        "the default mapper did not load correctly sized content");
    twx_harness_require(
        count_messages_containing(TWX_MAPPER_UNKNOWN_LOG) == 0,
        "a recognized mapper value emitted the unknown-value log");
    api->unload_game();
}

/* The wrong-size assertion rejects any acceptance. The control feeds this
 * helper a deliberately inverted observation. */
static bool wrong_size_check_result(bool accepted)
{
    return !accepted;
}

static void run_wrong_size_tests(twx_harness_lib *api)
{
    static const char canary[] = "twx-canary-path-should-not-appear";
    uint8_t rom[32769];
    struct retro_game_info game;
    size_t i;

    memset(rom, 0, sizeof rom);
    for (i = 0; i < TWX_MAPPER_CASE_COUNT; ++i) {
        unsigned delta;

        for (delta = 0; delta < 2; ++delta) {
            const size_t expected = twx_mapper_cases[i].size;
            const size_t actual =
                delta == 0 ? expected - 1 : expected + 1;
            char expected_message[TWX_MODEL_MESSAGE_CAPACITY];
            bool accepted;

            model.mapper_value = twx_mapper_cases[i].value;
            model.update_flag = false;
            clear_messages();
            memset(&game, 0, sizeof game);
            game.data = rom;
            game.size = actual;
            game.path = canary;

            accepted = api->load_game(&game);
            twx_harness_require(wrong_size_check_result(accepted),
                "a wrong-size load was accepted");
            (void)snprintf(expected_message, sizeof expected_message,
                "twentysixhundo: twx_mapper=%s expects %zu bytes; received %zu bytes. Content not loaded.",
                twx_mapper_cases[i].value, expected, actual);
            twx_harness_require(model.message_count == 1 &&
                                strcmp(model.messages[0], expected_message) == 0,
                "the wrong-size refusal did not name the mapper, expected size and actual size");
            twx_harness_require(strchr(model.messages[0], '/') == NULL,
                "the wrong-size refusal contains a path separator");
            twx_harness_require(strstr(model.messages[0], canary) == NULL,
                "the wrong-size refusal leaked the content path");

            /* No machine exists after the refusal: retro_run is a no-op and
             * the correct-size load is the first successful creation. It stays
             * in the init phase because it exercises the no-machine no-op
             * path. */
            twx_harness_phase = TWX_PHASE_INIT;
            api->run();
            clear_messages();
            game.size = expected;
            twx_harness_require(api->load_game(&game),
                "a correct-size load after a wrong-size refusal failed");
            api->unload_game();
        }
    }

    (void)printf("LIBRETRO_MAPPER_WRONG_SIZE_PASS\n");
}

/* The live-change assertion rejects an applied change or a missing/duplicate
 * restart message. The control feeds this helper the wrong observations. */
static bool live_change_check_result(bool loaded_board_changed,
                                     unsigned restart_messages)
{
    if (loaded_board_changed)
        return false;
    return restart_messages == 1;
}

static void run_live_change_tests(twx_harness_lib *api)
{
    static const char restart_text[] =
        "twx_mapper changed to f8-8k; restart content for it to take effect.";
    uint8_t rom[4096];
    struct retro_game_info game;
    unsigned updates_before;
    unsigned variables_before;
    unsigned restart_messages;

    memset(rom, 0, sizeof rom);
    memset(&game, 0, sizeof game);
    game.data = rom;
    game.size = sizeof rom;

    model.mapper_value = TWX_MAPPER_DEFAULT;
    model.update_flag = false;
    clear_messages();
    twx_harness_require(api->load_game(&game),
        "the live-change setup load failed");

    /* Change the frontend value after load. */
    model.mapper_value = "f8-8k";
    model.update_flag = true;
    clear_messages();
    updates_before = model.get_variable_update_calls;
    variables_before = model.get_variable_calls;
    twx_harness_phase = TWX_PHASE_LOADED;
    api->run();
    twx_harness_phase = TWX_PHASE_INIT;
    twx_harness_require(
        model.get_variable_update_calls == updates_before + 1 &&
        model.get_variable_calls == variables_before + 3,
        "retro_run did not check GET_VARIABLE_UPDATE first or read the region, mapper and palette options exactly once each");
    /* The restart-required message is emitted first (the mapper check runs
     * before the advance); the loaded zero-ROM run may then emit one bounded
     * stop diagnostic from the video loop. */
    twx_harness_require(model.message_count >= 1 &&
                        strcmp(model.messages[0],
                            "twentysixhundo: twx_mapper changed to f8-8k; restart content for it to take effect.") == 0 &&
                        count_messages_containing(restart_text) == 1 &&
                        model.message_count <= 2,
        "the live mapper change did not emit exactly one restart-required message");

    /* The frontend can raise the flag again; the same requested value must not
     * produce a duplicate message. */
    model.update_flag = true;
    twx_harness_phase = TWX_PHASE_LOADED;
    api->run();
    twx_harness_phase = TWX_PHASE_INIT;
    restart_messages = count_messages_containing(restart_text);
    twx_harness_require(live_change_check_result(false, restart_messages),
        "a second update emitted a duplicate restart-required message");

    /* The machine was never restarted or unloaded: a load while loaded is
     * still refused as already loaded. */
    clear_messages();
    twx_harness_require(!api->load_game(&game),
        "the live-change path unloaded or restarted the loaded machine");
    twx_harness_require(
        count_messages_containing("content already loaded") == 1,
        "the already-loaded refusal was not observed after the live change");

    /* The original board still loads after an explicit unload. */
    api->unload_game();
    model.mapper_value = TWX_MAPPER_DEFAULT;
    model.update_flag = false;
    clear_messages();
    twx_harness_require(api->load_game(&game),
        "the original mapper no longer loads the original content");
    api->unload_game();

    (void)printf("LIBRETRO_MAPPER_LIVE_CHANGE_PASS\n");
}

static void save_state(twx_harness_lib *api, uint8_t *state)
{
    twx_harness_require(api->serialize_size() == 692 && api->serialize(state, 692),
        "could not serialize loaded board");
}

static void board_load(twx_harness_lib *api, size_t board, uint8_t *image)
{
    struct retro_game_info game = {0};
    twx_test_board_probe(image, twx_mapper_cases[board].size);
    game.data = image;
    game.size = twx_mapper_cases[board].size;
    model.mapper_value = twx_mapper_cases[board].value;
    model.update_flag = false;
    clear_messages();
    twx_harness_require(api->load_game(&game), "board load failed");
}

static void board_run(twx_harness_lib *api)
{
    twx_harness_phase = TWX_PHASE_LOADED;
    api->run();
    twx_harness_phase = TWX_PHASE_INIT;
}

static void run_board_matrix(twx_harness_lib *api)
{
    uint8_t image[32768], states[9][692], before[692], after[692];
    uint8_t offered[692], offered_copy[692], replay[692], changed[692];
    size_t i, j;
    unsigned restores = 0, extents = 0;
    struct retro_game_info game = {0};
    const char *error;

    for (i = 0; i < TWX_MAPPER_CASE_COUNT; ++i) {
        board_load(api, i, image);
        save_state(api, states[i]);
        error = twx_test_board_reference(twx_mapper_cases[i].id,
            twx_mapper_cases[i].value, image, twx_mapper_cases[i].size,
            states[i], sizeof states[i]);
        twx_harness_require(error == NULL, error ? error : "native reference mismatch");
        api->unload_game();
    }

    for (i = 0; i < TWX_MAPPER_CASE_COUNT; ++i) {
        for (j = 0; j < TWX_MAPPER_CASE_COUNT; ++j) {
            char expected[TWX_MODEL_MESSAGE_CAPACITY];
            if (i == j) continue;
            if (twx_mapper_cases[i].size == twx_mapper_cases[j].size) {
                board_load(api, i, image);
                save_state(api, before);
                memcpy(offered, states[j], sizeof offered);
                memcpy(offered_copy, offered, sizeof offered);
                twx_harness_require(!api->unserialize(offered, sizeof offered),
                    "foreign board snapshot was accepted");
                save_state(api, after);
                twx_harness_require(twx_test_snapshot_compare(before, after) == NULL &&
                    !memcmp(offered, offered_copy, sizeof offered),
                    "foreign restore mutated state or input");
                memcpy(changed, after, sizeof changed);
                memcpy(changed + 20, states[j] + 20, 4);
                twx_harness_require(twx_test_snapshot_compare(before, changed) != NULL,
                    "snapshot comparison accepted swapped board id");
                memcpy(changed, after, sizeof changed);
                changed[100] ^= 1;
                twx_harness_require(twx_test_snapshot_compare(before, changed) != NULL,
                    "snapshot comparison accepted changed post-refusal state");
                board_run(api);
                save_state(api, after);
                api->unload_game();
                board_load(api, i, image);
                board_run(api);
                save_state(api, replay);
                twx_harness_require(!memcmp(after, replay, sizeof after),
                    "foreign restore changed continuation");
                api->unload_game();
                ++restores;
            } else {
                twx_test_board_probe(image, twx_mapper_cases[j].size);
                game.data = image;
                game.size = twx_mapper_cases[j].size;
                game.path = "private-path-canary";
                model.mapper_value = twx_mapper_cases[i].value;
                clear_messages();
                twx_harness_require(!api->load_game(&game), "wrong extent accepted");
                (void)snprintf(expected, sizeof expected,
                    "twentysixhundo: twx_mapper=%s expects %zu bytes; received %zu bytes. Content not loaded.",
                    twx_mapper_cases[i].value, twx_mapper_cases[i].size, game.size);
                twx_harness_require(model.message_count == 1 &&
                    strcmp(model.messages[0], expected) == 0 &&
                    !strchr(model.messages[0], '/') &&
                    !strstr(model.messages[0], game.path), "wrong extent diagnostic");
                twx_harness_require(api->serialize_size() == 0,
                    "wrong extent created a machine");
                board_load(api, i, image);
                api->unload_game();
                ++extents;
            }
        }
    }
    twx_harness_require(restores == 10 && extents == 62, "board matrix incomplete");

    board_load(api, 2, image);
    save_state(api, before);
    game.data = image; game.size = 4096;
    twx_harness_require(!api->load_game(&game), "already loaded replacement accepted");
    save_state(api, after);
    twx_harness_require(!memcmp(before, after, sizeof before), "replacement changed state");
    model.mapper_value = "f8sc-8k";
    clear_messages();
    model.update_flag = true;
    board_run(api);
    model.update_flag = true;
    board_run(api);
    twx_harness_require(count_messages_containing(
        "twentysixhundo: twx_mapper changed to f8sc-8k; restart content for it to take effect.") == 1,
        "F8SC restart notice was not emitted exactly once");
    save_state(api, after);
    twx_harness_require(twx_test_le32(after + 20) == 2, "live mapper identity changed");
    api->unload_game();
    board_load(api, 2, image);
    board_run(api); board_run(api);
    save_state(api, replay);
    twx_harness_require(!memcmp(after, replay, sizeof after), "live mapper change altered continuation");
    api->unload_game();
    board_load(api, 5, image);
    save_state(api, after);
    twx_harness_require(twx_test_le32(after + 20) == 5, "F8SC reload has wrong identity");
    api->unload_game();
    (void)printf("LIBRETRO_BOARD_PASS boards=9 cross_restore=10 wrong_size=62 restart=1\n");
    (void)printf("LIBRETRO_BOARD_CONTROLS_PASS swapped_id changed_state\n");
}

/* Reject both a replaced value and a trailing auto value. */
static bool auto_value_is_rejected(void)
{
    struct retro_core_option_v2_definition copy = {0};
    size_t i;
    copy.key = TWX_MAPPER_OPTION_KEY;
    copy.desc = "Cartridge Mapper";
    copy.info = TWX_MAPPER_INFO;
    copy.default_value = TWX_MAPPER_DEFAULT;
    for (i = 0; i < TWX_MAPPER_VALUE_COUNT; ++i)
        copy.values[i].value = twx_mapper_values[i];
    if (!validate_v2(&copy)) return false;
    copy.values[4].value = "auto";
    if (validate_v2(&copy)) return false;
    copy.values[4].value = twx_mapper_values[4];
    copy.values[TWX_MAPPER_VALUE_COUNT].value = "auto";
    return !validate_v2(&copy);
}

static int run_control(const char *case_name)
{
    if (strcmp(case_name, "auto-present") == 0) {
        if (auto_value_is_rejected()) {
            (void)printf("LIBRETRO_MAPPER_CONTROL_AUTO_PRESENT_PASS\n");
            return 0;
        }
        (void)fprintf(stderr,
            "LIBRETRO_MAPPER_MISMATCH: the nine-value validator accepted an auto value\n");
        return 1;
    }
    if (strcmp(case_name, "accepted-wrong-size") == 0) {
        if (!wrong_size_check_result(true)) {
            (void)printf("LIBRETRO_MAPPER_CONTROL_ACCEPTED_WRONG_SIZE_PASS\n");
            return 0;
        }
        (void)fprintf(stderr,
            "LIBRETRO_MAPPER_MISMATCH: the wrong-size assertion accepted an accepted size\n");
        return 1;
    }
    if (strcmp(case_name, "applied-live-change") == 0) {
        if (!live_change_check_result(true, 0)) {
            (void)printf("LIBRETRO_MAPPER_CONTROL_APPLIED_LIVE_CHANGE_PASS\n");
            return 0;
        }
        (void)fprintf(stderr,
            "LIBRETRO_MAPPER_MISMATCH: the live-change assertion accepted an applied change\n");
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

    run_registration_tests(&api);
    api.init();
    run_resolve_tests(&api);
    run_wrong_size_tests(&api);
    run_live_change_tests(&api);
    run_board_matrix(&api);
    api.deinit();

    if (twx_harness_close(&api) != 0)
        return 1;

    (void)printf("LIBRETRO_MAPPER_OPTIONS_PASS\n");
    return 0;
}
