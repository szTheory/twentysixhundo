/* Committed integer-only generator for the PAL presentation palette.
 *
 * The PAL colour model is a project-authored fit, not a hardware measurement
 * and not a copied table. For table code `hue * 8 + luma`:
 *
 *   Y = 32 * luma
 *   S = 32 for chromatic hues, 0 for the grey hues {0, 1, 14, 15}
 *   angle(k) = 195 - 15k (even k), 150 + 15k (odd k)   [Ball's base minus 15 deg]
 *   U = q(S * cos angle), V = q(S * sin angle)
 *   R = Y + q(74711 * V)
 *   G = Y - (q(25867 * U) + q(38063 * V))
 *   B = Y + q(133235 * U)
 *
 * Every channel is clamped to 0..255. The arithmetic is Q16 fixed point with
 * one rounding rule, q(a) = floor((a + 2^15) / 2^16), applied per product
 * before the channel sum. The coefficients are derived from BT.470's exact
 * decimal rationals (1140/1000, 3947/10000, 5808/10000, 2033/1000), never
 * written as approximate literals. Square roots come from integer Newton and
 * the twelve unit vectors from exact 30-degree rotations of the 15-degree
 * vector. No runtime trigonometry and no fractional type is used.
 *
 * The distinct-colour count is a measured property of these constants, not a
 * structural law: the same model yields 103 at other chroma magnitudes. The
 * check pins the measured count and the collision groups.
 *
 * Modes:
 *   --emit-table     the 16 table lines that land in the frozen table
 *   --emit-header    the 128 `{code, rgb}` rows that land in the expected header
 *   --emit-doc       the 128 documented `code NNN hue NN luma N rgb rrggbb` lines
 *   --check          assert the structure; optional --frozen-table PATH and
 *                    --frozen-header PATH regenerate and compare byte-for-byte
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWX_Q 16
#define TWX_ONE (INT64_C(1) << TWX_Q)
#define TWX_HALF (TWX_ONE / 2)
#define TWX_ENTRIES 128u

/* Exact-decimal BT.470 coefficients scaled to Q16. */
#define TWX_COEF(num, den) \
    (((int64_t)(num) * TWX_ONE + (den) / 2) / (den))

_Static_assert(TWX_COEF(1140, 1000) == 74711, "R coefficient 1.140 in Q16");
_Static_assert(TWX_COEF(3947, 10000) == 25867, "G coefficient 0.3947 in Q16");
_Static_assert(TWX_COEF(5808, 10000) == 38063, "G coefficient 0.5808 in Q16");
_Static_assert(TWX_COEF(2033, 1000) == 133235, "B coefficient 2.033 in Q16");

static int64_t vec_cos[12];
static int64_t vec_sin[12];

/* Integer Newton square root, floor. */
static uint64_t isqrt_u64(uint64_t n)
{
    if (n < 2u) return n;
    uint64_t x = n, y = (x + 1u) / 2u;
    while (y < x) {
        x = y;
        y = (x + n / x) / 2u;
    }
    return x;
}

/* q(a) = floor((a + 2^15) / 2^16), the single rounding rule. */
static int32_t q(int64_t a)
{
    int64_t t = a + TWX_HALF;
    if (t >= 0) return (int32_t)(t / TWX_ONE);
    return (int32_t)(-(((-t) + TWX_ONE - 1) / TWX_ONE));
}

static int64_t clamp255(int64_t v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return v;
}

/* cos15 = sqrt(2 + sqrt3) / 2 and sin15 = sqrt(2 - sqrt3) / 2, both from
 * integer square roots; the twelve unit vectors are the 15-degree vector
 * rotated eleven times by exactly 30 degrees. */
static void build_vectors(void)
{
    uint64_t s3 = isqrt_u64((uint64_t)3u * (uint64_t)TWX_ONE * (uint64_t)TWX_ONE);
    int64_t cos30 = (int64_t)(s3 / 2u);
    int64_t sin30 = TWX_HALF;
    int64_t plus = 2 * TWX_ONE + (int64_t)s3;
    int64_t minus = 2 * TWX_ONE - (int64_t)s3;
    int64_t x = (int64_t)(isqrt_u64((uint64_t)plus * (uint64_t)TWX_ONE) / 2u);
    int64_t y = (int64_t)(isqrt_u64((uint64_t)minus * (uint64_t)TWX_ONE) / 2u);
    for (unsigned m = 0; m < 12u; ++m) {
        vec_cos[m] = x;
        vec_sin[m] = y;
        int64_t nx = q(x * cos30 - y * sin30);
        int64_t ny = q(x * sin30 + y * cos30);
        x = nx;
        y = ny;
    }
}

static unsigned hue_of(unsigned code) { return code / 8u; }
static unsigned luma_of(unsigned code) { return code % 8u; }

static bool is_grey_hue(unsigned hue)
{
    return hue == 0u || hue == 1u || hue == 14u || hue == 15u;
}

static int hue_angle(unsigned hue)
{
    return (hue % 2u == 0u) ? (195 - 15 * (int)hue) : (150 + 15 * (int)hue);
}

static unsigned hue_vector(unsigned hue)
{
    int m = ((hue_angle(hue) % 360) - 15) / 30;
    if (m < 0) m += 12;
    return (unsigned)m;
}

static uint32_t derive(unsigned code)
{
    unsigned hue = hue_of(code), luma = luma_of(code);
    int64_t y = 32 * (int64_t)luma;
    int64_t u = 0, v = 0;
    if (!is_grey_hue(hue)) {
        unsigned m = hue_vector(hue);
        u = q(32 * vec_cos[m]);
        v = q(32 * vec_sin[m]);
    }
    int64_t r = y + q(TWX_COEF(1140, 1000) * v);
    int64_t g = y - (q(TWX_COEF(3947, 10000) * u) + q(TWX_COEF(5808, 10000) * v));
    int64_t b = y + q(TWX_COEF(2033, 1000) * u);
    r = clamp255(r);
    g = clamp255(g);
    b = clamp255(b);
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static unsigned channel(uint32_t rgb, unsigned shift)
{
    return (rgb >> shift) & 0xffu;
}

static bool name_green(uint32_t rgb)  { return channel(rgb, 8) > channel(rgb, 16) && channel(rgb, 8) > channel(rgb, 0); }
static bool name_red(uint32_t rgb)    { return channel(rgb, 16) > channel(rgb, 8) && channel(rgb, 16) > channel(rgb, 0); }
static bool name_yellow(uint32_t rgb) { return channel(rgb, 16) > channel(rgb, 0) && channel(rgb, 8) > channel(rgb, 0); }
static bool name_cyan(uint32_t rgb)   { return channel(rgb, 8) > channel(rgb, 16) && channel(rgb, 0) > channel(rgb, 16); }
static bool name_violet(uint32_t rgb) { return channel(rgb, 16) > channel(rgb, 8) && channel(rgb, 0) > channel(rgb, 8); }

static bool name_grey(uint32_t rgb)
{
    unsigned lo = channel(rgb, 16), hi = lo;
    for (unsigned shift = 8; shift <= 16; shift += 8) {
        unsigned c = channel(rgb, shift);
        if (c < lo) lo = c;
        if (c > hi) hi = c;
    }
    return hi - lo <= 2u;
}

static bool name_white(uint32_t rgb)
{
    return channel(rgb, 16) == 224u && channel(rgb, 8) == 224u &&
           channel(rgb, 0) == 224u;
}

static unsigned count_distinct(const uint32_t *rgb)
{
    unsigned distinct = 0;
    for (unsigned a = 0; a < TWX_ENTRIES; ++a) {
        bool seen = false;
        for (unsigned b = 0; b < a; ++b)
            if (rgb[a] == rgb[b]) { seen = true; break; }
        if (!seen) ++distinct;
    }
    return distinct;
}

/* Every equality must be a grey group: same luma and both hues in the grey
 * set. Each luma then has exactly one four-code grey group. */
static bool grey_groups_exact(const uint32_t *rgb, unsigned *groups)
{
    for (unsigned a = 0; a < TWX_ENTRIES; ++a) {
        for (unsigned b = a + 1u; b < TWX_ENTRIES; ++b) {
            if (rgb[a] != rgb[b]) continue;
            if (luma_of(a) != luma_of(b)) return false;
            if (!is_grey_hue(hue_of(a)) || !is_grey_hue(hue_of(b))) return false;
        }
    }
    unsigned count = 0;
    for (unsigned luma = 0; luma < 8u; ++luma) {
        uint32_t g0 = rgb[0u * 8u + luma];
        if (rgb[1u * 8u + luma] != g0 || rgb[14u * 8u + luma] != g0 ||
            rgb[15u * 8u + luma] != g0) return false;
        ++count;
    }
    *groups = count;
    return true;
}

/* The twelve chromatic hues ordered by ascending physical hue angle. */
static bool order_interleaved(void)
{
    static const unsigned expected[12] = {12, 10, 8, 6, 4, 2, 3, 5, 7, 9, 11, 13};
    unsigned order[12];
    for (unsigned i = 0; i < 12u; ++i) order[i] = i + 2u;
    for (unsigned i = 0; i < 12u; ++i)
        for (unsigned j = i + 1u; j < 12u; ++j) {
            int ai = ((hue_angle(order[i]) % 360) + 360) % 360;
            int aj = ((hue_angle(order[j]) % 360) + 360) % 360;
            if (aj < ai) { unsigned t = order[i]; order[i] = order[j]; order[j] = t; }
        }
    for (unsigned i = 0; i < 12u; ++i)
        if (order[i] != expected[i]) return false;
    return true;
}

static void format_table_line(char *buf, size_t cap, unsigned line)
{
    size_t at = 0;
    at += (size_t)snprintf(buf + at, cap - at, "   ");
    for (unsigned i = 0; i < 8u; ++i) {
        bool last = (line == 15u) && (i == 7u);
        at += (size_t)snprintf(buf + at, cap - at, " 0x%08xu%s",
                               derive(line * 8u + i), last ? "" : ",");
    }
    snprintf(buf + at, cap - at, "\n");
}

static void format_header_row(char *buf, size_t cap, unsigned code)
{
    snprintf(buf, cap, "{%u, 0x%08x}", code, derive(code));
}

static void format_doc_row(char *buf, size_t cap, unsigned code)
{
    snprintf(buf, cap,
             "code %03u hue %02u luma %u rgb %06x",
             code, hue_of(code), luma_of(code), derive(code) & 0xffffffu);
}

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)malloc((size_t)n + 1u);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = '\0';
    return buf;
}

static int check_frozen_table(const char *path)
{
    char *file = read_file(path);
    if (!file) {
        fprintf(stderr, "PALETTE_PAL_GENERATOR_DRIFT: cannot read %s\n", path);
        return 1;
    }
    char block[4096];
    size_t at = 0;
    for (unsigned line = 0; line < 16u; ++line) {
        char one[256];
        format_table_line(one, sizeof one, line);
        at += (size_t)snprintf(block + at, sizeof block - at, "%s", one);
    }
    int ok = strstr(file, block) != NULL;
    free(file);
    if (!ok) {
        fprintf(stderr, "PALETTE_PAL_GENERATOR_DRIFT: %s table differs\n", path);
        return 1;
    }
    return 0;
}

static int check_frozen_header(const char *path)
{
    char *file = read_file(path);
    if (!file) {
        fprintf(stderr, "PALETTE_PAL_GENERATOR_DRIFT: cannot read %s\n", path);
        return 1;
    }
    int ok = 1;
    for (unsigned code = 0; code < TWX_ENTRIES; ++code) {
        char row[64];
        format_header_row(row, sizeof row, code);
        if (!strstr(file, row)) {
            fprintf(stderr, "PALETTE_PAL_GENERATOR_DRIFT: %s missing %s\n",
                    path, row);
            ok = 0;
            break;
        }
    }
    free(file);
    return ok ? 0 : 1;
}

static int run_check(const char *frozen_table, const char *frozen_header)
{
    uint32_t rgb[TWX_ENTRIES];
    for (unsigned code = 0; code < TWX_ENTRIES; ++code) rgb[code] = derive(code);

    unsigned distinct = count_distinct(rgb);
    unsigned groups = 0;
    if (!grey_groups_exact(rgb, &groups)) {
        fprintf(stderr, "PALETTE_PAL_GENERATOR_FAIL: collision groups are not the grey hues\n");
        return 1;
    }
    if (!order_interleaved()) {
        fprintf(stderr, "PALETTE_PAL_GENERATOR_FAIL: hue order is not interleaved\n");
        return 1;
    }
    if (distinct != 104u) {
        fprintf(stderr, "PALETTE_PAL_GENERATOR_FAIL: distinct=%u, expected 104\n", distinct);
        return 1;
    }
    if (groups != 8u) {
        fprintf(stderr, "PALETTE_PAL_GENERATOR_FAIL: grey_groups=%u, expected 8\n", groups);
        return 1;
    }
    unsigned names = 0;
    struct { unsigned code; bool (*pred)(uint32_t); const char *name; } predicates[] = {
        {44u, name_green, "green"},
        {52u, name_red, "red"},
        {7u, name_white, "white"},
        {23u, name_yellow, "yellow"},
        {63u, name_cyan, "cyan"},
        {12u, name_grey, "grey"},
        {100u, name_violet, "violet"},
    };
    for (size_t i = 0; i < sizeof predicates / sizeof predicates[0]; ++i) {
        if (!predicates[i].pred(rgb[predicates[i].code])) {
            fprintf(stderr,
                    "PALETTE_PAL_GENERATOR_FAIL: sourced name %s fails at code %u (recorded limit, table not retuned)\n",
                    predicates[i].name, predicates[i].code);
            return 1;
        }
        ++names;
    }

    if (frozen_table && check_frozen_table(frozen_table)) return 1;
    if (frozen_header && check_frozen_header(frozen_header)) return 1;

    printf("PALETTE_PAL_GENERATOR_OK distinct=%u grey_groups=%u names=%u order=interleaved\n",
           distinct, groups, names);
    return 0;
}

static void usage(void)
{
    fputs("usage: twx_palette_gen --check [--frozen-table PATH] [--frozen-header PATH]\n"
          "       twx_palette_gen --emit-table | --emit-header | --emit-doc\n", stderr);
}

int main(int argc, char **argv)
{
    build_vectors();

    const char *frozen_table = NULL;
    const char *frozen_header = NULL;
    bool check = false, emit_table = false, emit_header = false, emit_doc = false;

    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--check")) check = true;
        else if (!strcmp(argv[i], "--emit-table")) emit_table = true;
        else if (!strcmp(argv[i], "--emit-header")) emit_header = true;
        else if (!strcmp(argv[i], "--emit-doc")) emit_doc = true;
        else if (!strcmp(argv[i], "--frozen-table") && i + 1 < argc) frozen_table = argv[++i];
        else if (!strcmp(argv[i], "--frozen-header") && i + 1 < argc) frozen_header = argv[++i];
        else { usage(); return 2; }
    }

    if (check) return run_check(frozen_table, frozen_header);

    if (emit_table) {
        for (unsigned line = 0; line < 16u; ++line) {
            char one[256];
            format_table_line(one, sizeof one, line);
            fputs(one, stdout);
        }
        return 0;
    }
    if (emit_header) {
        for (unsigned code = 0; code < TWX_ENTRIES; ++code) {
            char row[64];
            format_header_row(row, sizeof row, code);
            printf("    %s,\n", row);
        }
        return 0;
    }
    if (emit_doc) {
        for (unsigned code = 0; code < TWX_ENTRIES; ++code) {
            char row[64];
            format_doc_row(row, sizeof row, code);
            puts(row);
        }
        return 0;
    }

    usage();
    return 2;
}
