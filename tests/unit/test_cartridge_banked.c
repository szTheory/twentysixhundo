#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#ifndef TWX_BANKED_SOURCE_SHA256
#define TWX_BANKED_SOURCE_SHA256 "unpinned"
#endif

/* Original project-authored guests. Every expected value in this file is a
 * literal written here from the MOS 6502 instruction definitions and the
 * documented bank-switching board sizes; none is read back from the board
 * table under test. These fixtures are model tests, not physical power-on or
 * hardware-accuracy claims. Local test use follows project authorship;
 * redistribution rights are reserved. */

enum {
    BANK_SIZE = 4096,
    MAX_ROM = 32768,
    BOARD_COUNT = 5
};

/* Independently authored expectations: id, name, exact image size, bank
 * count, RAM bytes and cartridge window mask. */
typedef struct board_expect {
    twx_cartridge_id id;
    int id_value;
    const char *name;
    size_t size;
    uint32_t banks;
    uint32_t ram;
    uint16_t mask;
} board_expect;

static const board_expect boards[BOARD_COUNT] = {
    {TWX_CART_UNBANKED_4K, 0, "unbanked-4k", 4096u, 1u, 0u, 0x0fffu},
    {TWX_CART_UNBANKED_2K, 1, "unbanked-2k", 2048u, 1u, 0u, 0x07ffu},
    {TWX_CART_BANKED_F8_8K, 2, "f8-8k", 8192u, 2u, 0u, 0x0fffu},
    {TWX_CART_BANKED_F6_16K, 3, "f6-16k", 16384u, 4u, 0u, 0x0fffu},
    {TWX_CART_BANKED_F4_32K, 4, "f4-32k", 32768u, 8u, 0u, 0x0fffu}
};

static const char *g_control = NULL;

static bool mismatch(const char *case_name, const char *field)
{
    (void)printf("# ORACLE_MISMATCH: %s field=%s\n", case_name, field);
    return false;
}

static bool control_is(const char *name)
{
    return g_control != NULL && strcmp(g_control, name) == 0;
}

/* Tracer: an F8 image whose reset vector is valid in both banks but whose
 * only useful program sits in bank 1. Bank 0 parks on a jump to itself; bank
 * 1 stores $5A to RIOT RAM $80 and parks. A core that read bank 0 would never
 * write the marker. */
static void build_f8_tracer(uint8_t *image)
{
    static const uint8_t park[] = {0x4cu, 0x00u, 0xf0u};
    static const uint8_t program[] = {
        0xa9u, 0x5au,      /* F000: LDA #$5A */
        0x85u, 0x80u,      /* F002: STA $80 */
        0x4cu, 0x04u, 0xf0u /* F004: JMP $F004 */
    };

    memset(image, 0xeau, 2u * BANK_SIZE);
    memcpy(image, park, sizeof(park));
    memcpy(image + BANK_SIZE, program, sizeof(program));
    image[0x0ffcu] = 0x00u;
    image[0x0ffdu] = 0xf0u;
    image[BANK_SIZE + 0x0ffcu] = 0x00u;
    image[BANK_SIZE + 0x0ffdu] = 0xf0u;
}

static bool case_tracer(void)
{
    uint8_t image[2u * BANK_SIZE];
    uint8_t marker = 0u;
    twx_machine *machine = NULL;
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    const twx_input input = {0};
    bool ok = true;

    build_f8_tracer(image);
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL) {
        return mismatch("tracer", "create");
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_BANKED_F8_8K, image,
                                   sizeof(image)) != TWX_OK) {
        ok = mismatch("tracer", "load");
    } else if (machine->cartridge_board != TWX_CART_BANKED_F8_8K ||
               machine->cartridge_size != 8192u ||
               machine->cartridge_mask != 0x0fffu) {
        ok = mismatch("tracer", "board");
    } else if (machine->cart_state.bank != 1u ||
               machine->cart_state.bank_offset != 4096u) {
        ok = mismatch("tracer", "bank");
    } else if (twx_machine_advance(machine, &input, 60u, &output, &result) !=
                   TWX_OK ||
               twx_machine_read_riot_ram(machine, 0u, &marker, 1u) !=
                   TWX_OK) {
        ok = mismatch("tracer", "advance");
    } else if (marker != 0x5au) {
        ok = mismatch("tracer", "marker");
    }
    twx_machine_destroy(machine);
    return ok;
}

static const char *info_names[BOARD_COUNT];

static bool case_info(void)
{
    static uint8_t image[MAX_ROM];
    twx_cartridge_info info;
    twx_cartridge_info again;
    twx_cartridge_info untouched;
    twx_machine *machine = NULL;
    const twx_cartridge_id unknown[] = {(twx_cartridge_id)5,
                                        (twx_cartridge_id)99,
                                        (twx_cartridge_id)2147483647};
    size_t i;

    memset(image, 0xeau, sizeof(image));
    for (i = 0u; i < BOARD_COUNT; ++i) {
        const board_expect *b = &boards[i];

        if ((int)b->id != b->id_value) {
            return mismatch("info", "id");
        }
        memset(&info, 0xa5, sizeof(info));
        memset(&again, 0xa5, sizeof(again));
        if (twx_cartridge_get_info(b->id, &info) != TWX_OK ||
            twx_cartridge_get_info(b->id, &again) != TWX_OK) {
            return mismatch("info", "refusal");
        }
        if (info.id != b->id) {
            return mismatch("info", "id");
        }
        if (info.name == NULL || strcmp(info.name, b->name) != 0) {
            return mismatch("info", "name");
        }
        if (info.image_size != b->size) {
            return mismatch("info", "size");
        }
        if (info.bank_count != b->banks) {
            return mismatch("info", "banks");
        }
        if (info.ram_bytes != b->ram) {
            return mismatch("info", "ram");
        }
        if (info.name != again.name) {
            return mismatch("info", "static");
        }
        info_names[i] = info.name;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK) {
        return mismatch("info", "create");
    }
    for (i = 0u; i < BOARD_COUNT; ++i) {
        if (twx_cartridge_get_info(boards[i].id, &info) != TWX_OK ||
            twx_machine_load_cartridge(machine, boards[i].id, image,
                                       info.image_size) != TWX_OK) {
            twx_machine_destroy(machine);
            return mismatch("info", "size");
        }
    }
    twx_machine_destroy(machine);
    for (i = 0u; i < BOARD_COUNT; ++i) {
        if (strcmp(info_names[i], boards[i].name) != 0) {
            return mismatch("info", "static");
        }
    }
    for (i = 0u; i < sizeof(unknown) / sizeof(unknown[0]); ++i) {
        memset(&info, 0xa5, sizeof(info));
        memcpy(&untouched, &info, sizeof(info));
        if (twx_cartridge_get_info(unknown[i], &info) !=
                TWX_UNSUPPORTED_CARTRIDGE ||
            memcmp(&info, &untouched, sizeof(info)) != 0) {
            return mismatch("info", "refusal");
        }
    }
    if (twx_cartridge_get_info(TWX_CART_BANKED_F8_8K, NULL) !=
        TWX_INVALID_ARGUMENT) {
        return mismatch("info", "refusal");
    }
    {
        const size_t cartridge_bytes =
            sizeof(((twx_machine *)NULL)->cartridge);
        const size_t state_bytes = sizeof(twx_cart_state);

        (void)printf("# STORAGE_GROWTH: previous_cartridge_bytes=4096 "
                     "cartridge_bytes=%zu cart_state_bytes=%zu "
                     "growth_bytes=%zu\n",
                     cartridge_bytes, state_bytes,
                     cartridge_bytes - 4096u + state_bytes);
        if (cartridge_bytes != 32768u || state_bytes != 8u) {
            return mismatch("info", "storage");
        }
    }
    return true;
}

static twx_machine *make_machine(void)
{
    twx_machine *machine = NULL;

    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) !=
        TWX_OK) {
        return NULL;
    }
    return machine;
}

static bool matrix_ok(void)
{
    static uint8_t image[65537];
    const size_t extra[] = {0u, 1u, 2048u, 4096u, 8192u, 16384u, 32768u,
                            65536u, SIZE_MAX};
    size_t bi;
    size_t k;
    twx_machine *machine = make_machine();
    bool ok = machine != NULL;

    memset(image, 0xeau, sizeof(image));
    for (bi = 0u; ok && bi < BOARD_COUNT; ++bi) {
        size_t candidates[4u + sizeof(extra) / sizeof(extra[0])];
        size_t n = 0u;

        candidates[n++] = 0u;
        candidates[n++] = 1u;
        candidates[n++] = boards[bi].size - 1u;
        candidates[n++] = boards[bi].size + 1u;
        for (k = 0u; k < sizeof(extra) / sizeof(extra[0]); ++k) {
            candidates[n++] = extra[k];
        }
        for (k = 0u; ok && k < n; ++k) {
            twx_status expected = TWX_INVALID_IMAGE_SIZE;
            twx_status got;

            if (candidates[k] == boards[bi].size) {
                continue;
            }
            if (control_is("size_inference") &&
                boards[bi].id == TWX_CART_BANKED_F8_8K &&
                candidates[k] == 4096u) {
                expected = TWX_OK;
            }
            got = twx_machine_load_cartridge(machine, boards[bi].id, image,
                                             candidates[k]);
            if (got != expected) {
                ok = false;
            }
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool same_samples_and_ram(twx_machine *a, twx_machine *b)
{
    twx_av_sample sa[40];
    twx_av_sample sb[40];
    twx_output_buffers oa = {sa, 36u, 1u};
    twx_output_buffers ob = {sb, 36u, 1u};
    twx_advance_result ra;
    twx_advance_result rb;
    uint8_t ma[128];
    uint8_t mb[128];
    const twx_input input = {0};

    memset(sa, 0xa5, sizeof(sa));
    memset(sb, 0xa5, sizeof(sb));
    if (twx_machine_advance(a, &input, 36u, &oa, &ra) != TWX_OK ||
        twx_machine_advance(b, &input, 36u, &ob, &rb) != TWX_OK ||
        ra.consumed_color_clocks != rb.consumed_color_clocks ||
        ra.guest_color_clock_after != rb.guest_color_clock_after ||
        ra.samples_written != rb.samples_written ||
        memcmp(sa, sb, sizeof(sa)) != 0 ||
        twx_machine_read_riot_ram(a, 0u, ma, sizeof(ma)) != TWX_OK ||
        twx_machine_read_riot_ram(b, 0u, mb, sizeof(mb)) != TWX_OK ||
        memcmp(ma, mb, sizeof(ma)) != 0) {
        return false;
    }
    return true;
}

static bool preservation_ok(const char **field)
{
    static uint8_t image[2u * BANK_SIZE];
    static uint8_t other[MAX_ROM];
    twx_machine *subject = make_machine();
    twx_machine *reference = make_machine();
    const twx_input input = {0};
    twx_output_buffers none = {NULL, 0u, 0u};
    twx_advance_result result;
    bool ok = subject != NULL && reference != NULL;
    size_t i;

    build_f8_tracer(image);
    memset(other, 0xeau, sizeof(other));
    if (ok) {
        ok = twx_machine_load_cartridge(subject, TWX_CART_BANKED_F8_8K,
                                        image, sizeof(image)) == TWX_OK &&
             twx_machine_load_cartridge(reference, TWX_CART_BANKED_F8_8K,
                                        image, sizeof(image)) == TWX_OK &&
             twx_machine_advance(subject, &input, 12u, &none, &result) ==
                 TWX_OK &&
             twx_machine_advance(reference, &input, 12u, &none, &result) ==
                 TWX_OK;
    }
    if (!ok) {
        *field = "setup";
    } else {
        twx_status statuses[6];

        if (control_is("commit_before_validate")) {
            subject->cartridge[0] ^= 0xffu;
        }
        statuses[0] = twx_machine_load_cartridge(
            subject, TWX_CART_BANKED_F8_8K, other, sizeof(image) - 1u);
        statuses[1] = twx_machine_load_cartridge(
            subject, TWX_CART_UNBANKED_4K, other, sizeof(image));
        statuses[2] = twx_machine_load_cartridge(
            subject, (twx_cartridge_id)99, other, sizeof(image));
        statuses[3] = twx_machine_load_cartridge(
            subject, TWX_CART_BANKED_F8_8K, NULL, sizeof(image));
        statuses[4] = twx_machine_load_cartridge(
            NULL, TWX_CART_BANKED_F8_8K, other, sizeof(image));
        statuses[5] = twx_machine_load_cartridge(
            subject, TWX_CART_BANKED_F4_32K, other, SIZE_MAX);
        if (statuses[0] != TWX_INVALID_IMAGE_SIZE ||
            statuses[1] != TWX_INVALID_IMAGE_SIZE ||
            statuses[2] != TWX_UNSUPPORTED_CARTRIDGE ||
            statuses[3] != TWX_INVALID_ARGUMENT ||
            statuses[4] != TWX_INVALID_ARGUMENT ||
            statuses[5] != TWX_INVALID_IMAGE_SIZE) {
            *field = "status";
            ok = false;
        } else if (memcmp(subject->cartridge, reference->cartridge,
                          sizeof(subject->cartridge)) != 0) {
            *field = "image";
            ok = false;
        } else if (memcmp(subject, reference, sizeof(*subject)) != 0) {
            *field = "session";
            ok = false;
        } else if (!same_samples_and_ram(subject, reference)) {
            *field = "session";
            ok = false;
        }
    }
    (void)i;
    twx_machine_destroy(subject);
    twx_machine_destroy(reference);
    return ok;
}

static bool replacement_ok(const char **field)
{
    static uint8_t first_image[MAX_ROM];
    static uint8_t second_image[MAX_ROM];
    size_t a;
    size_t b;

    for (a = 0u; a < BOARD_COUNT; ++a) {
        for (b = 0u; b < BOARD_COUNT; ++b) {
            twx_machine *machine = make_machine();
            twx_machine *fresh = make_machine();
            twx_status status;
            bool pending;
            size_t k;

            if (a == b) {
                twx_machine_destroy(machine);
                twx_machine_destroy(fresh);
                continue;
            }
            memset(first_image, 0xaa, sizeof(first_image));
            memset(second_image, 0x55, sizeof(second_image));
            if (machine == NULL || fresh == NULL ||
                twx_machine_load_cartridge(machine, boards[a].id,
                                           first_image,
                                           boards[a].size) != TWX_OK) {
                twx_machine_destroy(machine);
                twx_machine_destroy(fresh);
                *field = "setup";
                return false;
            }
            twx_test_fail_next_cartridge_allocation();
            status = twx_machine_load_cartridge(machine, boards[b].id,
                                                second_image, boards[b].size);
            pending = twx_test_cartridge_allocation_failure_pending();
            twx_test_clear_cartridge_allocation_failure();
            if (status != TWX_OK) {
                twx_machine_destroy(machine);
                twx_machine_destroy(fresh);
                *field = "status";
                return false;
            }
            if (!pending) {
                twx_machine_destroy(machine);
                twx_machine_destroy(fresh);
                *field = "alloc";
                return false;
            }
            if (control_is("no_tail_zero")) {
                machine->cartridge[boards[b].size % MAX_ROM] = 0x77u;
                if (boards[b].size == MAX_ROM) {
                    machine->cartridge[MAX_ROM - 1u] = 0x77u;
                }
            }
            for (k = 0u; k < MAX_ROM; ++k) {
                const uint8_t want = k < boards[b].size ? 0x55u : 0u;

                if (machine->cartridge[k] != want) {
                    twx_machine_destroy(machine);
                    twx_machine_destroy(fresh);
                    *field = k < boards[b].size ? "image" : "tail";
                    return false;
                }
            }
            if (machine->cartridge_size != boards[b].size ||
                machine->cartridge_board != boards[b].id ||
                machine->cartridge_mask != boards[b].mask) {
                twx_machine_destroy(machine);
                twx_machine_destroy(fresh);
                *field = "board";
                return false;
            }
            if (twx_machine_load_cartridge(fresh, boards[b].id, second_image,
                                           boards[b].size) != TWX_OK ||
                memcmp(machine, fresh, sizeof(*machine)) != 0) {
                twx_machine_destroy(machine);
                twx_machine_destroy(fresh);
                *field = "session";
                return false;
            }
            twx_machine_destroy(machine);
            twx_machine_destroy(fresh);
        }
    }
    return true;
}

static bool case_extents(void)
{
    const char *field = "status";

    if (!matrix_ok()) {
        return mismatch("extents", "status");
    }
    if (!preservation_ok(&field)) {
        return mismatch("extents", field);
    }
    field = "status";
    if (!replacement_ok(&field)) {
        return mismatch("extents", field);
    }
    return true;
}

/* Hotspot windows from the recorded source observations (Horton mappers note,
 * Stella Programmer's Guide): F8 $1FF8-$1FF9, F6 $1FF6-$1FF9, F4 $1FF4-$1FFB.
 * Reads and writes of those addresses select a bank; the reported mirrors fold
 * through the 13-bit bus. Everything in this table is a literal. */
typedef struct hot_board {
    twx_cartridge_id id;
    size_t size;
    uint16_t first;
    uint16_t count;
    uint8_t power_on;
} hot_board;

#define HOT_COUNT 3u
static const hot_board hot_boards[HOT_COUNT] = {
    {TWX_CART_BANKED_F8_8K, 8192u, 0x1ff8u, 2u, 1u},
    {TWX_CART_BANKED_F6_16K, 16384u, 0x1ff6u, 4u, 3u},
    {TWX_CART_BANKED_F4_32K, 32768u, 0x1ff4u, 8u, 7u}
};

/* Test-owned image byte: offset o of bank b. Recomputed here, never read back
 * from the machine. */
static uint8_t image_byte(size_t bank, size_t offset)
{
    return (uint8_t)(offset * 7u + bank * 31u + 1u);
}

static void build_pattern_image(uint8_t *image, size_t banks)
{
    size_t b;
    size_t o;

    for (b = 0u; b < banks; ++b) {
        for (o = 0u; o < BANK_SIZE; ++o) {
            image[b * BANK_SIZE + o] = image_byte(b, o);
        }
    }
}

static twx_machine *load_machine(twx_cartridge_id id, const uint8_t *image,
                                 size_t size)
{
    twx_machine *machine = make_machine();

    if (machine != NULL &&
        twx_machine_load_cartridge(machine, id, image, size) != TWX_OK) {
        twx_machine_destroy(machine);
        return NULL;
    }
    return machine;
}

/* Moves the bank through a hotspot read on the bus, the same path the guest
 * uses; the host API has no other way. */
static void go_bank(twx_machine *machine, const hot_board *b, uint8_t bank)
{
    (void)twx_bus_read(machine, (uint16_t)(b->first + bank));
}

static bool bank_is(const twx_machine *machine, uint8_t bank)
{
    return twx_test_cartridge_bank(machine) == bank &&
           machine->cart_state.bank == bank &&
           machine->cart_state.bank_offset == (uint16_t)(bank * BANK_SIZE);
}

static bool last_trace_not_cartridge(twx_machine *machine)
{
    twx_bus_trace_record record;

    return twx_test_trace_count(machine) == 1u &&
           twx_test_trace_get(machine, 0u, &record) &&
           record.device != TWX_BUS_CARTRIDGE;
}

/* A bus access (read or write) at address from the given start bank; true
 * when the bank is unchanged afterward. */
static bool access_keeps_bank(twx_machine *machine, const hot_board *b,
                              uint16_t address, bool write, uint8_t start)
{
    go_bank(machine, b, start);
    if (write) {
        twx_bus_write(machine, address, 0x5au);
    } else {
        (void)twx_bus_read(machine, address);
    }
    return bank_is(machine, start);
}

static bool neighbors_ok(twx_machine *machine, const hot_board *b,
                         const char **field)
{
    const uint16_t below = (uint16_t)(b->first - 1u);
    const uint16_t above = (uint16_t)(b->first + b->count);
    const uint8_t tops[2] = {0u, (uint8_t)(b->count - 1u)};
    size_t w;
    size_t t;

    if (control_is("hotspot_bound_high") && b->id == TWX_CART_BANKED_F8_8K) {
        machine->cart_state.hotspot_count++;
    }
    if (control_is("hotspot_bound_low") && b->id == TWX_CART_BANKED_F8_8K) {
        machine->cart_state.hotspot_first--;
        machine->cart_state.hotspot_count++;
    }
    for (w = 0u; w < 2u; ++w) {
        for (t = 0u; t < 2u; ++t) {
            if (!access_keeps_bank(machine, b, below, w != 0u, tops[t])) {
                *field = "neighbor_below";
                return false;
            }
        }
    }
    for (w = 0u; w < 2u; ++w) {
        for (t = 0u; t < 2u; ++t) {
            if (!access_keeps_bank(machine, b, above, w != 0u, tops[t])) {
                *field = "neighbor_above";
                return false;
            }
        }
    }
    return true;
}

static bool aliases_ok(twx_machine *machine, const hot_board *b)
{
    const uint8_t tops[2] = {0u, (uint8_t)(b->count - 1u)};
    size_t a;
    size_t k;
    size_t t;

    for (a = 0u; a < b->count; ++a) {
        for (k = 0u; k < 3u; ++k) {
            const uint16_t address =
                (uint16_t)(((b->first + a) & 0x0fffu) + k * 0x2000u);

            for (t = 0u; t < 2u; ++t) {
                go_bank(machine, b, tops[t]);
                twx_test_trace_clear(machine);
                (void)twx_bus_read(machine, address);
                if (!bank_is(machine, tops[t]) ||
                    !last_trace_not_cartridge(machine)) {
                    return false;
                }
            }
        }
    }
    return true;
}

static bool hotspot_switch_ok(twx_machine *machine, const hot_board *b,
                              const char **field)
{
    size_t a;
    size_t k;
    size_t w;

    for (a = 0u; a < b->count; ++a) {
        for (w = 0u; w < 2u; ++w) {
            /* k = 0 is the base address; k = 1..7 are the A13-A15 mirrors. */
            for (k = 0u; k < 8u; ++k) {
                const uint16_t address =
                    (uint16_t)(b->first + a + k * 0x2000u);
                const uint8_t other = (uint8_t)((a + 1u) % b->count);

                go_bank(machine, b, other);
                if (w != 0u) {
                    twx_bus_write(machine, address, 0x5au);
                } else {
                    (void)twx_bus_read(machine, address);
                }
                if (!bank_is(machine, (uint8_t)a)) {
                    *field = k == 0u ? (w != 0u ? "write" : "read")
                                     : "mirror";
                    return false;
                }
            }
        }
    }
    return true;
}

/* Exhaustive sweep (banked): for every bank selected through a hotspot, every
 * cartridge address outside the hotspot window returns the independently
 * computed byte of that bank and leaves the bank alone; a write of 0xA5
 * changes neither the bank nor any ROM byte. */
static bool sweep_banked_ok(twx_machine *machine, const hot_board *b)
{
    size_t bank;
    size_t o;

    for (bank = 0u; bank < b->count; ++bank) {
        uint16_t address;

        go_bank(machine, b, (uint8_t)bank);
        for (address = 0x1000u; address <= 0x1fffu; ++address) {
            if (address >= b->first && address < b->first + b->count) {
                continue;
            }
            if (twx_bus_read(machine, address) !=
                    image_byte(bank, (size_t)(address & 0x0fffu)) ||
                !bank_is(machine, (uint8_t)bank)) {
                return false;
            }
            twx_bus_write(machine, address, 0xa5u);
            if (!bank_is(machine, (uint8_t)bank)) {
                return false;
            }
        }
        for (o = 0u; o < b->size; ++o) {
            if (machine->cartridge[o] != image_byte(o / BANK_SIZE,
                                                    o % BANK_SIZE)) {
                return false;
            }
        }
    }
    return true;
}

static bool unbanked_ok(twx_cartridge_id id, size_t size)
{
    static uint8_t image[MAX_ROM];
    twx_machine *machine;
    uint16_t address;
    size_t k;
    bool ok = true;

    for (k = 0u; k < size; ++k) {
        image[k] = image_byte(0u, k);
    }
    machine = load_machine(id, image, size);
    if (machine == NULL) {
        return false;
    }
    for (address = 0x1000u; ok && address <= 0x1fffu; ++address) {
        const size_t window = size - 1u;

        ok = twx_bus_read(machine, address) == image[address & window] &&
             bank_is(machine, 0u);
        twx_bus_write(machine, address, 0xa5u);
        ok = ok && bank_is(machine, 0u) &&
             machine->cartridge[address & window] == image[address & window];
    }
    for (address = 0x1ff0u; ok && address <= 0x1fffu; ++address) {
        for (k = 0u; ok && k < 8u; ++k) {
            const uint16_t a = (uint16_t)(address + k * 0x2000u);

            (void)twx_bus_read(machine, a);
            twx_bus_write(machine, a, 0x5au);
            ok = bank_is(machine, 0u);
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool case_hotspots(void)
{
    static uint8_t image[MAX_ROM];
    size_t i;

    for (i = 0u; i < HOT_COUNT; ++i) {
        const hot_board *b = &hot_boards[i];
        const char *field = "read";
        twx_machine *machine;

        build_pattern_image(image, b->size / BANK_SIZE);
        machine = load_machine(b->id, image, b->size);
        if (machine == NULL) {
            return mismatch("hotspots", "setup");
        }
        if (!hotspot_switch_ok(machine, b, &field) ||
            !neighbors_ok(machine, b, &field)) {
            twx_machine_destroy(machine);
            return mismatch("hotspots", field);
        }
        if (!aliases_ok(machine, b)) {
            twx_machine_destroy(machine);
            return mismatch("hotspots", "alias");
        }
        if (!sweep_banked_ok(machine, b)) {
            twx_machine_destroy(machine);
            return mismatch("hotspots", "sweep");
        }
        twx_machine_destroy(machine);
    }
    if (!unbanked_ok(TWX_CART_UNBANKED_4K, 4096u) ||
        !unbanked_ok(TWX_CART_UNBANKED_2K, 2048u)) {
        return mismatch("hotspots", "unbanked");
    }
    return true;
}

/* Emulator model policy, not physical power-on behavior: every board starts,
 * and restarts, in its last bank. */
static bool case_policy(void)
{
    static uint8_t image[MAX_ROM];
    static uint8_t tracer[2u * BANK_SIZE];
    struct {
        twx_cartridge_id id;
        size_t size;
        uint8_t bank;
    } table[BOARD_COUNT] = {
        {TWX_CART_UNBANKED_4K, 4096u, 0u},
        {TWX_CART_UNBANKED_2K, 2048u, 0u},
        {TWX_CART_BANKED_F8_8K, 8192u, 1u},
        {TWX_CART_BANKED_F6_16K, 16384u, 3u},
        {TWX_CART_BANKED_F4_32K, 32768u, 7u}
    };
    twx_machine *machine = make_machine();
    twx_cart_state zero;
    size_t i;
    size_t j;
    bool ok = true;

    if (machine == NULL) {
        return mismatch("policy", "setup");
    }
    if (control_is("initial_bank")) {
        table[2].bank = 0u;
    }
    memset(&zero, 0, sizeof(zero));
    if (memcmp(&machine->cart_state, &zero, sizeof(zero)) != 0 ||
        twx_test_cartridge_bank(machine) != 0u) {
        twx_machine_destroy(machine);
        return mismatch("policy", "bank");
    }
    memset(image, 0xeau, sizeof(image));
    for (i = 0u; ok && i < BOARD_COUNT; ++i) {
        if (twx_machine_load_cartridge(machine, table[i].id, image,
                                       table[i].size) != TWX_OK ||
            !bank_is(machine, table[i].bank)) {
            ok = false;
            break;
        }
        if (i >= 2u) {
            const hot_board *b = &hot_boards[i - 2u];

            go_bank(machine, b, 0u);
            if (bank_is(machine, table[i].bank) ||
                twx_machine_reset(machine) != TWX_OK ||
                !bank_is(machine, table[i].bank)) {
                ok = false;
                break;
            }
            go_bank(machine, b, 0u);
            if (twx_machine_load_cartridge(machine, table[i].id, image,
                                           table[i].size) != TWX_OK ||
                !bank_is(machine, table[i].bank)) {
                ok = false;
                break;
            }
            go_bank(machine, b, 0u);
            twx_machine_restart_internal(machine);
            if (!bank_is(machine, table[i].bank)) {
                ok = false;
                break;
            }
        }
        for (j = 0u; j < BOARD_COUNT; ++j) {
            if (twx_machine_load_cartridge(machine, table[j].id, image,
                                           table[j].size) != TWX_OK ||
                !bank_is(machine, table[j].bank)) {
                ok = false;
                break;
            }
        }
    }
    twx_machine_destroy(machine);
    if (!ok) {
        return mismatch("policy", "bank");
    }

    /* Boot probe: bank 1 holds the program that stores the marker, bank 0
     * parks. A reset that kept bank 0 would never write the marker. */
    build_f8_tracer(tracer);
    machine = load_machine(TWX_CART_BANKED_F8_8K, tracer, sizeof(tracer));
    if (machine != NULL) {
        const twx_input input = {0};
        twx_output_buffers none = {NULL, 0u, 0u};
        twx_advance_result result;
        uint8_t marker = 0u;

        ok = twx_machine_advance(machine, &input, 60u, &none, &result) ==
                 TWX_OK &&
             twx_machine_read_riot_ram(machine, 0u, &marker, 1u) == TWX_OK &&
             marker == 0x5au;
        (void)twx_bus_read(machine, 0x1ff8u);
        ok = ok && bank_is(machine, 0u) &&
             twx_machine_reset(machine) == TWX_OK;
        marker = 0u;
        ok = ok &&
             twx_machine_read_riot_ram(machine, 0u, &marker, 1u) == TWX_OK &&
             marker == 0u &&
             twx_machine_advance(machine, &input, 60u, &none, &result) ==
                 TWX_OK &&
             twx_machine_read_riot_ram(machine, 0u, &marker, 1u) == TWX_OK &&
             marker == 0x5au;
        twx_machine_destroy(machine);
    } else {
        ok = false;
    }
    return ok ? true : mismatch("policy", "boot");
}

/* CPU-emitted accesses. Each bank carries the same code at offset 0 so that
 * execution survives every switch, a signature byte at offset 0xF00 (0xA0 in
 * bank 0, 0xA1 in bank 1) and distinct tags at the hotspot offsets. The
 * expected values follow the NMOS access orders in the MOS programming manual:
 * an indexed read that crosses a page, an indexed store and an indexed
 * read-modify-write all perform a dummy read at the uncorrected address, and a
 * read-modify-write writes the unmodified value back before the new one. The
 * values at RIOT RAM $F8 and $F9 come from the corrected address $20F8 and
 * $20F9 folding to $00F8 and $00F9 on the 13-bit bus. */
static void build_cpu_access_image(uint8_t *image)
{
    static const uint8_t program[] = {
        0xa2u, 0xffu,                         /* LDX #$FF */
        0xddu, 0xf9u, 0x1fu,                  /* 1: CMP $1FF9,X */
        0xadu, 0x00u, 0xffu, 0x85u, 0x81u,    /*    LDA $FF00 ; STA $81 */
        0x8du, 0xf9u, 0x1fu,                  /* 2: STA $1FF9 */
        0xadu, 0x00u, 0xffu, 0x85u, 0x82u,
        0xeeu, 0xf8u, 0x1fu,                  /* 3: INC $1FF8 */
        0xadu, 0x00u, 0xffu, 0x85u, 0x83u,
        0xddu, 0xfau, 0x1eu,                  /* 4: CMP $1EFA,X */
        0xadu, 0x00u, 0xffu, 0x85u, 0x84u,
        0xfeu, 0xf9u, 0x1fu,                  /* 5: INC $1FF9,X */
        0xadu, 0x00u, 0xffu, 0x85u, 0x85u,
        0x9du, 0xfau, 0x1fu,                  /* 6: STA $1FFA,X */
        0xadu, 0x00u, 0xffu, 0x85u, 0x86u,
        0xa9u, 0x5au, 0x85u, 0xfeu,           /* LDA #$5A ; STA $FE */
        0x4cu, 0x36u, 0xf0u                   /* park: JMP $F036 */
    };
    size_t bank;

    memset(image, 0xeau, 2u * BANK_SIZE);
    for (bank = 0u; bank < 2u; ++bank) {
        uint8_t *base = image + bank * BANK_SIZE;

        memcpy(base, program, sizeof(program));
        base[0x0f00u] = (uint8_t)(0xa0u + bank);
        base[0x0ff8u] = (uint8_t)(0x11u + bank * 0x10u);
        base[0x0ff9u] = (uint8_t)(0x12u + bank * 0x10u);
        base[0x0ffcu] = 0x00u;
        base[0x0ffdu] = 0xf0u;
    }
}

static bool trace_at(const twx_machine *machine, size_t index,
                     twx_bus_trace_record *record)
{
    return twx_test_trace_get(machine, index, record);
}

static bool case_cpu_access(void)
{
    static uint8_t image[2u * BANK_SIZE];
    uint8_t expect[128];
    uint8_t ram[128];
    twx_machine *machine;
    const twx_input input = {0};
    twx_output_buffers none = {NULL, 0u, 0u};
    twx_advance_result result;
    size_t count;
    size_t i;
    bool seen_dummy = false;
    bool seen_rmw = false;
    bool seen_indexed_rmw = false;

    build_cpu_access_image(image);
    machine = load_machine(TWX_CART_BANKED_F8_8K, image, sizeof(image));
    if (machine == NULL) {
        return mismatch("cpu_access", "setup");
    }
    memset(expect, 0, sizeof(expect));
    expect[1] = control_is("cpu_expectation") ? 0xa1u : 0xa0u;
    expect[2] = 0xa1u;
    expect[3] = 0xa0u;
    expect[4] = 0xa1u;
    expect[5] = 0xa0u;
    expect[6] = 0xa1u;
    expect[0x78] = 0x01u;
    expect[0x79] = 0xa0u;
    expect[0x7e] = 0x5au;

    twx_test_trace_clear(machine);
    if (twx_machine_advance(machine, &input, 1500u, &none, &result) !=
            TWX_OK ||
        twx_machine_read_riot_ram(machine, 0u, ram, sizeof(ram)) != TWX_OK) {
        twx_machine_destroy(machine);
        return mismatch("cpu_access", "setup");
    }
    if (memcmp(ram, expect, sizeof(ram)) != 0) {
        twx_machine_destroy(machine);
        return mismatch("cpu_access", "ram");
    }
    count = twx_test_trace_count(machine);
    for (i = 0u; i + 3u < count; ++i) {
        twx_bus_trace_record r[4];
        size_t k;

        for (k = 0u; k < 4u; ++k) {
            if (!trace_at(machine, i + k, &r[k])) {
                break;
            }
        }
        if (k < 4u) {
            break;
        }
        /* Page-crossing indexed read: cartridge dummy read at $1FF8, then
         * the corrected read in RIOT RAM at $00F8. */
        if (r[0].device == TWX_BUS_CARTRIDGE && r[0].address == 0x1ff8u &&
            !r[0].write && r[1].device == TWX_BUS_RIOT_RAM &&
            r[1].address == 0x00f8u && !r[1].write) {
            if (r[2].address == 0x00f8u && r[2].write && r[3].address ==
                    0x00f8u && r[3].write) {
                /* Indexed read-modify-write: dummy, read, old, new. */
                if (r[2].value == r[1].value &&
                    r[3].value == (uint8_t)(r[1].value + 1u)) {
                    seen_indexed_rmw = true;
                }
            } else {
                seen_dummy = true;
            }
        }
        /* Absolute read-modify-write at the hotspot: read, write the read
         * value back, write value plus one; value relationship only. */
        if (r[0].address == 0x1ff8u && r[1].address == 0x1ff8u &&
            r[2].address == 0x1ff8u && !r[0].write && r[1].write &&
            r[2].write && r[1].value == r[0].value &&
            r[2].value == (uint8_t)(r[0].value + 1u)) {
            seen_rmw = true;
        }
    }
    twx_machine_destroy(machine);
    if (!seen_dummy) {
        return mismatch("cpu_access", "trace_dummy");
    }
    if (!seen_rmw || !seen_indexed_rmw) {
        return mismatch("cpu_access", "trace_rmw");
    }
    return true;
}

static void build_sampler(uint8_t *image, size_t banks)
{
    static const uint8_t code[] = {
        0xadu, 0x00u, 0xffu, /* F000: LDA $FF00 */
        0x85u, 0x80u,        /* F003: STA $80 */
        0x4cu, 0x00u, 0xf0u  /* F005: JMP $F000 */
    };
    size_t bank;

    memset(image, 0xeau, banks * BANK_SIZE);
    for (bank = 0u; bank < banks; ++bank) {
        uint8_t *base = image + bank * BANK_SIZE;

        memcpy(base, code, sizeof(code));
        base[0x0f00u] = (uint8_t)(0xa0u + bank);
        base[0x0ffcu] = 0x00u;
        base[0x0ffdu] = 0xf0u;
    }
}

static bool run_both(twx_machine *a, twx_machine *b, uint64_t clocks)
{
    const twx_input input = {0};
    twx_output_buffers none = {NULL, 0u, 0u};
    twx_advance_result ra;
    twx_advance_result rb;

    return twx_machine_advance(a, &input, clocks, &none, &ra) == TWX_OK &&
           twx_machine_advance(b, &input, clocks, &none, &rb) == TWX_OK;
}

static bool case_inspection(void)
{
    static uint8_t image[2u * BANK_SIZE];
    static uint8_t other[MAX_ROM + 1u];
    twx_machine *subject;
    twx_machine *control;
    twx_cartridge_info info;
    twx_profile_info profile;
    twx_bus_trace_record record;
    uint8_t ram[128];
    const twx_input input = {0};
    twx_output_buffers none = {NULL, 0u, 0u};
    twx_advance_result result;
    size_t i;
    bool ok;

    build_sampler(image, 2u);
    subject = load_machine(TWX_CART_BANKED_F8_8K, image, sizeof(image));
    control = load_machine(TWX_CART_BANKED_F8_8K, image, sizeof(image));
    if (subject == NULL || control == NULL) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return mismatch("inspection", "setup");
    }
    memset(other, 0xeau, sizeof(other));
    ok = run_both(subject, control, 90u);
    (void)twx_bus_read(subject, 0x1ff8u);
    (void)twx_bus_read(control, 0x1ff8u);
    ok = ok && run_both(subject, control, 30u);
    if (!ok || twx_test_cartridge_bank(subject) != 0u) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return mismatch("inspection", "setup");
    }

    /* Inspection, subject only. */
    (void)twx_machine_read_riot_ram(subject, 0u, ram, sizeof(ram));
    (void)twx_machine_read_riot_ram(subject, 5u, ram, 3u);
    (void)twx_machine_read_riot_ram(subject, 127u, ram, 1u);
    (void)twx_machine_read_riot_ram(subject, 120u, ram, 9u);
    for (i = 0u; i < BOARD_COUNT; ++i) {
        (void)twx_cartridge_get_info(boards[i].id, &info);
    }
    (void)twx_cartridge_get_info((twx_cartridge_id)99, &info);
    (void)twx_profile_get(TWX_PROFILE_NTSC_DIAGNOSTIC, &profile);
    (void)twx_test_trace_count(subject);
    (void)twx_test_trace_get(subject, 0u, &record);
    (void)twx_test_trace_get(subject, 5u, &record);
    (void)twx_test_trace_get(subject, 100000u, &record);
    twx_test_trace_clear(subject);
    (void)twx_cartridge_validate(TWX_CART_BANKED_F8_8K, image, sizeof(image));
    (void)twx_cartridge_validate(TWX_CART_BANKED_F4_32K, image, sizeof(image));
    (void)twx_machine_load_cartridge(subject, TWX_CART_BANKED_F8_8K, other,
                                     sizeof(image) - 1u);
    (void)twx_machine_load_cartridge(subject, TWX_CART_BANKED_F8_8K, other,
                                     sizeof(image) + 1u);
    (void)twx_machine_load_cartridge(subject, TWX_CART_UNBANKED_4K, other,
                                     sizeof(image));
    (void)twx_machine_load_cartridge(subject, TWX_CART_BANKED_F8_8K, other,
                                     SIZE_MAX);
    (void)twx_machine_load_cartridge(subject, (twx_cartridge_id)99, other,
                                     sizeof(image));
    (void)twx_machine_load_cartridge(subject, TWX_CART_BANKED_F8_8K, NULL,
                                     sizeof(image));
    (void)twx_machine_advance(subject, &input, 0u, &none, &result);
    (void)twx_machine_advance(subject, &input,
                              (uint64_t)TWX_MAX_ADVANCE_COLOR_CLOCKS + 1u,
                              &none, &result);
    if (control_is("inspection_switch")) {
        /* An inspector that touches the bus: second hotspot selects bank 1. */
        (void)twx_bus_read(subject, 0x1ff9u);
    }
    twx_test_trace_clear(subject);
    twx_test_trace_clear(control);

    if (twx_test_cartridge_bank(subject) != 0u ||
        twx_test_cartridge_bank(control) != 0u) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return mismatch("inspection", "bank");
    }
    if (memcmp(subject, control, sizeof(*subject)) != 0) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return mismatch("inspection", "machine");
    }
    ok = run_both(subject, control, 60u) &&
         twx_machine_read_riot_ram(subject, 0u, ram, 128u) == TWX_OK;
    {
        uint8_t ram_control[128];

        ok = ok &&
             twx_machine_read_riot_ram(control, 0u, ram_control, 128u) ==
                 TWX_OK &&
             memcmp(ram, ram_control, sizeof(ram)) == 0;
    }
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok ? true : mismatch("inspection", "machine");
}

/* Emulator policy, not a physical claim: on the cycle that touches a hotspot
 * the byte returned (and traced) is the newly selected bank's byte. This is
 * the only test that pins it. */
static bool case_cycle_value(void)
{
    static uint8_t image[2u * BANK_SIZE];
    twx_machine *machine;
    twx_bus_trace_record record;
    const uint8_t expected_first = control_is("cycle_value") ? 0x7eu : 0x3cu;
    uint8_t value;

    memset(image, 0xeau, sizeof(image));
    image[0x0ff8u] = 0x3cu;
    image[0x0ff9u] = 0x42u;
    image[BANK_SIZE + 0x0ff8u] = 0x7eu;
    image[BANK_SIZE + 0x0ff9u] = 0x5du;
    machine = load_machine(TWX_CART_BANKED_F8_8K, image, sizeof(image));
    if (machine == NULL || !bank_is(machine, 1u)) {
        twx_machine_destroy(machine);
        return mismatch("cycle_value", "setup");
    }
    twx_test_trace_clear(machine);
    value = twx_bus_read(machine, 0x1ff8u);
    if (value != expected_first || !bank_is(machine, 0u) ||
        !twx_test_trace_get(machine, 0u, &record) ||
        record.value != expected_first || record.write) {
        twx_machine_destroy(machine);
        return mismatch("cycle_value", "value");
    }
    value = twx_bus_read(machine, 0x1ff9u);
    if (value != 0x5du || !bank_is(machine, 1u)) {
        twx_machine_destroy(machine);
        return mismatch("cycle_value", "value");
    }
    twx_test_trace_clear(machine);
    twx_bus_write(machine, 0x1ff8u, 0xb4u);
    if (!bank_is(machine, 0u) || !twx_test_trace_get(machine, 0u, &record) ||
        !record.write || record.value != 0xb4u ||
        machine->cartridge[0x0ff8u] != 0x3cu ||
        machine->cartridge[BANK_SIZE + 0x0ff8u] != 0x7eu) {
        twx_machine_destroy(machine);
        return mismatch("cycle_value", "value");
    }
    twx_machine_destroy(machine);
    return true;
}

static bool same_cpu(const twx_machine *a, const twx_machine *b)
{
    return a->accumulator == b->accumulator && a->x_register == b->x_register &&
           a->y_register == b->y_register && a->status == b->status &&
           a->stack_pointer == b->stack_pointer &&
           a->program_counter == b->program_counter &&
           a->cpu_stage == b->cpu_stage &&
           a->cpu_cycle_count == b->cpu_cycle_count;
}

static bool same_riot(const twx_machine *a, const twx_machine *b)
{
    return memcmp(a->riot_ram, b->riot_ram, sizeof(a->riot_ram)) == 0 &&
           a->riot_timer_value == b->riot_timer_value &&
           a->riot_timer_prescale == b->riot_timer_prescale &&
           a->riot_timer_phase == b->riot_timer_phase &&
           a->riot_timer_running == b->riot_timer_running &&
           a->riot_port_a_latch == b->riot_port_a_latch &&
           a->riot_port_b_latch == b->riot_port_b_latch;
}

static const char *refusal_diff(const twx_machine *s, const twx_machine *c)
{
    if (s->cart_state.bank != c->cart_state.bank ||
        s->cart_state.bank != 0u ||
        s->cart_state.bank_offset != c->cart_state.bank_offset) {
        return "bank";
    }
    if (memcmp(s->cartridge, c->cartridge, sizeof(s->cartridge)) != 0) {
        return "image";
    }
    if (!same_cpu(s, c)) {
        return "cpu";
    }
    if (!same_riot(s, c)) {
        return "riot";
    }
    if (memcmp(s->tia_registers, c->tia_registers,
               sizeof(s->tia_registers)) != 0) {
        return "tia";
    }
    if (s->guest_color_clock != c->guest_color_clock) {
        return "clock";
    }
    if (memcmp(s, c, sizeof(*s)) != 0) {
        return "session";
    }
    return NULL;
}

static bool case_refusal_bank(void)
{
    static uint8_t image[MAX_ROM];
    static uint8_t other[65537];
    static twx_av_sample sa[300];
    static twx_av_sample sb[300];
    const size_t sizes[BOARD_COUNT] = {4096u, 2048u, 8192u, 16384u, 32768u};
    size_t i;

    memset(other, 0xeau, sizeof(other));
    for (i = 0u; i < HOT_COUNT; ++i) {
        const hot_board *b = &hot_boards[i];
        twx_machine *subject;
        twx_machine *control;
        const twx_input input = {0};
        twx_output_buffers oa = {sa, 300u, 1u};
        twx_output_buffers ob = {sb, 300u, 1u};
        twx_advance_result ra;
        twx_advance_result rb;
        size_t candidates[3u + BOARD_COUNT];
        twx_status status[8u + BOARD_COUNT];
        size_t n = 0u;
        size_t k;
        const char *diff = NULL;
        bool first = true;

        build_sampler(image, b->size / BANK_SIZE);
        subject = load_machine(b->id, image, b->size);
        control = load_machine(b->id, image, b->size);
        if (subject == NULL || control == NULL ||
            !run_both(subject, control, 90u)) {
            twx_machine_destroy(subject);
            twx_machine_destroy(control);
            return mismatch("refusal_bank", "setup");
        }
        go_bank(subject, b, 0u);
        go_bank(control, b, 0u);
        if (!run_both(subject, control, 60u) ||
            twx_test_cartridge_bank(subject) != 0u) {
            twx_machine_destroy(subject);
            twx_machine_destroy(control);
            return mismatch("refusal_bank", "setup");
        }
        candidates[n++] = b->size - 1u;
        candidates[n++] = b->size + 1u;
        candidates[n++] = SIZE_MAX;
        for (k = 0u; k < BOARD_COUNT; ++k) {
            if (sizes[k] != b->size) {
                candidates[n++] = sizes[k];
            }
        }
        for (k = 0u; k < n + 2u && diff == NULL; ++k) {
            twx_status got;
            twx_status want = TWX_INVALID_IMAGE_SIZE;

            if (k < n) {
                got = twx_machine_load_cartridge(subject, b->id, other,
                                                 candidates[k]);
            } else if (k == n) {
                got = twx_machine_load_cartridge(
                    subject, (twx_cartridge_id)99, other, b->size);
                want = TWX_UNSUPPORTED_CARTRIDGE;
            } else {
                got = twx_machine_load_cartridge(subject, b->id, NULL,
                                                 b->size);
                want = TWX_INVALID_ARGUMENT;
            }
            status[k] = got;
            if (got != want) {
                diff = "status";
                break;
            }
            if (first && control_is("refusal_bank_reset")) {
                twx_cartridge_restart(subject);
            }
            first = false;
            diff = refusal_diff(subject, control);
        }
        (void)status;
        if (diff == NULL) {
            memset(sa, 0xa5, sizeof(sa));
            memset(sb, 0xa5, sizeof(sb));
            if (twx_machine_advance(subject, &input, 300u, &oa, &ra) !=
                    TWX_OK ||
                twx_machine_advance(control, &input, 300u, &ob, &rb) !=
                    TWX_OK ||
                ra.samples_written != rb.samples_written ||
                memcmp(sa, sb, sizeof(sa)) != 0 ||
                memcmp(subject->riot_ram, control->riot_ram,
                       sizeof(subject->riot_ram)) != 0) {
                diff = "session";
            }
        }
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        if (diff != NULL) {
            return mismatch("refusal_bank", diff);
        }
    }
    return true;
}

typedef struct case_entry {
    const char *name;
    bool (*run)(void);
} case_entry;

static const case_entry cases[] = {
    {"tracer", case_tracer},
    {"info", case_info},
    {"extents", case_extents},
    {"hotspots", case_hotspots},
    {"policy", case_policy},
    {"cpu_access", case_cpu_access},
    {"inspection", case_inspection},
    {"cycle_value", case_cycle_value},
    {"refusal_bank", case_refusal_bank}
};

int main(int argc, char **argv)
{
    const char *selected = NULL;
    size_t index;

    for (int arg = 1; arg < argc; ++arg) {
        if (strncmp(argv[arg], "--case=", 7u) == 0) {
            selected = argv[arg] + 7;
        } else if (strncmp(argv[arg], "--control=", 10u) == 0) {
            g_control = argv[arg] + 10;
        } else {
            return 2;
        }
    }
    if (selected == NULL) {
        return 2;
    }
    for (index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        if (strcmp(cases[index].name, selected) == 0) {
            bool passed;

            (void)puts("TAP version 13");
            (void)puts("1..1");
            (void)printf("# source-sha256: %s\n", TWX_BANKED_SOURCE_SHA256);
            passed = cases[index].run();
            (void)printf("%s 1 - %s\n", passed ? "ok" : "not ok", selected);
            return passed ? 0 : 1;
        }
    }
    return 2;
}
