#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

/* Independent format-4 wire image for a newly loaded diagnostic 4 KiB
 * zero-filled cartridge. SHA-256 at bytes 32..63 was produced with Python's
 * hashlib over bytes(4096); all omitted designated bytes are literal zeros.
 * The numeric offsets are the wire contract, not C object offsets. */
static const uint8_t initial_golden[TWX_SNAPSHOT_V4_SIZE] = {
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

/* Independent frozen format-1 wire image for the same newly loaded diagnostic
 * 4 KiB zero-filled cartridge. It was preserved from the pre-baseline source
 * at HEAD before the format-2/3 fields were added; it is not synthesized from
 * the format-3 golden. SHA-256 at bytes 32..63 is hashlib over bytes(4096).
 * The numeric offsets are the wire contract, not C object offsets. */
static const uint8_t format1_golden[TWX_SNAPSHOT_V1_SIZE] = {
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

/* Color-profile format-3 image with nonzero missile and ball state. It starts
 * from the reset wire image above with the profile-wire byte 16 set to 1
 * (NTSC Color) and bytes 17-19 zero, then overrides only the twelve object
 * bytes at offsets 374-385: missile 0 phase 100, motion 3, delay 1, direction
 * 1; missile 1 phase 50, motion 8, delay 3, direction 0; ball phase 159,
 * motion 1, delay 2, direction 1. Every other field, including the header and
 * the 4 KiB zero-cartridge digest, is unchanged from the reset image. */
static const uint8_t format3_object_golden[TWX_SNAPSHOT_V3_SIZE] = {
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

/* Independent format-4 wire image for a Color machine, built by hand from the
 * documented layout rather than captured output. It starts from the reset wire
 * image with the profile byte 16 set to 1 (NTSC Color), then sets nonzero
 * player state (phase 100/40, old graphics 0x3c/0x66 at the player blocks and
 * the dedicated latch bytes so the encoder fixed point holds, new graphics
 * 0x5a/0x0f), ball state (phase 150, motion 2, delay 1, direction 1), ball
 * enables 0x02/0x03, the full fifteen-bit collision mask 0x7fff and the
 * 76-clock HBLANK comb. The matching GRP0/GRP1/ENABL register bytes at absolute
 * offsets 231/232/235 are 0x5a/0x0f/0x02 so the Color new-latch mirror rule
 * holds. Bytes 293/372 and 298/373 mirror each other because the encoder writes
 * old_graphics to both places. */
static const uint8_t format4_full_golden[TWX_SNAPSHOT_V4_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 4, [10] = 64,
    [16] = 1, [17] = 0, [18] = 0, [19] = 0,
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
    [292] = 100, [293] = 0x3c, [294] = 3, [295] = 1, [296] = 1,
    [297] = 40, [298] = 0x66, [299] = 2, [300] = 0, [301] = 0,
    [306] = 0x24,
    [231] = 0x5a, [232] = 0x0f, [235] = 0x02, /* GRP0, GRP1, ENABL */
    [372] = 0x3c, [373] = 0x66,
    [382] = 150, [383] = 2, [384] = 1, [385] = 1,
    [386] = 0x5a, [387] = 0x0f,
    [388] = 0x02, [389] = 0x03,
    [390] = 0xff, [391] = 0x7f,
    [392] = 76
};

static int fail(const char *case_name, const char *detail)
{
    (void)printf("# ORACLE_MISMATCH: %s: %s\n", case_name, detail);
    return 0;
}

static int clock_once(twx_machine *machine)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    if (twx_machine_advance(machine, &input, 1u, &output, &result) != TWX_OK ||
        result.consumed_color_clocks != 1u ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
        (void)printf("# ORACLE_MISMATCH: one-clock advance failed\n");
        return 0;
    }
    return 1;
}

/* Project-authored parked 4 KiB cartridge image: a JMP-to-self loop so the CPU
 * stays in one place while the object counters advance. */
static void park_image(uint8_t image[TWX_ROM_SIZE])
{
    (void)memset(image, 0, TWX_ROM_SIZE);
    image[0] = 0x4cu; /* JMP $1000 */
    image[1] = 0x00u;
    image[2] = 0x10u;
    image[0x0ffcu] = 0x00u;
    image[0x0ffdu] = 0x10u;
}

static int case_wire(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t guarded[TWX_SNAPSHOT_V4_SIZE + 2u];
    uint8_t api_output[TWX_SNAPSHOT_V4_SIZE + 2u];
    uint8_t legacy_v2[TWX_SNAPSHOT_V2_SIZE];
    uint8_t second[TWX_SNAPSHOT_V4_SIZE];
    uint8_t before[TWX_SNAPSHOT_V4_SIZE];
    uint8_t after[TWX_SNAPSHOT_V4_SIZE];
    uint8_t refused[TWX_SNAPSHOT_V4_SIZE];
    uint8_t color_image[TWX_ROM_SIZE];
    uint8_t collision_wire[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *machine = NULL;
    twx_machine *color = NULL;
    twx_machine *restored = NULL;
    size_t snapshot_size = 0u;
    size_t written = 0u;
    size_t ci;
    int ok = 0;

    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL ||
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                   image, sizeof(image)) != TWX_OK) {
        fail("wire", "machine creation or zero-ROM load failed");
        goto done;
    }
    (void)memset(guarded, 0xa5, sizeof(guarded));
    if (!twx_snapshot_encode(machine, guarded + 1u) ||
        guarded[0] != 0xa5u || guarded[sizeof(guarded) - 1u] != 0xa5u) {
        fail("wire", "encode failed or crossed its output canaries");
        goto done;
    }
    if (memcmp(guarded + 1u, initial_golden, TWX_SNAPSHOT_V4_SIZE) != 0) {
        size_t i;
        for (i = 0u; i < TWX_SNAPSHOT_V4_SIZE; ++i) {
            if (guarded[i + 1u] != initial_golden[i]) {
                (void)printf("# ORACLE_MISMATCH: wire byte %zu expected=%02x actual=%02x\n",
                             i, initial_golden[i], guarded[i + 1u]);
                break;
            }
        }
        goto done;
    }
    if (!twx_snapshot_encode(machine, second) ||
        memcmp(second, initial_golden, sizeof(second)) != 0) {
        fail("wire", "repeated save differed from the complete golden image");
        goto done;
    }

    (void)memset(api_output, 0xa5, sizeof(api_output));
    if (twx_machine_snapshot_size(machine, &snapshot_size) != TWX_OK ||
        snapshot_size != TWX_SNAPSHOT_V4_SIZE ||
        twx_machine_save_snapshot(machine, api_output + 1u,
                                  TWX_SNAPSHOT_V4_SIZE, &written) != TWX_OK ||
        written != TWX_SNAPSHOT_V4_SIZE || api_output[0] != 0xa5u ||
        api_output[sizeof(api_output) - 1u] != 0xa5u ||
        memcmp(api_output + 1u, initial_golden,
               TWX_SNAPSHOT_V4_SIZE) != 0) {
        fail("wire", "public snapshot sizing or save did not report format 4");
        goto done;
    }
    if (api_output[9] != 4u) {
        fail("wire", "public snapshot save did not report wire version 4");
        goto done;
    }

    if (twx_snapshot_decode(machine, format1_golden, sizeof(format1_golden)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(after, initial_golden, sizeof(after)) != 0) {
        fail("wire", "frozen format-1 snapshot did not restore and re-encode as v4");
        goto done;
    }

    (void)memcpy(legacy_v2, format1_golden, sizeof(format1_golden));
    legacy_v2[8] = 2u;
    legacy_v2[28] = 0x36u;
    legacy_v2[29] = 0x01u;
    legacy_v2[372] = 0u;
    legacy_v2[373] = 0u;
    if (twx_snapshot_decode(machine, legacy_v2, sizeof(legacy_v2)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(after, initial_golden, sizeof(after)) != 0) {
        fail("wire", "frozen format-1 plus latch bytes did not restore as v4");
        goto done;
    }

    if (!clock_once(machine) || !twx_snapshot_encode(machine, before) ||
        twx_snapshot_decode(machine, initial_golden,
                            sizeof(initial_golden)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(after, initial_golden, sizeof(after)) != 0) {
        fail("wire", "golden state did not restore into the stepped machine");
        goto done;
    }

    if (!clock_once(machine) || !twx_snapshot_encode(machine, before)) {
        fail("wire", "could not encode pre-refusal target");
        goto done;
    }
    (void)memcpy(refused, initial_golden, sizeof(refused));
    refused[12] = 1u;
    if (twx_snapshot_decode(machine, refused, sizeof(refused)) !=
            TWX_SNAPSHOT_RESULT_INVALID ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(before, after, sizeof(before)) != 0 ||
        guarded[0] != 0xa5u || guarded[sizeof(guarded) - 1u] != 0xa5u) {
        fail("wire", "reserved-field refusal changed target or canary");
        goto done;
    }

    /* Format 4 serializes the collision latches: a Color machine latches a
     * P0-M0 collision, encodes to the 393-byte wire, and a decode into a
     * fresh Color machine restores the same nonzero CX reads. */
    {
        const size_t wire_size = TWX_SNAPSHOT_V4_SIZE;
        uint8_t source_cx[8];
        park_image(color_image);
        if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &color) != TWX_OK ||
            color == NULL ||
            twx_machine_load_cartridge(color, TWX_CART_UNBANKED_4K,
                                       color_image, sizeof(color_image)) !=
                TWX_OK ||
            twx_machine_create(TWX_PROFILE_NTSC_COLOR, &restored) != TWX_OK ||
            restored == NULL ||
            twx_machine_load_cartridge(restored, TWX_CART_UNBANKED_4K,
                                       color_image, sizeof(color_image)) !=
                TWX_OK) {
            fail("wire", "could not create Color collision instances");
            goto done;
        }
        twx_tia_write(color, 0x06u, 0x1Eu); /* COLUP0 */
        twx_tia_write(color, 0x1Bu, 0xFFu); /* GRP0 */
        twx_tia_write(color, 0x1Du, 0x02u); /* ENAM0 */
        for (ci = 0u; ci < 69u; ++ci) {
            if (!clock_once(color)) {
                fail("wire", "collision machine failed to advance");
                goto done;
            }
        }
        if (twx_tia_read(color, 0x30u) == 0u) {
            fail("wire", "authored P0-M0 collision did not latch");
            goto done;
        }
        for (ci = 0u; ci < 8u; ++ci) {
            source_cx[ci] = twx_tia_read(color, (uint8_t)(0x30u + ci));
        }
        if (wire_size != 393u ||
            !twx_snapshot_encode(color, collision_wire) ||
            collision_wire[8] != 4u ||
            collision_wire[390] == 0u || collision_wire[391] != 0u) {
            fail("wire", "latched machine did not encode a format-4 mask");
            goto done;
        }
        if (twx_snapshot_decode(restored, collision_wire, wire_size) !=
            TWX_SNAPSHOT_RESULT_OK) {
            fail("wire", "format-4 collision record did not decode");
            goto done;
        }
        for (ci = 0u; ci < 8u; ++ci) {
            if (twx_tia_read(restored, (uint8_t)(0x30u + ci)) != source_cx[ci]) {
                fail("wire", "decoded collision latches did not match the source");
                goto done;
            }
        }
        if (source_cx[0] == 0u) {
            fail("wire", "format-4 CXM0P read was unexpectedly clear");
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(restored);
    twx_machine_destroy(color);
    twx_machine_destroy(machine);
    if (ok) {
        (void)puts("SNAPSHOT_WIRE_PASS");
    }
    return ok;
}

typedef struct byte_edit {
    uint16_t offset;
    uint8_t value;
} byte_edit;

typedef struct invalid_case {
    const char *name;
    byte_edit edits[6];
    size_t edit_count;
    twx_snapshot_result expected;
} invalid_case;

#define ONE(name_, offset_, value_) \
    { name_, {{offset_, value_}}, 1u, TWX_SNAPSHOT_RESULT_INVALID }

static const invalid_case invalid_snapshot_cases[] = {
    ONE("riot timer stopped value", 196, 1),
    ONE("riot timer stopped prescale", 197, 1),
    ONE("riot timer stopped phase", 199, 1),
    ONE("riot timer stopped interrupt", 202, 1),
    ONE("riot timer stopped underflow", 203, 1),
    {"riot timer zero phase", {{201, 1}, {196, 1}, {197, 1}, {199, 0}},
     4u, TWX_SNAPSHOT_RESULT_INVALID},
    {"riot timer phase exceeds prescale", {{201, 1}, {196, 1}, {197, 1}, {199, 2}},
     4u, TWX_SNAPSHOT_RESULT_INVALID},
    {"riot timer unsupported prescale", {{201, 1}, {196, 1}, {197, 2}, {199, 1}},
     4u, TWX_SNAPSHOT_RESULT_INVALID},
    {"riot timer interrupt needs prescale one", {{201, 1}, {196, 1}, {197, 8}, {199, 1}, {202, 1}},
     5u, TWX_SNAPSHOT_RESULT_INVALID},
    {"riot underflow needs interrupt", {{201, 1}, {196, 255}, {197, 1}, {199, 1}, {203, 1}},
     5u, TWX_SNAPSHOT_RESULT_INVALID},
    ONE("tia pending control range", 268, 16),
    ONE("tia pending frequency range", 269, 32),
    ONE("tia pending volume range", 270, 16),
    ONE("tia effective control range", 271, 16),
    ONE("tia effective frequency range", 272, 32),
    ONE("tia effective volume range", 273, 16),
    ONE("tia audio divider range", 274, 32),
    ONE("tia poly4 zero", 275, 0),
    ONE("tia poly4 exceeds mask", 275, 16),
    ONE("diagnostic poly4 reset seed", 275, 14),
    {"tia poly9 zero", {{277, 0}, {278, 0}}, 2u,
     TWX_SNAPSHOT_RESULT_INVALID},
    {"tia poly9 exceeds mask", {{277, 0}, {278, 2}}, 2u,
     TWX_SNAPSHOT_RESULT_INVALID},
    {"diagnostic poly9 reset seed", {{277, 0xfe}, {278, 1}}, 2u,
     TWX_SNAPSHOT_RESULT_INVALID},
    ONE("tia pending control must match raw register", 268, 1),
    ONE("diagnostic player phase fixed", 292, 1),
    ONE("diagnostic player graphics latch fixed", 372, 1),
    ONE("diagnostic motion count fixed", 294, 1),
    ONE("diagnostic motion delay fixed", 295, 1),
    ONE("diagnostic motion direction fixed", 296, 1),
    ONE("cpu status reserved bit five", 306, 0x04),
    ONE("cpu status break bit", 306, 0x34),
    ONE("cpu stage id", 310, 4),
    ONE("cpu reset phase", 311, 7),
    ONE("cpu reset micro-op", 313, 1),
    ONE("cpu reset cycle count", 326, 1),
    {"cpu execute rejects unsupported opcode", {{310, 2}, {311, 7}, {312, 2}},
     3u, TWX_SNAPSHOT_RESULT_INVALID},
    {"cpu implied opcode micro-op range", {{310, 2}, {311, 7}, {312, 0xea}, {313, 1}},
     4u, TWX_SNAPSHOT_RESULT_INVALID},
    {"cpu branch live condition", {{310, 2}, {311, 7}, {312, 0xd0}, {313, 1}, {306, 0x26}},
     5u, TWX_SNAPSHOT_RESULT_INVALID},
    ONE("scheduler horizontal range", 343, 228),
    ONE("scheduler horizontal clock relation", 343, 1),
    ONE("scheduler audio phase range", 302, 114),
    ONE("scheduler audio phase relation", 302, 1),
    ONE("scheduler divider range", 342, 3),
    ONE("scheduler divider relation", 342, 1),
    ONE("scheduler frame count bound", 346, 1),
    ONE("diagnostic observer counter bound", 354, 4),
    ONE("inactive observer counter", 358, 1),
    ONE("unbanked board bank range", 371, 1),
    ONE("input up canonical boolean", 364, 2),
    ONE("input down canonical boolean", 365, 2),
    ONE("input left canonical boolean", 366, 2),
    ONE("input right canonical boolean", 367, 2),
    ONE("input fire canonical boolean", 368, 2),
    ONE("input reset canonical boolean", 369, 2),
    ONE("input select canonical boolean", 370, 2),
    ONE("riot running canonical boolean", 201, 2),
    ONE("riot interrupt canonical boolean", 202, 2),
    ONE("riot underflow canonical boolean", 203, 2),
    ONE("tia waveform canonical boolean", 279, 2),
    ONE("tia channel one waveform canonical boolean", 291, 2),
    ONE("tia player direction canonical boolean", 296, 2),
    ONE("tia player one direction canonical boolean", 301, 2),
    ONE("cpu page-cross canonical boolean", 322, 2),
    ONE("cpu branch-cross canonical boolean", 325, 2),
    ONE("scheduler wsync canonical boolean", 345, 2),
    ONE("observer line-high canonical boolean", 362, 2),
    ONE("scheduler unsupported canonical boolean", 363, 2),
    ONE("collision mask bit fifteen", 391, 0x80),
    ONE("hblank comb below range", 392, 67),
    ONE("hblank comb above range", 392, 69),
    ONE("format four payload extent", 28, 0x48),
    ONE("diagnostic collision latches clear", 390, 1),
    ONE("diagnostic comb at rest", 392, 76),
    ONE("diagnostic player zero new graphics clear", 386, 1),
    ONE("diagnostic player one new graphics clear", 387, 1)
};

#undef ONE

static int create_loaded_machine(twx_profile_id profile,
                                 twx_cartridge_id board,
                                 const uint8_t *image,
                                 size_t image_size,
                                 twx_machine **out)
{
    if (twx_machine_create(profile, out) != TWX_OK || *out == NULL ||
        twx_machine_load_cartridge(*out, board, image, image_size) != TWX_OK) {
        twx_machine_destroy(*out);
        *out = NULL;
        return 0;
    }
    return 1;
}

static int encode_snapshot(const char *name,
                           const twx_machine *machine,
                           uint8_t bytes[TWX_SNAPSHOT_V4_SIZE])
{
    if (!twx_snapshot_encode(machine, bytes)) {
        (void)printf("# ORACLE_MISMATCH: %s: snapshot encode failed\n", name);
        return 0;
    }
    return 1;
}

static const char *snapshot_result_name(twx_snapshot_result result)
{
    switch (result) {
    case TWX_SNAPSHOT_RESULT_OK: return "accepted";
    case TWX_SNAPSHOT_RESULT_INVALID: return "invalid";
    case TWX_SNAPSHOT_RESULT_UNSUPPORTED_VERSION:
        return "unsupported-version";
    case TWX_SNAPSHOT_RESULT_MISMATCH: return "identity-mismatch";
    }
    return "unknown-result";
}

static int advance_one_with_input(twx_machine *machine,
                                 const twx_input *input,
                                 twx_advance_result *result);

static int expect_decode_result_unchanged(
    const char *name,
    twx_machine *target,
    const uint8_t *bytes,
    size_t size,
    twx_snapshot_result expected)
{
    uint8_t before[TWX_SNAPSHOT_V4_SIZE];
    uint8_t after[TWX_SNAPSHOT_V4_SIZE];
    twx_snapshot_result actual;
    const twx_input input = {0};
    twx_advance_result advance_result;

    /* Keep a reset payload distinct from the live refusal target. The target
     * remains at that clock because every prior refusal is atomic. */
    if (target->guest_color_clock == 0u &&
        (!advance_one_with_input(target, &input, &advance_result) ||
         advance_result.consumed_color_clocks != 1u)) {
            (void)printf("# ORACLE_MISMATCH: %s: could not prepare distinct target\n",
                         name);
            return 0;
    }
    if (!encode_snapshot(name, target, before)) return 0;
    actual = twx_snapshot_decode(target, bytes, size);
    if (actual != expected) {
        (void)printf("# ORACLE_MISMATCH: %s: expected %s, got %s\n",
                     name, snapshot_result_name(expected),
                     snapshot_result_name(actual));
        return 0;
    }
    if (!encode_snapshot(name, target, after) ||
        memcmp(before, after, sizeof(before)) != 0) {
        (void)printf("# ORACLE_MISMATCH: %s: refusal changed target bytes\n",
                     name);
        return 0;
    }
    (void)printf("SNAPSHOT_DOMAIN_REFUSED field=%s result=%s\n",
                 name, snapshot_result_name(actual));
    return 1;
}

static int expect_valid_restore(const char *name,
                                twx_machine *target,
                                const uint8_t bytes[TWX_SNAPSHOT_V4_SIZE])
{
    uint8_t after[TWX_SNAPSHOT_V4_SIZE];
    if (twx_snapshot_decode(target, bytes, TWX_SNAPSHOT_V4_SIZE) !=
            TWX_SNAPSHOT_RESULT_OK ||
        !encode_snapshot(name, target, after) ||
        memcmp(bytes, after, sizeof(after)) != 0) {
        (void)printf("# ORACLE_MISMATCH: %s: valid state did not restore exactly\n",
                     name);
        return 0;
    }
    return 1;
}

static int advance_one_with_input(twx_machine *machine,
                                 const twx_input *input,
                                 twx_advance_result *result)
{
    twx_output_buffers output = {NULL, 0u, 0u};
    return twx_machine_advance(machine, input, 1u, &output, result) == TWX_OK;
}

static void set_vector(uint8_t *image, uint16_t address)
{
    image[0x0ffcu] = (uint8_t)address;
    image[0x0ffdu] = (uint8_t)(address >> 8u);
}

static void build_boundary_guest(uint8_t image[TWX_ROM_SIZE])
{
    /* Project-authored probe bytes, with no imported ROM or game content.
     * The test observes exact one-color-clock cuts from the public producer;
     * its reset vector and boundary address are literal below. */
    static const uint8_t setup[] = {
        0xa9, 0x04, 0x85, 0x15,       /* valid audio mode 4 */
        0xa9, 0x1f, 0x85, 0x17,       /* pending frequency 31 */
        0xa9, 0x0f, 0x85, 0x19,       /* pending volume 15 */
        0xa9, 0x01, 0x8d, 0x94, 0x02, /* RIOT timer reload 1 */
        0xa9, 0xf0, 0x85, 0x20, 0x85, 0x2a, /* HMP0 and HMOVE */
        0xa9, 0x00, 0x85, 0x10,       /* RESP0 */
        0xa9, 0x00, 0x85, 0x83,       /* IZX pointer low */
        0xa9, 0xf0, 0x85, 0x84,       /* IZX pointer high */
        0xa2, 0x03, 0xa1, 0x80,       /* LDA ($80,X) */
        0xa9, 0xfd, 0x85, 0x80,       /* IZY pointer low */
        0xa9, 0xf0, 0x85, 0x81,       /* IZY pointer high */
        0xa0, 0x03, 0xb1, 0x80,       /* LDA ($80),Y crosses page */
        0xb5, 0x7f, 0xb6, 0x7f,       /* zero-page X and Y indexed */
        0xa2, 0x03, 0xa0, 0x03,
        0xbd, 0xfd, 0xf0,             /* absolute X read crosses page */
        0xb9, 0xfd, 0xf0,             /* absolute Y read crosses page */
        0xe6, 0x80,                   /* zero-page RMW */
        0xf6, 0x7f,                   /* zero-page X RMW */
        0xee, 0x80, 0xf0,             /* absolute RMW */
        0xa2, 0x03, 0xfe, 0xfd, 0xf0, /* absolute X RMW across page */
        0xa9, 0x02, 0x85, 0x00        /* VSYNC rises */
    };

    (void)memset(image, 0xeau, TWX_ROM_SIZE);
    (void)memcpy(image, setup, sizeof(setup));
    image[0x00fau] = 0xa9; /* LDA #1 gives BNE a taken path. */
    image[0x00fbu] = 0x01;
    image[0x00fcu] = 0xd0; /* BNE F101: a live page-cross branch. */
    image[0x00fdu] = 0x03;
    image[0x0101u] = 0xa9; /* Falling VSYNC after several complete lines. */
    image[0x0102u] = 0x00;
    image[0x0103u] = 0x85;
    image[0x0104u] = 0x00;
    image[0x0105u] = 0x4c;
    image[0x0106u] = 0x00;
    image[0x0107u] = 0xf0;
    set_vector(image, 0xf000u);
}

static int case_producer_boundaries(void)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t offered[TWX_SNAPSHOT_V4_SIZE];
    uint8_t actual[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    unsigned int tick;
    int saw_timer_underflow = 0;
    int saw_audio_edge = 0;
    int saw_pending_audio = 0;
    int saw_cpu_divider[3] = {0, 0, 0};
    int saw_indexed_page_cross = 0;
    int saw_branch_edge = 0;
    int saw_horizontal_zero = 0;
    int saw_falling_vsync_latch = 0;
    int saw_frame_boundary = 0;
    int checked_indexed_invariant = 0;
    int checked_branch_invariant = 0;
    int ok = 0;

    build_boundary_guest(image);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("domains", "could not create the authored boundary guest");
        goto done;
    }

    /* Every record is produced by a one-clock public advance. This crosses
     * reset, CPU micro-ops, the timer underflow, audio edge, raster wraps,
     * player motion, and the VSYNC fall while a prior whole-line latch remains. */
    for (tick = 0u; tick < 2100u; ++tick) {
        const twx_input input = {
            (tick & 1u) != 0u, (tick & 2u) != 0u,
            (tick & 4u) != 0u, (tick & 8u) != 0u,
            (tick & 16u) != 0u, (tick & 32u) != 0u,
            (tick & 64u) != 0u
        };
        twx_advance_result result;
        if (!advance_one_with_input(source, &input, &result) ||
            result.consumed_color_clocks != 1u ||
            result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            !encode_snapshot("producer boundary", source, offered)) {
            fail("domains", "authored boundary guest failed to advance/save");
            goto done;
        }
        if (!checked_indexed_invariant &&
            source->cpu_stage == TWX_CPU_EXECUTE &&
            source->opcode == 0xbdu && source->micro_op >= 2u &&
            source->page_crossed) {
            (void)memcpy(actual, offered, sizeof(actual));
            actual[322] = 0u;
            if (!expect_decode_result_unchanged(
                    "CPU indexed live page-cross relation", target, actual,
                    sizeof(actual), TWX_SNAPSHOT_RESULT_INVALID)) goto done;
            checked_indexed_invariant = 1;
        }
        if (!checked_branch_invariant &&
            source->cpu_stage == TWX_CPU_EXECUTE &&
            source->opcode == 0xd0u && source->micro_op > 0u) {
            (void)memcpy(actual, offered, sizeof(actual));
            actual[306] = (uint8_t)(actual[306] | 0x02u);
            if (!expect_decode_result_unchanged(
                    "CPU live branch condition relation", target, actual,
                    sizeof(actual), TWX_SNAPSHOT_RESULT_INVALID)) goto done;
            checked_branch_invariant = 1;
        }
        if (twx_snapshot_decode(target, offered, sizeof(offered)) !=
                TWX_SNAPSHOT_RESULT_OK ||
            !encode_snapshot("producer boundary", target, actual) ||
            memcmp(offered, actual, sizeof(offered)) != 0) {
            (void)printf("# ORACLE_MISMATCH: producer boundary clock=%llu h=%u stage=%u micro=%u VSYNC=%u line-high=%u\n",
                         (unsigned long long)source->guest_color_clock,
                         (unsigned int)source->horizontal_clock,
                         (unsigned int)source->cpu_stage,
                         (unsigned int)source->micro_op,
                         (unsigned int)(source->tia_registers[0] & 2u),
                         (unsigned int)source->vsync_line_high_entire);
            goto done;
        }
        saw_timer_underflow |= source->riot_timer_underflow_this_tick;
        saw_pending_audio |=
            source->tia_audio_channels[0].pending_control !=
                source->tia_audio_channels[0].effective_control ||
            source->tia_audio_channels[0].pending_frequency !=
                source->tia_audio_channels[0].effective_frequency ||
            source->tia_audio_channels[0].pending_volume !=
                source->tia_audio_channels[0].effective_volume;
        saw_audio_edge |= source->tia_audio_channels[0].effective_control == 4u;
        if (source->cpu_divider_phase < 3u) {
            saw_cpu_divider[source->cpu_divider_phase] = 1;
        }
        saw_indexed_page_cross |=
            source->cpu_stage == TWX_CPU_EXECUTE &&
            source->opcode == 0xbdu && source->micro_op >= 2u &&
            source->page_crossed;
        saw_branch_edge |= source->cpu_stage == TWX_CPU_EXECUTE &&
                           source->opcode == 0xd0u && source->micro_op > 0u;
        saw_horizontal_zero |= source->horizontal_clock == 0u;
        saw_falling_vsync_latch |=
            (source->tia_registers[0] & 2u) == 0u &&
            source->vsync_line_high_entire;
        saw_frame_boundary |= source->frame_boundaries != 0u;
    }

    if (!saw_timer_underflow || !saw_audio_edge || !saw_pending_audio ||
        !saw_indexed_page_cross || !saw_branch_edge ||
        !checked_indexed_invariant || !checked_branch_invariant ||
        !saw_cpu_divider[0] || !saw_cpu_divider[1] || !saw_cpu_divider[2] ||
        !saw_horizontal_zero || !saw_falling_vsync_latch ||
        !saw_frame_boundary) {
        fail("domains", "the authored run missed a required hardware boundary");
        goto done;
    }
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static void build_audio_stop_guest(uint8_t image[TWX_ROM_SIZE],
                                   size_t leading_nops)
{
    static const uint8_t setup[] = {
        0xa9, 0x02, 0x85, 0x15,       /* unsupported Color AUDC0 mode 2 */
        0xa9, 0x01, 0x85, 0x19,       /* nonzero volume arms the stop */
        0x4c, 0x00, 0xf0              /* bounded loop if no stop occurs */
    };
    size_t i;

    (void)memset(image, 0xeau, TWX_ROM_SIZE);
    for (i = 0u; i < leading_nops && i < 0x00f0u; ++i) {
        image[i] = 0xeau;
    }
    (void)memcpy(image + leading_nops, setup, sizeof(setup));
    set_vector(image, 0xf000u);
}

static int case_audio_stop(size_t leading_nops,
                           uint64_t minimum_delay,
                           uint64_t maximum_delay,
                           const char *name)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t offered[TWX_SNAPSHOT_V4_SIZE];
    uint8_t malformed[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    uint64_t pending_clock = 0u;
    uint64_t stop_clock = 0u;
    unsigned int tick;
    int ok = 0;

    build_audio_stop_guest(image, leading_nops);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail(name, "could not create independent audio-stop instances");
        goto done;
    }
    for (tick = 0u; tick < 228u; ++tick) {
        const twx_input input = {0};
        twx_advance_result result;
        if (!advance_one_with_input(source, &input, &result) ||
            result.consumed_color_clocks != 1u) {
            fail(name, "audio-stop guest failed to consume a color clock");
            goto done;
        }
        if (pending_clock == 0u && !source->unsupported_execution &&
            source->tia_registers[0x15u] == 2u &&
            source->tia_registers[0x19u] == 1u) {
            pending_clock = source->guest_color_clock;
        }
        if (source->unsupported_execution) {
            if (result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION) {
                fail(name, "audio refusal did not report unsupported execution");
                goto done;
            }
            stop_clock = source->guest_color_clock;
            break;
        }
    }
    if (pending_clock == 0u || stop_clock == 0u || stop_clock <= pending_clock ||
        stop_clock - pending_clock < minimum_delay ||
        stop_clock - pending_clock > maximum_delay) {
        (void)printf("# ORACLE_MISMATCH: %s: invalid edge timing pending=%llu stop=%llu\n",
                     name, (unsigned long long)pending_clock,
                     (unsigned long long)stop_clock);
        goto done;
    }
    if (!encode_snapshot(name, source, offered)) goto done;

    /* The stop state is produced by the two-stage TIA audio latch and must
     * round-trip with its pending/effective values synchronized at the edge. */
    (void)memcpy(malformed, offered, sizeof(malformed));
    malformed[342] = (uint8_t)(source->cpu_divider_phase == 2u ? 1u : 0u);
    if (!expect_decode_result_unchanged("audio stop divider cross-field",
                                        target, malformed, sizeof(malformed),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(malformed, offered, sizeof(malformed));
    malformed[363] = 0u;
    if (!expect_decode_result_unchanged("audio stop latch cross-field",
                                        target, malformed, sizeof(malformed),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    if (!expect_valid_restore(name, target, offered)) goto done;
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_cpu_stop(void)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t offered[TWX_SNAPSHOT_V4_SIZE];
    uint8_t malformed[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    unsigned int tick;
    int ok = 0;

    (void)memset(image, 0xeau, sizeof(image));
    image[0] = 0x02u; /* NMOS 6507 illegal opcode rejected by this CPU table. */
    set_vector(image, 0xf000u);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("CPU stop", "could not create independent CPU-stop instances");
        goto done;
    }
    for (tick = 0u; tick < 64u && !source->unsupported_execution; ++tick) {
        const twx_input input = {0};
        twx_advance_result result;
        if (!advance_one_with_input(source, &input, &result) ||
            result.consumed_color_clocks != 1u) {
            fail("CPU stop", "CPU-stop guest failed to consume a color clock");
            goto done;
        }
    }
    if (!source->unsupported_execution || source->cpu_stage != TWX_CPU_STOPPED ||
        !encode_snapshot("CPU stop", source, offered)) {
        fail("CPU stop", "authored unsupported opcode did not produce CPU stop");
        goto done;
    }
    (void)memcpy(malformed, offered, sizeof(malformed));
    malformed[312] = 0xeau; /* STOPPED cannot carry a supported fetched opcode. */
    if (!expect_decode_result_unchanged("CPU stop opcode cross-field", target,
                                        malformed, sizeof(malformed),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(malformed, offered, sizeof(malformed));
    malformed[363] = 0u;
    if (!expect_decode_result_unchanged("CPU stop latch cross-field", target,
                                        malformed, sizeof(malformed),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    if (!expect_valid_restore("CPU stop", target, offered)) goto done;
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_wsync_at_h_zero(void)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t offered[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    unsigned int i;
    int ok = 0;

    (void)memset(image, 0xeau, sizeof(image));
    image[30] = 0xd0u; /* BNE skips one NOP; reset P has Z clear. */
    image[31] = 1u;
    image[32] = 0xeau;
    image[33] = 0xa9u;
    image[34] = 0u;
    image[35] = 0x8du; /* STA $0002 (WSYNC) is the 76th CPU cycle. */
    image[36] = 0x02u;
    image[37] = 0x00u;
    set_vector(image, 0xf000u);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("WSYNC h=0", "could not create WSYNC boundary instances");
        goto done;
    }
    for (i = 0u; i < 228u; ++i) {
        const twx_input input = {0};
        twx_advance_result result;
        if (!advance_one_with_input(source, &input, &result) ||
            result.consumed_color_clocks != 1u) {
            fail("WSYNC h=0", "guest failed before the wrap write");
            goto done;
        }
    }
    if (source->guest_color_clock != 228u ||
        source->horizontal_clock != 0u || !source->tia_wsync_wait ||
        !encode_snapshot("WSYNC h=0", source, offered) ||
        !expect_valid_restore("WSYNC write at h=0 after wrap", target, offered)) {
        fail("WSYNC h=0", "source-produced wait at h=0 did not restore");
        goto done;
    }
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_color_scalar_domains(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t base[TWX_SNAPSHOT_V4_SIZE];
    uint8_t offered[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    static const invalid_case color_invalid[] = {
        {"color player phase range", {{292, 160}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color player motion count range", {{294, 9}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color player motion delay range", {{295, 4}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color player one phase range", {{297, 160}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color player one motion count range", {{299, 9}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color player one motion delay range", {{300, 4}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color poly4 zero", {{275, 0}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color poly9 exceeds width", {{289, 0}, {290, 2}}, 2u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color observer inactive counter", {{354, 1}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color effective unsupported audio", {{271, 2}, {273, 1}}, 2u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile phase range", {{374, 160}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile motion count range", {{375, 9}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile motion delay range", {{376, 4}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile direction range", {{377, 2}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile one phase range", {{378, 160}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile one motion count range", {{379, 9}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile one motion delay range", {{380, 4}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color missile one direction range", {{381, 2}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color ball phase range", {{382, 160}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color ball motion count range", {{383, 9}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color ball motion delay range", {{384, 4}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color ball direction range", {{385, 2}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color collision mask bit fifteen", {{391, 0x80}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color hblank comb below range", {{392, 67}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID},
        {"color hblank comb above range", {{392, 69}}, 1u,
         TWX_SNAPSHOT_RESULT_INVALID}
    };
    static const uint8_t supported_modes[] = {1u, 8u};
    size_t i;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target) ||
        !encode_snapshot("Color domain baseline", source, base)) {
        fail("Color domains", "could not create Color validation baseline");
        goto done;
    }
    if (base[16] != 1u || base[17] != 0u || base[18] != 0u || base[19] != 0u) {
        fail("Color domains", "explicit Color profile wire ID changed");
        goto done;
    }
    for (i = 0u; i < sizeof(color_invalid) / sizeof(color_invalid[0]); ++i) {
        const invalid_case *test = &color_invalid[i];
        size_t edit;
        (void)memcpy(offered, base, sizeof(offered));
        for (edit = 0u; edit < test->edit_count; ++edit) {
            offered[test->edits[edit].offset] = test->edits[edit].value;
        }
        if (!expect_decode_result_unchanged(test->name, target, offered,
                                            sizeof(offered), test->expected))
            goto done;
    }

    /* The Color new-graphics and ball-new-enable latches must mirror their raw
     * registers; a crafted record that breaks either mirror is refused
     * atomically. format4_full_golden is a hand-built Color record whose
     * latches and registers agree after the Phase 27 update. The register-side
     * edits prove the equality is symmetric, and the player-one control covers
     * the second player. */
    (void)memcpy(offered, format4_full_golden, sizeof(offered));
    offered[386] = 0x5bu; /* differs from GRP0 0x5a */
    if (!expect_decode_result_unchanged("color new graphics mirrors GRP0",
                                        target, offered, sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(offered, format4_full_golden, sizeof(offered));
    offered[387] = 0x00u; /* differs from GRP1 0x0f */
    if (!expect_decode_result_unchanged(
            "color player one new graphics mirrors GRP1", target, offered,
            sizeof(offered), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(offered, format4_full_golden, sizeof(offered));
    offered[388] = 0x03u; /* differs from ENABL 0x02 */
    if (!expect_decode_result_unchanged("color ball new enable mirrors ENABL",
                                        target, offered, sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(offered, format4_full_golden, sizeof(offered));
    offered[231] = 0x00u; /* GRP0 no longer equals latch 0x5a */
    if (!expect_decode_result_unchanged(
            "color GRP0 register mirrors new graphics", target, offered,
            sizeof(offered), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(offered, format4_full_golden, sizeof(offered));
    offered[232] = 0x00u; /* GRP1 no longer equals latch 0x0f */
    if (!expect_decode_result_unchanged(
            "color GRP1 register mirrors new graphics", target, offered,
            sizeof(offered), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(offered, format4_full_golden, sizeof(offered));
    offered[235] = 0x00u; /* ENABL no longer equals latch 0x02 */
    if (!expect_decode_result_unchanged(
            "color ENABL register mirrors new enable", target, offered,
            sizeof(offered), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }

    (void)memcpy(offered, base, sizeof(offered));
    offered[292] = 159u;
    offered[293] = 0xffu;
    offered[372] = 0xffu; /* the stored old latch is authoritative */
    offered[294] = 8u;
    offered[295] = 3u;
    offered[296] = 1u;
    if (!expect_valid_restore("Color player upper state boundary", target,
                              offered)) goto done;

    for (i = 0u; i < sizeof(supported_modes) / sizeof(supported_modes[0]); ++i) {
        const uint8_t control = supported_modes[i];
        (void)memcpy(offered, base, sizeof(offered));
        offered[204u + 0x15u] = control;
        offered[204u + 0x19u] = 1u;
        offered[268] = control;
        offered[270] = 1u;
        offered[271] = control;
        offered[273] = 1u;
        if (!expect_valid_restore("Color supported audio mode", target,
                                  offered)) goto done;
    }

    /* Pending unsupported controls are retained until their next audio edge;
     * only an unsupported effective mode without the corresponding stop latch
     * is malformed. */
    (void)memcpy(offered, base, sizeof(offered));
    offered[204u + 0x15u] = 2u;
    offered[204u + 0x19u] = 1u;
    offered[268] = 2u;
    offered[270] = 1u;
    if (!expect_valid_restore("pending unsupported audio before reference edge",
                              target, offered)) goto done;
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_board_identities(void)
{
    static const struct board_wire_case {
        twx_cartridge_id id;
        size_t image_size;
        uint32_t wire_id;
    } cases[] = {
        {TWX_CART_UNBANKED_2K, TWX_ROM_2K_SIZE, 1u},
        {TWX_CART_BANKED_F8_8K, TWX_ROM_SIZE * 2u, 2u},
        {TWX_CART_BANKED_F6_16K, TWX_ROM_SIZE * 4u, 3u},
        {TWX_CART_BANKED_F4_32K, TWX_ROM_SIZE * 8u, 4u}
    };
    uint8_t image[TWX_MAX_CARTRIDGE_ROM] = {0};
    uint8_t bytes[TWX_SNAPSHOT_V4_SIZE];
    size_t i;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        twx_machine *source = NULL;
        twx_machine *target = NULL;
        const uint32_t extent = (uint32_t)cases[i].image_size;
        if (!create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   cases[i].id, image,
                                   cases[i].image_size, &source) ||
            !create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   cases[i].id, image,
                                   cases[i].image_size, &target) ||
            !encode_snapshot("board identity", source, bytes)) {
            twx_machine_destroy(target);
            twx_machine_destroy(source);
            return fail("board identities", "board setup or encode failed");
        }
        if (bytes[20] != (uint8_t)cases[i].wire_id || bytes[21] != 0u ||
            bytes[22] != 0u || bytes[23] != 0u ||
            bytes[24] != (uint8_t)extent ||
            bytes[25] != (uint8_t)(extent >> 8u) ||
            bytes[26] != (uint8_t)(extent >> 16u) ||
            bytes[27] != (uint8_t)(extent >> 24u) ||
            twx_snapshot_decode(target, bytes, sizeof(bytes)) !=
                TWX_SNAPSHOT_RESULT_OK) {
            twx_machine_destroy(target);
            twx_machine_destroy(source);
            return fail("board identities", "explicit wire board mapping changed");
        }
        twx_machine_destroy(target);
        twx_machine_destroy(source);
    }
    return 1;
}

/* The zero 4 KiB cartridge's reset vector is 0x0000, which lands in TIA space
 * and fetches an unsupported opcode once the CPU leaves reset. Keep the zero
 * image's digest, which the golden binds to, but point reset at a JMP-to-self
 * loop so the CPU stays parked while the object counters advance. */
static void park_zero_cartridge(twx_machine *machine)
{
    machine->cartridge[0] = 0x4cu; /* JMP $1000 */
    machine->cartridge[1] = 0x00u;
    machine->cartridge[2] = 0x10u;
    machine->cartridge[0x0ffcu] = 0x00u; /* reset vector 0x1000 */
    machine->cartridge[0x0ffdu] = 0x10u;
}

static int shared_format3_prefix_matches(const uint8_t *v4,
                                         const uint8_t *v3)
{
    size_t i;

    /* The retained format-3 golden is a legacy input; re-encoding it now
     * emits format 4. The version at 8-9 and the payload extent at 28-31 are
     * the only header fields that legitimately differ. */
    for (i = 0u; i < TWX_SNAPSHOT_V3_SIZE; ++i) {
        if (i == 8u || i == 9u || (i >= 28u && i <= 31u)) {
            continue;
        }
        if (v4[i] != v3[i]) {
            return 0;
        }
    }
    return 1;
}

static int case_missile_ball_continuation(void)
{
    enum { CONTINUATION_CLOCKS = 160 };
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t copy_a[TWX_SNAPSHOT_V3_SIZE];
    uint8_t copy_b[TWX_SNAPSHOT_V3_SIZE];
    uint8_t copy_zero[TWX_SNAPSHOT_V3_SIZE];
    uint8_t reencoded[TWX_SNAPSHOT_V4_SIZE];
    twx_av_sample av_a[CONTINUATION_CLOCKS];
    twx_av_sample av_b[CONTINUATION_CLOCKS];
    twx_av_sample av_zero[CONTINUATION_CLOCKS];
    twx_advance_result result_a;
    twx_advance_result result_b;
    twx_advance_result result_zero;
    const twx_input input = {0};
    twx_machine *a = NULL;
    twx_machine *b = NULL;
    twx_machine *zero = NULL;
    size_t i;
    int ok = 0;

    if (format3_object_golden[16] != 1u || format3_object_golden[17] != 0u ||
        format3_object_golden[18] != 0u || format3_object_golden[19] != 0u) {
        fail("object continuation",
             "nonzero object golden lost the Color profile wire");
        goto done;
    }
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &a) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &b) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &zero)) {
        fail("object continuation", "could not create independent Color machines");
        goto done;
    }
    /* The Color-profile nonzero object golden must decode (at its exact
     * format-3 extent) and re-encode the shared format-3 prefix
     * byte-identically before its copies drive the continuation comparison. */
    if (twx_snapshot_decode(a, format3_object_golden,
                            sizeof(format3_object_golden)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(a, reencoded) ||
        !shared_format3_prefix_matches(reencoded, format3_object_golden)) {
        fail("object continuation", "nonzero object golden did not round-trip");
        goto done;
    }

    (void)memcpy(copy_a, format3_object_golden, sizeof(copy_a));
    (void)memcpy(copy_b, format3_object_golden, sizeof(copy_b));
    (void)memcpy(copy_zero, format3_object_golden, sizeof(copy_zero));
    {
        uint8_t *copies[3] = {copy_a, copy_b, copy_zero};
        for (i = 0u; i < 3u; ++i) {
            copies[i][233] = 2u;    /* ENAM0 */
            copies[i][234] = 2u;    /* ENAM1 */
            copies[i][235] = 2u;    /* ENABL */
            copies[i][210] = 0x1eu; /* COLUP0 */
            copies[i][211] = 0x2cu; /* COLUP1 */
            copies[i][212] = 0x3au; /* COLUPF */
        }
    }
    (void)memset(copy_zero + 374, 0, 12u);

    if (twx_snapshot_decode(a, copy_a, sizeof(copy_a)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        twx_snapshot_decode(b, copy_b, sizeof(copy_b)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        twx_snapshot_decode(zero, copy_zero, sizeof(copy_zero)) !=
            TWX_SNAPSHOT_RESULT_OK) {
        fail("object continuation", "object-state copies did not decode");
        goto done;
    }
    park_zero_cartridge(a);
    park_zero_cartridge(b);
    park_zero_cartridge(zero);
    {
        twx_output_buffers output_a = {
            av_a, CONTINUATION_CLOCKS,
            TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        twx_output_buffers output_b = {
            av_b, CONTINUATION_CLOCKS,
            TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        twx_output_buffers output_zero = {
            av_zero, CONTINUATION_CLOCKS,
            TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        const twx_status status_a = twx_machine_advance(
            a, &input, CONTINUATION_CLOCKS, &output_a, &result_a);
        const twx_status status_b = twx_machine_advance(
            b, &input, CONTINUATION_CLOCKS, &output_b, &result_b);
        const twx_status status_zero = twx_machine_advance(
            zero, &input, CONTINUATION_CLOCKS, &output_zero, &result_zero);
        if (status_a != TWX_OK || status_b != TWX_OK ||
            status_zero != TWX_OK ||
            result_a.consumed_color_clocks != CONTINUATION_CLOCKS ||
            result_b.consumed_color_clocks != CONTINUATION_CLOCKS ||
            result_zero.consumed_color_clocks != CONTINUATION_CLOCKS) {
            (void)printf("# ORACLE_MISMATCH: object continuation: advance failed consumed=%llu/%llu/%llu stop=%d/%d/%d\n",
                         (unsigned long long)result_a.consumed_color_clocks,
                         (unsigned long long)result_b.consumed_color_clocks,
                         (unsigned long long)result_zero.consumed_color_clocks,
                         (int)result_a.stop_reason, (int)result_b.stop_reason,
                         (int)result_zero.stop_reason);
            goto done;
        }
    }
    if (memcmp(av_a, av_b, sizeof(av_a)) != 0 ||
        memcmp(a->riot_ram, b->riot_ram, sizeof(a->riot_ram)) != 0 ||
        result_a.stop_reason != result_b.stop_reason) {
        fail("object continuation",
             "two nonzero-object machines diverged on A/V or RIOT RAM");
        goto done;
    }
    if (memcmp(av_a, av_zero, sizeof(av_a)) == 0) {
        fail("object continuation",
             "zero object state produced the same A/V trace as nonzero state");
        goto done;
    }
    (void)puts("SNAPSHOT_OBJECT_CONTINUATION_PASS");
    ok = 1;

done:
    twx_machine_destroy(zero);
    twx_machine_destroy(b);
    twx_machine_destroy(a);
    return ok;
}

static int case_grp_vdel_seed(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t base[TWX_SNAPSHOT_V4_SIZE];
    uint8_t v1[TWX_SNAPSHOT_V1_SIZE];
    uint8_t v3[TWX_SNAPSHOT_V3_SIZE];
    uint8_t after[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target) ||
        !encode_snapshot("GRP/VDEL seed baseline", source, base)) {
        fail("GRP/VDEL seed", "could not create Color seeding instances");
        goto done;
    }

    (void)memcpy(v1, base, sizeof(v1));
    v1[8] = 1u;         /* version 1 */
    v1[28] = 0x34u;     /* payload 308 */
    v1[29] = 0x01u;
    v1[231] = 0x5au;    /* GRP0 */
    v1[241] = 0u;       /* VDELP0 clear */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) || after[372] != 0x5au) {
        fail("GRP/VDEL seed", "format-1 GRP0 did not seed the player 0 latch");
        goto done;
    }

    v1[241] = 1u;       /* VDELP0 set */
    v1[293] = 0x3cu;    /* player 0 delayed graphics */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) || after[372] != 0x3cu) {
        fail("GRP/VDEL seed", "format-1 VDEL did not select the delayed latch");
        goto done;
    }

    /* Formats 2-3 seed old_graphics from the stored latch byte and rebuild
     * new_graphics from the GRP register, so a mid-object save/restore keeps
     * displaying the latch that was live when the snapshot was taken. */
    (void)memcpy(v3, base, sizeof(v3));
    v3[8] = 3u;               /* version 3 */
    v3[28] = 0x42u;           /* payload 322 */
    v3[29] = 0x01u;
    v3[204u + 0x1bu] = 0x5au; /* GRP0 register: new_graphics */
    v3[372] = 0x3cu;          /* player 0 old_graphics */
    v3[293] = 0x3cu;          /* player 0 delayed-graphics wire byte */
    if (twx_snapshot_decode(target, v3, sizeof(v3)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[372] != 0x3cu || after[293] != 0x3cu) {
        fail("GRP/VDEL seed", "format-3 old_graphics latch did not round-trip");
        goto done;
    }
    (void)puts("SNAPSHOT_GRP_VDEL_PASS");
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_format1_diagnostic_grp(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t base[TWX_SNAPSHOT_V4_SIZE];
    uint8_t v1[TWX_SNAPSHOT_V1_SIZE];
    uint8_t after[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target) ||
        !encode_snapshot("format-1 diagnostic GRP baseline", source, base)) {
        fail("format-1 diagnostic GRP",
             "could not create Diagnostic seeding instances");
        goto done;
    }

    /* Diagnostic writes store GRP in the register file but never update the
     * player latches. A legacy format-1 image from such a machine therefore
     * carries a nonzero GRP byte, a zero delayed byte and no latch field. The
     * decoder must not seed the unused latch from GRP and reject the record. */
    (void)memcpy(v1, base, sizeof(v1));
    v1[8] = 1u;          /* version 1 */
    v1[28] = 0x34u;      /* payload 308 */
    v1[29] = 0x01u;
    v1[231] = 0x5au;     /* GRP0 register */
    v1[241] = 0u;        /* VDELP0 clear */
    v1[293] = 0u;        /* player 0 delayed byte */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[386] != 0u || after[387] != 0u ||
        after[372] != 0u || after[373] != 0u) {
        fail("format-1 diagnostic GRP",
             "nonzero GRP v1 record was refused or seeded an unused latch");
        goto done;
    }
    (void)puts("SNAPSHOT_FORMAT1_DIAGNOSTIC_GRP_PASS");
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_format4_full_golden(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t reencoded[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *target = NULL;
    static const uint8_t expected_cx[8] = {
        0xc0u, 0xc0u, 0xc0u, 0xc0u, 0xc0u, 0xc0u, 0x80u, 0xc0u
    };
    size_t i;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("format4 golden", "could not create Color golden target");
        goto done;
    }
    if (twx_snapshot_decode(target, format4_full_golden,
                            sizeof(format4_full_golden)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, reencoded) ||
        memcmp(reencoded, format4_full_golden, sizeof(reencoded)) != 0) {
        fail("format4 golden", "nonzero format-4 golden was not a fixed point");
        goto done;
    }
    for (i = 0u; i < 8u; ++i) {
        const uint8_t actual = twx_tia_read(target, (uint8_t)(0x30u + i));
        if (actual != expected_cx[i]) {
            (void)printf("# ORACLE_MISMATCH: format4 golden CX%zu expected=%02x actual=%02x\n",
                         i, expected_cx[i], actual);
            goto done;
        }
    }
    (void)puts("SNAPSHOT_FORMAT4_GOLDEN_PASS");
    ok = 1;

done:
    twx_machine_destroy(target);
    return ok;
}

static int case_legacy_seed_observable(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t v1[TWX_SNAPSHOT_V1_SIZE];
    uint8_t v2[TWX_SNAPSHOT_V2_SIZE];
    uint8_t v3[TWX_SNAPSHOT_V3_SIZE];
    uint8_t after[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *target = NULL;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("legacy seed", "could not create Color legacy-seed target");
        goto done;
    }

    /* Format 1: new graphics from GRP, old graphics from GRP because VDELP is
     * clear, and the ball pair from ENABL. */
    (void)memcpy(v1, format4_full_golden, sizeof(v1));
    v1[8] = 1u;
    v1[28] = 0x34u;
    v1[29] = 0x01u;
    v1[231] = 0x11u; /* GRP0 */
    v1[232] = 0x22u; /* GRP1 */
    v1[235] = 0x03u; /* ENABL */
    v1[241] = 0u;    /* VDELP0 clear */
    v1[242] = 0u;    /* VDELP1 clear */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[386] != 0x11u || after[387] != 0x22u ||
        after[372] != 0x11u || after[373] != 0x22u ||
        after[388] != 0x03u || after[389] != 0x03u ||
        after[390] != 0u || after[391] != 0u || after[392] != 68u) {
        fail("legacy seed", "format-1 seeds were not observable in a v4 encode");
        goto done;
    }

    /* Formats 2 and 3: old graphics from the stored latch bytes, new graphics
     * from GRP, and the ball pair from ENABL. */
    (void)memcpy(v2, format4_full_golden, sizeof(v2));
    v2[8] = 2u;
    v2[28] = 0x36u;
    v2[29] = 0x01u;
    v2[231] = 0x11u;
    v2[232] = 0x22u;
    v2[235] = 0x03u;
    v2[372] = 0x3cu;
    v2[373] = 0x66u;
    if (twx_snapshot_decode(target, v2, sizeof(v2)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[386] != 0x11u || after[387] != 0x22u ||
        after[372] != 0x3cu || after[373] != 0x66u ||
        after[388] != 0x03u || after[389] != 0x03u ||
        after[390] != 0u || after[391] != 0u || after[392] != 68u) {
        fail("legacy seed", "format-2 seeds were not observable in a v4 encode");
        goto done;
    }

    (void)memcpy(v3, format4_full_golden, sizeof(v3));
    v3[8] = 3u;
    v3[28] = 0x42u;
    v3[29] = 0x01u;
    v3[231] = 0x11u;
    v3[232] = 0x22u;
    v3[235] = 0x03u;
    v3[372] = 0x3cu;
    v3[373] = 0x66u;
    if (twx_snapshot_decode(target, v3, sizeof(v3)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[386] != 0x11u || after[387] != 0x22u ||
        after[372] != 0x3cu || after[373] != 0x66u ||
        after[388] != 0x03u || after[389] != 0x03u ||
        after[390] != 0u || after[391] != 0u || after[392] != 68u) {
        fail("legacy seed", "format-3 seeds were not observable in a v4 encode");
        goto done;
    }
    (void)puts("SNAPSHOT_LEGACY_SEED_PASS");
    ok = 1;

done:
    twx_machine_destroy(target);
    return ok;
}

static int case_stale_latch_control(void)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t wire[TWX_SNAPSHOT_V4_SIZE];
    uint8_t v3[TWX_SNAPSHOT_V3_SIZE];
    uint8_t after[TWX_SNAPSHOT_V4_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    size_t i;
    int ok = 0;

    park_image(image);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("stale latch", "could not create Color stale-state instances");
        goto done;
    }
    twx_tia_write(target, 0x06u, 0x1Eu); /* COLUP0 */
    twx_tia_write(target, 0x1Bu, 0xFFu); /* GRP0 */
    twx_tia_write(target, 0x1Du, 0x02u); /* ENAM0 */
    for (i = 0u; i < 69u; ++i) {
        if (!clock_once(target)) {
            fail("stale latch", "stale-state machine failed to advance");
            goto done;
        }
    }
    if (twx_tia_read(target, 0x30u) == 0u) {
        fail("stale latch", "authored P0-M0 collision did not latch");
        goto done;
    }
    twx_tia_write(target, 0x2Au, 0x00u); /* early HMOVE arms the 76-clock comb */
    if (target->tia_hblank_clocks != 76u) {
        fail("stale latch", "early HMOVE did not extend the comb");
        goto done;
    }

    /* A valid format-3 record carries no collision or comb state. Decoding it
     * into the latched machine must clear the stale latches and reset the
     * comb to 68 rather than inherit them. */
    if (!twx_snapshot_encode(source, wire)) {
        fail("stale latch", "could not encode the clean source");
        goto done;
    }
    (void)memcpy(v3, wire, sizeof(v3));
    v3[8] = 3u;
    v3[28] = 0x42u;
    v3[29] = 0x01u;
    if (twx_snapshot_decode(target, v3, sizeof(v3)) != TWX_SNAPSHOT_RESULT_OK) {
        fail("stale latch", "clean format-3 record did not decode");
        goto done;
    }
    for (i = 0u; i < 8u; ++i) {
        if (twx_tia_read(target, (uint8_t)(0x30u + i)) != 0u) {
            fail("stale latch", "a v3 restore left stale collision latches");
            goto done;
        }
    }
    if (!twx_snapshot_encode(target, after) || after[392] != 68u) {
        fail("stale latch", "a v3 restore did not reset the HBLANK comb");
        goto done;
    }
    (void)puts("SNAPSHOT_STALE_LATCH_PASS");
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int compare_continuation(const char *name,
                                twx_machine *a,
                                twx_machine *b,
                                size_t clocks,
                                const twx_av_sample *av_a,
                                const twx_av_sample *av_b)
{
    if (memcmp(av_a, av_b, clocks * sizeof(twx_av_sample)) != 0) {
        (void)printf("# ORACLE_MISMATCH: %s: A/V samples diverged\n", name);
        return 0;
    }
    if (memcmp(a->riot_ram, b->riot_ram, sizeof(a->riot_ram)) != 0) {
        (void)printf("# ORACLE_MISMATCH: %s: RIOT RAM diverged\n", name);
        return 0;
    }
    return 1;
}

static int case_format4_continuation(void)
{
    enum { MID_LATCH_CLOCKS = 160, MID_OBJECT_CLOCKS = 456 };
    uint8_t image[TWX_ROM_SIZE];
    uint8_t wire[TWX_SNAPSHOT_V4_SIZE];
    uint8_t reencoded[TWX_SNAPSHOT_V4_SIZE];
    uint8_t v3[TWX_SNAPSHOT_V3_SIZE];
    twx_av_sample av_a[MID_LATCH_CLOCKS];
    twx_av_sample av_b[MID_LATCH_CLOCKS];
    twx_av_sample av_obj_a[MID_OBJECT_CLOCKS];
    twx_av_sample av_obj_b[MID_OBJECT_CLOCKS];
    twx_av_sample av_obj_v3[MID_OBJECT_CLOCKS];
    twx_machine *source = NULL;
    twx_machine *restored = NULL;
    twx_machine *object_source = NULL;
    twx_machine *object_restored = NULL;
    twx_machine *object_v3 = NULL;
    const uint8_t ball_color = (uint8_t)(0x1eu >> 1u);
    size_t i;
    int saw_lit_ball = 0;
    int ok = 0;

    park_image(image);

    /* Mid-latch: latch a P0-M0 collision and arm the 76-clock comb on the
     * first visible line, then save mid-line. */
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &restored)) {
        fail("format4 continuation", "could not create mid-latch instances");
        goto done;
    }
    twx_tia_write(source, 0x06u, 0x1Eu); /* COLUP0 */
    twx_tia_write(source, 0x1Bu, 0xFFu); /* GRP0 */
    twx_tia_write(source, 0x1Du, 0x02u); /* ENAM0 */
    for (i = 0u; i < 69u; ++i) {
        if (!clock_once(source)) {
            fail("format4 continuation", "mid-latch machine failed to advance");
            goto done;
        }
    }
    if ((source->tia_collisions & 0x0002u) == 0u) {
        fail("format4 continuation", "authored P0-M0 collision did not latch");
        goto done;
    }
    twx_tia_write(source, 0x2Au, 0x00u); /* early HMOVE arms the comb */
    if (source->tia_hblank_clocks != 76u ||
        !twx_snapshot_encode(source, wire) ||
        (wire[390] == 0u && wire[391] == 0u) || wire[392] != 76u) {
        fail("format4 continuation", "mid-latch wire lost the mask or comb");
        goto done;
    }
    if (twx_snapshot_decode(restored, wire, sizeof(wire)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        restored->tia_collisions != source->tia_collisions) {
        fail("format4 continuation", "mid-latch decode did not restore the mask");
        goto done;
    }
    for (i = 0u; i < 8u; ++i) {
        if (twx_tia_read(restored, (uint8_t)(0x30u + i)) !=
            twx_tia_read(source, (uint8_t)(0x30u + i))) {
            fail("format4 continuation", "mid-latch CX reads diverged");
            goto done;
        }
    }
    if (!twx_snapshot_encode(restored, reencoded) ||
        memcmp(reencoded, wire, sizeof(wire)) != 0) {
        fail("format4 continuation", "mid-latch restore did not re-encode");
        goto done;
    }
    {
        const twx_input input = {0};
        twx_advance_result result_a;
        twx_advance_result result_b;
        twx_output_buffers output_a = {
            av_a, MID_LATCH_CLOCKS, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        twx_output_buffers output_b = {
            av_b, MID_LATCH_CLOCKS, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        if (twx_machine_advance(source, &input, MID_LATCH_CLOCKS,
                                &output_a, &result_a) != TWX_OK ||
            twx_machine_advance(restored, &input, MID_LATCH_CLOCKS,
                                &output_b, &result_b) != TWX_OK ||
            result_a.requested_color_clocks != MID_LATCH_CLOCKS ||
            result_a.consumed_color_clocks != MID_LATCH_CLOCKS ||
            result_b.consumed_color_clocks != MID_LATCH_CLOCKS ||
            result_a.stop_reason != result_b.stop_reason ||
            result_a.samples_written != result_b.samples_written ||
            result_a.observed_frame_boundaries !=
                result_b.observed_frame_boundaries ||
            !compare_continuation("mid-latch tail", source, restored,
                                  MID_LATCH_CLOCKS, av_a, av_b)) {
            fail("format4 continuation", "mid-latch tail diverged");
            goto done;
        }
    }

    /* Mid-object: with VDELBL clear, ENABL 2 loads both ball latches; setting
     * VDELBL and then writing ENABL 0 updates only the new latch, leaving the
     * old latch at 2 while the ENABL register reads 0. */
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &object_source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &object_restored) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &object_v3)) {
        fail("format4 continuation", "could not create mid-object instances");
        goto done;
    }
    twx_tia_write(object_source, 0x1Fu, 0x02u); /* ENABL 2, VDELBL clear */
    twx_tia_write(object_source, 0x27u, 0x01u); /* VDELBL set */
    twx_tia_write(object_source, 0x1Fu, 0x00u); /* new enable 0, old stays 2 */
    twx_tia_write(object_source, 0x08u, 0x1Eu); /* COLUPF lights the ball */
    if (object_source->tia_ball.new_enable != 0u ||
        object_source->tia_ball.old_enable != 2u ||
        object_source->tia_registers[0x1Fu] != 0u) {
        fail("format4 continuation", "VDELBL sequence did not split the latches");
        goto done;
    }
    for (i = 0u; i < 69u; ++i) {
        if (!clock_once(object_source)) {
            fail("format4 continuation", "mid-object machine failed to advance");
            goto done;
        }
    }
    if (!twx_snapshot_encode(object_source, wire) ||
        wire[388] != 0u || wire[389] != 2u ||
        wire[204u + 0x1Fu] != 0u) {
        fail("format4 continuation", "mid-object wire lost the old enable");
        goto done;
    }
    if (twx_snapshot_decode(object_restored, wire, sizeof(wire)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        object_restored->tia_ball.new_enable != 0u ||
        object_restored->tia_ball.old_enable != 2u) {
        fail("format4 continuation", "format-4 restore reseeded the ball enable");
        goto done;
    }

    (void)memcpy(v3, wire, sizeof(v3));
    v3[8] = 3u;
    v3[28] = 0x42u;
    v3[29] = 0x01u;
    if (twx_snapshot_decode(object_v3, v3, sizeof(v3)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        object_v3->tia_ball.old_enable != 0u) {
        fail("format4 continuation", "format-3 restore did not reseed from ENABL");
        goto done;
    }

    {
        const twx_input input = {0};
        twx_advance_result result_a;
        twx_advance_result result_b;
        twx_advance_result result_v3;
        twx_output_buffers output_a = {
            av_obj_a, MID_OBJECT_CLOCKS, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        twx_output_buffers output_b = {
            av_obj_b, MID_OBJECT_CLOCKS, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        twx_output_buffers output_v3 = {
            av_obj_v3, MID_OBJECT_CLOCKS, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        if (twx_machine_advance(object_source, &input, MID_OBJECT_CLOCKS,
                                &output_a, &result_a) != TWX_OK ||
            twx_machine_advance(object_restored, &input, MID_OBJECT_CLOCKS,
                                &output_b, &result_b) != TWX_OK ||
            twx_machine_advance(object_v3, &input, MID_OBJECT_CLOCKS,
                                &output_v3, &result_v3) != TWX_OK ||
            result_a.requested_color_clocks != MID_OBJECT_CLOCKS ||
            result_a.consumed_color_clocks != MID_OBJECT_CLOCKS ||
            result_b.consumed_color_clocks != MID_OBJECT_CLOCKS ||
            result_v3.consumed_color_clocks != MID_OBJECT_CLOCKS ||
            result_a.stop_reason != result_b.stop_reason ||
            result_b.stop_reason != result_v3.stop_reason ||
            result_a.samples_written != result_b.samples_written ||
            result_a.observed_frame_boundaries !=
                result_b.observed_frame_boundaries ||
            !compare_continuation("mid-object tail", object_source,
                                  object_restored, MID_OBJECT_CLOCKS,
                                  av_obj_a, av_obj_b)) {
            fail("format4 continuation", "mid-object tail diverged");
            goto done;
        }
        if (memcmp(av_obj_a, av_obj_v3,
                   MID_OBJECT_CLOCKS * sizeof(twx_av_sample)) == 0) {
            fail("format4 continuation",
                 "format-3 restore did not differ from format 4");
            goto done;
        }
        for (i = 0u; i < MID_OBJECT_CLOCKS; ++i) {
            if (av_obj_b[i].color_code == ball_color) {
                saw_lit_ball = 1;
                break;
            }
        }
        if (!saw_lit_ball) {
            fail("format4 continuation", "restored tail never showed the ball color");
            goto done;
        }
    }
    (void)puts("SNAPSHOT_FORMAT4_CONTINUATION_PASS");
    ok = 1;

done:
    twx_machine_destroy(object_v3);
    twx_machine_destroy(object_restored);
    twx_machine_destroy(object_source);
    twx_machine_destroy(restored);
    twx_machine_destroy(source);
    return ok;
}

static int case_domains(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t base[TWX_SNAPSHOT_V4_SIZE];
    uint8_t offered[TWX_SNAPSHOT_V4_SIZE];
    uint8_t oversized[TWX_SNAPSHOT_V4_SIZE + 1u];
    uint8_t banked_image[TWX_ROM_SIZE * 2u] = {0};
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    size_t i;
    int ok = 0;

    /* A buffer-size mismatch is not expressible as a byte edit, so the outer
     * extent gate and the version-versus-extent branches get their own table.
     * Two rows are shorter than the minimum record; six carry a valid extent
     * with the wrong version byte. */
    static const struct extent_case {
        const char *name;
        uint8_t version;
        size_t offered_size;
    } extent_invalid[] = {
        {"short extent version 1", 1u, 322u},
        {"short extent version 3", 3u, 308u},
        {"version 1 extent 374", 1u, 374u},
        {"version 1 extent 386", 1u, 386u},
        {"version 2 extent 372", 2u, 372u},
        {"version 2 extent 386", 2u, 386u},
        {"version 3 extent 372", 3u, 372u},
        {"version 3 extent 374", 3u, 374u},
        {"version 4 extent 372", 4u, 372u},
        {"version 4 extent 374", 4u, 374u},
        {"version 4 extent 386", 4u, 386u},
        {"version 1 extent 393", 1u, 393u},
        {"version 2 extent 393", 2u, 393u},
        {"version 3 extent 393", 3u, 393u}
    };

    if (!create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target) ||
        !encode_snapshot("domain baseline", source, base)) {
        fail("domains", "could not create domain test baseline");
        goto done;
    }
    {
        const twx_input input = {0};
        twx_advance_result result;
        if (!advance_one_with_input(target, &input, &result)) {
            fail("domains", "could not distinguish refusal target from payload");
            goto done;
        }
    }

    for (i = 0u; i < sizeof(invalid_snapshot_cases) /
                        sizeof(invalid_snapshot_cases[0]); ++i) {
        const invalid_case *test = &invalid_snapshot_cases[i];
        size_t edit;
        (void)memcpy(offered, base, sizeof(offered));
        for (edit = 0u; edit < test->edit_count; ++edit) {
            offered[test->edits[edit].offset] = test->edits[edit].value;
        }
        if (!expect_decode_result_unchanged(test->name, target, offered,
                                            sizeof(offered), test->expected)) {
            goto done;
        }
    }

    for (i = 0u; i < 128u; ++i) {
        size_t bit;
        (void)memcpy(offered, base, sizeof(offered));
        for (bit = 0u; bit < 7u; ++bit) {
            offered[364u + bit] = (uint8_t)((i >> bit) & 1u);
        }
        if (!expect_valid_restore("all canonical logical input combinations",
                                  target, offered)) {
            goto done;
        }
    }

    /* The format admits arbitrary raw TIA bytes, and an audio period may
     * retain a pending update while the prior effective mode still runs. */
    (void)memcpy(offered, base, sizeof(offered));
    offered[204u + 0x06u] = 0xffu;
    if (!expect_valid_restore("raw TIA byte", target, offered)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[204u + 0x15u] = 4u;
    offered[268] = 4u;
    offered[274] = 31u; /* divider may exceed the pending frequency zero */
    if (!expect_valid_restore("pending audio update with retained divider",
                              target, offered)) goto done;

    /* Header, identity, exact extent and framing have stable reason classes. */
    (void)memcpy(offered, base, sizeof(offered));
    offered[8] = 5u;
    if (!expect_decode_result_unchanged("unsupported snapshot version", target,
                                        offered, sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_UNSUPPORTED_VERSION))
        goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[12] = 1u;
    if (!expect_decode_result_unchanged("reserved header", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[0] = 'X';
    if (!expect_decode_result_unchanged("magic field", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[10] = 63u;
    if (!expect_decode_result_unchanged("header extent", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[28] = 0x33u;
    if (!expect_decode_result_unchanged("payload extent", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[16] = 5u;
    if (!expect_decode_result_unchanged("unknown profile wire id", target,
                                        offered, sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[20] = 5u;
    if (!expect_decode_result_unchanged("unknown board wire id", target,
                                        offered, sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[16] = 1u; /* known but different profile */
    if (!expect_decode_result_unchanged("profile identity", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_MISMATCH)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[20] = 1u; /* known but different unbanked board */
    if (!expect_decode_result_unchanged("board identity", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_MISMATCH)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[24] = 0u;
    offered[25] = 0u;
    if (!expect_decode_result_unchanged("image extent identity", target,
                                        offered, sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_MISMATCH)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[32] ^= 1u;
    if (!expect_decode_result_unchanged("digest identity", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_MISMATCH)) goto done;
    if (!expect_decode_result_unchanged("truncated format 4", target, base,
                                        sizeof(base) - 1u,
                                        TWX_SNAPSHOT_RESULT_INVALID) ||
        !expect_decode_result_unchanged("null snapshot", target, NULL,
                                        sizeof(base),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(oversized, base, sizeof(base));
    oversized[sizeof(base)] = 0u;
    if (!expect_decode_result_unchanged("oversized format 4", target,
                                        oversized, sizeof(oversized),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;

    for (i = 0u; i < sizeof(extent_invalid) / sizeof(extent_invalid[0]); ++i) {
        (void)memcpy(offered, base, sizeof(offered));
        offered[8] = extent_invalid[i].version;
        if (!expect_decode_result_unchanged(extent_invalid[i].name, target,
                                            offered,
                                            extent_invalid[i].offered_size,
                                            TWX_SNAPSHOT_RESULT_INVALID)) {
            goto done;
        }
    }

    twx_machine_destroy(target);
    twx_machine_destroy(source);
    target = NULL;
    source = NULL;
    if (!create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_BANKED_F8_8K,
                               banked_image, sizeof(banked_image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC,
                               TWX_CART_BANKED_F8_8K,
                               banked_image, sizeof(banked_image), &target) ||
        !encode_snapshot("F8 bank baseline", source, base)) {
        fail("domains", "could not create F8 bank validation case");
        goto done;
    }
    if (!expect_valid_restore("F8 power-on bank", target, base)) goto done;
    (void)memcpy(offered, base, sizeof(offered));
    offered[371] = 2u;
    if (!expect_decode_result_unchanged("F8 bank range", target, offered,
                                        sizeof(offered),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;

    if (!case_color_scalar_domains() || !case_board_identities() ||
        !case_wsync_at_h_zero() || !case_cpu_stop() ||
        !case_missile_ball_continuation() || !case_grp_vdel_seed() ||
        !case_format1_diagnostic_grp() ||
        !case_format4_full_golden() || !case_legacy_seed_observable() ||
        !case_stale_latch_control() || !case_format4_continuation() ||
        !case_audio_stop(0u, 58u, 113u, "early audio stop") ||
        !case_audio_stop(9u, 1u, 57u, "late audio stop") ||
        !case_producer_boundaries()) goto done;
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    if (ok) (void)puts("SNAPSHOT_DOMAINS_PASS");
    return ok;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--case=wire") == 0) {
        return case_wire() ? 0 : 1;
    }
    if (argc == 2 && strcmp(argv[1], "--case=domains") == 0) {
        return case_domains() ? 0 : 1;
    }
    (void)fprintf(stderr, "usage: %s --case=wire|domains\n", argv[0]);
    return 2;
}
