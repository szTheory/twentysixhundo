#include "diagnostic_recipe_internal.h"

#include <stdio.h>
#include <string.h>

/* Structural checks of the built F-series probe images. Every expectation is a
 * literal in the row table below, written independently of the recipe's own
 * board table. One row describes one built image. */

#define BANK_SIZE 4096u
#define PROGRAM_LIMIT 0xef0u

typedef struct fseries_row {
    const char *name;
    twx_fseries_board board;
    twx_fseries_probe probe;
    size_t size;
    size_t banks;
    uint8_t signatures[8];
    const uint8_t *program_prefix;
    size_t prefix_length;
    size_t exact_program_length; /* nonzero: every later program byte is 0xEA */
    uint8_t vector_last[2];
    uint8_t vector_other[2];
    int decode; /* nonzero: decode the program and check the counts below */
    size_t counts[11]; /* in the order of decode_ops */
} fseries_row;

/* The eleven opcodes the main guest uses, with instruction lengths. */
typedef struct decode_op {
    uint8_t opcode;
    size_t length;
    const char *name;
} decode_op;

static const decode_op decode_ops[11] = {
    {0x2cu, 3u, "BIT abs"}, {0x8du, 3u, "STA abs"}, {0x85u, 2u, "STA zp"},
    {0x9du, 3u, "STA abs,X"}, {0xadu, 3u, "LDA abs"}, {0xa9u, 2u, "LDA imm"},
    {0xa2u, 2u, "LDX imm"}, {0xddu, 3u, "CMP abs,X"}, {0xeeu, 3u, "INC abs"},
    {0xfeu, 3u, "INC abs,X"}, {0x4cu, 3u, "JMP abs"}
};

static const uint8_t reset_any_program[] = {
    0xadu, 0x00u, 0xffu, 0x85u, 0x80u, 0xa9u, 0xa5u,
    0x85u, 0xfeu, 0x4cu, 0x09u, 0xf0u
};

static const uint8_t main_prefix[] = {0xadu, 0x00u, 0xffu, 0x85u, 0x80u};

static const uint8_t trap_bytes[] = {
    0xa9u, 0xeeu, 0x85u, 0xfeu, 0x4cu, 0xf4u, 0xfeu
};

static const fseries_row rows[] = {
    {"f8-reset-any", TWX_FSERIES_BOARD_F8, TWX_FSERIES_PROBE_RESET_ANY,
     8192u, 2u, {0x80u, 0x81u}, reset_any_program,
     sizeof(reset_any_program), sizeof(reset_any_program),
     {0x00u, 0xf0u}, {0x00u, 0xf0u}, 0, {0}},
    {"f8", TWX_FSERIES_BOARD_F8, TWX_FSERIES_PROBE_MAIN,
     8192u, 2u, {0x80u, 0x81u}, main_prefix, sizeof(main_prefix), 285u,
     {0x00u, 0xf0u}, {0xf0u, 0xfeu}, 1,
     /* BIT, STA abs, STA zp, STA abs,X, LDA abs, LDA imm, LDX imm,
      * CMP abs,X, INC abs, INC abs,X, JMP: counted by hand from the
      * section rules (108 instructions, 285 bytes). */
     {15u, 9u, 35u, 2u, 32u, 3u, 1u, 4u, 4u, 2u, 1u}},
    {"f6-reset-any", TWX_FSERIES_BOARD_F6, TWX_FSERIES_PROBE_RESET_ANY,
     16384u, 4u, {0x60u, 0x61u, 0x62u, 0x63u}, reset_any_program,
     sizeof(reset_any_program), sizeof(reset_any_program),
     {0x00u, 0xf0u}, {0x00u, 0xf0u}, 0, {0}},
    {"f6", TWX_FSERIES_BOARD_F6, TWX_FSERIES_PROBE_MAIN,
     16384u, 4u, {0x60u, 0x61u, 0x62u, 0x63u}, main_prefix, sizeof(main_prefix), 459u,
     {0x00u, 0xf0u}, {0xf0u, 0xfeu}, 1,
     /* counted by hand from the section rules for 4 banks */
     {21u, 13u, 57u, 4u, 52u, 5u, 1u, 8u, 8u, 4u, 1u}},
    {"f4-reset-any", TWX_FSERIES_BOARD_F4, TWX_FSERIES_PROBE_RESET_ANY,
     32768u, 8u, {0x40u, 0x41u, 0x42u, 0x43u, 0x44u, 0x45u, 0x46u, 0x47u}, reset_any_program,
     sizeof(reset_any_program), sizeof(reset_any_program),
     {0x00u, 0xf0u}, {0x00u, 0xf0u}, 0, {0}},
    {"f4", TWX_FSERIES_BOARD_F4, TWX_FSERIES_PROBE_MAIN,
     32768u, 8u, {0x40u, 0x41u, 0x42u, 0x43u, 0x44u, 0x45u, 0x46u, 0x47u}, main_prefix, sizeof(main_prefix), 807u,
     {0x00u, 0xf0u}, {0xf0u, 0xfeu}, 1,
     /* counted by hand from the section rules for 8 banks */
     {33u, 21u, 101u, 8u, 92u, 9u, 1u, 16u, 16u, 8u, 1u}}
};

static int fail(char *reason, size_t capacity, const char *name,
                const char *message, size_t detail)
{
    (void)snprintf(reason, capacity, "%s: %s (%zu)", name, message, detail);
    return 0;
}

static int check_decode(const fseries_row *row, const uint8_t *image,
                        char *reason, size_t capacity)
{
    size_t counts[11] = {0};
    size_t position = 0u;
    size_t last_load = 0u;
    size_t index;

    for (;;) {
        size_t kind;

        for (kind = 0u; kind < 11u; kind++) {
            if (image[position] == decode_ops[kind].opcode) {
                break;
            }
        }
        if (kind == 11u || position + decode_ops[kind].length > PROGRAM_LIMIT) {
            return fail(reason, capacity, row->name,
                        "unknown opcode or program overrun", position);
        }
        counts[kind]++;
        if (decode_ops[kind].opcode == 0xadu) {
            last_load = position;
        }
        if (decode_ops[kind].opcode == 0x4cu) {
            /* The only jump is the sampler's self loop: it targets the load
             * directly before the final store. */
            const size_t target = (size_t)image[position + 1u] +
                                  ((size_t)image[position + 2u] << 8) -
                                  0xf000u;
            if (target != last_load) {
                return fail(reason, capacity, row->name,
                            "jump does not target the sampler load", target);
            }
            position += decode_ops[kind].length;
            break;
        }
        position += decode_ops[kind].length;
    }
    if (position != row->exact_program_length) {
        return fail(reason, capacity, row->name, "wrong program length",
                    position);
    }
    for (index = 0u; index < 11u; index++) {
        if (counts[index] != row->counts[index]) {
            return fail(reason, capacity, row->name, decode_ops[index].name,
                        counts[index]);
        }
    }
    /* Sampler pattern: LDA $FF00, STA $FD, JMP to that load, exactly once. */
    {
        size_t matches = 0u;
        size_t scan;

        for (scan = 0u; scan + 8u <= PROGRAM_LIMIT; scan++) {
            if (image[scan] == 0xadu && image[scan + 1u] == 0x00u &&
                image[scan + 2u] == 0xffu && image[scan + 3u] == 0x85u &&
                image[scan + 4u] == 0xfdu && image[scan + 5u] == 0x4cu &&
                image[scan + 6u] == (uint8_t)((0xf000u + scan) & 0xffu) &&
                image[scan + 7u] == (uint8_t)((0xf000u + scan) >> 8)) {
                matches++;
            }
        }
        if (matches != 1u) {
            return fail(reason, capacity, row->name,
                        "sampler loop count", matches);
        }
    }
    return 1;
}

static int check_row(const fseries_row *row, char *reason, size_t capacity)
{
    static uint8_t image[TWX_FIXTURE_MAX_IMAGE];
    static uint8_t guarded[TWX_FIXTURE_MAX_IMAGE];
    uint8_t canary[TWX_FIXTURE_MAX_IMAGE];
    size_t size;
    size_t bank;
    size_t offset;

    /* A destination one byte short is refused and left untouched. */
    (void)memset(canary, 0xccu, sizeof(canary));
    (void)memcpy(guarded, canary, sizeof(guarded));
    if (twx_fixture_build_fseries(guarded, row->size - 1u, row->board,
                                  row->probe) != 0u) {
        return fail(reason, capacity, row->name, "short capacity accepted",
                    row->size - 1u);
    }
    if (memcmp(guarded, canary, sizeof(guarded)) != 0) {
        return fail(reason, capacity, row->name,
                    "short capacity wrote bytes", 0u);
    }
    if (twx_fixture_build_fseries(NULL, row->size, row->board, row->probe) !=
        0u) {
        return fail(reason, capacity, row->name, "null destination accepted",
                    0u);
    }

    size = twx_fixture_build_fseries(image, sizeof(image), row->board,
                                     row->probe);
    if (size != row->size) {
        return fail(reason, capacity, row->name, "wrong image size", size);
    }

    for (bank = 0u; bank < row->banks; bank++) {
        const uint8_t *base = image + bank * BANK_SIZE;
        size_t index;

        if (base[0xf00u] != row->signatures[bank]) {
            return fail(reason, capacity, row->name, "wrong signature", bank);
        }
        for (offset = 0u; offset < PROGRAM_LIMIT; offset++) {
            if (base[offset] != image[offset]) {
                return fail(reason, capacity, row->name,
                            "common area differs", bank * BANK_SIZE + offset);
            }
        }
        for (index = 0u; index < sizeof(trap_bytes); index++) {
            if (base[PROGRAM_LIMIT + index] != trap_bytes[index]) {
                return fail(reason, capacity, row->name, "trap differs",
                            bank);
            }
        }
        for (offset = 0xef7u; offset < 0xf00u; offset++) {
            if (base[offset] != 0xeau) {
                return fail(reason, capacity, row->name,
                            "filler before signature", offset);
            }
        }
        for (offset = 0xf01u; offset < 0xff4u; offset++) {
            if (base[offset] != 0xeau) {
                return fail(reason, capacity, row->name,
                            "filler after signature", offset);
            }
        }
        for (offset = 0xff4u; offset <= 0xffbu; offset++) {
            if (base[offset] != (uint8_t)(0xb0u + bank)) {
                return fail(reason, capacity, row->name, "tag byte differs",
                            bank * BANK_SIZE + offset);
            }
        }
        {
            const uint8_t *vector = bank + 1u == row->banks
                ? row->vector_last : row->vector_other;
            if (base[0xffcu] != vector[0] || base[0xffdu] != vector[1] ||
                base[0xffeu] != vector[0] || base[0xfffu] != vector[1]) {
                return fail(reason, capacity, row->name, "vector differs",
                            bank);
            }
        }
    }

    if (memcmp(image, row->program_prefix, row->prefix_length) != 0) {
        return fail(reason, capacity, row->name, "program prefix differs",
                    0u);
    }
    if (row->exact_program_length != 0u) {
        for (offset = row->exact_program_length; offset < PROGRAM_LIMIT;
             offset++) {
            if (image[offset] != 0xeau) {
                return fail(reason, capacity, row->name,
                            "byte after program is not filler", offset);
            }
        }
    }
    if (row->decode && !check_decode(row, image, reason, capacity)) {
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    char reason[256];
    fseries_row wrong;
    size_t index;
    int wrong_mode = 0;

    if (argc == 2 && strcmp(argv[1], "--wrong-expectation") == 0) {
        wrong_mode = 1;
    } else if (argc != 1) {
        (void)fprintf(stderr,
                      "usage: fseries_fixture_layout [--wrong-expectation]\n");
        return 2;
    }

    if (wrong_mode) {
        wrong = rows[0];
        wrong.signatures[1] = 0x80u;
        if (check_row(&wrong, reason, sizeof(reason))) {
            (void)printf("# wrong-expectation control unexpectedly passed\n");
            return 1;
        }
        (void)printf("# ORACLE_MISMATCH: fseries layout: %s\n", reason);
        return 3;
    }

    for (index = 0u; index < sizeof(rows) / sizeof(rows[0]); index++) {
        if (!check_row(&rows[index], reason, sizeof(reason))) {
            (void)fprintf(stderr, "fseries layout: %s\n", reason);
            return 1;
        }
    }
    (void)printf("fseries layout: %zu images ok\n",
                 sizeof(rows) / sizeof(rows[0]));
    return 0;
}
