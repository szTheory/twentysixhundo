#include "internal/twx_internal.h"
#include "../fixtures/snapshot_continue_fixture.h"
#include "../fixtures/snapshot_wire_expectations.h"
#include "../fixtures/sc_guest.h"
#include "../fixtures/e0_guest.h"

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

/* Independently enumerated public metadata expectations. */
static const board_expect metadata_boards[] = {
    {(twx_cartridge_id)0, 0, "unbanked-4k", 4096u, 1u, 0u, 0x0fffu},
    {(twx_cartridge_id)1, 1, "unbanked-2k", 2048u, 1u, 0u, 0x07ffu},
    {(twx_cartridge_id)2, 2, "f8-8k", 8192u, 2u, 0u, 0x0fffu},
    {(twx_cartridge_id)3, 3, "f6-16k", 16384u, 4u, 0u, 0x0fffu},
    {(twx_cartridge_id)4, 4, "f4-32k", 32768u, 8u, 0u, 0x0fffu},
    {TWX_CART_BANKED_F8SC_8K, 5, "f8sc-8k", 8192u, 2u, 128u, 0x0fffu},
    {TWX_CART_BANKED_F6SC_16K, 6, "f6sc-16k", 16384u, 4u, 128u, 0x0fffu},
    {TWX_CART_BANKED_F4SC_32K, 7, "f4sc-32k", 32768u, 8u, 128u, 0x0fffu},
    {TWX_CART_BANKED_E0_8K, 8, "e0-8k", 8192u, 8u, 0u, 0x0fffu}
};
#define METADATA_COUNT (sizeof(metadata_boards) / sizeof(metadata_boards[0]))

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

/* Frozen on the archived pre-phase core. Hash only explicitly serialized
 * observations, not C structure padding or host pointers. */
typedef struct parity_reference { const char *av, *trace, *snapshot, *tail; } parity_reference;
static const parity_reference parity_references[15] = {
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "bf354d38e7472964f13ca045b1431f75c553cb95e9138d760881c2cef614fabb", "e254c066296d369f58f827385a21350beeb8f0e82512f28cd4ea90fa01536e22", "98ee6c19299074370fa10007e0c5cf0d1e2a298d2d422f5b01536d8548687bf8"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "bf354d38e7472964f13ca045b1431f75c553cb95e9138d760881c2cef614fabb", "991f2152b956d8a49305ca7216d8215e39588829d73c1991be0767c6c9c9e846", "21c5714567eb5aabdea73583fbb698e7ac8dd105e0d3ba3156b3278ed7470a4c"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "bf354d38e7472964f13ca045b1431f75c553cb95e9138d760881c2cef614fabb", "98dc87c268a48f273afd7895037e5b9523f55444ef3a15dd08d79ca6f2fed9a4", "89f94f8433ae4a09808b80ec0930b026f74c4ea213a80ac3b21fbe4bca4a8f19"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "3f078e22c82bd054fc5ff1311fb45b03110ed1627b3cb112e6c90c892a3ef2f7", "f2d59d51eef4bc8266ea1052e07573f1eb57475a44c48fd9855fbbab7a37adcb", "d7ad2411eacbc262b33c2255fab6dd7710856d55398a564cca7ccbabf4c08572"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "3f078e22c82bd054fc5ff1311fb45b03110ed1627b3cb112e6c90c892a3ef2f7", "5bb7daf0e7be288589b0027d58fee5450d13a242c1b86fd696ab487f0158806c", "3f14ee1d71acc109a9eee235e53fee58cf5081fdf62b0902e3f045863cdee30a"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "3f078e22c82bd054fc5ff1311fb45b03110ed1627b3cb112e6c90c892a3ef2f7", "47f3f794a5f72cd239500403812eb0b34de90d10cb12f93a6421730ba7d098e5", "66ab5f363e40485ed74abdc23346525c043c38b4963c1c811475bf371b44b131"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "59cba255aab0582c99ebf7a9156bf65cf67a278ba6db9c9720f56ce5e2ebb60f", "ad215bc85c7d33e5db6c747f3f7fb8980358f807ff6f0293ed17e8a90492f8d9", "fd4cbbe7b5396ff7db93fe44ea58193644f3d401dd318fcaf0a0d3d29a0a092c"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "59cba255aab0582c99ebf7a9156bf65cf67a278ba6db9c9720f56ce5e2ebb60f", "bbfaa4de3779f942b20e62369bbe70f244a716d4c3f4311d5fd794df0116ef02", "eeafc169b29456194827217c2ae48d99b9f2618bebaa7233a996acfe1d2d6793"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "59cba255aab0582c99ebf7a9156bf65cf67a278ba6db9c9720f56ce5e2ebb60f", "3c0a5294c322f2b9ae0f19a7008a95f19ba02762c7cfb353b1c4cc2d057a446b", "696129c4f7206cd5739dcdf6d75061494e3db30c7c51faa71e00daa0e3a95315"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "cde23281a21b3a3f99f004d4ed6b931a705a15f68675cede150987b86dcabeec", "5b590592ecbf757f440b7c4fc47970563948317b5a785635799055ab389468b6", "07e35301b870756980e217473f45a45034c349462be4522cda8a615be9cdc907"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "cde23281a21b3a3f99f004d4ed6b931a705a15f68675cede150987b86dcabeec", "1546f68dab6f8d1b6cc2ba5de7bcd321474e077d49d46e244f327cec74b896b6", "e9304580f5ea4c21b32cd8b9319bad5abe7864edcc87b722c5456ab04fd79608"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "cde23281a21b3a3f99f004d4ed6b931a705a15f68675cede150987b86dcabeec", "b0d17fb7a17ef3d8c57585b177fb15c0631a1ee1f8285e10ce4f43d65f76a00b", "07189cc5e9e36362ead4cad42447b0c93461c5946c59d0277918c53aeb57538a"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "dfbf14f98ae73d7d8f8d45b778f9d44bbcbdd502fac91afdd41152c68fe3fdb6", "d78609ae15730a3e80c379acda8daeb1e45d4a2d490a0f42e7e08d847bb12533", "6040aed85efe4ef50537e36329db5e944e01e5500e2565e9c1f55d9ae6c687d3"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "dfbf14f98ae73d7d8f8d45b778f9d44bbcbdd502fac91afdd41152c68fe3fdb6", "7e097bfd1bf8e46a4b359c8d42ec7ea374fe55604aa2ebf397b87444d55c0496", "0c3a34d3b884b4ee5edb0fc155e70fde48b5050b30a4a064c54853aad773382d"},
    {"79d2cc551d52084e05bebeb17012ee71cc9b33c751fc004fc4406793edb9da83", "dfbf14f98ae73d7d8f8d45b778f9d44bbcbdd502fac91afdd41152c68fe3fdb6", "eeb49501d8adfdfbd60e9bc3daaa8589a2dbcf486f9439b84b5234487cd7ff95", "9a628f4167eb99699389fceeed9d405a252bb4aff1192f00c7693bd3b3099eae"},
};
static bool parity_digest(const char *field, const uint8_t *bytes, size_t size, const char *expected)
{
    static const char hex[] = "0123456789abcdef";
    uint8_t digest[32]; char actual[65]; size_t i;
    twx_sha256(bytes, size, digest);
    for (i = 0; i < 32; ++i) { actual[i*2] = hex[digest[i] >> 4]; actual[i*2+1] = hex[digest[i] & 15]; }
    actual[64] = '\0';
    return strcmp(actual, expected) == 0 || mismatch("legacy_parity", field);
}
/* The archived-core bus sequence includes hotspot neighbors and 13-bit
 * mirrors, an A12-clear access, the 2 KiB mirror and lifecycle operations. */
static bool parity_bus(twx_machine *m, size_t board, const uint8_t *image, size_t size)
{
    static const uint16_t first[] = {0x1ff8u, 0x1ff8u, 0x1ff8u, 0x1ff6u, 0x1ff4u};
    static const size_t count[] = {2u, 2u, 2u, 4u, 8u};
    static const char *const expected[] = {
        "9d86ed1d6b56e7dbcf8d22e21341f50acbf9cf7691ab4c066a8b41de700f9a6c",
        "8be5c74f9ed5bee83f9c31a1575ba980cc97224be4c924390511806ea39a45f2",
        "67d557492574b8b96a5e7e82f1000fd653c776f16b9f247e9787f01bc31d8f07",
        "88da3bbffd189efbe8b5d827dcb22ab4ad2078030fdce4e33eb7f793295d9c64",
        "f032e38d54cdc616d6c91ab577652f82f3320e8227c5d3c5f2e1093e566104f0"
    };
    uint8_t bytes[512], before[692], after[692];
    size_t i, k = 0u, written;
    if (twx_machine_load_cartridge(m, boards[board].id, image, size) != TWX_OK)
        return mismatch("legacy_parity", "bus_load");
    for (i = 0; i < count[board] + 2; ++i) {
        uint16_t address = (uint16_t)(first[board] - 1u + i);
        bytes[k++] = twx_bus_read(m, address);
        bytes[k++] = m->cart_state.bank;
        twx_bus_write(m, (uint16_t)(address | 0xe000u), 0x5au);
        bytes[k++] = m->cart_state.bank;
    }
    (void)twx_bus_read(m, 0x0ff8u);
    bytes[k++] = m->cart_state.bank;
    bytes[k++] = twx_bus_read(m, 0x1000u);
    bytes[k++] = twx_bus_read(m, 0x1800u);
    if (board >= 2u) (void)twx_bus_read(m, first[board]);
    if (twx_machine_save_snapshot(m, before, sizeof(before), &written) != TWX_OK ||
        written != sizeof(before) ||
        twx_machine_load_cartridge(m, boards[board].id, image, size - 1u) != TWX_INVALID_IMAGE_SIZE ||
        twx_machine_save_snapshot(m, after, sizeof(after), &written) != TWX_OK ||
        written != sizeof(after) || memcmp(before, after, sizeof(before)) != 0)
        return mismatch("legacy_parity", "refused_load");
    bytes[k++] = m->cart_state.bank;
    if (twx_machine_reset(m) != TWX_OK) return mismatch("legacy_parity", "reset");
    bytes[k++] = m->cart_state.bank;
    if (twx_machine_load_cartridge(m, boards[board].id, image, size) != TWX_OK)
        return mismatch("legacy_parity", "reload");
    bytes[k++] = m->cart_state.bank;
    return parity_digest("bus", bytes, k, expected[board]);
}

static bool parity_case(size_t board, size_t profile)
{
    uint8_t image[MAX_ROM], wire[692], restored_wire[692], tail1[692], tail2[692];
    uint8_t historical[562], historical_tail[562];
    uint8_t avbytes[973 * 4], trace[4096 * 13];
    twx_av_sample av[973], a[60], b[60];
    const twx_input input = {0};
    twx_machine *m = NULL, *r = NULL;
    twx_advance_result ar, br;
    twx_output_buffers o = {av, 973, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_output_buffers oa = {a, 60, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_output_buffers ob = {b, 60, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    const parity_reference *ref = &parity_references[board * 3 + profile];
    size_t n, i, k, written; bool ok = false;
    n = twx_make_snapshot_continue_fixture(boards[board].id, image, sizeof(image));
    if (n != boards[board].size ||
        twx_machine_create((twx_profile_id)profile, &m) != TWX_OK ||
        twx_machine_create((twx_profile_id)profile, &r) != TWX_OK ||
        twx_machine_load_cartridge(m, boards[board].id, image, n) != TWX_OK ||
        twx_machine_load_cartridge(r, boards[board].id, image, n) != TWX_OK ||
        twx_machine_advance(m, &input, 973, &o, &ar) != TWX_OK ||
        ar.consumed_color_clocks != 973 || ar.observed_frame_boundaries != 1 || ar.samples_written != 973 ||
        twx_machine_save_snapshot(m, wire, sizeof(wire), &written) != TWX_OK || written != sizeof(wire) ||
        twx_machine_restore_snapshot(r, wire, sizeof(wire)) != TWX_OK ||
        twx_machine_save_snapshot(r, restored_wire, sizeof(restored_wire), &written) != TWX_OK ||
        written != sizeof(wire) || memcmp(wire, restored_wire, sizeof(wire)) != 0 ||
        wire[371] != m->cart_state.bank || !snapshot65_project(historical, wire, (unsigned)profile)) { mismatch("legacy_parity", "setup_restore"); goto done; }
    for (i = 0; i < 973; ++i) {
        avbytes[4*i] = av[i].color_code; avbytes[4*i+1] = av[i].video_flags;
        avbytes[4*i+2] = av[i].audio_channel_0; avbytes[4*i+3] = av[i].audio_channel_1;
    }
    k = 0;
    for (i = 0; i < twx_test_trace_count(m); ++i) {
        twx_bus_trace_record tr; unsigned j;
        if (!twx_test_trace_get(m, i, &tr)) { mismatch("legacy_parity", "trace_read"); goto done; }
        for (j = 0; j < 8; ++j) trace[k++] = (uint8_t)(tr.cycle >> (8*j));
        trace[k++] = (uint8_t)tr.address; trace[k++] = (uint8_t)(tr.address >> 8);
        trace[k++] = tr.value; trace[k++] = (uint8_t)tr.device; trace[k++] = (uint8_t)tr.write;
    }
    if (m->test_trace_overflow ||
        twx_machine_advance(m, &input, 60, &oa, &ar) != TWX_OK ||
        twx_machine_advance(r, &input, 60, &ob, &br) != TWX_OK ||
        ar.samples_written != 60 || br.samples_written != 60 ||
        memcmp(a, b, sizeof(a)) != 0 ||
        twx_machine_save_snapshot(m, tail1, sizeof(tail1), &written) != TWX_OK ||
        twx_machine_save_snapshot(r, tail2, sizeof(tail2), &written) != TWX_OK ||
        memcmp(tail1, tail2, sizeof(tail1)) != 0 || tail1[371] != m->cart_state.bank ||
        !snapshot65_project(historical_tail, tail1, (unsigned)profile)) { mismatch("legacy_parity", "continuation"); goto done; }
    if (control_is("frame_byte")) avbytes[0] ^= 1;
    if (control_is("trace_value")) trace[10] ^= 1;
    if (control_is("snapshot_byte")) historical[0] ^= 1;
    ok = parity_digest("frame", avbytes, sizeof(avbytes), ref->av) &&
         parity_digest("trace", trace, k, ref->trace) &&
         parity_digest("snapshot", historical, sizeof(historical), ref->snapshot) &&
         parity_digest("tail", historical_tail, sizeof(historical_tail), ref->tail) &&
         parity_bus(m, board, image, n);
    if (ok) printf("# LEGACY_PARITY board=%zu profile=%zu boundary=1 samples=973 snapshot=562\n", board, profile);
done:
    twx_machine_destroy(m); twx_machine_destroy(r); return ok;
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

static bool case_e0_tracer(void)
{
    uint8_t image[8192], output[692];
    twx_machine *m = NULL;
    twx_status status;
    size_t bank, size = 999u, written = 99u;
    bool ok = false;

    for (bank = 0; bank < 8; ++bank)
        memset(image + bank * 1024u, (int)(0x40u + bank), 1024u);
    image[7u * 1024u + 0x3fcu] = 0x34u;
    image[7u * 1024u + 0x3fdu] = 0xfcu;
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &m) != TWX_OK)
        return mismatch("e0_tracer", "create");
    status = twx_machine_load_cartridge(m, TWX_CART_BANKED_E0_8K, image, sizeof(image));
    if (status != TWX_OK) {
        if (status == TWX_UNSUPPORTED_CARTRIDGE)
            puts("# E0_LOAD_RED expected=TWX_OK actual=TWX_UNSUPPORTED_CARTRIDGE");
        mismatch("e0_tracer", "load");
        goto done;
    }
    if (twx_bus_read(m, 0x1000u) != 0x44u || twx_bus_read(m, 0x1400u) != 0x45u ||
        twx_bus_read(m, 0x1800u) != 0x46u || twx_bus_read(m, 0x1c00u) != 0x47u ||
        twx_bus_read(m, 0x1ffcu) != 0x34u || twx_bus_read(m, 0x1ffdu) != 0xfcu) {
        mismatch("e0_tracer", "startup"); goto done;
    }
    if (twx_bus_read(m, 0x1fe7u) != 0x47u || twx_bus_read(m, 0x1000u) != 0x47u) {
        mismatch("e0_tracer", "read_switch"); goto done;
    }
    twx_bus_write(m, 0x1fe9u, 0xa5u);
    if (m->bus_latch != 0xa5u || twx_bus_read(m, 0x1400u) != 0x41u) {
        mismatch("e0_tracer", "write_switch"); goto done;
    }
    memset(output, 0xa5, sizeof(output));
    if (twx_machine_snapshot_size(m, &size) != TWX_OK || size != sizeof(output)) {
        mismatch("e0_tracer", "snapshot_size"); goto done;
    }
    if (twx_machine_save_snapshot(m, output, sizeof(output), &written) != TWX_OK ||
        written != sizeof(output) || output[371] != 7u || output[690] != 1u || output[691] != 6u) {
        mismatch("e0_tracer", "snapshot_save"); goto done;
    }
    if (twx_machine_reset(m) != TWX_OK || twx_bus_read(m, 0x1000u) != 0x44u ||
        twx_bus_read(m, 0x1400u) != 0x45u || twx_bus_read(m, 0x1800u) != 0x46u ||
        twx_bus_read(m, 0x1c00u) != 0x47u || twx_bus_read(m, 0x1ffcu) != 0x34u ||
        twx_bus_read(m, 0x1ffdu) != 0xfcu) {
        mismatch("e0_tracer", "reset"); goto done;
    }
    puts("# E0_TRACER_PASS startup=456 fixed=7 reset=456");
    ok = true;
done:
    twx_machine_destroy(m);
    return ok;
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
    if (ok) {
        size_t board, profile;
        for (board = 0u; board < BOARD_COUNT; ++board) {
            for (profile = 0u; profile < 3u; ++profile) {
                if (!parity_case(board, profile)) return false;
            }
        }
        (void)puts("# LEGACY_PARITY_PASS boards=5 profiles=3 cases=15");
        (void)puts("# SNAPSHOT65_PARITY_PASS projected=15 current=692");
    }
    return ok;
}

/* Split-port observations use distinct hidden ROM bytes and a reset vector
 * outside the RAM window. Addresses deliberately exercise 13-bit mirrors. */
static const struct sc_board_row {
    twx_cartridge_id sc, parent;
    size_t size, banks;
    uint16_t first;
} sc_boards[] = {
    {TWX_CART_BANKED_F8SC_8K, TWX_CART_BANKED_F8_8K, 8192u, 2u, 0x1ff8u},
    {TWX_CART_BANKED_F6SC_16K, TWX_CART_BANKED_F6_16K, 16384u, 4u, 0x1ff6u},
    {TWX_CART_BANKED_F4SC_32K, TWX_CART_BANKED_F4_32K, 32768u, 8u, 0x1ff4u}
};

/* Check each individual bus observation, clearing before the access so the
 * bounded trace cannot silently overflow during the exhaustive sweep. */
static bool sc_access(twx_machine *m, uint16_t address, bool write,
                      uint8_t driven, uint8_t expected)
{
    twx_bus_trace_record record;
    uint8_t actual;
    twx_test_trace_clear(m);
    if (write) {
        twx_bus_write(m, address, driven);
        actual = driven;
    } else {
        actual = twx_bus_read(m, address);
    }
    return actual == expected && m->bus_latch == expected &&
        !m->test_trace_overflow && twx_test_trace_count(m) == 1u &&
        twx_test_trace_get(m, 0u, &record) &&
        record.address == (address & 0x1fffu) &&
        record.device == TWX_BUS_CARTRIDGE && record.write == write &&
        record.value == expected;
}

static uint8_t e0_pattern(unsigned bank, unsigned offset)
{
    return (uint8_t)(bank * 29u + offset * 17u + (offset >> 4u));
}

static bool e0_state(const twx_machine *m, const uint8_t banks[3])
{
    return m->cart_state.bank == banks[0] && m->cart_state.selectors[0] == banks[1] &&
        m->cart_state.selectors[1] == banks[2] &&
        m->cart_state.bank_offset == (uint16_t)(banks[0] * 1024u);
}

static void e0_set(twx_machine *m, const uint8_t banks[3])
{
    twx_bus_write(m, (uint16_t)(0x1fe0u + banks[0]), 0u);
    twx_bus_write(m, (uint16_t)(0x1fe8u + banks[1]), 0u);
    twx_bus_write(m, (uint16_t)(0x1ff0u + banks[2]), 0u);
}

static bool case_e0_matrix(void)
{
    static uint8_t image[8192];
    static twx_machine before;
    const uint16_t first[] = {0x1fe0u, 0x1fe8u, 0x1ff0u};
    const uint8_t startup[] = {4u, 5u, 6u};
    twx_machine *m = NULL, *twin = NULL;
    size_t bank, off, slot, alias, direction, profile;
    const char *field = "create";
    bool ok = false;
    for (bank = 0; bank < 8u; ++bank)
        for (off = 0; off < 1024u; ++off)
            image[bank * 1024u + off] = e0_pattern((unsigned)bank, (unsigned)off);
    for (profile = 0; profile < 3u; ++profile) {
        if (twx_machine_create((twx_profile_id)profile, &m) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &twin) != TWX_OK ||
            twx_machine_load_cartridge(m, TWX_CART_BANKED_E0_8K, image, sizeof(image)) != TWX_OK ||
            twx_machine_load_cartridge(twin, TWX_CART_BANKED_E0_8K, image, sizeof(image)) != TWX_OK)
            goto done;
        field = "startup";
        if (!e0_state(m, startup)) goto done;
        {
            static const size_t invalid_sizes[] = {0u, 8191u, 8193u, SIZE_MAX};
            size_t i;
            for (i = 0; i < sizeof(invalid_sizes) / sizeof(invalid_sizes[0]); ++i) {
                memcpy(&before, m, sizeof(before));
                field = "initial_refusal";
                if (twx_machine_load_cartridge(m, TWX_CART_BANKED_E0_8K, image, invalid_sizes[i]) != TWX_INVALID_IMAGE_SIZE ||
                    memcmp(m, &before, sizeof(before)) != 0) goto done;
            }
            memcpy(&before, m, sizeof(before));
            if (twx_machine_load_cartridge(NULL, TWX_CART_BANKED_E0_8K, image, sizeof(image)) != TWX_INVALID_ARGUMENT ||
                twx_machine_load_cartridge(m, TWX_CART_BANKED_E0_8K, NULL, sizeof(image)) != TWX_INVALID_ARGUMENT ||
                twx_machine_load_cartridge(m, (twx_cartridge_id)9, image, sizeof(image)) != TWX_UNSUPPORTED_CARTRIDGE ||
                memcmp(m, &before, sizeof(before)) != 0) goto done;
        }
        for (slot = 0; slot < 3u; ++slot) for (bank = 0; bank < 8u; ++bank)
          for (alias = 0; alias < 8u; ++alias) for (direction = 0; direction < 2u; ++direction) {
            uint8_t banks[] = {1u, 3u, 5u};
            uint16_t address = (uint16_t)(first[slot] + bank + alias * 0x2000u);
            uint8_t driven = 0xb6u;
            banks[slot] = (uint8_t)((bank + 1u) & 7u);
            e0_set(m, banks);
            field = "preselect";
            if (!e0_state(m, banks)) goto done;
            field = "selector_access";
            if (!sc_access(m, address, direction != 0u, driven,
                           direction ? driven : e0_pattern(7u, address & 0x3ffu))) goto done;
            banks[slot] = (uint8_t)bank;
            field = "selector_state";
            if (!e0_state(m, banks)) goto done;
            for (off = 0; off < 4u; ++off) {
                uint8_t expected = e0_pattern(off == 3u ? 7u : banks[off], 0x155u);
                field = "window";
                if (!sc_access(m, (uint16_t)(0x1155u + off * 0x400u), false, 0u, expected)) goto done;
            }
          }
        for (slot = 0; slot < 3u; ++slot) for (bank = 0; bank < 8u; ++bank) {
            uint8_t banks[] = {1u, 3u, 5u}; banks[slot] = (uint8_t)bank; e0_set(m, banks);
            for (off = 0; off < 1024u; ++off) {
                field = "offset";
                if (!sc_access(m, (uint16_t)(0x1000u + slot * 1024u + off), false, 0u,
                               e0_pattern((unsigned)bank, (unsigned)off))) goto done;
            }
        }
        for (off = 0; off < 1024u; ++off) {
            field = "fixed_offset";
            if (!sc_access(m, (uint16_t)(0x1c00u + off), false, 0u,
                           e0_pattern(7u, (unsigned)off))) goto done;
        }
        for (off = 0; off < 4096u; ++off) {
            uint16_t physical = (uint16_t)(0x1000u + off);
            if (physical >= 0x1fe0u && physical <= 0x1ff7u) continue;
            for (alias = 0; alias < 8u; ++alias) for (direction = 0; direction < 2u; ++direction) {
                uint8_t banks[] = {2u, 4u, 6u};
                uint16_t address = (uint16_t)(physical + alias * 0x2000u);
                unsigned window = (unsigned)off / 1024u;
                uint8_t expected = direction ? 0xacu : e0_pattern(window == 3u ? 7u : banks[window], (unsigned)off & 1023u);
                e0_set(m, banks);
                field = "neighbor_access";
                if (!sc_access(m, address, direction != 0u, 0xacu, expected)) goto done;
                field = "neighbor_state";
                if (!e0_state(m, banks)) goto done;
            }
        }
        {
            uint8_t banks[] = {2u, 4u, 6u};
            e0_set(m, banks);
            (void)twx_bus_read(m, 0x1ff7u);
            banks[2] = 7u;
            field = "endpoint_1ff7";
            if (!e0_state(m, banks)) goto done;
            e0_set(m, (const uint8_t[]){2u, 4u, 6u});
            (void)twx_bus_read(m, 0x1ff8u);
            banks[2] = 6u;
            field = "endpoint_1ff8";
            if (!e0_state(m, banks)) goto done;
        }
        for (alias = 0; alias < 8u; ++alias) for (direction = 0; direction < 2u; ++direction) {
            twx_bus_trace_record record;
            uint8_t banks[] = {2u, 4u, 6u}; e0_set(m, banks); twx_test_trace_clear(m);
            if (direction) twx_bus_write(m, (uint16_t)(0x0080u + alias * 0x2000u), 0x5au);
            else (void)twx_bus_read(m, (uint16_t)(0x0080u + alias * 0x2000u));
            field = "a12_clear";
            if (!e0_state(m, banks) || m->test_trace_overflow || twx_test_trace_count(m) != 1u ||
                !twx_test_trace_get(m, 0u, &record) || record.device == TWX_BUS_CARTRIDGE ||
                record.write != (direction != 0u) || record.address != 0x0080u) goto done;
        }
        {
            static const size_t sizes[] = {0u, 8191u, 8193u, SIZE_MAX};
            uint8_t banks[] = {2u, 4u, 6u}; size_t i;
            if (twx_machine_reset(m) != TWX_OK || twx_machine_reset(twin) != TWX_OK) goto done;
            memset(m->test_trace_records, 0, sizeof(m->test_trace_records));
            memset(twin->test_trace_records, 0, sizeof(twin->test_trace_records));
            e0_set(m, banks); e0_set(twin, banks); twx_test_trace_clear(m); twx_test_trace_clear(twin);
            for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]) + 2u; ++i) {
                twx_status status, expected = TWX_INVALID_IMAGE_SIZE;
                memcpy(&before, m, sizeof(before));
                if (i < sizeof(sizes) / sizeof(sizes[0]))
                    status = twx_machine_load_cartridge(m, TWX_CART_BANKED_E0_8K, image, sizes[i]);
                else if (i == sizeof(sizes) / sizeof(sizes[0])) {
                    status = twx_machine_load_cartridge(m, TWX_CART_BANKED_E0_8K, NULL, sizeof(image)); expected = TWX_INVALID_ARGUMENT;
                } else {
                    status = twx_machine_load_cartridge(m, (twx_cartridge_id)9, image, sizeof(image)); expected = TWX_UNSUPPORTED_CARTRIDGE;
                }
                field = "refused_load";
                if (status != expected || memcmp(m, &before, sizeof(before)) != 0) goto done;
            }
            for (i = 0; i < 3u; ++i) {
                uint16_t address = (uint16_t)(0x1155u + i * 1024u);
                field = "refused_signature";
                if (twx_bus_read(m, address) != e0_pattern(banks[i], 0x155u) ||
                    twx_bus_read(twin, address) != e0_pattern(banks[i], 0x155u)) goto done;
            }
            {
                const twx_input input = {0}; twx_av_sample a[96], b[96];
                twx_output_buffers oa = {a, 96u, 1u}, ob = {b, 96u, 1u}; twx_advance_result ra, rb;
                field = "refused_continuation";
                if (twx_machine_advance(m, &input, 96u, &oa, &ra) != TWX_OK ||
                    twx_machine_advance(twin, &input, 96u, &ob, &rb) != TWX_OK ||
                    ra.samples_written != rb.samples_written || memcmp(a, b, ra.samples_written * sizeof(a[0])) != 0 ||
                    memcmp(m, twin, sizeof(*m)) != 0) goto done;
            }
        }
        field = "reset_reload";
        if (twx_machine_reset(m) != TWX_OK || !e0_state(m, startup) ||
            twx_machine_load_cartridge(m, TWX_CART_BANKED_E0_8K, image, sizeof(image)) != TWX_OK || !e0_state(m, startup)) goto done;
        twx_machine_destroy(m); m = NULL; twx_machine_destroy(twin); twin = NULL;
    }
    puts("# E0_MATRIX_PASS aliases=8 banks=8 selectors=3 directions=2"); ok = true;
done:
    twx_machine_destroy(m); twx_machine_destroy(twin);
    return ok || mismatch("e0_matrix", field);
}

static bool sc_exhaustive(twx_machine *m, const struct sc_board_row *board,
                          const uint8_t *image)
{
    size_t bank, index, alias, pass;
    uint8_t second_image[MAX_ROM];
    memcpy(second_image, image, board->size);
    for (bank = 0; bank < board->banks; ++bank)
        memset(second_image + bank * BANK_SIZE, 0xf1, 256u);
    /* A12-clear aliases must never be decoded as cartridge traffic. */
    for (alias = 0; alias < 8u; ++alias) {
        twx_bus_trace_record record;
        twx_test_trace_clear(m);
        (void)twx_bus_read(m, (uint16_t)(0x0080u + alias * 0x2000u));
        if (m->test_trace_overflow || twx_test_trace_count(m) != 1u ||
            !twx_test_trace_get(m, 0u, &record) ||
            record.device == TWX_BUS_CARTRIDGE)
            return mismatch("sc_ports", "a12_clear");
    }
    {
        twx_bus_trace_record record;
        uint8_t bank_before = m->cart_state.bank;
        twx_test_trace_clear(m);
        (void)twx_bus_read(m, 0x0fffu);
        if (!twx_test_trace_get(m, 0u, &record) ||
            record.device == TWX_BUS_CARTRIDGE ||
            m->cart_state.bank != bank_before || m->test_trace_overflow)
            return mismatch("sc_ports", "lower_window_neighbor");
    }
    for (pass = 0; pass < 2u; ++pass) {
        for (bank = 0; bank < board->banks; ++bank) {
            uint16_t hotspot = (uint16_t)(board->first + bank);
            uint8_t rom = image[bank * BANK_SIZE + (hotspot & 0xfffu)];
            if (!sc_access(m, hotspot, false, 0u, rom) ||
                m->cart_state.bank != bank ||
                !sc_access(m, (uint16_t)(board->first + ((bank + 1u) % board->banks)),
                           true, 0x39u, 0x39u) ||
                !sc_access(m, hotspot, true, 0xceu, 0xceu) ||
                m->cart_state.bank != bank) return mismatch("sc_ports", "hotspot");
            for (index = 0; index < 2u; ++index) {
                uint16_t neighbor = index == 0u ? (uint16_t)(board->first - 1u) :
                    (uint16_t)(board->first + board->banks);
                uint8_t value = image[bank * BANK_SIZE + (neighbor & 0xfffu)];
                if (!sc_access(m, neighbor, false, 0u, value) ||
                    m->cart_state.bank != bank ||
                    !sc_access(m, neighbor, true, 0x71u, 0x71u) ||
                    m->cart_state.bank != bank)
                    return mismatch("sc_ports", "hotspot_neighbor");
            }
            if (!sc_access(m, 0x1100u, false, 0u,
                           image[bank * BANK_SIZE + 0x100u]))
                return mismatch("sc_ports", "window_neighbor");
            for (index = 0; index < 128u; ++index) {
                uint8_t pattern = (uint8_t)index;
                for (alias = 0; alias < 8u; ++alias) {
                    uint16_t w = (uint16_t)(0x1000u + index + alias * 0x2000u);
                    uint16_t r = (uint16_t)(w + 0x80u);
                    uint8_t seed = 0xa5u;
                    if (!sc_access(m, w, true, pattern, pattern) ||
                        !sc_access(m, r, false, 0u, pattern) ||
                        !sc_access(m, r, true, seed, seed) ||
                        !sc_access(m, r, false, 0u, pattern) ||
                        !sc_access(m, r, true, seed, seed) ||
                        !sc_access(m, w, false, 0u, seed) ||
                        !sc_access(m, r, false, 0u, seed))
                        return mismatch("sc_ports", "alias_port_trace");
                }
                /* Write in this bank, then select another bank and observe
                 * the same byte; neither selector owns a private array. */
                if (!sc_access(m, (uint16_t)(0x1000u + index), true, pattern, pattern) ||
                    !sc_access(m, (uint16_t)(board->first + ((bank + 1u) % board->banks)),
                               true, 0x39u, 0x39u) ||
                    !sc_access(m, (uint16_t)(0x1080u + index), false, 0u, pattern) ||
                    !sc_access(m, hotspot, true, 0x39u, 0x39u))
                    return mismatch("sc_ports", "shared_bank_ram");
            }
        }
        /* Replace through the public API with a different hidden ROM window. */
        if (pass == 0u && twx_machine_load_cartridge(m, board->sc, second_image,
                                                      board->size) != TWX_OK)
            return mismatch("sc_ports", "second_image_load");
    }
    return true;
}

static bool sc_ports_board(const struct sc_board_row *board)
{
    uint8_t image[MAX_ROM], output[692];
    twx_machine *machine = NULL;
    twx_cartridge_info info;
    twx_bus_trace_record trace;
    size_t size = 99u, written = 99u, bank;
    bool ok = false;

    memset(image, 0xeau, sizeof(image));
    image[0] = 0x12u; image[0x80] = 0x23u; image[0x100] = 0x46u;
    image[(board->banks - 1u) * BANK_SIZE] = 0x67u;
    image[(board->banks - 1u) * BANK_SIZE + 0x80] = 0x89u;
    image[(board->banks - 1u) * BANK_SIZE + 0x100] = 0x57u;
    for (bank = 0u; bank < board->banks; ++bank) {
        memset(image + bank * BANK_SIZE, 0xf0, 256u);
        image[bank * BANK_SIZE + 0xffc] = 0x00u;
        image[bank * BANK_SIZE + 0xffd] = 0xf1u;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK)
        return mismatch("sc_ports", "create");
    if (twx_cartridge_get_info(board->sc, &info) != TWX_OK ||
        info.image_size != board->size || info.bank_count != board->banks ||
        info.ram_bytes != 128u ||
        twx_machine_load_cartridge(machine, board->sc,
                                   image, board->size) != TWX_OK) {
        (void)printf("# sc_ports board=%d\n", (int)board->sc);
        mismatch("sc_ports", "native_load_and_metadata");
        goto done;
    }
    if (!sc_exhaustive(machine, board, image)) goto done;
    twx_test_trace_clear(machine);
    twx_bus_write(machine, 0xf000u, 0x35u);
    if (!twx_test_trace_get(machine, 0u, &trace) || trace.address != 0x1000u ||
        trace.device != TWX_BUS_CARTRIDGE || !trace.write || trace.value != 0x35u)
        { mismatch("sc_ports", "write_trace"); goto done; }
    (void)twx_bus_read(machine, board->first);
    if (twx_bus_read(machine, 0xf080u) != 0x35u ||
        !twx_test_trace_get(machine, 2u, &trace) || trace.address != 0x1080u ||
        trace.device != TWX_BUS_CARTRIDGE || trace.write || trace.value != 0x35u ||
        twx_bus_read(machine, 0x1100u) != 0x46u)
        { mismatch("sc_ports", "bank_and_gap"); goto done; }
    if (twx_machine_reset(machine) != TWX_OK || machine->cart_state.bank != board->banks - 1u ||
        twx_bus_read(machine, 0xf080u) != 0x35u ||
        twx_bus_read(machine, 0x1100u) != 0x57u)
        { mismatch("sc_ports", "reset_preserves_ram"); goto done; }
    twx_bus_write(machine, 0xf080u, 0xa6u);
    if (twx_bus_read(machine, 0xf000u) != 0xa6u ||
        twx_bus_read(machine, 0xf080u) != 0xa6u)
        { mismatch("sc_ports", "split_port_latch"); goto done; }
    memset(output, 0xa5, sizeof(output));
    if (twx_machine_snapshot_size(machine, &size) != TWX_OK ||
        size != sizeof(output) ||
        twx_machine_save_snapshot(machine, output, sizeof(output), &written) !=
            TWX_OK || written != sizeof(output) || output[562] != 0xa6u)
        { mismatch("sc_ports", "snapshot_refusal"); goto done; }
    ok = true;
done:
    twx_machine_destroy(machine);
    return ok;
}

static bool case_sc_ports(void)
{
    size_t i;
    for (i = 0u; i < sizeof(sc_boards) / sizeof(sc_boards[0]); ++i) {
        if (!sc_ports_board(&sc_boards[i])) return false;
    }
    return true;
}

/* Frozen codec goldens, copied without changing their bytes; see the
 * independent wire descriptions in test_snapshot_codec.c. */
static const uint8_t sc_format1_golden[TWX_SNAPSHOT_V1_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 1, [10] = 64,
    [24] = 0, [25] = 16,
    [28] = 0x34, [29] = 0x01,
    [32] = 0xad, [33] = 0x7f, [34] = 0xac, [35] = 0xb2,
    [36] = 0x58, [37] = 0x6f, [38] = 0xc6, [39] = 0xe9,
    [40] = 0x66, [41] = 0xc0, [42] = 0x04, [43] = 0xd7,
    [44] = 0xd1, [45] = 0xd1, [46] = 0x6b, [47] = 0x02,
    [48] = 0x4f, [49] = 0x58, [50] = 0x05, [51] = 0xff,
    [52] = 0x7c, [53] = 0xb4, [54] = 0x7c, [55] = 0x7a,
    [56] = 0x85, [57] = 0xda, [58] = 0xbd, [59] = 0x8b,
    [60] = 0x48, [61] = 0x89, [62] = 0x2c, [63] = 0xa7,
    [275] = 0x0f, [277] = 0xff, [278] = 0x01,
    [287] = 0x0f, [289] = 0xff, [290] = 0x01,
    [306] = 0x24
};
static const uint8_t sc_format3_object_golden[TWX_SNAPSHOT_V3_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 3, [10] = 64,
    [16] = 1, [17] = 0, [18] = 0, [19] = 0,
    [24] = 0, [25] = 16,
    [28] = 0x42, [29] = 0x01,
    [32] = 0xad, [33] = 0x7f, [34] = 0xac, [35] = 0xb2,
    [36] = 0x58, [37] = 0x6f, [38] = 0xc6, [39] = 0xe9,
    [40] = 0x66, [41] = 0xc0, [42] = 0x04, [43] = 0xd7,
    [44] = 0xd1, [45] = 0xd1, [46] = 0x6b, [47] = 0x02,
    [48] = 0x4f, [49] = 0x58, [50] = 0x05, [51] = 0xff,
    [52] = 0x7c, [53] = 0xb4, [54] = 0x7c, [55] = 0x7a,
    [56] = 0x85, [57] = 0xda, [58] = 0xbd, [59] = 0x8b,
    [60] = 0x48, [61] = 0x89, [62] = 0x2c, [63] = 0xa7,
    [275] = 0x0f, [277] = 0xff, [278] = 0x01,
    [287] = 0x0f, [289] = 0xff, [290] = 0x01,
    [306] = 0x24,
    [374] = 100, [375] = 3, [376] = 1, [377] = 1,
    [378] = 50, [379] = 8, [380] = 3, [381] = 0,
    [382] = 159, [383] = 1, [384] = 2, [385] = 1
};
static const uint8_t sc_initial_golden[TWX_SNAPSHOT_V4_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 4, [10] = 64,
    [24] = 0, [25] = 16,
    [28] = 0x49, [29] = 0x01,
    [32] = 0xad, [33] = 0x7f, [34] = 0xac, [35] = 0xb2,
    [36] = 0x58, [37] = 0x6f, [38] = 0xc6, [39] = 0xe9,
    [40] = 0x66, [41] = 0xc0, [42] = 0x04, [43] = 0xd7,
    [44] = 0xd1, [45] = 0xd1, [46] = 0x6b, [47] = 0x02,
    [48] = 0x4f, [49] = 0x58, [50] = 0x05, [51] = 0xff,
    [52] = 0x7c, [53] = 0xb4, [54] = 0x7c, [55] = 0x7a,
    [56] = 0x85, [57] = 0xda, [58] = 0xbd, [59] = 0x8b,
    [60] = 0x48, [61] = 0x89, [62] = 0x2c, [63] = 0xa7,
    [275] = 0x0f, [277] = 0xff, [278] = 0x01,
    [287] = 0x0f, [289] = 0xff, [290] = 0x01,
    [306] = 0x24,
    [392] = 68
};
static const uint8_t sc_format5_golden[TWX_SNAPSHOT_V5_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 5, [10] = 64,
    [24] = 0, [25] = 16,
    [28] = 0xf1, [29] = 0x01,
    [32] = 0xad, [33] = 0x7f, [34] = 0xac, [35] = 0xb2,
    [36] = 0x58, [37] = 0x6f, [38] = 0xc6, [39] = 0xe9,
    [40] = 0x66, [41] = 0xc0, [42] = 0x04, [43] = 0xd7,
    [44] = 0xd1, [45] = 0xd1, [46] = 0x6b, [47] = 0x02,
    [48] = 0x4f, [49] = 0x58, [50] = 0x05, [51] = 0xff,
    [52] = 0x7c, [53] = 0xb4, [54] = 0x7c, [55] = 0x7a,
    [56] = 0x85, [57] = 0xda, [58] = 0xbd, [59] = 0x8b,
    [60] = 0x48, [61] = 0x89, [62] = 0x2c, [63] = 0xa7,
    [196] = 0xff, [197] = 0x40, [198] = 0x00,
    [199] = 0x01, [200] = 0x00, [201] = 1,
    [275] = 0x0f, [277] = 0xff, [278] = 0x01,
    [287] = 0x0f, [289] = 0xff, [290] = 0x01,
    [306] = 0x24,
    [392] = 68
};

static bool sc_restore_refused(twx_machine *subject, twx_machine *twin,
                               const uint8_t *wire, size_t size,
                               twx_status expected)
{
    static twx_machine before;
    twx_av_sample a[96], b[96];
    twx_output_buffers oa = {a, 96u, 1u}, ob = {b, 96u, 1u};
    twx_advance_result ra = {0}, rb = {0};
    const twx_input input = {0};
    size_t i;

    memcpy(&before, subject, sizeof(before));
    if (twx_machine_restore_snapshot(subject, wire, size) != expected ||
        memcmp(subject, &before, sizeof(before)) != 0) return false;
    for (i = 0; i < 128u; ++i) {
        uint8_t value = (uint8_t)(i ^ 0xa5u);
        if (twx_bus_read(subject, (uint16_t)(0x1080u + i)) != value ||
            twx_bus_read(twin, (uint16_t)(0x1080u + i)) != value) return false;
    }
    if (subject->cart_state.bank != 0u || twin->cart_state.bank != 0u ||
        twx_machine_advance(subject, &input, 96u, &oa, &ra) != TWX_OK ||
        twx_machine_advance(twin, &input, 96u, &ob, &rb) != TWX_OK ||
        ra.samples_written != rb.samples_written ||
        memcmp(a, b, ra.samples_written * sizeof(a[0])) != 0 ||
        memcmp(subject, twin, sizeof(*subject)) != 0) return false;
    return true;
}

/* Each refusal is checked against the whole caller span and live machine,
 * then against a separately loaded peer after public save and continuation. */
static bool snapshot65_refused(twx_machine *m, twx_machine *peer,
                               uint8_t wire[692], size_t extent,
                               twx_status expected, const char *name, size_t offset)
{
    uint8_t copy[692], before[692], after[692], peer_wire[692];
    twx_machine live;
    twx_av_sample a[96], b[96];
    twx_output_buffers oa = {a, 96u, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_output_buffers ob = {b, 96u, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_advance_result ra, rb;
    const twx_input input = {0};
    size_t written;
    twx_status got;
    memcpy(copy, wire, sizeof(copy));
    memcpy(&live, m, sizeof(live));
    if (twx_machine_save_snapshot(m, before, sizeof(before), &written) != TWX_OK || written != 692u)
        return mismatch(name, "before_save");
    got = twx_machine_restore_snapshot(m, wire, extent);
    if (got != expected || memcmp(wire, copy, sizeof(copy)) || memcmp(m, &live, sizeof(live)) ||
        twx_machine_save_snapshot(m, after, sizeof(after), &written) != TWX_OK || written != 692u ||
        memcmp(before, after, sizeof(before)) ||
        twx_machine_save_snapshot(peer, peer_wire, sizeof(peer_wire), &written) != TWX_OK || written != 692u ||
        memcmp(before, peer_wire, sizeof(before))) {
        printf("# SNAPSHOT65_REFUSAL_FAIL %s offset=%zu expected=%d actual=%d\n", name, offset, (int)expected, (int)got);
        return false;
    }
    if (twx_machine_advance(m, &input, 96u, &oa, &ra) != TWX_OK ||
        twx_machine_advance(peer, &input, 96u, &ob, &rb) != TWX_OK ||
        ra.consumed_color_clocks != rb.consumed_color_clocks ||
        ra.samples_written != rb.samples_written || ra.observed_frame_boundaries != rb.observed_frame_boundaries ||
        memcmp(a, b, ra.samples_written * sizeof(a[0])) ||
        twx_machine_save_snapshot(m, after, sizeof(after), &written) != TWX_OK ||
        twx_machine_save_snapshot(peer, peer_wire, sizeof(peer_wire), &written) != TWX_OK ||
        memcmp(after, peer_wire, sizeof(after))) return mismatch(name, "continuation");
    printf("# SNAPSHOT65_REFUSAL %s offset=%zu expected=%d actual=%d\n", name, offset, (int)expected, (int)got);
    return true;
}

static bool snapshot65_refusal_matrix(void)
{
    static uint8_t image[MAX_ROM];
    uint8_t wire[692], initial[692], other[692];
    static const size_t offsets[] = {371u, 690u, 691u};
    static const size_t legacy_sizes[] = {372u, 374u, 386u, 393u, 561u, 562u, 562u};
    twx_machine *m = NULL, *peer = NULL;
    size_t board, profile, i, j, written;
    bool ok = false;
    for (board = 0; board < METADATA_COUNT; ++board) for (profile = 0; profile < 3u; ++profile) {
        const board_expect *b = &metadata_boards[board];
        if (twx_machine_create((twx_profile_id)profile, &m) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &peer) != TWX_OK ||
            twx_machine_load_cartridge(m, b->id, image, b->size) != TWX_OK ||
            twx_machine_load_cartridge(peer, b->id, image, b->size) != TWX_OK ||
            !snapshot65_expected(initial, (unsigned)board, (unsigned)profile, 0)) goto done;
        printf("# SNAPSHOT65_MATRIX board=%zu profile=%zu\n", board, profile);
        {
            uint8_t guarded[694];
            memset(guarded, 0xa5, sizeof(guarded));
            if (twx_machine_save_snapshot(m, guarded + 1u, 692u, &written) != TWX_OK || written != 692u ||
                guarded[0] != 0xa5u || guarded[693] != 0xa5u || memcmp(guarded + 1u, initial, 692u)) goto done;
            memset(guarded, 0xa5, sizeof(guarded));
            if (twx_machine_save_snapshot(m, guarded + 1u, 693u, &written) != TWX_OK || written != 692u ||
                guarded[0] != 0xa5u || guarded[693] != 0xa5u || memcmp(guarded + 1u, initial, 692u)) goto done;
        }
        for (i = 0; i < 3u; ++i) {
            if (i > 0u && board != 8u) {
                for (j = 0; j < 3u; ++j) {
                    memcpy(wire, initial, sizeof(wire));
                    wire[offsets[i]] = (uint8_t)(j == 0u ? 1u : j == 1u ? b->banks : 255u);
                    if (!snapshot65_refused(m, peer, wire, sizeof(wire), TWX_INVALID_SNAPSHOT, "unused_selector", offsets[i])) goto done;
                }
                continue;
            }
            for (j = 0; j < 2u; ++j) {
                memcpy(wire, initial, sizeof(wire)); wire[offsets[i]] = (uint8_t)(j ? 255u : b->banks);
                if (!snapshot65_refused(m, peer, wire, sizeof(wire), TWX_INVALID_SNAPSHOT, "selector_bound", offsets[i])) goto done;
            }
            memcpy(wire, initial, sizeof(wire)); wire[offsets[i]] = (uint8_t)(b->banks - 1u);
            if (twx_machine_restore_snapshot(m, wire, sizeof(wire)) != TWX_OK ||
                twx_machine_restore_snapshot(peer, wire, sizeof(wire)) != TWX_OK ||
                twx_machine_save_snapshot(m, wire, sizeof(wire), &written) != TWX_OK ||
                written != sizeof(wire) || wire[offsets[i]] != b->banks - 1u) {
                printf("# SNAPSHOT65_MISMATCH selector_max board=%zu offset=%zu expected=%u actual=%u\n",
                       board, offsets[i], (unsigned)(b->banks - 1u), wire[offsets[i]]);
                goto done;
            }
        }
        if (!b->ram) for (i = 0; i < 128u; ++i) {
            memcpy(wire, initial, sizeof(wire)); wire[562u + i] = 1u;
            if (!snapshot65_refused(m, peer, wire, sizeof(wire), TWX_INVALID_SNAPSHOT, "nonram_byte", 562u + i)) goto done;
        }
        for (i = 1u; i <= 7u; ++i) {
            unsigned domain = i == 7u ? 2u : 0u;
            const uint8_t *golden = i <= 2u ? sc_format1_golden : i == 3u ? sc_format3_object_golden : i == 4u ? sc_initial_golden : sc_format5_golden;
            size_t extent = legacy_sizes[i - 1u];
            if (i <= 5u) {
                memset(wire, 0, sizeof(wire));
                memcpy(wire, golden, i == 2u ? sizeof(sc_format1_golden) : extent);
                if (i == 2u) { wire[8] = 2u; wire[28] = 0x36u; wire[29] = 1u; }
            } else {
                if (!snapshot65_expected(other, 0u, domain, 0) || !snapshot65_project(wire, other, domain)) goto done;
            }
            for (j = 5u; j <= 8u; ++j) {
                if (!snapshot65_expected(other, (unsigned)j, domain, 0)) goto done;
                wire[16] = (uint8_t)domain; wire[20] = (uint8_t)j;
                memcpy(wire + 24u, other + 24u, 4u); memcpy(wire + 32u, other + 32u, 32u);
                if (!snapshot65_refused(m, peer, wire, extent, TWX_INVALID_SNAPSHOT, "legacy_board_gate", i * 100u + j)) goto done;
            }
        }
        for (i = 0; i < METADATA_COUNT; ++i) {
            if (i == board || metadata_boards[i].size != b->size) continue;
            if (!snapshot65_expected(wire, (unsigned)i, (unsigned)profile, 0) ||
                !snapshot65_refused(m, peer, wire, sizeof(wire), TWX_SNAPSHOT_MISMATCH, "cross_board", board * 10u + i)) goto done;
        }
        memcpy(wire, initial, sizeof(wire)); wire[32] ^= 1u; wire[8] = 99u; wire[371] = 255u;
        if (!snapshot65_refused(m, peer, wire, sizeof(wire), TWX_UNSUPPORTED_SNAPSHOT_VERSION, "unknown_before_invalid", 8u)) goto done;
        wire[8] = initial[8]; wire[0] ^= 1u;
        if (!snapshot65_refused(m, peer, wire, sizeof(wire), TWX_INVALID_SNAPSHOT, "magic_before_mismatch", 0u) ||
            !snapshot65_refused(m, peer, wire, 691u, TWX_INVALID_SNAPSHOT, "extent_before_mismatch", 691u)) goto done;
        wire[0] ^= 1u;
        if (!snapshot65_refused(m, peer, wire, sizeof(wire), TWX_SNAPSHOT_MISMATCH, "identity_before_state", 371u)) goto done;
        twx_machine_destroy(m); m = NULL; twx_machine_destroy(peer); peer = NULL;
    }
    puts("# SNAPSHOT65_REFUSAL_PASS legacy=7 impossible=4 cross_board=both");
    ok = true;
done:
    twx_machine_destroy(m); twx_machine_destroy(peer);
    return ok || mismatch("snapshot65_refusals", "matrix");
}

static bool snapshot65_trace_read(twx_machine *m, uint16_t address, uint8_t value)
{
    size_t i;
    for (i = 0; i < twx_test_trace_count(m); ++i) {
        twx_bus_trace_record tr;
        if (twx_test_trace_get(m, i, &tr) && !tr.write &&
            tr.address == (address & 0x1fffu) && tr.value == value) return true;
    }
    return false;
}

static bool snapshot65_continue(void)
{
    static const char *const digests[] = {
        "5e5b10c4a1a9640d62b214b641e0593dc2cd8c830da9ddc146e9836740ae7d53",
        "db48ab658261a55a94a3da360b8607681544de3d629764e002f3859310daf58e",
        "0510103260f17ced7bfcb53fd92ca1a097902075a6900d95625edfd2d6b27af1",
        "7c725c6fd4042677f6622e8947160a5a0498d1c79ad4402d7db9f697887d788d"
    };
    static uint8_t image[MAX_ROM];
    uint8_t wire[692], restored[692], final_a[692], final_b[692], changed[692], riot[17];
    twx_av_sample a[392], b[392];
    twx_machine *source = NULL, *peer = NULL, *probe = NULL;
    const twx_input input = {0};
    twx_output_buffers no_output = {NULL, 0u, 0u};
    twx_advance_result ra, rb;
    size_t row, profile, i, written;
    const char *field = "setup";
    bool ok = false;
    for (row = 0; row < 4u; ++row) for (profile = 0; profile < 3u; ++profile) {
        const snapshot65_guest *g = &snapshot65_guests[row];
        const board_expect *board = &metadata_boards[g->board];
        twx_output_buffers oa = {a, g->tail_clocks, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
        twx_output_buffers ob = {b, g->tail_clocks, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
        field = "guest_digest";
        if ((row < 3u ? sc_build_guest(image, board->size) != board->size : !e0_build_guest(image, board->size)) ||
            !parity_digest("guest_digest", image, board->size, digests[row])) goto done;
        field = "create_load";
        if (twx_machine_create((twx_profile_id)profile, &source) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &peer) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &probe) != TWX_OK ||
            twx_machine_load_cartridge(source, board->id, image, board->size) != TWX_OK ||
            twx_machine_load_cartridge(peer, board->id, image, board->size) != TWX_OK ||
            twx_machine_load_cartridge(probe, board->id, image, board->size) != TWX_OK) goto done;
        if (row < 3u) twx_bus_write(source, 0x107fu, 0x7bu);
        twx_test_trace_clear(source);
        field = "cut_advance";
        if (twx_machine_advance(source, &input, g->cut_clocks, &no_output, &ra) != TWX_OK ||
            ra.requested_color_clocks != g->cut_clocks || ra.consumed_color_clocks != g->cut_clocks ||
            ra.stop_reason != TWX_STOP_BUDGET_EXHAUSTED || source->test_trace_overflow) goto done;
        field = "cut_wire";
        if (twx_machine_save_snapshot(source, wire, sizeof(wire), &written) != TWX_OK || written != sizeof(wire)) goto done;
        {
            static const size_t selector_offsets[] = {371u, 690u, 691u};
            for (i = 0; i < 3u; ++i) if (wire[selector_offsets[i]] != g->selectors[i]) {
                printf("# SNAPSHOT65_MISMATCH selector_order offset=%zu expected=%u actual=%u\n",
                       selector_offsets[i], g->selectors[i], wire[selector_offsets[i]]);
                goto done;
            }
        }
        if (row < 3u && (wire[562] != g->ram0 || wire[689] != 0x7bu)) {
            printf("# SNAPSHOT65_MISMATCH writer_ram_last offset=689 expected=123 actual=%u\n", wire[689]);
            goto done;
        }
        field = "immediate_fixed_point";
        memset(restored, 0xa5, sizeof(restored));
        if (twx_machine_restore_snapshot(peer, wire, sizeof(wire)) != TWX_OK ||
            twx_machine_save_snapshot(peer, restored, sizeof(restored), &written) != TWX_OK ||
            written != sizeof(restored) || memcmp(wire, restored, sizeof(wire))) {
            size_t diff = snapshot65_difference(wire, restored, sizeof(wire));
            printf("# SNAPSHOT65_MISMATCH fixed_point offset=%zu expected=%u actual=%u\n", diff,
                   diff < sizeof(wire) ? wire[diff] : 0u, diff < sizeof(wire) ? restored[diff] : 0u);
            goto done;
        }
        twx_test_trace_clear(source); twx_test_trace_clear(peer);
        field = "tail_advance";
        if (twx_machine_advance(source, &input, g->tail_clocks, &oa, &ra) != TWX_OK ||
            twx_machine_advance(peer, &input, g->tail_clocks, &ob, &rb) != TWX_OK ||
            ra.requested_color_clocks != g->tail_clocks || rb.requested_color_clocks != g->tail_clocks ||
            ra.consumed_color_clocks != g->tail_clocks || rb.consumed_color_clocks != g->tail_clocks ||
            ra.guest_color_clock_after != rb.guest_color_clock_after ||
            ra.stop_reason != TWX_STOP_BUDGET_EXHAUSTED || rb.stop_reason != ra.stop_reason ||
            ra.valid_channels != rb.valid_channels || ra.samples_written != g->tail_clocks ||
            rb.samples_written != g->tail_clocks || ra.observed_frame_boundaries != rb.observed_frame_boundaries ||
            memcmp(a, b, g->tail_clocks * sizeof(a[0])) || source->test_trace_overflow || peer->test_trace_overflow) goto done;
        field = "guest_trace";
        if (!(row == 3u ? snapshot65_trace_read(source, 0xf800u, 0xa2u) :
                          snapshot65_trace_read(source, 0xf080u, 0xf0u)) ||
            !(row == 3u ? snapshot65_trace_read(peer, 0xf800u, 0xa2u) :
                          snapshot65_trace_read(peer, 0xf080u, 0xf0u))) goto done;
        field = "guest_riot";
        if (twx_machine_read_riot_ram(source, 0u, riot, sizeof(riot)) != TWX_OK || memcmp(riot, g->riot, sizeof(riot)) ||
            twx_machine_read_riot_ram(peer, 0u, riot, sizeof(riot)) != TWX_OK || memcmp(riot, g->riot, sizeof(riot))) goto done;
        field = "final_save";
        if (twx_machine_save_snapshot(source, final_a, sizeof(final_a), &written) != TWX_OK || written != 692u ||
            twx_machine_save_snapshot(peer, final_b, sizeof(final_b), &written) != TWX_OK || written != 692u ||
            memcmp(final_a, final_b, sizeof(final_a)) ||
            (row < 3u && (final_a[562] != g->ram0 || final_a[689] != 0x7bu)) ||
            (row == 3u && (final_a[371] != g->selectors[0] || final_a[690] != g->selectors[1] || final_a[691] != g->selectors[2]))) goto done;
        field = "guest_visible_state";
        if (row < 3u) {
            for (i = 0; i < board->banks; ++i) {
                if (twx_machine_restore_snapshot(probe, wire, sizeof(wire)) != TWX_OK) goto done;
                (void)twx_bus_read(probe, (uint16_t)(sc_boards[row].first + i));
                if (twx_bus_read(probe, 0x1080u) != g->ram0 || twx_bus_read(probe, 0x10ffu) != 0x7bu) goto done;
            }
        } else {
            static const uint16_t addresses[] = {0x1000u,0x1400u,0x1800u};
            static const uint8_t values[] = {0xa7u,0xa1u,0xa2u};
            for (i = 0; i < 3u; ++i) {
                if (twx_machine_restore_snapshot(probe, wire, sizeof(wire)) != TWX_OK || twx_bus_read(probe, addresses[i]) != values[i]) goto done;
            }
        }
        field = "valid_state_controls";
        for (i = 0; i < (row == 3u ? 3u : 1u); ++i) {
            static const size_t offsets[] = {371u,690u,691u};
            static const uint16_t addresses[] = {0x1000u,0x1400u,0x1800u};
            size_t offset = row == 3u ? offsets[i] : 562u, j;
            uint8_t expected = row == 3u ? (uint8_t)(0xa0u + g->selectors[i]) : g->ram0;
            uint8_t actual;
            memcpy(changed, wire, sizeof(changed));
            changed[offset] = row == 3u ? (uint8_t)((g->selectors[i] + 1u) % 8u) : (uint8_t)(g->ram0 ^ 1u);
            if (twx_machine_restore_snapshot(probe, changed, sizeof(changed)) != TWX_OK) goto done;
            actual = twx_bus_read(probe, row == 3u ? addresses[i] : 0x1080u);
            printf("# SNAPSHOT65_VALID_STATE_CONTROL board=%u profile=%zu offset=%zu expected=%u actual=%u\n", g->board, profile, offset, expected, actual);
            if (actual == expected || actual != (row == 3u ? (uint8_t)(0xa0u + changed[offset]) : changed[offset])) goto done;
            if (row == 3u) for (j = 0; j < 3u; ++j) if (j != i && twx_bus_read(probe, addresses[j]) != (uint8_t)(0xa0u + g->selectors[j])) goto done;
        }
        printf("# SNAPSHOT65_CONTINUE board=%u profile=%zu cut=%u tail=%u fixed=692\n", g->board, profile, g->cut_clocks, g->tail_clocks);
        twx_machine_destroy(source); source = NULL; twx_machine_destroy(peer); peer = NULL; twx_machine_destroy(probe); probe = NULL;
    }
    puts("# SNAPSHOT65_CONTINUE_PASS boards=4 profiles=3 fixed=12");
    ok = true;
done:
    twx_machine_destroy(source); twx_machine_destroy(peer); twx_machine_destroy(probe);
    return ok || mismatch("snapshot65_continue", field);
}

static bool case_sc_snapshot(void)
{
    static const size_t sizes[] = {372u, 374u, 386u, 393u, 561u};
    static const size_t capacities[] = {0u, 561u, 562u, 580u, 691u};
    static uint8_t image[MAX_ROM], zero[4096], wire[708], offered[708], output[708];
    static twx_machine before;
    twx_machine *subject = NULL, *twin = NULL, *parent = NULL, *gold = NULL;
    size_t row, profile, i, v, written, size;
    const char *field = "setup";
    bool ok = false;

    if (!snapshot65_refusal_matrix() || !snapshot65_continue()) return false;
    memset(image, 0xeau, sizeof(image));
    for (i = 0u; i < 8u; ++i) {
        image[i * BANK_SIZE + 0x100u] = 0x4cu; /* JMP $F100 */
        image[i * BANK_SIZE + 0x101u] = 0x00u;
        image[i * BANK_SIZE + 0x102u] = 0xf1u;
        image[i * BANK_SIZE + 0xffcu] = 0x00u;
        image[i * BANK_SIZE + 0xffdu] = 0xf1u;
    }
    for (row = 0u; row < sizeof(sc_boards) / sizeof(sc_boards[0]); ++row) {
      const struct sc_board_row *board = &sc_boards[row];
      for (profile = 0u; profile < 3u; ++profile) {
        if (twx_machine_create((twx_profile_id)profile, &subject) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &twin) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &parent) != TWX_OK)
            goto done;
        size = 999u; written = 999u; memset(output, 0xa5, sizeof(output));
        memcpy(&before, subject, sizeof(before));
        field = "argument_precedence";
        if (twx_machine_snapshot_size(NULL, &size) != TWX_INVALID_ARGUMENT || size != 999u ||
            twx_machine_snapshot_size(subject, NULL) != TWX_INVALID_ARGUMENT ||
            twx_machine_snapshot_size(subject, &size) != TWX_NO_CARTRIDGE || size != 999u ||
            twx_machine_save_snapshot(NULL, output, sizeof(output), &written) != TWX_INVALID_ARGUMENT || written != 0u ||
            twx_machine_save_snapshot(subject, NULL, sizeof(output), &written) != TWX_INVALID_ARGUMENT || written != 0u ||
            twx_machine_save_snapshot(subject, output, sizeof(output), NULL) != TWX_INVALID_ARGUMENT ||
            twx_machine_save_snapshot(subject, output, sizeof(output), &written) != TWX_NO_CARTRIDGE || written != 0u ||
            memcmp(subject, &before, sizeof(before)) != 0)
            goto done;
        for (i = 0u; i < sizeof(output); ++i) if (output[i] != 0xa5u) goto done;
        field = "load";
        if (twx_machine_load_cartridge(subject, board->sc, image, board->size) != TWX_OK ||
            twx_machine_load_cartridge(twin, board->sc, image, board->size) != TWX_OK ||
            twx_machine_load_cartridge(parent, board->parent, image, board->size) != TWX_OK) goto done;
        for (i = 0u; i < 128u; ++i) {
            twx_bus_write(subject, (uint16_t)(0x1000u + i), (uint8_t)(i ^ 0xa5u));
            twx_bus_write(twin, (uint16_t)(0x1000u + i), (uint8_t)(i ^ 0xa5u));
        }
        (void)twx_bus_read(subject, board->first); (void)twx_bus_read(twin, board->first);
        field = "save_canaries";
        for (i = 0u; i < sizeof(capacities) / sizeof(capacities[0]); ++i) {
            size_t j;
            size = 999u; written = 999u; memset(output, 0xa5, sizeof(output));
            memcpy(&before, subject, sizeof(before));
            if (twx_machine_snapshot_size(subject, &size) != TWX_OK || size != 692u ||
                memcmp(subject, &before, sizeof(before)) != 0 ||
                twx_machine_save_snapshot(subject, output, capacities[i], &written) != TWX_OUTPUT_TOO_SMALL || written != 0u ||
                memcmp(subject, &before, sizeof(before)) != 0) goto done;
            for (j = 0u; j < sizeof(output); ++j) if (output[j] != 0xa5u) goto done;
        }
        field = "parent_wire";
        if (twx_machine_save_snapshot(parent, wire, sizeof(wire), &written) != TWX_OK || written != 692u ||
            !sc_restore_refused(subject, twin, wire, written, TWX_SNAPSHOT_MISMATCH)) goto done;
        for (v = 1u; v <= 5u; ++v) {
            const uint8_t *golden = v <= 2u ? sc_format1_golden : v == 3u ? sc_format3_object_golden : v == 4u ? sc_initial_golden : sc_format5_golden;
            size_t original = v <= 2u ? sizeof(sc_format1_golden) : sizes[v - 1u];
            memset(wire, 0, sizeof(wire)); memcpy(wire, golden, original);
            if (v == 2u) { wire[8] = 2u; wire[28] = 0x36u; wire[29] = 1u; }
            /* Verify the unmodified codec golden on its original identity. */
            field = "golden_control";
            if (twx_machine_create((twx_profile_id)wire[16], &gold) != TWX_OK ||
                twx_machine_load_cartridge(gold, TWX_CART_UNBANKED_4K, zero, sizeof(zero)) != TWX_OK ||
                twx_machine_restore_snapshot(gold, wire, sizes[v - 1u]) != TWX_OK) goto done;
            twx_machine_destroy(gold); gold = NULL;
            wire[16] = (uint8_t)profile; wire[20] = 5u;
            wire[24] = 0u; wire[25] = (uint8_t)(board->size >> 8u);
            memcpy(wire + 32u, subject->cartridge_digest, 32u);
            field = "legacy_wire";
            for (i = 0u; i < 4u; ++i) {
                memcpy(offered, wire, sizes[v - 1u]); offered[20] = (uint8_t)(5u + i);
                if (!sc_restore_refused(subject, twin, offered, sizes[v - 1u], TWX_INVALID_SNAPSHOT)) goto done;
            }
        }
        field = "current_wire";
        if (twx_machine_save_snapshot(parent, wire, sizeof(wire), &written) != TWX_OK ||
            !snapshot65_project(offered, wire, (unsigned)profile)) goto done;
        memcpy(wire, offered, 562u);
        for (i = 0u; i < 4u; ++i) {
            memcpy(offered, wire, 562u); offered[20] = (uint8_t)(5u + i);
            if (!sc_restore_refused(subject, twin, offered, 562u, TWX_INVALID_SNAPSHOT)) goto done;
        }
        memcpy(offered, wire, 562u); offered[20] = 5u; offered[371] = 0xffu; offered[32] ^= 1u;
        if (!sc_restore_refused(subject, twin, offered, 562u, TWX_INVALID_SNAPSHOT) ||
            !sc_restore_refused(subject, twin, offered, 560u, TWX_INVALID_SNAPSHOT)) goto done;
        offered[8] = 99u;
        if (!sc_restore_refused(subject, twin, offered, 562u, TWX_UNSUPPORTED_SNAPSHOT_VERSION)) goto done;
        twx_machine_destroy(subject); subject = NULL;
        twx_machine_destroy(twin); twin = NULL;
        twx_machine_destroy(parent); parent = NULL;
      }
    }
    ok = true;
done:
    twx_machine_destroy(subject); twx_machine_destroy(twin);
    twx_machine_destroy(parent); twx_machine_destroy(gold);
    return ok || mismatch("sc_snapshot", field);
}

static bool e0_snapshot_continue(twx_machine *subject, twx_machine *twin)
{
    twx_av_sample a[96], b[96];
    twx_output_buffers oa = {a, 96u, 1u}, ob = {b, 96u, 1u};
    twx_advance_result ra = {0}, rb = {0};
    const twx_input input = {0};
    const uint8_t selected[] = {1u, 2u, 3u};
    if (twx_machine_advance(subject, &input, 96u, &oa, &ra) != TWX_OK ||
        twx_machine_advance(twin, &input, 96u, &ob, &rb) != TWX_OK ||
        ra.consumed_color_clocks != 96u || rb.consumed_color_clocks != 96u ||
        ra.samples_written != rb.samples_written ||
        ra.observed_frame_boundaries != rb.observed_frame_boundaries ||
        memcmp(a, b, ra.samples_written * sizeof(a[0])) != 0 ||
        !e0_state(subject, selected) || !e0_state(twin, selected) ||
        memcmp(subject, twin, sizeof(*subject)) != 0)
        return mismatch("e0_snapshot", "continuation");
    return true;
}

static bool e0_restore_refused(twx_machine *subject, twx_machine *twin,
                               const uint8_t *wire, size_t size, twx_status expected)
{
    static twx_machine before;
    memcpy(&before, subject, sizeof(before));
    if (twx_machine_restore_snapshot(subject, wire, size) != expected)
        return mismatch("e0_snapshot", "restore_status");
    if (memcmp(subject, &before, sizeof(before)) != 0)
        return mismatch("e0_snapshot", "restore_state");
    return e0_snapshot_continue(subject, twin);
}

static bool case_e0_snapshot(void)
{
    static const size_t sizes[] = {372u, 374u, 386u, 393u, 561u};
    static const size_t capacities[] = {0u, 561u, 562u, 580u, 691u};
    static uint8_t image[8192], zero[4096], wire[708], offered[708], output[708], sentinel[708];
    static twx_machine before;
    const uint8_t selected[] = {1u, 2u, 3u};
    twx_machine *subject = NULL, *twin = NULL, *parent = NULL, *gold = NULL;
    size_t profile, i, v, written, size;
    const char *field = "setup";
    bool ok = false;
    memset(image, 0xeau, sizeof(image));
    image[7u * 1024u] = 0x4cu; image[7u * 1024u + 1u] = 0x00u; image[7u * 1024u + 2u] = 0xfcu;
    image[7u * 1024u + 0x3fcu] = 0x00u; image[7u * 1024u + 0x3fdu] = 0xfcu;
    memset(sentinel, 0xa5, sizeof(sentinel));
    for (profile = 0; profile < 3u; ++profile) {
        if (twx_machine_create((twx_profile_id)profile, &subject) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &twin) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &parent) != TWX_OK) goto done;
        size = 999u; written = 999u; memcpy(output, sentinel, sizeof(output));
        memcpy(&before, subject, sizeof(before));
        field = "argument_precedence";
        if (twx_machine_snapshot_size(NULL, &size) != TWX_INVALID_ARGUMENT || size != 999u ||
            twx_machine_snapshot_size(subject, NULL) != TWX_INVALID_ARGUMENT ||
            twx_machine_snapshot_size(subject, &size) != TWX_NO_CARTRIDGE || size != 999u ||
            twx_machine_save_snapshot(NULL, output, sizeof(output), &written) != TWX_INVALID_ARGUMENT || written != 0u ||
            twx_machine_save_snapshot(subject, NULL, sizeof(output), &written) != TWX_INVALID_ARGUMENT || written != 0u ||
            twx_machine_save_snapshot(subject, output, sizeof(output), NULL) != TWX_INVALID_ARGUMENT ||
            twx_machine_save_snapshot(subject, output, sizeof(output), &written) != TWX_NO_CARTRIDGE || written != 0u ||
            twx_machine_restore_snapshot(NULL, wire, 562u) != TWX_INVALID_ARGUMENT ||
            twx_machine_restore_snapshot(subject, NULL, 562u) != TWX_INVALID_ARGUMENT ||
            twx_machine_restore_snapshot(subject, wire, 562u) != TWX_NO_CARTRIDGE ||
            memcmp(output, sentinel, sizeof(output)) != 0 || memcmp(subject, &before, sizeof(before)) != 0) goto done;
        field = "load";
        if (twx_machine_load_cartridge(subject, TWX_CART_BANKED_E0_8K, image, sizeof(image)) != TWX_OK ||
            twx_machine_load_cartridge(twin, TWX_CART_BANKED_E0_8K, image, sizeof(image)) != TWX_OK ||
            twx_machine_load_cartridge(parent, TWX_CART_UNBANKED_4K, zero, sizeof(zero)) != TWX_OK) goto done;
        e0_set(subject, selected); e0_set(twin, selected);
        memcpy(&before, subject, sizeof(before));
        size = 999u; written = 999u; memcpy(output, sentinel, sizeof(output));
        field = "live_argument_precedence";
        if (twx_machine_snapshot_size(NULL, &size) != TWX_INVALID_ARGUMENT || size != 999u ||
            twx_machine_snapshot_size(subject, NULL) != TWX_INVALID_ARGUMENT ||
            twx_machine_save_snapshot(NULL, output, sizeof(output), &written) != TWX_INVALID_ARGUMENT || written != 0u ||
            twx_machine_save_snapshot(subject, NULL, sizeof(output), &written) != TWX_INVALID_ARGUMENT || written != 0u ||
            twx_machine_save_snapshot(subject, output, sizeof(output), NULL) != TWX_INVALID_ARGUMENT ||
            memcmp(output, sentinel, sizeof(output)) != 0 || memcmp(subject, &before, sizeof(before)) != 0 ||
            !e0_snapshot_continue(subject, twin)) goto done;
        for (i = 0; i < sizeof(capacities) / sizeof(capacities[0]); ++i) {
            size = 999u; written = 999u; memcpy(output, sentinel, sizeof(output));
            memcpy(&before, subject, sizeof(before));
            field = "size_status";
            if (twx_machine_snapshot_size(subject, &size) != TWX_OK) goto done;
            field = "size_preservation";
            if (size != 692u || memcmp(subject, &before, sizeof(before)) != 0) goto done;
            if (!e0_snapshot_continue(subject, twin)) goto done;
            memcpy(&before, subject, sizeof(before));
            field = "save_status";
            if (twx_machine_save_snapshot(subject, output, capacities[i], &written) != TWX_OUTPUT_TOO_SMALL) goto done;
            field = "save_written";
            if (written != 0u) goto done;
            field = "save_buffer";
            if (memcmp(output, sentinel, sizeof(output)) != 0 || memcmp(subject, &before, sizeof(before)) != 0) goto done;
            if (!e0_snapshot_continue(subject, twin)) goto done;
        }
        field = "foreign_wire";
        if (twx_machine_save_snapshot(parent, wire, sizeof(wire), &written) != TWX_OK || written != 692u ||
            twx_machine_restore_snapshot(parent, wire, written) != TWX_OK ||
            !e0_restore_refused(subject, twin, wire, written, TWX_SNAPSHOT_MISMATCH)) goto done;
        for (v = 1u; v <= 5u; ++v) {
            const uint8_t *golden = v <= 2u ? sc_format1_golden : v == 3u ? sc_format3_object_golden : v == 4u ? sc_initial_golden : sc_format5_golden;
            size_t original = v <= 2u ? sizeof(sc_format1_golden) : sizes[v - 1u];
            memset(wire, 0, sizeof(wire)); memcpy(wire, golden, original);
            if (v == 2u) { wire[8] = 2u; wire[28] = 0x36u; wire[29] = 1u; }
            field = "golden_control";
            if (twx_machine_create((twx_profile_id)wire[16], &gold) != TWX_OK ||
                twx_machine_load_cartridge(gold, TWX_CART_UNBANKED_4K, zero, sizeof(zero)) != TWX_OK ||
                twx_machine_restore_snapshot(gold, wire, sizes[v - 1u]) != TWX_OK) goto done;
            twx_machine_destroy(gold); gold = NULL;
            wire[16] = (uint8_t)profile; wire[20] = 8u; wire[24] = 0u; wire[25] = 32u;
            memcpy(wire + 32u, subject->cartridge_digest, 32u);
            field = "legacy_wire";
            if (!e0_restore_refused(subject, twin, wire, sizes[v - 1u], TWX_INVALID_SNAPSHOT)) goto done;
        }
        field = "current_wire";
        if (twx_machine_save_snapshot(parent, wire, sizeof(wire), &written) != TWX_OK || written != 692u ||
            twx_machine_restore_snapshot(parent, wire, written) != TWX_OK ||
            !snapshot65_project(offered, wire, (unsigned)profile)) goto done;
        memcpy(wire, offered, 562u);
        memcpy(offered, wire, 562u); offered[20] = 8u; offered[24] = 0u; offered[25] = 32u;
        memcpy(offered + 32u, subject->cartridge_digest, 32u);
        if (!e0_restore_refused(subject, twin, offered, 562u, TWX_INVALID_SNAPSHOT) ||
            !e0_restore_refused(subject, twin, offered, 560u, TWX_INVALID_SNAPSHOT)) goto done;
        offered[0] ^= 1u;
        if (!e0_restore_refused(subject, twin, offered, 562u, TWX_INVALID_SNAPSHOT)) goto done;
        offered[0] ^= 1u; offered[8] = 99u;
        if (!e0_restore_refused(subject, twin, offered, 562u, TWX_UNSUPPORTED_SNAPSHOT_VERSION)) goto done;
        twx_machine_destroy(subject); subject = NULL; twx_machine_destroy(twin); twin = NULL;
        twx_machine_destroy(parent); parent = NULL;
    }
    puts("# E0_SNAPSHOT_PASS profiles=3 legacy=1-7 continuation=96"); ok = true;
done:
    twx_machine_destroy(subject); twx_machine_destroy(twin); twx_machine_destroy(parent); twx_machine_destroy(gold);
    return ok || mismatch("e0_snapshot", field);
}

static bool sc_ram_is(twx_machine *m, bool seeded)
{
    size_t i;
    for (i = 0; i < 128u; ++i) {
        uint8_t expected = seeded ? (uint8_t)(i | 0x80u) : 0u;
        if (twx_bus_read(m, (uint16_t)(0x1080u + i)) != expected) return false;
    }
    return true;
}

static void sc_seed(twx_machine *m)
{
    size_t i;
    for (i = 0; i < 128u; ++i)
        twx_bus_write(m, (uint16_t)(0x1000u + i), (uint8_t)(i | 0x80u));
}

static bool case_sc_lifecycle(void)
{
    static uint8_t image[MAX_ROM], changed[MAX_ROM];
    static twx_machine before;
    twx_machine *m = NULL, *twin = NULL, *fresh = NULL;
    const char *field = "create";
    size_t row, profile, target, i, k;
    bool ok = false;
    memset(image, 0xeau, sizeof(image));
    for (i = 0; i < 8u; ++i) {
        image[i * BANK_SIZE + 0x100u] = 0x4cu;
        image[i * BANK_SIZE + 0x101u] = 0x00u;
        image[i * BANK_SIZE + 0x102u] = 0xf1u;
        image[i * BANK_SIZE + 0xffcu] = 0x00u;
        image[i * BANK_SIZE + 0xffdu] = 0xf1u;
        image[i * BANK_SIZE + 0x110u] = (uint8_t)(0x40u + i);
    }
    memcpy(changed, image, sizeof(image));
    for (i = 0; i < 8u; ++i) changed[i * BANK_SIZE + 0x120u] ^= 0x5au;
    for (row = 0; row < 3u; ++row) for (profile = 0; profile < 3u; ++profile) {
        const struct sc_board_row *board = &sc_boards[row];
        if (twx_machine_create((twx_profile_id)profile, &m) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &twin) != TWX_OK) goto done;
        for (i = 0; i < 128u; ++i)
            if (m->cart_ram[i] != 0u || twin->cart_ram[i] != 0u) goto done;
        field = "first_load";
        if (twx_machine_load_cartridge(m, board->sc, image, board->size) != TWX_OK ||
            twx_machine_load_cartridge(twin, board->sc, image, board->size) != TWX_OK ||
            !sc_ram_is(m, false) || !sc_ram_is(twin, false)) goto done;
        (void)printf("# SC_CREATE board=%zu profile=%zu zero=128\n", row, profile);
        field = "reset";
        sc_seed(m);
        (void)twx_bus_read(m, board->first);
        if (!sc_ram_is(twin, false) || twx_machine_reset(m) != TWX_OK ||
            m->cart_state.bank != board->banks - 1u ||
            twx_bus_read(m, 0x1110u) != (uint8_t)(0x40u + board->banks - 1u) ||
            !sc_ram_is(m, true)) goto done;
        (void)printf("# SC_RESET board=%zu profile=%zu retained=128\n", row, profile);
        field = "replacement";
        for (target = 0; target < 4u; ++target) {
            const struct sc_board_row *next = &sc_boards[target % 3u];
            if (twx_machine_load_cartridge(m, board->sc, image, board->size) != TWX_OK)
                goto done;
            sc_seed(m);
            if (target == 3u &&
                twx_machine_load_cartridge(m, TWX_CART_UNBANKED_4K, image, BANK_SIZE) != TWX_OK)
                goto done;
            if (twx_machine_load_cartridge(m, next->sc, changed, next->size) != TWX_OK ||
                twx_machine_create((twx_profile_id)profile, &fresh) != TWX_OK ||
                twx_machine_load_cartridge(fresh, next->sc, changed, next->size) != TWX_OK ||
                m->cartridge_board != fresh->cartridge_board ||
                m->cartridge_size != fresh->cartridge_size ||
                memcmp(m->cartridge, fresh->cartridge, sizeof(m->cartridge)) != 0 ||
                memcmp(m->cartridge_digest, fresh->cartridge_digest, sizeof(m->cartridge_digest)) != 0 ||
                memcmp(&m->cart_state, &fresh->cart_state, sizeof(m->cart_state)) != 0 ||
                !sc_ram_is(m, false) || !sc_ram_is(fresh, false)) goto done;
            twx_machine_destroy(fresh); fresh = NULL;
        }
        (void)printf("# SC_REPLACE board=%zu profile=%zu targets=4 zero=128\n", row, profile);
        field = "refusal_setup";
        twx_machine_destroy(m); m = NULL;
        twx_machine_destroy(twin); twin = NULL;
        if (twx_machine_create((twx_profile_id)profile, &m) != TWX_OK ||
            twx_machine_create((twx_profile_id)profile, &twin) != TWX_OK ||
            twx_machine_load_cartridge(m, board->sc, image, board->size) != TWX_OK ||
            twx_machine_load_cartridge(twin, board->sc, image, board->size) != TWX_OK) goto done;
        sc_seed(m); sc_seed(twin);
        (void)twx_bus_read(m, board->first); (void)twx_bus_read(twin, board->first);
        twx_test_trace_clear(m); twx_test_trace_clear(twin);
        for (k = 0; k < 7u; ++k) {
            twx_cartridge_id id = board->sc;
            const uint8_t *bytes = image;
            size_t size = board->size;
            twx_status expected = TWX_INVALID_IMAGE_SIZE;
            twx_av_sample a[96], b[96];
            twx_output_buffers oa = {a, 96u, 1u}, ob = {b, 96u, 1u};
            twx_advance_result ra = {0}, rb = {0};
            const twx_input input = {0};
            if (k == 0u) { bytes = NULL; expected = TWX_INVALID_ARGUMENT; }
            if (k == 1u) { id = (twx_cartridge_id)9; expected = TWX_UNSUPPORTED_CARTRIDGE; }
            if (k == 2u) { id = TWX_CART_BANKED_E0_8K; size = 8191u; }
            if (k == 3u) size = 0u;
            if (k == 4u) size = board->size - 1u;
            if (k == 5u) size = board->size + 1u;
            if (k == 6u) size = sc_boards[(row + 1u) % 3u].size;
            memcpy(&before, m, sizeof(before));
            field = "refused_load";
            if (twx_machine_load_cartridge(m, id, bytes, size) != expected ||
                memcmp(m, &before, sizeof(before)) != 0) goto done;
            field = "refused_continuation";
            if (twx_machine_advance(m, &input, 96u, &oa, &ra) != TWX_OK ||
                twx_machine_advance(twin, &input, 96u, &ob, &rb) != TWX_OK ||
                ra.samples_written != rb.samples_written ||
                memcmp(a, b, ra.samples_written * sizeof(a[0])) != 0 ||
                memcmp(m, twin, sizeof(*m)) != 0) goto done;
        }
        (void)printf("# SC_REFUSAL board=%zu profile=%zu cases=7 continuation=96\n", row, profile);
        twx_machine_destroy(m); m = NULL;
        twx_machine_destroy(twin); twin = NULL;
    }
    (void)puts("# SC_LIFECYCLE_PASS create reset replace refusal");
    ok = true;
done:
    twx_machine_destroy(m); twx_machine_destroy(twin); twx_machine_destroy(fresh);
    return ok || mismatch("sc_lifecycle", field);
}

static const char *info_names[METADATA_COUNT];

static bool case_info(void)
{
    static const struct {
        uint8_t shift, count, start[3], fixed;
        uint16_t first[3], last[3], mask;
    } geometry[] = {
        {12, 0, {0,0,0}, 255, {0,0,0}, {0,0,0}, 0x0fff},
        {11, 0, {0,0,0}, 255, {0,0,0}, {0,0,0}, 0x07ff},
        {12, 1, {1,0,0}, 255, {0x1ff8,0,0}, {0x1ff9,0,0}, 0x0fff},
        {12, 1, {3,0,0}, 255, {0x1ff6,0,0}, {0x1ff9,0,0}, 0x0fff},
        {12, 1, {7,0,0}, 255, {0x1ff4,0,0}, {0x1ffb,0,0}, 0x0fff},
        {12, 1, {1,0,0}, 255, {0x1ff8,0,0}, {0x1ff9,0,0}, 0x0fff},
        {12, 1, {3,0,0}, 255, {0x1ff6,0,0}, {0x1ff9,0,0}, 0x0fff},
        {12, 1, {7,0,0}, 255, {0x1ff4,0,0}, {0x1ffb,0,0}, 0x0fff},
        {10, 3, {4,5,6}, 7, {0x1fe0,0x1fe8,0x1ff0},
         {0x1fe7,0x1fef,0x1ff7}, 0x03ff}
    };
    static uint8_t image[MAX_ROM];
    twx_cartridge_info info;
    twx_cartridge_info again;
    twx_cartridge_info untouched;
    twx_machine *machine = NULL;
    const twx_cartridge_id unknown[] = {(twx_cartridge_id)-1,
                                        (twx_cartridge_id)9,
                                        (twx_cartridge_id)99,
                                        (twx_cartridge_id)2147483647};
    size_t i;

    memset(image, 0xeau, sizeof(image));
    for (i = 0u; i < METADATA_COUNT; ++i) {
        const board_expect *b = &metadata_boards[i];
        const twx_cartridge_board *descriptor = twx_cartridge_board_find(b->id);
        size_t j;

        if ((int)b->id != b->id_value) {
            return mismatch("info", "id");
        }
        if (descriptor == NULL || descriptor->bank_shift != geometry[i].shift ||
            descriptor->register_count != geometry[i].count ||
            descriptor->fixed_final_bank != geometry[i].fixed ||
            descriptor->mirror_mask != geometry[i].mask ||
            !descriptor->load_enabled ||
            descriptor->image_size != ((size_t)descriptor->bank_count << descriptor->bank_shift)) {
            return mismatch("info", "geometry");
        }
        for (j = 0u; j < 3u; ++j) {
            if (descriptor->registers[j].first != geometry[i].first[j] ||
                descriptor->registers[j].last != geometry[i].last[j] ||
                descriptor->registers[j].startup != geometry[i].start[j])
                return mismatch("info", "register_geometry");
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
    for (i = 0u; i < METADATA_COUNT; ++i) {
        if (twx_cartridge_get_info(metadata_boards[i].id, &info) != TWX_OK ||
            twx_machine_load_cartridge(machine, metadata_boards[i].id, image,
                                       info.image_size) != TWX_OK) {
            twx_machine_destroy(machine);
            return mismatch("info", "size");
        }
    }
    twx_machine_destroy(machine);
    for (i = 0u; i < METADATA_COUNT; ++i) {
        if (strcmp(info_names[i], metadata_boards[i].name) != 0) {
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
        const size_t ram_bytes = sizeof(((twx_machine *)NULL)->cart_ram);

        (void)printf("# STORAGE_GROWTH: previous_cartridge_bytes=4096 "
                     "cartridge_bytes=%zu cart_state_bytes=%zu cart_ram_bytes=%zu "
                     "growth_bytes=%zu\n",
                     cartridge_bytes, state_bytes, ram_bytes,
                     cartridge_bytes - 4096u + state_bytes + ram_bytes);
        if (cartridge_bytes != 32768u || state_bytes != 10u || ram_bytes != 128u) {
            return mismatch("info", "storage");
        }
    }
    (void)printf("# BOARD_METADATA_PASS rows=%zu disabled=%zu\n",
                 METADATA_COUNT, (size_t)0u);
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
    {
        twx_machine *empty = make_machine();
        twx_machine before;
        const twx_cartridge_id unknown = (twx_cartridge_id)9;
        if (empty == NULL) return mismatch("refusal_bank", "empty_create");
        memcpy(&before, empty, sizeof(before));
        {
            size_t lengths[] = {8192u, 8191u};
            size_t j;
            if (twx_machine_load_cartridge(empty, unknown, NULL, 8192u) !=
                    TWX_INVALID_ARGUMENT ||
                memcmp(empty, &before, sizeof(before)) != 0) {
                twx_machine_destroy(empty);
                return mismatch("refusal_bank", "disabled_null");
            }
            for (j = 0u; j < sizeof(lengths) / sizeof(lengths[0]); ++j) {
                if (twx_machine_load_cartridge(empty, unknown, other, lengths[j]) !=
                        TWX_UNSUPPORTED_CARTRIDGE ||
                    memcmp(empty, &before, sizeof(before)) != 0) {
                    twx_machine_destroy(empty);
                    return mismatch("refusal_bank", "empty_disabled");
                }
            }
        }
        twx_machine_destroy(empty);
    }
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
        if (diff == NULL) {
            size_t lengths[] = {8192u, 8191u};
            size_t j;
            if (twx_machine_load_cartridge(subject, (twx_cartridge_id)9, NULL, 8192u) !=
                    TWX_INVALID_ARGUMENT || refusal_diff(subject, control) != NULL)
                diff = "unknown_null";
            for (j = 0u; j < sizeof(lengths) / sizeof(lengths[0]); ++j) {
                if (twx_machine_load_cartridge(subject, (twx_cartridge_id)9,
                                               other, lengths[j]) !=
                        TWX_UNSUPPORTED_CARTRIDGE) {
                    diff = "disabled_status";
                    break;
                }
                diff = refusal_diff(subject, control);
                if (diff != NULL) break;
            }
        }
        if (diff == NULL) {
            uint8_t record[692], offered[562], after[692];
            size_t written = 0u;
            if (twx_machine_save_snapshot(subject, record, sizeof(record),
                                          &written) != TWX_OK || written != sizeof(record)) {
                diff = "snapshot_setup";
            }
            for (k = BOARD_COUNT; k < METADATA_COUNT && diff == NULL; ++k) {
                size_t variant;
                for (variant = 0u; variant < 3u && diff == NULL; ++variant) {
                    if (!snapshot65_project(offered, record, 0u)) { diff = "projection"; break; }
                    offered[20] = (uint8_t)k;
                    if (variant == 1u) offered[371] = 0xffu;
                    if (variant == 2u) offered[24] ^= 1u;
                    if (twx_machine_restore_snapshot(subject, offered, sizeof(offered)) !=
                            TWX_INVALID_SNAPSHOT ||
                        twx_machine_save_snapshot(subject, after, sizeof(after),
                                                  &written) != TWX_OK ||
                        written != sizeof(after) || memcmp(record, after, sizeof(record)) != 0 ||
                        refusal_diff(subject, control) != NULL) {
                        diff = "disabled_wire";
                    }
                }
            }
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
    {"e0_tracer", case_e0_tracer},
    {"e0_matrix", case_e0_matrix},
    {"e0_snapshot", case_e0_snapshot},
    {"snapshot65_continue", snapshot65_continue},
    {"snapshot65_refusals", snapshot65_refusal_matrix},
    {"sc_ports", case_sc_ports},
    {"sc_snapshot", case_sc_snapshot},
    {"sc_lifecycle", case_sc_lifecycle},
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
