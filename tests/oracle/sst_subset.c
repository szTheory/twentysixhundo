/*
 * Test-only subset tool for SingleStepTests-format files.
 *
 *   sst_subset select INPUT OUTPUT LINES   pick 32 tests by the stratified rule
 *   sst_subset check  INPUT SUBSET LINES   prove SUBSET is those upstream lines
 *   sst_subset audit  SUBSET OPCODE_HEX    standalone shape check of a subset
 *   sst_subset selftest TMPDIR             synthetic, offline self-proof
 *
 * Selection depends only on the bytes of INPUT. Line terminators are
 * normalized to LF in written subsets and in comparisons.
 */
#include "sst_json.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SUBSET_SIZE 32u
#define RARITY_TARGET 24u
#define MAX_TESTS 20000u

/* Dimension bit layout (profile "bits"). */
#define BIT_CYCLES(c) (1ull << (c))           /* 1..16 */
#define BIT_D_SET (1ull << 20)
#define BIT_D_CLEAR (1ull << 21)
#define BIT_CHANGED(b) (1ull << (24 + (b)))   /* 0..7 */
#define BIT_PCHIGH (1ull << 32)
#define BIT_LOWFF (1ull << 33)
#define BIT_STACK(k) (1ull << (36 + (k)))     /* 0..6 */

typedef struct profile {
    unsigned line;
    uint64_t bits;
    uint64_t key;
} profile;

static char line_buffer[SST_MAX_LINE + 2u];
static profile profs[MAX_TESTS];
static unsigned char selected_flag[MAX_TESTS];
static unsigned order[MAX_TESTS];
static unsigned group_first[MAX_TESTS];
static unsigned group_size[MAX_TESTS];
static uint64_t group_key[MAX_TESTS];
static unsigned group_order[MAX_TESTS];
static unsigned unselected[MAX_TESTS];
static int quiet;

static void report(const char *fmt, ...)
{
    va_list args;
    if (quiet) {
        return;
    }
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
}

/* Returns 1 for a line, 0 for EOF, -1 for a line that does not fit. */
static int read_line(FILE *file, size_t *length)
{
    size_t n;
    if (fgets(line_buffer, (int)sizeof line_buffer, file) == NULL) {
        return 0;
    }
    n = strlen(line_buffer);
    if (n == sizeof line_buffer - 1u && line_buffer[n - 1u] != '\n') {
        return -1;
    }
    *length = n;
    return 1;
}

static size_t strip_lf(size_t length)
{
    if (length > 0 && line_buffer[length - 1u] == '\n') {
        length--;
    }
    return length;
}

static void compute_profile(const sst_test *test, profile *out)
{
    unsigned i;
    unsigned s = test->initial.s;
    unsigned changed = (unsigned)(test->initial.p ^ test->final_state.p);
    unsigned stack_class;
    unsigned lowff = 0;
    unsigned pchigh = (test->initial.pc >> 8) != (test->final_state.pc >> 8);
    unsigned dflag = (test->initial.p >> 3) & 1u;
    uint64_t bits = BIT_CYCLES(test->cycle_count);

    for (i = 1; i < test->cycle_count; i++) {
        if ((test->cycles[i].address & 0xffu) == 0xffu) {
            lowff = 1;
        }
    }
    switch (s) {
    case 0x00: stack_class = 0; break;
    case 0x01: stack_class = 1; break;
    case 0x02: stack_class = 2; break;
    case 0xfd: stack_class = 3; break;
    case 0xfe: stack_class = 4; break;
    case 0xff: stack_class = 5; break;
    default: stack_class = 6; break;
    }
    bits |= dflag ? BIT_D_SET : BIT_D_CLEAR;
    for (i = 0; i < 8u; i++) {
        if ((changed >> i) & 1u) {
            bits |= BIT_CHANGED(i);
        }
    }
    if (pchigh) {
        bits |= BIT_PCHIGH;
    }
    if (lowff) {
        bits |= BIT_LOWFF;
    }
    bits |= BIT_STACK(stack_class);
    out->bits = bits;
    out->key = (uint64_t)test->cycle_count | ((uint64_t)dflag << 5) | ((uint64_t)changed << 6)
        | ((uint64_t)pchigh << 14) | ((uint64_t)lowff << 15) | ((uint64_t)stack_class << 16);
}

static int load_tests(const char *path, size_t *count)
{
    FILE *file = fopen(path, "rb");
    size_t length = 0;
    unsigned lineno = 0;
    int rc;
    *count = 0;
    if (file == NULL) {
        report("SST_SUBSET_ERROR: SST_SUBSET_OPEN %s\n", path);
        return 1;
    }
    while ((rc = read_line(file, &length)) > 0) {
        sst_test test;
        sst_parse_status status;
        lineno++;
        if (line_buffer[0] != '{') {
            continue;
        }
        if (*count >= MAX_TESTS) {
            report("SST_SUBSET_ERROR: SST_SUBSET_TOO_MANY\n");
            fclose(file);
            return 1;
        }
        status = sst_parse_test_line(line_buffer, length, &test);
        if (status != SST_PARSE_OK) {
            report("SST_SUBSET_ERROR: SST_SUBSET_PARSE line=%u %s\n", lineno, sst_parse_status_name(status));
            fclose(file);
            return 1;
        }
        compute_profile(&test, &profs[*count]);
        profs[*count].line = lineno;
        (*count)++;
    }
    fclose(file);
    if (rc < 0) {
        report("SST_SUBSET_ERROR: SST_SUBSET_LINE_TOO_LONG\n");
        return 1;
    }
    return 0;
}

static int compare_order(const void *a, const void *b)
{
    unsigned x = *(const unsigned *)a;
    unsigned y = *(const unsigned *)b;
    if (profs[x].key != profs[y].key) {
        return profs[x].key < profs[y].key ? -1 : 1;
    }
    return x < y ? -1 : (x > y ? 1 : 0);
}

static int compare_group(const void *a, const void *b)
{
    unsigned x = *(const unsigned *)a;
    unsigned y = *(const unsigned *)b;
    if (group_size[x] != group_size[y]) {
        return group_size[x] < group_size[y] ? -1 : 1;
    }
    if (group_key[x] != group_key[y]) {
        return group_key[x] < group_key[y] ? -1 : 1;
    }
    return x < y ? -1 : (x > y ? 1 : 0);
}

/* Fills picked[] with ascending physical line numbers. Returns 0 or 1. */
static int select_lines(size_t count, unsigned picked[SUBSET_SIZE])
{
    size_t i;
    unsigned nsel = 0;
    unsigned bit;
    uint64_t file_bits = 0;
    uint64_t covered = 0;
    size_t groups = 0;
    unsigned filled;

    if (count < SUBSET_SIZE) {
        report("SST_SUBSET_ERROR: SST_SUBSET_TOO_FEW\n");
        return 1;
    }
    memset(selected_flag, 0, count);
    for (i = 0; i < count; i++) {
        file_bits |= profs[i].bits;
    }

    /* Pass 0: coverage of every dimension value present anywhere. */
    for (bit = 0; bit < 64u; bit++) {
        uint64_t mask = 1ull << bit;
        if ((file_bits & mask) == 0 || (covered & mask) != 0) {
            continue;
        }
        for (i = 0; i < count; i++) {
            if (profs[i].bits & mask) {
                break;
            }
        }
        selected_flag[i] = 1;
        covered |= profs[i].bits;
        if (++nsel > SUBSET_SIZE) {
            report("SST_SUBSET_ERROR: SST_SUBSET_COVERAGE\n");
            return 1;
        }
    }

    /* Pass 1: rarity of the full profile tuple. */
    for (i = 0; i < count; i++) {
        order[i] = (unsigned)i;
    }
    qsort(order, count, sizeof order[0], compare_order);
    for (i = 0; i < count; i++) {
        if (i == 0 || profs[order[i]].key != profs[order[i - 1u]].key) {
            group_first[groups] = order[i];
            group_size[groups] = 0;
            group_key[groups] = profs[order[i]].key;
            groups++;
        }
        group_size[groups - 1u]++;
    }
    for (i = 0; i < groups; i++) {
        group_order[i] = (unsigned)i;
    }
    qsort(group_order, groups, sizeof group_order[0], compare_group);
    for (i = 0; i < groups && nsel < RARITY_TARGET; i++) {
        unsigned first = group_first[group_order[i]];
        if (!selected_flag[first]) {
            selected_flag[first] = 1;
            nsel++;
        }
    }

    /* Pass 2: fixed-stride fill over the remaining tests. */
    if (nsel < SUBSET_SIZE) {
        size_t m = 0;
        unsigned remaining = SUBSET_SIZE - nsel;
        size_t stride;
        unsigned k;
        for (i = 0; i < count; i++) {
            if (!selected_flag[i]) {
                unselected[m++] = (unsigned)i;
            }
        }
        stride = m / remaining;
        for (k = 0; k < remaining; k++) {
            selected_flag[unselected[k * stride]] = 1;
        }
    }

    filled = 0;
    for (i = 0; i < count && filled < SUBSET_SIZE; i++) {
        if (selected_flag[i]) {
            picked[filled++] = profs[i].line;
        }
    }
    return filled == SUBSET_SIZE ? 0 : 1;
}

static int cmd_select(const char *input, const char *output, const char *lines_path)
{
    size_t count = 0;
    unsigned picked[SUBSET_SIZE];
    FILE *in;
    FILE *out;
    FILE *lines;
    unsigned lineno = 0;
    unsigned next = 0;
    size_t length = 0;

    if (load_tests(input, &count) != 0 || select_lines(count, picked) != 0) {
        return 1;
    }
    in = fopen(input, "rb");
    out = fopen(output, "wb");
    lines = fopen(lines_path, "wb");
    if (in == NULL || out == NULL || lines == NULL) {
        report("SST_SUBSET_ERROR: SST_SUBSET_OPEN\n");
        if (in) fclose(in);
        if (out) fclose(out);
        if (lines) fclose(lines);
        return 1;
    }
    while (next < SUBSET_SIZE && read_line(in, &length) > 0) {
        lineno++;
        if (lineno == picked[next]) {
            length = strip_lf(length);
            fwrite(line_buffer, 1, length, out);
            fputc('\n', out);
            fprintf(lines, "%u\n", lineno);
            next++;
        }
    }
    fclose(in);
    if (fclose(out) != 0 || fclose(lines) != 0 || next != SUBSET_SIZE) {
        return 1;
    }
    return 0;
}

static char stored_input[SUBSET_SIZE][SST_MAX_LINE + 2u];
static char stored_subset[SUBSET_SIZE][SST_MAX_LINE + 2u];

static int read_line_list(const char *path, unsigned nums[SUBSET_SIZE])
{
    FILE *file = fopen(path, "rb");
    size_t length = 0;
    unsigned n = 0;
    int rc;
    if (file == NULL) {
        report("SST_SUBSET_ERROR: SST_SUBSET_OPEN %s\n", path);
        return 1;
    }
    while ((rc = read_line(file, &length)) > 0) {
        char *end = NULL;
        unsigned long v;
        if (n >= SUBSET_SIZE || line_buffer[0] < '0' || line_buffer[0] > '9') {
            fclose(file);
            report("SST_SUBSET_ERROR: SST_SUBSET_LINES list shape\n");
            return 1;
        }
        v = strtoul(line_buffer, &end, 10);
        if (end == NULL || *end != '\n' || v == 0 || v > 0x7fffffffu || (n > 0 && v <= nums[n - 1u])) {
            fclose(file);
            report("SST_SUBSET_ERROR: SST_SUBSET_LINES list value\n");
            return 1;
        }
        nums[n++] = (unsigned)v;
    }
    fclose(file);
    if (rc < 0 || n != SUBSET_SIZE) {
        report("SST_SUBSET_ERROR: SST_SUBSET_LINES list count\n");
        return 1;
    }
    return 0;
}

static int cmd_check(const char *input, const char *subset, const char *lines_path)
{
    unsigned nums[SUBSET_SIZE];
    unsigned again[SUBSET_SIZE];
    FILE *file;
    size_t length = 0;
    size_t count = 0;
    unsigned lineno = 0;
    unsigned next = 0;
    unsigned n = 0;
    unsigned i;
    int rc;

    if (read_line_list(lines_path, nums) != 0) {
        return 1;
    }
    file = fopen(input, "rb");
    if (file == NULL) {
        report("SST_SUBSET_ERROR: SST_SUBSET_OPEN %s\n", input);
        return 1;
    }
    while (next < SUBSET_SIZE && (rc = read_line(file, &length)) > 0) {
        lineno++;
        if (lineno == nums[next]) {
            length = strip_lf(length);
            memcpy(stored_input[next], line_buffer, length);
            stored_input[next][length] = '\0';
            next++;
        }
    }
    fclose(file);
    if (next != SUBSET_SIZE) {
        report("SST_SUBSET_ERROR: SST_SUBSET_LINES input shorter than list\n");
        return 1;
    }
    file = fopen(subset, "rb");
    if (file == NULL) {
        report("SST_SUBSET_ERROR: SST_SUBSET_OPEN %s\n", subset);
        return 1;
    }
    while ((rc = read_line(file, &length)) > 0) {
        if (n >= SUBSET_SIZE) {
            n++;
            break;
        }
        length = strip_lf(length);
        memcpy(stored_subset[n], line_buffer, length);
        stored_subset[n][length] = '\0';
        n++;
    }
    fclose(file);
    if (rc < 0 || n != SUBSET_SIZE) {
        report("SST_SUBSET_ERROR: SST_SUBSET_LINES subset line count\n");
        return 1;
    }
    for (i = 0; i < SUBSET_SIZE; i++) {
        if (strcmp(stored_input[i], stored_subset[i]) != 0) {
            report("SST_SUBSET_ERROR: SST_SUBSET_LINES difference at subset line %u\n", i + 1u);
            return 1;
        }
    }
    if (load_tests(input, &count) != 0 || select_lines(count, again) != 0
        || memcmp(nums, again, sizeof nums) != 0) {
        report("SST_SUBSET_ERROR: SST_SUBSET_NOT_REPRODUCIBLE\n");
        return 1;
    }
    return 0;
}

static int hex_digit_lower(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

static int cmd_audit(const char *subset, const char *opcode_hex)
{
    FILE *file;
    size_t length = 0;
    unsigned n = 0;
    int rc;
    int hi;
    int lo;

    if (strlen(opcode_hex) != 2u || (hi = hex_digit_lower(opcode_hex[0])) < 0
        || (lo = hex_digit_lower(opcode_hex[1])) < 0) {
        report("SST_SUBSET_ERROR: SST_SUBSET_AUDIT opcode argument\n");
        return 1;
    }
    file = fopen(subset, "rb");
    if (file == NULL) {
        report("SST_SUBSET_ERROR: SST_SUBSET_OPEN %s\n", subset);
        return 1;
    }
    while ((rc = read_line(file, &length)) > 0) {
        sst_test test;
        sst_parse_status status = sst_parse_test_line(line_buffer, length, &test);
        n++;
        if (status != SST_PARSE_OK || test.name_bytes[0] != (uint8_t)(hi * 16 + lo)) {
            fclose(file);
            report("SST_SUBSET_ERROR: SST_SUBSET_AUDIT line %u\n", n);
            return 1;
        }
    }
    fclose(file);
    if (rc < 0 || n != SUBSET_SIZE) {
        report("SST_SUBSET_ERROR: SST_SUBSET_AUDIT line count %u\n", n);
        return 1;
    }
    return 0;
}

/* ---- selftest ---------------------------------------------------------- */

#define SYN_MAX 200u

typedef struct gen_info {
    unsigned cycles;
    unsigned s;
    unsigned p;
    unsigned fp;
    unsigned pc;
    unsigned fpc;
    unsigned addr[7];
} gen_info;

static gen_info gens[SYN_MAX];
static unsigned lcg_state;

static unsigned lcg_next(void)
{
    lcg_state = lcg_state * 1664525u + 1013904223u;
    return lcg_state >> 8;
}

static int write_synthetic(const char *path, unsigned tests)
{
    static const unsigned specials[6] = {0x00u, 0x01u, 0x02u, 0xfdu, 0xfeu, 0xffu};
    FILE *file = fopen(path, "wb");
    unsigned t;
    if (file == NULL) {
        return 1;
    }
    lcg_state = 0x2600u;
    fputs("[\n", file);
    for (t = 0; t < tests; t++) {
        gen_info *g = &gens[t];
        unsigned c;
        g->cycles = 2u + lcg_next() % 6u;
        g->pc = lcg_next() & 0xffffu;
        if (lcg_next() % 4u == 0) {
            g->pc = (g->pc & 0xff00u) | 0xfdu;
        }
        g->s = (lcg_next() % 2u) ? specials[lcg_next() % 6u] : (lcg_next() & 0xffu);
        g->p = lcg_next() & 0xffu;
        g->fp = (lcg_next() % 3u == 0) ? (g->p ^ (lcg_next() & 0xffu)) : g->p;
        g->fpc = (lcg_next() % 3u == 0) ? ((g->pc + 2u + (lcg_next() & 0x7fu)) & 0xffffu) : ((g->pc + 1u) & 0xffffu);
        for (c = 0; c < g->cycles; c++) {
            g->addr[c] = (g->pc + c) & 0xffffu;
        }
        if (g->cycles > 2u && lcg_next() % 5u == 0) {
            g->addr[2] = ((lcg_next() & 0xffu) << 8) | 0xffu;
        }
        fprintf(file, "{\"name\": \"ea %02x %02x\", \"initial\": {\"pc\": %u, \"s\": %u, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": %u, \"ram\": [[%u, 234]]}, "
                      "\"final\": {\"pc\": %u, \"s\": %u, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": %u, \"ram\": [[%u, 234]]}, \"cycles\": [",
                t & 0xffu, g->p, g->pc, g->s, g->p, g->pc, g->fpc, g->s, g->fp, g->pc);
        for (c = 0; c < g->cycles; c++) {
            fprintf(file, "%s[%u, 234, \"%s\"]", c ? ", " : "", g->addr[c], c == 1u ? "write" : "read");
        }
        fprintf(file, "]}%s\n", t + 1u < tests ? "," : "");
    }
    fputs("]\n", file);
    return fclose(file) != 0;
}

static size_t read_whole(const char *path, char *buffer, size_t cap)
{
    FILE *file = fopen(path, "rb");
    size_t n;
    if (file == NULL) {
        return 0;
    }
    n = fread(buffer, 1, cap - 1u, file);
    fclose(file);
    buffer[n] = '\0';
    return n;
}

static int write_whole(const char *path, const char *buffer, size_t length)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return 1;
    }
    fwrite(buffer, 1, length, file);
    return fclose(file) != 0;
}

/* Independent token encoding, deliberately unrelated to the selector's bit layout. */
static void tokens_for(const gen_info *g, unsigned char *tok)
{
    unsigned b;
    unsigned c;
    static const unsigned specials[6] = {0x00u, 0x01u, 0x02u, 0xfdu, 0xfeu, 0xffu};
    int special = 0;
    tok[1000u + g->cycles] = 1;
    tok[2000u + ((g->p >> 3) & 1u)] = 1;
    for (b = 0; b < 8u; b++) {
        if (((g->p ^ g->fp) >> b) & 1u) {
            tok[3000u + b] = 1;
        }
    }
    if ((g->pc >> 8) != (g->fpc >> 8)) {
        tok[4000u] = 1;
    }
    for (c = 1; c < g->cycles; c++) {
        if ((g->addr[c] % 256u) == 255u) {
            tok[5000u] = 1;
        }
    }
    for (c = 0; c < 6u; c++) {
        if (g->s == specials[c]) {
            tok[6000u + g->s] = 1;
            special = 1;
        }
    }
    if (!special) {
        tok[6999u] = 1;
    }
}

static int cmd_selftest(const char *dir)
{
    static char text_a[1 << 20];
    static char text_b[1 << 20];
    static unsigned char file_tok[7000];
    static unsigned char sel_tok[7000];
    char input[512], small[512], sub1[512], sub2[512], ln1[512], ln2[512], bad[512], cut[512];
    unsigned nums[SUBSET_SIZE];
    size_t len_a;
    size_t len_b;
    size_t i;
    unsigned covered = 0;
    char *colon;
    char *last_nl;
    int failed = 0;

#define PATH(var, name) \
    do { if (snprintf(var, sizeof var, "%s/%s", dir, name) >= (int)sizeof var) return 1; } while (0)
    PATH(input, "synthetic.jsonl");
    PATH(small, "small.jsonl");
    PATH(sub1, "subset1.jsonl");
    PATH(sub2, "subset2.jsonl");
    PATH(ln1, "lines1.txt");
    PATH(ln2, "lines2.txt");
    PATH(bad, "subset_bad.jsonl");
    PATH(cut, "subset_cut.jsonl");
#undef PATH

    if (write_synthetic(input, SYN_MAX) != 0) {
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_WRITE\n");
        return 1;
    }
    if (cmd_select(input, sub1, ln1) != 0 || cmd_select(input, sub2, ln2) != 0) {
        return 1;
    }

    /* Exactly 32, ascending, reproducible byte for byte. */
    len_a = read_whole(sub1, text_a, sizeof text_a);
    len_b = read_whole(sub2, text_b, sizeof text_b);
    if (len_a == 0 || len_a != len_b || memcmp(text_a, text_b, len_a) != 0) {
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_REPRODUCE\n");
        return 1;
    }
    len_a = read_whole(ln1, text_a, sizeof text_a);
    len_b = read_whole(ln2, text_b, sizeof text_b);
    if (len_a != len_b || memcmp(text_a, text_b, len_a) != 0 || read_line_list(ln1, nums) != 0) {
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_LINES\n");
        return 1;
    }

    /* Independent coverage recomputation from generator parameters. */
    for (i = 0; i < SYN_MAX; i++) {
        tokens_for(&gens[i], file_tok);
    }
    for (i = 0; i < SUBSET_SIZE; i++) {
        if (nums[i] < 2u || nums[i] - 2u >= SYN_MAX) {
            return 1;
        }
        tokens_for(&gens[nums[i] - 2u], sel_tok);
    }
    for (i = 0; i < sizeof file_tok; i++) {
        if (file_tok[i]) {
            covered++;
            if (!sel_tok[i]) {
                fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_COVERAGE token=%zu\n", i);
                failed = 1;
            }
        }
    }
    if (failed) {
        return 1;
    }

    /* check passes on the unaltered subset, fails after one changed byte. */
    quiet = 1;
    if (cmd_check(input, sub1, ln1) != 0) {
        quiet = 0;
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_CHECK_PASS\n");
        return 1;
    }
    len_a = read_whole(sub1, text_a, sizeof text_a);
    colon = strchr(text_a + 40, ':');
    if (colon == NULL) {
        quiet = 0;
        return 1;
    }
    *colon = ';';
    if (write_whole(bad, text_a, len_a) != 0 || cmd_check(input, bad, ln1) == 0) {
        quiet = 0;
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_CHECK_ALTERED\n");
        return 1;
    }

    /* audit: right opcode passes; wrong opcode and 31 lines fail. */
    if (cmd_audit(sub1, "ea") != 0 || cmd_audit(sub1, "a9") == 0) {
        quiet = 0;
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_AUDIT\n");
        return 1;
    }
    len_a = read_whole(sub1, text_a, sizeof text_a);
    text_a[len_a - 1u] = '\0';
    last_nl = strrchr(text_a, '\n');
    if (last_nl == NULL || write_whole(cut, text_a, (size_t)(last_nl - text_a) + 1u) != 0 || cmd_audit(cut, "ea") == 0) {
        quiet = 0;
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_AUDIT_31\n");
        return 1;
    }

    /* Fewer than 32 tests is refused. */
    if (write_synthetic(small, 31u) != 0 || cmd_select(small, sub2, ln2) == 0) {
        quiet = 0;
        fprintf(stderr, "SST_SUBSET_ERROR: SST_SUBSET_SELFTEST_TOO_FEW\n");
        return 1;
    }
    quiet = 0;
    printf("SST_SUBSET_SELFTEST dimension_values_covered=%u selected=%u\n", covered, SUBSET_SIZE);
    puts("SST_SUBSET_SELFTEST_PASS");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 5 && strcmp(argv[1], "select") == 0) {
        return cmd_select(argv[2], argv[3], argv[4]);
    }
    if (argc == 5 && strcmp(argv[1], "check") == 0) {
        return cmd_check(argv[2], argv[3], argv[4]);
    }
    if (argc == 4 && strcmp(argv[1], "audit") == 0) {
        return cmd_audit(argv[2], argv[3]);
    }
    if (argc == 3 && strcmp(argv[1], "selftest") == 0) {
        return cmd_selftest(argv[2]);
    }
    fprintf(stderr, "usage: sst_subset select INPUT OUTPUT LINES | check INPUT SUBSET LINES | audit SUBSET OPCODE_HEX | selftest TMPDIR\n");
    return 2;
}
