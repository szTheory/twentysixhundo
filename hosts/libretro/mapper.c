/* Explicit cartridge-mapper table for the libretro adapter.
 *
 * The nine value strings are a public contract: they are the exact strings the
 * frontend persists for the twx_mapper core option. The table is the single
 * source of truth shared with core_options.c and the refusal messages. Board
 * selection is explicit: the size is never inferred. */

#include "instance.h"

#include <string.h>

static const twx_mapper_entry twx_mappers[] = {
    {"unbanked-4k", TWX_CART_UNBANKED_4K},
    {"unbanked-2k", TWX_CART_UNBANKED_2K},
    {"f8-8k", TWX_CART_BANKED_F8_8K},
    {"f6-16k", TWX_CART_BANKED_F6_16K},
    {"f4-32k", TWX_CART_BANKED_F4_32K},
    {"f8sc-8k", TWX_CART_BANKED_F8SC_8K},
    {"f6sc-16k", TWX_CART_BANKED_F6SC_16K},
    {"f4sc-32k", TWX_CART_BANKED_F4SC_32K},
    {"e0-8k", TWX_CART_BANKED_E0_8K}
};

#define TWX_MAPPER_COUNT (sizeof twx_mappers / sizeof twx_mappers[0])
_Static_assert(TWX_MAPPER_COUNT == 9,
    "twx_mapper must have exactly nine values");

const twx_mapper_entry *twx_libretro_mapper_lookup(const char *value)
{
    size_t i;

    if (!value)
        return NULL;
    for (i = 0; i < TWX_MAPPER_COUNT; ++i) {
        if (strcmp(value, twx_mappers[i].value) == 0)
            return &twx_mappers[i];
    }
    return NULL;
}

const char *twx_libretro_mapper_value(twx_cartridge_id board)
{
    size_t i;

    for (i = 0; i < TWX_MAPPER_COUNT; ++i) {
        if (twx_mappers[i].board == board)
            return twx_mappers[i].value;
    }
    return NULL;
}

twx_cartridge_id twx_libretro_resolve_mapper(void)
{
    struct retro_variable variable;
    const twx_mapper_entry *entry;

    memset(&variable, 0, sizeof variable);
    variable.key = "twx_mapper";
    variable.value = NULL;
    if (g_instance.environ_cb)
        (void)g_instance.environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &variable);

    entry = twx_libretro_mapper_lookup(variable.value);
    if (!entry) {
        /* This helper runs once per load, so one message per call is one
         * message per content load. */
        twx_libretro_emit_message(
            "twentysixhundo: twx_mapper is unset or unknown; using unbanked-4k.",
            RETRO_LOG_WARN);
        return TWX_CART_UNBANKED_4K;
    }
    return entry->board;
}
