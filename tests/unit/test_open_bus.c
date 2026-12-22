#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#define ROM_SIZE 4096u
#define ROM_2K_SIZE 2048u

/* Project-authored model lane for the v0.11 open-bus read model. Every
 * expected value below is derived from the documented decode rule and the
 * literal guest instruction schedule, never from a captured run:
 *   - one shared bus latch, updated only at twx_bus_read/twx_bus_write and
 *     seeded 0xFF by start_session and a legacy restore;
 *   - TIA reads decode A0-A3 and return (driven & mask) | (latch & ~mask);
 *   - RIOT reads decode A0-A2 with no fallback.
 * This unit lane is the per-address authority for the exact values and for the
 * write-latch and RMW order. The eight 4 KiB openbus guests in
 * tests/fixtures/diagnostic_recipe.c are the sweep-class observations. The two
 * levels are complementary and neither replaces the other.
 * Local test use follows project authorship; redistribution is reserved. The
 * exact recipe-source SHA-256 is printed in the TAP header. */

typedef enum open_bus_mode {
    OPEN_BUS_POSITIVE,
    OPEN_BUS_WRONG_EXPECTATION,
    OPEN_BUS_CONSTANT_FALLBACK,
    OPEN_BUS_WRONG_SEED,
    OPEN_BUS_WRONG_LEGACY_SEED,
    OPEN_BUS_WRONG_SPLIT,
    OPEN_BUS_LAST_OPERAND
} open_bus_mode;

static void image_begin(uint8_t image[ROM_SIZE], uint16_t entry)
{
    memset(image, 0xeau, ROM_SIZE);
    image[0xffcu] = (uint8_t)(entry & 0xffu);
    image[0xffdu] = (uint8_t)(entry >> 8);
}

static bool machine_begin_board(twx_machine **machine,
                                twx_cartridge_id board,
                                const uint8_t *image,
                                size_t size)
{
    return twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) == TWX_OK &&
           *machine != NULL &&
           twx_machine_load_cartridge(*machine, board, image, size) == TWX_OK;
}

static bool machine_begin(twx_machine **machine,
                          const uint8_t image[ROM_SIZE])
{
    return machine_begin_board(machine, TWX_CART_UNBANKED_4K, image, ROM_SIZE);
}

static bool advance_plain(twx_machine *machine, uint64_t clocks)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;

    return twx_machine_advance(machine, &input, clocks, &output, &result) ==
               TWX_OK &&
           result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED;
}

static bool read_ram(twx_machine *machine, size_t offset, uint8_t *value)
{
    return twx_machine_read_riot_ram(machine, offset, value, 1u) == TWX_OK;
}

/* Task 1: the seed, the write path and idempotent unmodeled reads. */
static bool test_latch_seed_write_idempotent(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    const uint8_t after_write =
        mode == OPEN_BUS_CONSTANT_FALLBACK ? 0xffu : 0x2eu;
    bool ok;

    image_begin(image, 0xf000u);
    ok = machine_begin(&machine, image) &&
         twx_bus_read(machine, 0x000eu) == 0xffu;
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    twx_bus_write(machine, 0x0180u, 0x2eu);
    ok = ok && twx_bus_read(machine, 0x000eu) == after_write;
    ok = ok && twx_bus_read(machine, 0x000eu) == after_write;

    /* A direct chip read never updates the latch; the next bus read still
     * returns the last value the bus drove. $30 decodes to CXM0P, which drives
     * D7/D6, so a latch-writing TIA read would leave 0xC0 | 0x37 = 0xF7 and
     * this assertion would catch it. */
    machine->tia_collisions = (uint16_t)((1u << 5u) | (1u << 1u));
    twx_bus_write(machine, 0x0180u, 0x77u);
    (void)twx_tia_read(machine, 0x30u);
    ok = ok && twx_bus_read(machine, 0x000eu) == 0x77u;

    twx_machine_destroy(machine);
    return ok;
}

/* Task 1: the reset seed alone, discriminated by a seed-zero control. */
static bool test_seed_is_ff(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    const uint8_t expected = mode == OPEN_BUS_WRONG_SEED ? 0x00u : 0xffu;
    bool ok;

    image_begin(image, 0xf000u);
    ok = machine_begin(&machine, image) &&
         twx_bus_read(machine, 0x000eu) == expected;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 2: dbhq zero-page vectors as machine lanes. Each operand fetch drives
 * the latch, so the read returns that operand with the register's driven bits
 * applied. */
static bool test_tia_dbhq_vectors(open_bus_mode mode)
{
    static const uint8_t code[] = {
        0xa5u, 0x2eu, 0x85u, 0x80u, /* LDA $2E; STA $80 */
        0xa5u, 0x3cu, 0x85u, 0x81u, /* LDA $3C; STA $81 */
        0xa5u, 0x70u, 0x85u, 0x82u, /* LDA $70; STA $82 */
        0xa5u, 0x1cu, 0x85u, 0x83u, /* LDA $1C; STA $83 */
        0x4cu, 0x14u, 0xf0u         /* JMP $F014 */
    };
    uint8_t image[ROM_SIZE];
    uint8_t observed[4] = {0u, 0u, 0u, 0u};
    twx_machine *machine = NULL;
    size_t i;
    bool ok;

    image_begin(image, 0xf000u);
    memcpy(image, code, sizeof(code));
    ok = machine_begin(&machine, image) && advance_plain(machine, 300u);
    for (i = 0u; ok && i < 4u; i++) {
        ok = read_ram(machine, i, &observed[i]);
    }
    /* $3C is INPT4 with fire released: D7 driven high, low seven bits are the
     * operand. The wrong-expectation control plants the write-value model. */
    ok = ok && observed[0] == 0x2eu &&
         observed[1] == (mode == OPEN_BUS_WRONG_EXPECTATION ? 0xdau : 0xbcu) &&
         observed[2] == 0x30u && observed[3] == 0x9cu;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 2: $00 and $30 are the same decoded CXM0P register. The driven D7/D6
 * bits agree; only the operand residue differs. */
static bool test_tia_cx_alias(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    uint8_t a;
    uint8_t b;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    ok = machine_begin(&machine, image);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    /* CXM0P D7 (P1-M0, bit 5) and D6 (P0-M0, bit 1) in the frozen model's
     * documented collision bit order. */
    machine->tia_collisions = (uint16_t)((1u << 5u) | (1u << 1u));
    twx_bus_write(machine, 0x0180u, 0x00u);
    a = twx_bus_read(machine, 0x0000u);
    twx_bus_write(machine, 0x0180u, 0x30u);
    b = twx_bus_read(machine, 0x0030u);
    ok = ok && (a & 0xc0u) == 0xc0u && (b & 0xc0u) == 0xc0u &&
         (a & 0x3fu) == 0x00u && (b & 0x3fu) == 0x30u;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 2: $0E/$1E/$4E are the no-register decode and return the full latch. */
static bool test_tia_no_register(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    ok = machine_begin(&machine, image);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    twx_bus_write(machine, 0x0180u, 0x5au);
    ok = ok && twx_bus_read(machine, 0x000eu) == 0x5au;
    twx_bus_write(machine, 0x0180u, 0x5au);
    ok = ok && twx_bus_read(machine, 0x001eu) == 0x5au;
    twx_bus_write(machine, 0x0180u, 0x5au);
    ok = ok && twx_bus_read(machine, 0x004eu) == 0x5au;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 2: the 13-bit address fold makes $200E/$400E/$800E agree and sends
 * $F00E/$F03C to the cartridge image. */
static bool test_tia_address_fold(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    uint8_t a;
    uint8_t b;
    uint8_t c;
    uint8_t d;
    uint8_t e;
    uint8_t f;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    image[0x00eu] = 0x11u;
    image[0x03cu] = 0x22u;
    ok = machine_begin(&machine, image);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    twx_bus_write(machine, 0x0180u, 0x5au);
    a = twx_bus_read(machine, 0x200eu);
    twx_bus_write(machine, 0x0180u, 0x5au);
    b = twx_bus_read(machine, 0x400eu);
    twx_bus_write(machine, 0x0180u, 0x5au);
    c = twx_bus_read(machine, 0x800eu);
    twx_bus_write(machine, 0x0180u, 0x5au);
    d = twx_bus_read(machine, 0x203cu);
    twx_bus_write(machine, 0x0180u, 0x5au);
    e = twx_bus_read(machine, 0x403cu);
    twx_bus_write(machine, 0x0180u, 0x5au);
    f = twx_bus_read(machine, 0x803cu);
    twx_bus_write(machine, 0x0180u, 0x5au);
    ok = ok && a == 0x5au && b == 0x5au && c == 0x5au;
    ok = ok && d == e && e == f && (d & 0x80u) != 0u;
    ok = ok && twx_bus_read(machine, 0xf00eu) == 0x11u;
    ok = ok && twx_bus_read(machine, 0xf03cu) == 0x22u;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 2: CXBLPF drives D7 only, so LDA $46 returns $46. A D6-driven model
 * would return $06; the lane rejects that planted value. */
static bool test_tia_cxblpf(open_bus_mode mode)
{
    static const uint8_t code[] = {
        0xa5u, 0x46u, 0x85u, 0x80u, /* LDA $46; STA $80 */
        0x4cu, 0x04u, 0xf0u         /* JMP $F004 */
    };
    uint8_t image[ROM_SIZE];
    uint8_t observed = 0u;
    twx_machine *machine = NULL;
    const uint8_t planted_d6_driven = 0x06u;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    memcpy(image, code, sizeof(code));
    ok = machine_begin(&machine, image) && advance_plain(machine, 300u) &&
         read_ram(machine, 0u, &observed);
    ok = ok && observed == 0x46u && observed != planted_d6_driven;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 2: the requirement's $004F -> $4F fact is a zero-page read. */
static bool test_tia_zero_page_4f(open_bus_mode mode)
{
    static const uint8_t code[] = {
        0xa5u, 0x4fu, 0x85u, 0x80u, /* LDA $4F; STA $80 */
        0x4cu, 0x04u, 0xf0u         /* JMP $F004 */
    };
    uint8_t image[ROM_SIZE];
    uint8_t observed = 0u;
    twx_machine *machine = NULL;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    memcpy(image, code, sizeof(code));
    ok = machine_begin(&machine, image) && advance_plain(machine, 300u) &&
         read_ram(machine, 0u, &observed) && observed == 0x4fu;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 3: RIOT reads decode A0-A2 exhaustively. A direct register write keeps
 * the bus latch out of the comparison, so a read that returned the latch
 * instead of the register would fail. */
static bool test_riot_decode(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    ok = machine_begin(&machine, image);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }

    /* TIM1T load $42 through the chip seam, so the latch stays untouched. */
    twx_riot_write(machine, 0x0294u, 0x42u);
    twx_bus_write(machine, 0x0180u, 0x99u);
    ok = ok && twx_bus_read(machine, 0x0284u) == 0x42u;
    ok = ok && twx_bus_read(machine, 0x0286u) == 0x42u;
    ok = ok && twx_bus_read(machine, 0x028cu) == 0x42u;
    ok = ok && twx_bus_read(machine, 0x028eu) == 0x42u;
    ok = ok && twx_bus_read(machine, 0x0294u) == 0x42u;

    twx_bus_write(machine, 0x0180u, 0x99u);
    ok = ok && twx_bus_read(machine, 0x0285u) == 0x00u;
    ok = ok && twx_bus_read(machine, 0x0287u) == 0x00u;
    ok = ok && twx_bus_read(machine, 0x028du) == 0x00u;
    ok = ok && twx_bus_read(machine, 0x028fu) == 0x00u;

    twx_riot_write(machine, 0x0280u, 0x5au);
    twx_riot_write(machine, 0x0281u, 0xffu);
    twx_bus_write(machine, 0x0180u, 0x99u);
    ok = ok && twx_bus_read(machine, 0x0288u) == 0x5au;
    twx_bus_write(machine, 0x0180u, 0x99u);
    ok = ok && twx_bus_read(machine, 0x0280u) == 0x5au;

    twx_machine_destroy(machine);
    return ok;
}

/* Task 3: formats 1-5 carry no latch, so a legacy decode seeds 0xFF. Each
 * record is the encoded format-5 wire with only its version and payload-size
 * header fields narrowed, so the shared apply_candidate seed is exercised for
 * every legacy extent. The wrong-legacy-seed control zeroes the applied latch
 * and must fail. */
static void put_u16_le(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)(value & 0xffu);
    out[1] = (uint8_t)(value >> 8);
}

static void put_u32_le(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value & 0xffu);
    out[1] = (uint8_t)((value >> 8) & 0xffu);
    out[2] = (uint8_t)((value >> 16) & 0xffu);
    out[3] = (uint8_t)((value >> 24) & 0xffu);
}

static bool test_legacy_restore_seed(open_bus_mode mode)
{
    static const struct legacy_extent {
        uint16_t version;
        size_t size;
        uint32_t payload;
    } extents[] = {
        {1u, TWX_SNAPSHOT_V1_SIZE, TWX_SNAPSHOT_V1_PAYLOAD_SIZE},
        {2u, TWX_SNAPSHOT_V2_SIZE, TWX_SNAPSHOT_V2_PAYLOAD_SIZE},
        {3u, TWX_SNAPSHOT_V3_SIZE, TWX_SNAPSHOT_V3_PAYLOAD_SIZE},
        {4u, TWX_SNAPSHOT_V4_SIZE, TWX_SNAPSHOT_V4_PAYLOAD_SIZE},
        {5u, TWX_SNAPSHOT_V5_SIZE, TWX_SNAPSHOT_V5_PAYLOAD_SIZE}
    };
    uint8_t image[ROM_SIZE];
    uint8_t wire[TWX_SNAPSHOT_SIZE];
    uint8_t record[TWX_SNAPSHOT_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    size_t i;
    bool ok;

    image_begin(image, 0xf000u);
    ok = machine_begin(&source, image) && machine_begin(&target, image);
    if (!ok) {
        twx_machine_destroy(source);
        twx_machine_destroy(target);
        return false;
    }
    ok = twx_snapshot_encode(source, wire);
    for (i = 0u; ok && i < sizeof(extents) / sizeof(extents[0]); i++) {
        memcpy(record, wire, sizeof(record));
        put_u16_le(record + 8u, extents[i].version);      /* version */
        put_u32_le(record + 28u, extents[i].payload);     /* payload size */
        /* Dirty the target's latch so the decode must replace it. */
        twx_bus_write(target, 0x0180u, 0x00u);
        ok = twx_snapshot_decode(target, record, extents[i].size) ==
             TWX_SNAPSHOT_RESULT_OK;
        if (ok && mode == OPEN_BUS_WRONG_LEGACY_SEED) {
            target->bus_latch = 0x00u;
        }
        ok = ok && twx_bus_read(target, 0x000eu) == 0xffu;
    }
    twx_machine_destroy(source);
    twx_machine_destroy(target);
    return ok;
}

/* Task 1: a committed 2K image is an A11 mirror in its upper half, so
 * $1000/$1800/$3000 read the same image byte and $17FF/$1FFF read the same
 * last byte. The cartridge path has no latch branch and no bounds guard; this
 * lane is the end-to-end proof through the corrected bus. */
static bool test_cartridge_2k_a11_mirror(open_bus_mode mode)
{
    uint8_t image[ROM_2K_SIZE];
    twx_machine *machine = NULL;
    size_t index;
    bool ok;

    (void)mode;
    for (index = 0u; index < ROM_2K_SIZE; index++) {
        image[index] = (uint8_t)((index * 29u + 17u) & 0xffu);
    }
    image[0x000u] = 0x12u;
    image[0x7ffu] = 0x7bu;
    /* Reset vector at the folded top of the 2K image. */
    image[0x7fcu] = 0x00u;
    image[0x7fdu] = 0xf0u;
    ok = machine_begin_board(&machine, TWX_CART_UNBANKED_2K, image,
                             ROM_2K_SIZE);
    ok = ok && machine->cartridge_mask == 0x07ffu &&
         machine->cartridge_size == ROM_2K_SIZE &&
         twx_bus_read(machine, 0x1000u) == image[0x000u] &&
         twx_bus_read(machine, 0x1800u) == image[0x000u] &&
         twx_bus_read(machine, 0x3000u) == image[0x000u] &&
         twx_bus_read(machine, 0x17ffu) == image[0x7ffu] &&
         twx_bus_read(machine, 0x1fffu) == image[0x7ffu];
    twx_machine_destroy(machine);
    return ok;
}

/* Task 2: the board table's arithmetic keeps every board and every selectable
 * bank in-image. bank_offset = bank * 4096 and mask = 0x07FF for the 2K board,
 * 0x0FFF otherwise, matching twx_cartridge_commit. No runtime branch or bounds
 * guard is added to the read path; this invariant is the proof. */
static bool test_cartridge_board_invariant(open_bus_mode mode)
{
    static const twx_cartridge_id ids[] = {
        TWX_CART_UNBANKED_4K,
        TWX_CART_UNBANKED_2K,
        TWX_CART_BANKED_F8_8K,
        TWX_CART_BANKED_F6_16K,
        TWX_CART_BANKED_F4_32K
    };
    size_t board_index;
    bool ok = true;

    (void)mode;
    for (board_index = 0u;
         ok && board_index < sizeof(ids) / sizeof(ids[0]);
         board_index++) {
        const twx_cartridge_board *board =
            twx_cartridge_board_find(ids[board_index]);
        const uint16_t mask =
            ids[board_index] == TWX_CART_UNBANKED_2K ? 0x07ffu : 0x0fffu;
        size_t bank;

        ok = board != NULL;
        for (bank = 0u; ok && bank < board->bank_count; bank++) {
            const size_t bank_offset = bank * 4096u;
            size_t address;

            for (address = 0u; ok && address < 0x2000u; address++) {
                const size_t offset = bank_offset + (address & mask);

                ok = offset < board->image_size;
            }
        }
    }
    return ok;
}

/* Task 3: a page-cross dummy read returns the latch value from the last
 * operand fetch (the high byte $03), not the low operand ($FE). The RMW read
 * returns the latch (the operand $02), then the old write ($02) and the new
 * write ($03) appear in that order. Phase 54 LADDER-04: --last-operand plants
 * the wrong model (the low operand $FE), so the dummy lane must fail closed. */
static bool test_dummy_and_rmw_order(open_bus_mode mode)
{
    static const uint8_t code[] = {
        0xa2u, 0x02u,        /* F000: LDX #$02 */
        0xbdu, 0xfeu, 0x03u, /* F002: LDA $03FE,X (page cross) */
        0x85u, 0x80u,        /* F005: STA $80 */
        0xe6u, 0x02u,        /* F007: INC $02 (RMW) */
        0x4cu, 0x09u, 0xf0u  /* F009: JMP $F009 */
    };
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    size_t count;
    size_t index;
    bool saw_dummy = false;
    bool saw_rmw = false;
    const uint8_t expected_dummy =
        mode == OPEN_BUS_LAST_OPERAND ? 0xfeu : 0x03u;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    memcpy(image, code, sizeof(code));
    ok = machine_begin(&machine, image) && advance_plain(machine, 21u);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    twx_test_trace_clear(machine);
    ok = advance_plain(machine, 100u);
    count = twx_test_trace_count(machine);
    for (index = 0u; ok && index < count; index++) {
        twx_bus_trace_record record;

        ok = twx_test_trace_get(machine, index, &record);
        if (!ok) {
            break;
        }
        if (!record.write && record.address == 0x0300u &&
            record.value == expected_dummy) {
            saw_dummy = true;
        }
        if (!record.write && record.address == 0x0002u &&
            record.value == 0x02u && index + 2u < count) {
            twx_bus_trace_record old_write;
            twx_bus_trace_record new_write;

            if (twx_test_trace_get(machine, index + 1u, &old_write) &&
                twx_test_trace_get(machine, index + 2u, &new_write) &&
                old_write.write && old_write.address == 0x0002u &&
                old_write.value == 0x02u && new_write.write &&
                new_write.address == 0x0002u && new_write.value == 0x03u) {
                saw_rmw = true;
            }
        }
    }
    ok = ok && saw_dummy && saw_rmw;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 3: 100 clocks in one call equals 68 + 32 in two calls. The latch is a
 * per-access model, so a per-color-clock mutation diverges and fails closed.
 * WSYNC-halted skipped repeated reads remain a named limit (D-04); this lane
 * covers non-halted cycles only. */
static bool advance_one_clock_mutate_latch(twx_machine *machine,
                                           uint64_t clocks)
{
    uint64_t index;

    for (index = 0u; index < clocks; index++) {
        if (!advance_plain(machine, 1u)) {
            return false;
        }
        /* A per-color-clock update outside the two bus entry points. The +1
         * never cancels itself, so the wrong model provably diverges. */
        machine->bus_latch = (uint8_t)(machine->bus_latch + 1u);
    }
    return true;
}

static bool split_calls_equal(twx_machine *whole,
                              twx_machine *split,
                              const uint8_t whole_wire[TWX_SNAPSHOT_SIZE])
{
    uint8_t split_wire[TWX_SNAPSHOT_SIZE];

    return twx_snapshot_encode(split, split_wire) &&
           memcmp(whole_wire, split_wire, sizeof(split_wire)) == 0 &&
           whole->frame_boundaries == split->frame_boundaries &&
           whole->bus_latch == split->bus_latch;
}

static bool test_split_call_equality(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    uint8_t whole_wire[TWX_SNAPSHOT_SIZE];
    twx_machine *whole = NULL;
    twx_machine *split = NULL;
    twx_machine *wrong = NULL;
    bool ok;

    image_begin(image, 0xf000u);
    ok = machine_begin(&whole, image) && machine_begin(&split, image) &&
         machine_begin(&wrong, image);
    if (!ok) {
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        twx_machine_destroy(wrong);
        return false;
    }
    ok = advance_plain(whole, 100u) && advance_plain(split, 68u) &&
         advance_plain(split, 32u) && twx_snapshot_encode(whole, whole_wire);
    if (ok && mode == OPEN_BUS_WRONG_SPLIT) {
        /* Plant the per-color-clock model on the comparison side. The
         * equality must fail; if it does not, the control is vacuous and this
         * lane fails closed with ORACLE_MISMATCH. */
        ok = advance_one_clock_mutate_latch(wrong, 68u) &&
             advance_one_clock_mutate_latch(wrong, 32u) &&
             split_calls_equal(whole, wrong, whole_wire);
    } else if (ok) {
        /* The positive lane proves split-call equality and that a
         * per-color-clock latch mutation diverges. */
        ok = split_calls_equal(whole, split, whole_wire);
        if (ok) {
            ok = advance_one_clock_mutate_latch(wrong, 68u) &&
                 advance_one_clock_mutate_latch(wrong, 32u) &&
                 !split_calls_equal(whole, wrong, whole_wire);
        }
    }
    twx_machine_destroy(whole);
    twx_machine_destroy(split);
    twx_machine_destroy(wrong);
    return ok;
}

/* Task 3: the read-register masks are (driven & mask) | (latch & ~mask). CXM0P
 * drives D7/D6, so $30 and $70 return the driven bits over their masked
 * operand residue. A write-value model returns $30 and $70 unmasked and must
 * fail. */
static bool test_read_register_masks(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    uint8_t read_30;
    uint8_t read_70;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    ok = machine_begin(&machine, image);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    machine->tia_collisions = (uint16_t)((1u << 5u) | (1u << 1u));
    twx_bus_write(machine, 0x0180u, 0x30u);
    read_30 = twx_bus_read(machine, 0x0030u);
    twx_bus_write(machine, 0x0180u, 0x70u);
    read_70 = twx_bus_read(machine, 0x0070u);
    ok = read_30 == (uint8_t)(0xc0u | (0x30u & 0x3fu)) &&
         read_70 == (uint8_t)(0xc0u | (0x70u & 0x3fu)) &&
         read_30 != 0x30u && read_70 != 0x70u;
    twx_machine_destroy(machine);
    return ok;
}

/* Task 3: the cartridge-to-TIA-to-RIOT chain. A page-cross indexed read whose
 * discarded dummy address is the cartridge byte at $FF3C drives the latch, so
 * the following INPT4 read at $003C takes that byte's low seven bits with
 * INPT4's driven D7. A same-address dummy leaves the operand $3C in the latch
 * and is rejected as vacuous. The known timer proves the RIOT register, not the
 * latch, drove the final read. */
static bool test_cartridge_chain_latch(open_bus_mode mode)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    uint8_t cartridge;
    uint8_t chained;
    uint8_t vacuous;
    uint8_t riot;
    bool ok;

    (void)mode;
    image_begin(image, 0xf000u);
    /* A 4 KiB board maps $FF3C to image offset $F3C. */
    image[0xf3cu] = 0x5au;
    ok = machine_begin(&machine, image);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    cartridge = twx_bus_read(machine, 0xff3cu);
    chained = twx_bus_read(machine, 0x003cu);
    ok = ok && cartridge == 0x5au &&
         chained == (uint8_t)(0x80u | (0x5au & 0x7fu));
    twx_bus_write(machine, 0x0180u, 0x3cu);
    vacuous = twx_bus_read(machine, 0x003cu);
    ok = ok && vacuous == (uint8_t)(0x80u | 0x3cu) && vacuous != chained;
    twx_riot_write(machine, 0x0294u, 0x42u);
    riot = twx_bus_read(machine, 0x0284u);
    ok = ok && riot == 0x42u && riot != chained;
    twx_machine_destroy(machine);
    return ok;
}

typedef bool (*open_bus_case_fn)(open_bus_mode mode);

typedef struct open_bus_case {
    const char *name;
    open_bus_case_fn run;
} open_bus_case;

static const open_bus_case cases[] = {
    {"bus_latch_seed_write_idempotent", test_latch_seed_write_idempotent},
    {"reset_seed_is_ff", test_seed_is_ff},
    {"tia_dbhq_zero_page_vectors", test_tia_dbhq_vectors},
    {"tia_cx_alias_driven_bits", test_tia_cx_alias},
    {"tia_no_register_full_latch", test_tia_no_register},
    {"tia_address_fold_and_cartridge", test_tia_address_fold},
    {"tia_cxblpf_d6_undriven", test_tia_cxblpf},
    {"tia_zero_page_4f_control", test_tia_zero_page_4f},
    {"riot_a0_a2_decode", test_riot_decode},
    {"legacy_restore_seeds_ff", test_legacy_restore_seed},
    {"cartridge_2k_a11_mirror", test_cartridge_2k_a11_mirror},
    {"cartridge_board_invariant", test_cartridge_board_invariant},
    {"dummy_and_rmw_order", test_dummy_and_rmw_order},
    {"split_call_equality", test_split_call_equality},
    {"read_register_masks", test_read_register_masks},
    {"cartridge_chain_latch", test_cartridge_chain_latch}
};

static const size_t case_count = sizeof(cases) / sizeof(cases[0]);

static void tap_result(unsigned int number, const char *name, bool passed)
{
    if (passed) {
        (void)printf("ok %u - %s\n", number, name);
    } else {
        (void)printf("not ok %u - %s\n# ORACLE_MISMATCH: %s\n",
                     number, name, name);
    }
}

int main(int argc, char **argv)
{
    open_bus_mode mode = OPEN_BUS_POSITIVE;
    size_t start = 0u;
    size_t end = case_count;
    size_t index;
    unsigned int failed = 0u;

    if (argc == 2) {
        if (strcmp(argv[1], "--wrong-expectation") == 0) {
            mode = OPEN_BUS_WRONG_EXPECTATION;
            start = 2u;
            end = 3u;
        } else if (strcmp(argv[1], "--constant-fallback") == 0) {
            mode = OPEN_BUS_CONSTANT_FALLBACK;
            start = 0u;
            end = 1u;
        } else if (strcmp(argv[1], "--wrong-seed") == 0) {
            mode = OPEN_BUS_WRONG_SEED;
            start = 1u;
            end = 2u;
        } else if (strcmp(argv[1], "--wrong-legacy-seed") == 0) {
            mode = OPEN_BUS_WRONG_LEGACY_SEED;
            start = 9u;
            end = 10u;
        } else if (strcmp(argv[1], "--wrong-split") == 0) {
            mode = OPEN_BUS_WRONG_SPLIT;
            start = 13u;
            end = 14u;
        } else if (strcmp(argv[1], "--last-operand") == 0) {
            mode = OPEN_BUS_LAST_OPERAND;
            start = 12u;
            end = 13u;
        } else {
            (void)fprintf(stderr,
                          "usage: %s [--wrong-expectation|--constant-fallback|"
                          "--wrong-seed|--wrong-legacy-seed|--wrong-split|"
                          "--last-operand]\n",
                          argv[0]);
            return 2;
        }
    }

    (void)printf("1..%zu\n", end - start);
    (void)printf("# recipe-source-sha256: %s\n", TWX_OPEN_BUS_SOURCE_SHA256);
    for (index = start; index < end; index++) {
        const bool passed = cases[index].run(mode);
        tap_result((unsigned int)(index - start) + 1u, cases[index].name,
                   passed);
        if (!passed) {
            failed++;
        }
    }
    return failed == 0u ? 0 : 1;
}
