/* Core-option registration for the libretro adapter.
 *
 * The version probe selects the frontend's supported registration API. The
 * return value of a set call is deliberately ignored: SET_CORE_OPTIONS_V2
 * returns whether categories are enabled, not whether registration succeeded,
 * so it must never choose a fallback. The nine mapper value strings agree
 * exactly with the table in mapper.c, and unbanked-4k is first for the v0
 * default. twx_palette is presentation-only: region follows the loaded
 * television region, and an explicit ntsc or pal selects that table. It never
 * expresses a region. */

#include "instance.h"

static struct retro_core_option_v2_definition twx_option_definitions_v2[] = {
    {
        "twx_region",
        "Region",
        NULL,
        "Selects the television region. A change takes effect on the next content load.",
        NULL,
        NULL,
        {
            {"ntsc", NULL},
            {"pal", NULL},
            {NULL, NULL}
        },
        "ntsc"
    },
    {
        "twx_mapper",
        "Cartridge Mapper",
        NULL,
        "Selects the cartridge board. A change takes effect on the next content load.",
        NULL,
        NULL,
        {
            {"unbanked-4k", NULL},
            {"unbanked-2k", NULL},
            {"f8-8k", NULL},
            {"f6-16k", NULL},
            {"f4-32k", NULL},
            {"f8sc-8k", NULL},
            {"f6sc-16k", NULL},
            {"f4sc-32k", NULL},
            {"e0-8k", NULL},
            {NULL, NULL}
        },
        "unbanked-4k"
    },
    {
        "twx_palette",
        "Palette",
        NULL,
        "Selects the presentation palette. region follows the loaded television region; a change affects presented colors only.",
        NULL,
        NULL,
        {
            {"region", NULL},
            {"ntsc", NULL},
            {"pal", NULL},
            {NULL, NULL}
        },
        "region"
    },
    {0}
};

static struct retro_core_option_definition twx_option_definitions_v1[] = {
    {
        "twx_region",
        "Region",
        "Selects the television region. A change takes effect on the next content load.",
        {
            {"ntsc", NULL},
            {"pal", NULL},
            {NULL, NULL}
        },
        "ntsc"
    },
    {
        "twx_mapper",
        "Cartridge Mapper",
        "Selects the cartridge board. A change takes effect on the next content load.",
        {
            {"unbanked-4k", NULL},
            {"unbanked-2k", NULL},
            {"f8-8k", NULL},
            {"f6-16k", NULL},
            {"f4-32k", NULL},
            {"f8sc-8k", NULL},
            {"f6sc-16k", NULL},
            {"f4sc-32k", NULL},
            {"e0-8k", NULL},
            {NULL, NULL}
        },
        "unbanked-4k"
    },
    {
        "twx_palette",
        "Palette",
        "Selects the presentation palette. region follows the loaded television region; a change affects presented colors only.",
        {
            {"region", NULL},
            {"ntsc", NULL},
            {"pal", NULL},
            {NULL, NULL}
        },
        "region"
    },
    {0}
};

static struct retro_variable twx_option_variables_v0[] = {
    {
        "twx_region",
        "Region; ntsc|pal"
    },
    {
        "twx_mapper",
        "Cartridge Mapper; unbanked-4k|unbanked-2k|f8-8k|f6-16k|f4-32k|f8sc-8k|f6sc-16k|f4sc-32k|e0-8k"
    },
    {
        "twx_palette",
        "Palette; region|ntsc|pal"
    },
    {NULL, NULL}
};

void twx_libretro_register_options(void)
{
    unsigned version = 0;

    if (!g_instance.environ_cb)
        return;
    if (!g_instance.environ_cb(RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION,
            &version))
        version = 0;

    if (version >= 2) {
        struct retro_core_options_v2 options;

        options.categories = NULL;
        options.definitions = twx_option_definitions_v2;
        (void)g_instance.environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2,
            &options);
    } else if (version == 1) {
        (void)g_instance.environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS,
            twx_option_definitions_v1);
    } else {
        (void)g_instance.environ_cb(RETRO_ENVIRONMENT_SET_VARIABLES,
            twx_option_variables_v0);
    }
}
