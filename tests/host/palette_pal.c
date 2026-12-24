#include "presentation.h"
#include "palette_pal_expectations.h"
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define REQUIRE(x, message) \
    do { \
        if (!(x)) { \
            fprintf(stderr, "PALETTE_PAL_MISMATCH: %s\n", message); \
            return 1; \
        } \
    } while (0)

#define CARD_WIDTH 160u
#define CARD_HEIGHT 228u
#define CARD_PIXELS (CARD_WIDTH * CARD_HEIGHT)

static unsigned channel(uint32_t rgb, unsigned shift)
{
    return (rgb >> shift) & 0xffu;
}

static uint64_t fnv1a64(const void *data, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

static void build_card(uint8_t *codes)
{
    for (unsigned y = 0; y < CARD_HEIGHT; ++y)
        for (unsigned x = 0; x < CARD_WIDTH; ++x)
            codes[y * CARD_WIDTH + x] = twx_palette_pal_card_code(x, y);
}

/* Control: one mutated expected RGB must make the runtime comparison reject.
 * Only the expected side is mutated, so the frozen PAL table must disagree. */
static int control_palette_drift(void)
{
    struct twx_palette_pal_entry expected[TWX_PAL_PALETTE_ENTRY_COUNT];
    memcpy(expected, twx_palette_pal_expected, sizeof expected);
    expected[42].rgb ^= 0x00000100u;
    bool rejected = false;
    for (unsigned code = 0; code < TWX_PAL_PALETTE_ENTRY_COUNT; ++code)
        if (twx_palette_lookup(TWX_PALETTE_PAL, (uint8_t)code) !=
            expected[code].rgb)
            rejected = true;
    REQUIRE(rejected, "drift control did not reject the mutated expected entry");
    REQUIRE(twx_palette_lookup(TWX_PALETTE_PAL, 42u) != expected[42].rgb,
            "drift control did not reject expected entry 42");
    puts("SDL3_PALETTE_PAL_DRIFT_PASS: PALETTE_PAL_MISMATCH: expected entry 42");
    return 0;
}

/* Control: one mutated expected card code must make the pinned-hash comparison
 * reject. The real card must match the pin first, so a comparison that stopped
 * looking at the card cannot satisfy the control by accident. */
static int control_native_index(void)
{
    uint8_t codes[CARD_PIXELS];
    build_card(codes);
    REQUIRE(fnv1a64(codes, sizeof codes) == TWX_PALETTE_PAL_CARD_HASH,
            "native-index control real card hash differs from the pin");
    codes[0] ^= 1u;
    REQUIRE(fnv1a64(codes, sizeof codes) != TWX_PALETTE_PAL_CARD_HASH,
            "native-index control accepted the mutated expected code at (0,0)");
    puts("SDL3_PALETTE_PAL_NATIVE_INDEX_PASS: mutated expected card code rejected by the pinned hash");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--control")) {
        if (!strcmp(argv[2], "palette-drift")) return control_palette_drift();
        if (!strcmp(argv[2], "native-index")) return control_native_index();
    }
    if (argc != 1) {
        fputs("usage: twx_sdl3_palette_pal [--control palette-drift|native-index]\n",
              stderr);
        return 2;
    }

    /* Test 1: the independent derive, the frozen expected rows and the
     * region-aware runtime lookup must agree for every code. */
    for (unsigned code = 0; code < TWX_PAL_PALETTE_ENTRY_COUNT; ++code) {
        REQUIRE(twx_palette_pal_expected[code].code == code,
                "expected table is not in code order");
        REQUIRE(twx_palette_pal_derive((uint8_t)code) ==
                    twx_palette_pal_expected[code].rgb,
                "derived entry differs from the expected table");
        REQUIRE(twx_palette_lookup(TWX_PALETTE_PAL, (uint8_t)code) ==
                    twx_palette_pal_expected[code].rgb,
                "frozen PAL runtime entry differs from the expected table");
    }

    /* Test 2: the seven sourced names classify under dominance predicates on
     * the runtime lookup. A failing name is a palette limit, not a retune. */
    {
        uint32_t green = twx_palette_lookup(TWX_PALETTE_PAL, 44u);
        REQUIRE(channel(green, 8) > channel(green, 16) &&
                channel(green, 8) > channel(green, 0),
                "green 44 is not G-dominant");
        uint32_t red = twx_palette_lookup(TWX_PALETTE_PAL, 52u);
        REQUIRE(channel(red, 16) > channel(red, 8) &&
                channel(red, 16) > channel(red, 0),
                "red 52 is not R-dominant");
        uint32_t white = twx_palette_lookup(TWX_PALETTE_PAL, 7u);
        REQUIRE(channel(white, 16) == 224u && channel(white, 8) == 224u &&
                channel(white, 0) == 224u,
                "white 7 is not the model maximum grey");
        uint32_t yellow = twx_palette_lookup(TWX_PALETTE_PAL, 23u);
        REQUIRE(channel(yellow, 16) > channel(yellow, 0) &&
                channel(yellow, 8) > channel(yellow, 0),
                "yellow 23 is not R and G above B");
        uint32_t cyan = twx_palette_lookup(TWX_PALETTE_PAL, 63u);
        REQUIRE(channel(cyan, 8) > channel(cyan, 16) &&
                channel(cyan, 0) > channel(cyan, 16),
                "cyan 63 is not G and B above R");
        uint32_t grey = twx_palette_lookup(TWX_PALETTE_PAL, 12u);
        unsigned lo = channel(grey, 16), hi = lo;
        for (unsigned shift = 8; shift <= 16; shift += 8) {
            unsigned c = channel(grey, shift);
            if (c < lo) lo = c;
            if (c > hi) hi = c;
        }
        REQUIRE(hi - lo <= 2u, "grey 12 is not achromatic within two steps");
        uint32_t violet = twx_palette_lookup(TWX_PALETTE_PAL, 100u);
        REQUIRE(channel(violet, 16) > channel(violet, 8) &&
                channel(violet, 0) > channel(violet, 8),
                "violet 100 is not R and B above G");
    }

    /* Test 3: the four grey hues reproduce the NTSC hue-0 column at each luma. */
    {
        const unsigned grey_hues[] = {0u, 1u, 14u, 15u};
        for (unsigned luma = 0; luma < 8u; ++luma) {
            uint32_t ntsc_grey = twx_palette((uint8_t)luma);
            for (unsigned i = 0; i < sizeof grey_hues / sizeof grey_hues[0]; ++i) {
                uint8_t code = (uint8_t)(grey_hues[i] * 8u + luma);
                REQUIRE(twx_palette_lookup(TWX_PALETTE_PAL, code) == ntsc_grey,
                        "PAL grey hue differs from the NTSC hue-0 column");
            }
        }
    }

    /* Test 4: the 160x228 native-index card covers all 128 codes and its
     * FNV-1a 64 fingerprint matches the pin. */
    uint8_t codes[CARD_PIXELS];
    build_card(codes);
    {
        bool seen[TWX_PAL_PALETTE_ENTRY_COUNT];
        memset(seen, 0, sizeof seen);
        for (unsigned i = 0; i < CARD_PIXELS; ++i) seen[codes[i]] = true;
        for (unsigned code = 0; code < TWX_PAL_PALETTE_ENTRY_COUNT; ++code)
            REQUIRE(seen[code], "card does not cover every PAL code");
    }
    uint64_t native_hash = fnv1a64(codes, sizeof codes);
    REQUIRE(native_hash == TWX_PALETTE_PAL_CARD_HASH,
            "native-index card hash differs from the pin");

    printf("SDL3_PALETTE_PAL_PASS: entries=128 card=160x228 native-hash=%016" PRIx64
           "\n", native_hash);
    return 0;
}
