#include "presentation.h"
#include "../../fixtures/palette_expectations.h"
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define REQUIRE(x, message) \
    do { \
        if (!(x)) { \
            fprintf(stderr, "PALETTE_MISMATCH: %s\n", message); \
            return 1; \
        } \
    } while (0)

#define CARD_CHUNK 4096u
#define CARD_PIXELS (160u * 192u)

/* Synthetic color-chart signal, not a second raster implementation. The
 * qualified fall is h12 on line 4, so crop row 38 begins on source line 42.
 * Every visible clock carries video_flags 0 and the documented cell code, so
 * the presentation applies no blank override and the card fills 160x192. */
static twx_av_sample card_signal(unsigned clock)
{
    unsigned h = clock % 228u, line = clock / 228u;
    unsigned phase = line % 262u;
    bool sync = (phase >= 2u && phase <= 3u) || (phase == 4u && h < 12u);
    twx_av_sample s = {
        0,
        (uint8_t)((h < 68u ? TWX_VIDEO_HBLANK : 0u) |
                  (sync ? TWX_VIDEO_VSYNC : 0u)),
        0, 0
    };
    if (h >= 68u && line >= 42u && line < 42u + 192u) {
        s.color_code = twx_palette_card_code(h - 68u, line - 42u);
        s.video_flags = 0;
    }
    return s;
}

static bool feed_card(twx_presentation *p, unsigned begin, unsigned end,
                      unsigned chunk)
{
    twx_av_sample samples[CARD_CHUNK];
    while (begin < end) {
        size_t n = end - begin;
        if (n > chunk) n = chunk;
        for (size_t i = 0; i < n; ++i)
            samples[i] = card_signal(begin + (unsigned)i);
        if (!twx_presentation_consume(p, samples, n)) return false;
        begin += (unsigned)n;
    }
    return true;
}

static bool run_card(twx_presentation *p, twx_palette_id id)
{
    memset(p, 0, sizeof *p);
    twx_presentation_select_palette(p, id);
    return feed_card(p, 100u, 266u * 228u + 13u, CARD_CHUNK) &&
           p->frames == 1u;
}

/* Synthetic PAL-region stream, not a second raster implementation: 312 lines
 * per frame with the qualified fall on line 4, so the PAL crop (top 45) and
 * its partial-write publish rule are exercised. Every visible, non-sync clock
 * carries a deterministic code with video_flags 0. */
static twx_av_sample pal_signal(unsigned clock)
{
    unsigned h = clock % 228u, line = clock / 228u;
    unsigned phase = line % 312u;
    bool sync = (phase >= 2u && phase <= 3u) || (phase == 4u && h < 12u);
    twx_av_sample s = {
        0,
        (uint8_t)((h < 68u ? TWX_VIDEO_HBLANK : 0u) |
                  (sync ? TWX_VIDEO_VSYNC : 0u)),
        0, 0
    };
    if (h >= 68u && !sync) s.color_code = (uint8_t)((h - 68u + line) % 128u);
    return s;
}

static bool feed_pal(twx_presentation *p, unsigned begin, unsigned end,
                     unsigned chunk)
{
    twx_av_sample samples[CARD_CHUNK];
    while (begin < end) {
        size_t n = end - begin;
        if (n > chunk) n = chunk;
        for (size_t i = 0; i < n; ++i)
            samples[i] = pal_signal(begin + (unsigned)i);
        if (!twx_presentation_consume(p, samples, n)) return false;
        begin += (unsigned)n;
    }
    return true;
}

/* Follow-versus-explicit: a zeroed presentation with the PAL region selected
 * and no palette selection presents the PAL table, while an explicit NTSC
 * selection on the same PAL presentation presents the NTSC table. The native
 * index plane and the frame counters must stay identical, proving the choice
 * is presentation-only. */
static int test_follow_vs_explicit(void)
{
    twx_presentation follow, explicit_ntsc;
    const unsigned end = 3u * 312u * 228u;

    memset(&follow, 0, sizeof follow);
    twx_presentation_select_region(&follow, TWX_PRESENTATION_PAL);
    memset(&explicit_ntsc, 0, sizeof explicit_ntsc);
    twx_presentation_select_region(&explicit_ntsc, TWX_PRESENTATION_PAL);
    twx_presentation_select_palette(&explicit_ntsc, TWX_PALETTE_NTSC);
    REQUIRE(!follow.palette_selected && explicit_ntsc.palette_selected,
            "follow and explicit palette flags differ");
    REQUIRE(feed_pal(&follow, 100u, end, CARD_CHUNK) &&
                feed_pal(&explicit_ntsc, 100u, end, CARD_CHUNK),
            "PAL follow/explicit stream was refused");
    REQUIRE(follow.frames >= 1u && follow.frames == explicit_ntsc.frames &&
                follow.boundaries == explicit_ntsc.boundaries,
            "explicit palette changed machine-side frames or boundaries");
    REQUIRE(!memcmp(follow.codes, explicit_ntsc.codes, sizeof follow.codes),
            "explicit palette changed the native-index plane");
    for (unsigned at = 0; at < CARD_PIXELS; ++at) {
        uint8_t code = follow.codes[at];
        REQUIRE(follow.pixels[at] == twx_palette_lookup(TWX_PALETTE_PAL, code),
                "follow-region presentation did not use the PAL table");
        REQUIRE(explicit_ntsc.pixels[at] ==
                    twx_palette_lookup(TWX_PALETTE_NTSC, code),
                "explicit NTSC presentation did not use the NTSC table");
    }
    REQUIRE(memcmp(follow.pixels, explicit_ntsc.pixels,
                   sizeof follow.pixels) != 0,
            "follow and explicit presentations are identical");
    puts("SDL3_PALETTE_FOLLOW_PASS: PAL follows region, explicit NTSC is presentation-only");
    return 0;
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

/* Build the expected native-index card once. The positive lane and the named
 * control share this array so both compare the published plane against the
 * same independent expectation. */
static void build_expected_codes(uint8_t *expected)
{
    for (unsigned y = 0; y < 192u; ++y)
        for (unsigned x = 0; x < 160u; ++x)
            expected[y * 160u + x] = twx_palette_card_code(x, y);
}

/* The published native-index plane must equal the expected card for every
 * pixel. The positive lane calls this with the real expected array; the control
 * calls it with one mutated entry and requires it to reject. A comparison that
 * stopped looking at codes would pass the positive lane but fail the control. */
static bool native_plane_matches(const twx_presentation *p,
                                 const uint8_t *expected)
{
    for (unsigned y = 0; y < 192u; ++y)
        for (unsigned x = 0; x < 160u; ++x)
            if (p->codes[y * 160u + x] != expected[y * 160u + x])
                return false;
    return true;
}

/* Control: one mutated expected RGB must make the runtime comparison reject.
 * Only the expected side is mutated, so the real frozen table must disagree. */
static int control_palette_drift(void)
{
    struct twx_palette_entry expected[TWX_PALETTE_ENTRY_COUNT];
    memcpy(expected, twx_palette_expected, sizeof expected);
    expected[42].rgb ^= 0x00000100u;
    bool rejected = false;
    for (unsigned code = 0; code < TWX_PALETTE_ENTRY_COUNT; ++code)
        if (twx_palette((uint8_t)code) != expected[code].rgb)
            rejected = true;
    REQUIRE(rejected, "drift control did not reject the mutated expected entry");
    REQUIRE(twx_palette(42) != expected[42].rgb,
            "drift control did not reject expected entry 42");
    puts("SDL3_PALETTE_DRIFT_PASS: PALETTE_MISMATCH: expected entry 42");
    return 0;
}

/* Control: one mutated expected card code must make the published native-index
 * plane reject through the same comparison the positive lane uses. The real
 * expected array must pass first, so a comparison that no longer looks at codes
 * cannot satisfy the control by accident. */
static int control_native_index(void)
{
    twx_presentation p;
    uint8_t expected_codes[CARD_PIXELS];
    REQUIRE(run_card(&p, TWX_PALETTE_NTSC),
            "native-index control card did not publish one frame");
    build_expected_codes(expected_codes);
    REQUIRE(native_plane_matches(&p, expected_codes),
            "native-index control real published plane differs from the card");
    expected_codes[0] ^= 1u;
    REQUIRE(!native_plane_matches(&p, expected_codes),
            "native-index control accepted the mutated expected code at (0,0)");
    puts("SDL3_PALETTE_NATIVE_INDEX_PASS: mutated expected code rejected by the published plane comparison");
    return 0;
}

/* Control: the alternate palette changes only presented RGB. Codes, frames and
 * boundaries stay byte-identical while pixels[] must differ. */
static int control_machine_unchanged(void)
{
    twx_presentation ntsc, alt;
    REQUIRE(run_card(&ntsc, TWX_PALETTE_NTSC) &&
            run_card(&alt, TWX_PALETTE_TEST_ALT),
            "machine-unchanged control card did not publish one frame");
    REQUIRE(ntsc.frames == alt.frames && ntsc.boundaries == alt.boundaries,
            "alternate palette changed machine-side frames or boundaries");
    REQUIRE(!memcmp(ntsc.codes, alt.codes, sizeof ntsc.codes),
            "alternate palette changed the native-index plane");
    REQUIRE(memcmp(ntsc.pixels, alt.pixels, sizeof ntsc.pixels) != 0,
            "alternate palette did not change presented RGB");
    puts("SDL3_PALETTE_MACHINE_UNCHANGED_PASS: codes and frames identical, pixels differ");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--control")) {
        if (!strcmp(argv[2], "palette-drift")) return control_palette_drift();
        if (!strcmp(argv[2], "native-index")) return control_native_index();
        if (!strcmp(argv[2], "machine-unchanged"))
            return control_machine_unchanged();
    }
    if (argc != 1) {
        fputs("usage: twx_sdl3_palette "
              "[--control palette-drift|native-index|machine-unchanged]\n",
              stderr);
        return 2;
    }

    /* Test 1: the documented formula, the expected table and the frozen
     * runtime table must agree for every code. */
    for (unsigned code = 0; code < TWX_PALETTE_ENTRY_COUNT; ++code) {
        REQUIRE(twx_palette_expected[code].code == code,
                "expected table is not in code order");
        REQUIRE(twx_palette_derive((uint8_t)code) ==
                    twx_palette_expected[code].rgb,
                "derived entry differs from the expected table");
        REQUIRE(twx_palette((uint8_t)code) ==
                    twx_palette_expected[code].rgb,
                "frozen runtime entry differs from the expected table");
    }

    /* Test 2: the five literals the presentation lane already asserts. */
    {
        const uint32_t literals[] = {
            0xff000000u, 0xffe0e0e0u, 0xffb09040u, 0xffc07848u, 0xfff0ffa0u
        };
        const uint8_t codes[] = {0u, 7u, 12u, 20u, 127u};
        for (unsigned i = 0; i < 5; ++i) {
            REQUIRE(twx_palette_expected[codes[i]].rgb == literals[i],
                    "expected table lost an asserted literal");
            REQUIRE(twx_palette(codes[i]) == literals[i],
                    "frozen runtime table lost an asserted literal");
        }
    }

    /* Test 3: after one complete synthetic frame, every published native code
     * and converted pixel must match the documented card. The code-plane
     * comparison is the same helper the native-index control exercises. */
    twx_presentation p;
    REQUIRE(run_card(&p, TWX_PALETTE_NTSC),
            "card stream did not publish one complete frame");
    uint8_t expected_codes[CARD_PIXELS];
    build_expected_codes(expected_codes);
    REQUIRE(native_plane_matches(&p, expected_codes),
            "published native-index card code differs");
    for (unsigned y = 0; y < 192u; ++y) {
        for (unsigned x = 0; x < 160u; ++x) {
            unsigned at = y * 160u + x;
            REQUIRE(p.pixels[at] == twx_palette_expected[expected_codes[at]].rgb,
                    "published RGB card pixel differs");
        }
    }

    /* Test 4: the FNV-1a 64 fingerprint of the published native-index plane
     * equals the fingerprint of the independently built expected card. */
    uint64_t native_hash = fnv1a64(p.codes, CARD_PIXELS);
    REQUIRE(native_hash == fnv1a64(expected_codes, sizeof expected_codes),
            "native-index card hash differs");

    /* Test 5: the selection survives twx_presentation_reset. A reset clears
     * assembly (palette_ready) but must preserve palette_id, so the rebuilt
     * table still uses the selected palette and only pixels[] changes. */
    twx_presentation alt;
    memset(&alt, 0, sizeof alt);
    twx_presentation_select_palette(&alt, TWX_PALETTE_TEST_ALT);
    REQUIRE(feed_card(&alt, 100u, 101u, CARD_CHUNK) && alt.palette_ready,
            "alternate palette was not built before reset");
    twx_presentation_reset(&alt);
    REQUIRE(alt.palette_id == TWX_PALETTE_TEST_ALT,
            "reset cleared the palette selection");
    REQUIRE(!alt.palette_ready, "reset did not clear palette_ready");
    REQUIRE(feed_card(&alt, 100u, 266u * 228u + 13u, CARD_CHUNK) &&
                alt.frames == 1u,
            "reset alternate card did not publish one frame");
    /* Code 1 is swap-invariant (32,32,32); code 12 differs per channel, so
     * the red/blue swap must be visible there. */
    REQUIRE(alt.palette[12] == 0xff4090b0u,
            "alternate palette entry 12 is not the red/blue swap");
    REQUIRE(p.palette[12] == 0xffb09040u && alt.palette[12] != p.palette[12],
            "alternate palette entry 12 matches NTSC");
    REQUIRE(alt.frames == p.frames && alt.boundaries == p.boundaries,
            "alternate palette changed machine-side frames or boundaries");
    REQUIRE(!memcmp(alt.codes, p.codes, sizeof alt.codes),
            "alternate palette changed the native-index plane");

    /* Reselecting NTSC and resetting again must rebuild the reference pixels
     * from the same stream. */
    twx_presentation_select_palette(&alt, TWX_PALETTE_NTSC);
    twx_presentation_reset(&alt);
    REQUIRE(alt.palette_id == TWX_PALETTE_NTSC,
            "reset cleared the NTSC reselection");
    REQUIRE(!alt.palette_ready,
            "reset did not clear palette_ready after the NTSC reselect");
    REQUIRE(feed_card(&alt, 100u, 266u * 228u + 13u, CARD_CHUNK) &&
                alt.frames == 2u,
            "NTSC reselect did not publish a second frame");
    REQUIRE(!memcmp(alt.pixels, p.pixels, sizeof alt.pixels),
            "NTSC reselect did not restore the reference pixels");

    /* Test 6: the palette follows the selected region by default, and an
     * explicit cross-region selection is presentation-only. */
    if (test_follow_vs_explicit() != 0) return 1;

    printf("SDL3_PALETTE_PASS: entries=128 card=160x192 native-hash=%016" PRIx64
           " reset-preserved\n", native_hash);
    return 0;
}
