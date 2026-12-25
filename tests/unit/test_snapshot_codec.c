#include "internal/twx_internal.h"
#include "../fixtures/snapshot_wire_expectations.h"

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

/* Independent format-5 wire image for the same newly loaded diagnostic 4 KiB
 * zero-filled cartridge. It repeats the format-4 golden's designated bytes
 * with the wire version at 8 set to 5 and the payload extent at 28-29 set to
 * 497 (0x01f1). Bytes 393-560 are the appended Group A/B fields at their
 * documented all-zero reset values, so they are omitted designated bytes. The
 * reset encode now carries the documented deterministic power-on RIOT timer
 * policy at offsets 196-203 (value $FF, little-endian prescale $0040, phase
 * $0001, running, no interrupt, no underflow); the wire size and version are
 * unchanged. The numeric offsets are the wire contract, not C object
 * offsets. */
static const uint8_t format5_golden[TWX_SNAPSHOT_V5_SIZE] = {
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

/* Independent format-6 wire image for the same newly loaded diagnostic 4 KiB
 * zero-filled cartridge. It repeats the format-5 golden's designated bytes
 * verbatim through byte 560, sets the wire version at 8 to 6 and the payload
 * extent at 28-29 to 498 (0x01f2), and appends byte 561 = 0xFF. Byte 561 is the
 * documented 0xFF power-on seed plus "no bus advance occurred", authored from
 * the contract, never captured from the encoder. The numeric offsets are the
 * wire contract, not C object offsets. */
static const uint8_t format6_golden[TWX_SNAPSHOT_V6_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 6, [10] = 64,
    [24] = 0, [25] = 16,
    [28] = 0xf2, [29] = 0x01,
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
    [392] = 68,
    [561] = 0xff
};

/* Independent nonzero format-5 fixed point: the Color reset wire (format5_golden
 * with the profile byte at 16 set to 1) plus nonzero appended Group A/B fields.
 * It proves the encoder reads every appended field rather than writing zeros.
 * resample_phase 39,374,999 is 0x0258d097; filter_history[0] is 1 and [15] is
 * -1; dc_previous_input is -2^46 (the inclusive lower bound, 0xffffc00000000000
 * in two's complement); dc_previous_output is 0x0102030405060708; peak is
 * 0x01020304, which is above INT16_MAX, so the clip count may be UINT32_MAX.
 * Channel 0 carries divider_count 0x1f with divider_res 0 and channel 1 carries
 * divider_res 1 with divider_count 0, so both satisfy the Group A reset-latch
 * invariant while still exercising nonzero fields. Offsets 196-203 carry the
 * documented deterministic power-on RIOT timer tuple from the reset wire; the
 * wire size and version are unchanged.
 *
 * This record is an immutable encode-only fixed point: its dc_previous_output
 * 0x0102030405060708 exceeds the 2^48 bound and its dc_previous_input -2^46
 * with a zero ring sum yields a negative level_q23, so audio_output_state_valid
 * refuses it. It must never be offered to the decoder. */
static const uint8_t format5_state_golden[TWX_SNAPSHOT_V5_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 5, [10] = 64,
    [16] = 1,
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
    [392] = 68,
    [393] = 0x1f, [394] = 0x15, [395] = 0x0b,
    [396] = 1, [397] = 0, [398] = 1,
    [399] = 0, [400] = 0x1f, [401] = 0x0f,
    [402] = 0, [403] = 1, [404] = 0,
    [405] = 0x97, [406] = 0xd0, [407] = 0x58, [408] = 0x02,
    [409] = 1,
    [529] = 0xff, [530] = 0xff, [531] = 0xff, [532] = 0xff,
    [533] = 0xff, [534] = 0xff, [535] = 0xff, [536] = 0xff,
    [542] = 0xc0, [543] = 0xff, [544] = 0xff,
    [545] = 0x08, [546] = 0x07, [547] = 0x06, [548] = 0x05,
    [549] = 0x04, [550] = 0x03, [551] = 0x02, [552] = 0x01,
    [553] = 0x04, [554] = 0x03, [555] = 0x02, [556] = 0x01,
    [557] = 0xff, [558] = 0xff, [559] = 0xff, [560] = 0xff
};

/* Independent nonzero format-6 fixed point, decoder-valid by construction. It
 * repeats format5_state_golden's header with the version at 8 set to 6 and the
 * payload extent at 28-29 set to 498 (0x01f2), authors byte 561 = 0x5A as an
 * independently chosen in-domain nonzero, non-0xFF latch, and replaces the
 * legacy golden's out-of-domain Group B DC words with in-domain values:
 * dc_previous_input 0x0000009900000000 (bytes 537-544 = 00 00 00 00 99 00 00
 * 00) and dc_previous_output 0x0000010203040506 (bytes 545-552 = 06 05 04 03 02
 * 01 00 00). The input is a multiple of 128 and, with filter_history[0]=1 and
 * [15]=-1 (ring sum 0), yields level_q23 = 0x0000009900000000/128 = 612*2^23,
 * non-negative and Q23-aligned with level 612 a legal gain multiple; the output
 * is far inside +/-2^48, so audio_output_state_valid accepts the record. A
 * the historical projection of a re-save must reproduce this 562-byte record,
 * proving the golden is decoder-valid and the encoder reads the live latch. */
static const uint8_t format6_state_golden[TWX_SNAPSHOT_V6_SIZE] = {
    [0] = 'T', [1] = 'W', [2] = 'X', [3] = 'S',
    [4] = 'T', [5] = 'A', [6] = 'T', [7] = 'E',
    [8] = 6, [10] = 64,
    [16] = 1,
    [24] = 0, [25] = 16,
    [28] = 0xf2, [29] = 0x01,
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
    [392] = 68,
    [393] = 0x1f, [394] = 0x15, [395] = 0x0b,
    [396] = 1, [397] = 0, [398] = 1,
    [399] = 0, [400] = 0x1f, [401] = 0x0f,
    [402] = 0, [403] = 1, [404] = 0,
    [405] = 0x97, [406] = 0xd0, [407] = 0x58, [408] = 0x02,
    [409] = 1,
    [529] = 0xff, [530] = 0xff, [531] = 0xff, [532] = 0xff,
    [533] = 0xff, [534] = 0xff, [535] = 0xff, [536] = 0xff,
    [541] = 0x99,
    [545] = 0x06, [546] = 0x05, [547] = 0x04, [548] = 0x03,
    [549] = 0x02, [550] = 0x01,
    [553] = 0x04, [554] = 0x03, [555] = 0x02, [556] = 0x01,
    [557] = 0xff, [558] = 0xff, [559] = 0xff, [560] = 0xff,
    [561] = 0x5a
};

/* The stopped-timer expectation for a decoded legacy wire. A legacy image
 * carries the old stopped timer (all-zero bytes 196-203), so a decode-and-
 * re-encode must reproduce a stopped timer rather than the model's power-on
 * policy. The buffer is filled from the documented format-6 golden so only the
 * eight timer bytes differ from the reset-encode golden. */
static void twx_test_stopped_timer_golden(uint8_t out[TWX_SNAPSHOT_SIZE])
{
    (void)snapshot65_expected(out, 0, 0, 0);
    (void)memset(out + 196, 0, 8u);
}

static int current_matches_v6(const uint8_t *current, const uint8_t legacy[562], unsigned profile)
{
    uint8_t projected[562];
    return snapshot65_project(projected, current, profile) &&
           memcmp(projected, legacy, sizeof projected) == 0;
}

static int fail(const char *case_name, const char *detail)
{
    (void)printf("# ORACLE_MISMATCH: %s: %s\n", case_name, detail);
    return 0;
}

/* Test-only format-5-only reader control: it accepts exactly the frozen
 * format-5 header (magic, wire version 5, header size 64, payload 497) at the
 * exact 561-byte extent. A production reader must keep accepting formats 1-4;
 * this predicate exists only to prove each legacy wire is distinguishable. */
static int format5_only_reader(const uint8_t *bytes, size_t size)
{
    static const uint8_t magic[8] = {
        (uint8_t)'T', (uint8_t)'W', (uint8_t)'X', (uint8_t)'S',
        (uint8_t)'T', (uint8_t)'A', (uint8_t)'T', (uint8_t)'E'
    };

    if (bytes == NULL || size != TWX_SNAPSHOT_V5_SIZE) {
        return 0;
    }
    return memcmp(bytes, magic, sizeof(magic)) == 0 &&
           bytes[8] == 5u && bytes[9] == 0u &&
           bytes[10] == 64u && bytes[11] == 0u &&
           bytes[28] == 0xf1u && bytes[29] == 0x01u;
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

/* Driven CX bits only. Used by legacy-format lanes where the wire carries no
 * bus latch. CXBLPF (index 6) drives D7 only; every other CX register drives
 * D7/D6. */
static uint8_t cx_driven_bits(uint8_t value, size_t index)
{
    return (uint8_t)(value & (index == 6u ? 0x80u : 0xc0u));
}

static int legacy_prefix_matches(const uint8_t *v5,
                                 const uint8_t *legacy,
                                 size_t legacy_size);

static int case_snapshot65_goldens(void)
{
    static const size_t sizes[9] = {4096, 2048, 8192, 16384, 32768,
                                    8192, 16384, 32768, 8192};
    static const unsigned order[9] = {5, 0, 1, 2, 3, 4, 6, 7, 8};
    static const uint16_t hotspots[3] = {0x1ff8u, 0x1ff6u, 0x1ff4u};
    uint8_t image[32768] = {0}, expected[692], guarded[694], copy[692], again[692];
    unsigned p, n, seeded;
    for (p = 0; p < 3; ++p) for (n = 0; n < 9; ++n) {
        unsigned board = order[n];
        for (seeded = 0; seeded <= (board >= 5); ++seeded) {
            twx_machine *source = NULL, *target = NULL;
            twx_status status;
            size_t size = 0, written = 0, i, difference;
            int ok = 0;
            if (twx_machine_create((twx_profile_id)p, &source) != TWX_OK ||
                twx_machine_create((twx_profile_id)p, &target) != TWX_OK ||
                twx_machine_load_cartridge(source, (twx_cartridge_id)board, image, sizes[board]) != TWX_OK ||
                twx_machine_load_cartridge(target, (twx_cartridge_id)board, image, sizes[board]) != TWX_OK)
                goto golden_done;
            status = twx_machine_snapshot_size(source, &size);
            if (status != TWX_OK) {
                if (board == 5 && p == 0 && !seeded)
                    (void)printf("SNAPSHOT65_RED field=sc_size expected=TWX_OK actual=%s\n",
                                 status == TWX_UNSUPPORTED_CARTRIDGE ? "TWX_UNSUPPORTED_CARTRIDGE" : "OTHER");
                goto golden_done;
            }
            if (size != 692) goto golden_done;
            if (seeded) {
                if (board == 8) {
                    twx_bus_write(source, 0x1fe1u, 0);
                    twx_bus_write(source, 0x1feau, 0);
                    twx_bus_write(source, 0x1ff3u, 0);
                } else {
                    for (i = 0; i < 128; ++i)
                        twx_bus_write(source, (uint16_t)(0x1000u + i), (uint8_t)(i ^ 0xa5u));
                    twx_bus_write(source, hotspots[board - 5], 0);
                }
                twx_bus_write(source, 0x0080u, 0x5au);
            }
            (void)memset(guarded, 0xa5, sizeof guarded);
            if (!snapshot65_expected(expected, board, p, (int)seeded) ||
                twx_machine_save_snapshot(source, guarded + 1, 692, &written) != TWX_OK ||
                written != 692 || guarded[0] != 0xa5 || guarded[693] != 0xa5)
                goto golden_done;
            difference = snapshot65_difference(expected, guarded + 1, 692);
            if (difference != 692) {
                (void)printf("# SNAPSHOT65_MISMATCH board=%u profile=%u seeded=%u offset=%zu expected=%02x actual=%02x\n",
                             board, p, seeded, difference, expected[difference], guarded[1 + difference]);
                goto golden_done;
            }
            (void)memcpy(copy, guarded + 1, sizeof copy);
            if (twx_machine_restore_snapshot(target, guarded + 1, 692) != TWX_OK ||
                memcmp(copy, guarded + 1, 692) != 0 ||
                target->cart_state.bank_offset != (uint16_t)(target->cart_state.bank << target->cart_state.bank_shift) ||
                twx_machine_save_snapshot(target, again, sizeof again, &written) != TWX_OK ||
                written != 692 || memcmp(again, expected, 692) != 0)
                goto golden_done;
            ok = 1;
golden_done:
            twx_machine_destroy(target);
            twx_machine_destroy(source);
            if (!ok) return fail("snapshot65 golden", "current snapshot mismatch");
        }
    }
    puts("SNAPSHOT65_GOLDEN_PASS boards=9 profiles=3 cases=27");
    return 1;
}

static int case_wire(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t guarded[TWX_SNAPSHOT_SIZE + 2u];
    uint8_t api_output[TWX_SNAPSHOT_SIZE + 2u];
    uint8_t legacy_v2[TWX_SNAPSHOT_V2_SIZE];
    uint8_t second[TWX_SNAPSHOT_SIZE];
    uint8_t before[TWX_SNAPSHOT_SIZE];
    uint8_t after[TWX_SNAPSHOT_SIZE];
    uint8_t refused[TWX_SNAPSHOT_SIZE];
    uint8_t color_image[TWX_ROM_SIZE];
    uint8_t collision_wire[TWX_SNAPSHOT_SIZE];
    uint8_t state_wire[TWX_SNAPSHOT_SIZE];
    uint8_t reencoded[TWX_SNAPSHOT_SIZE];
    uint8_t stopped[TWX_SNAPSHOT_SIZE];
    twx_machine *machine = NULL;
    twx_machine *color = NULL;
    twx_machine *restored = NULL;
    twx_machine *state_machine = NULL;
    size_t snapshot_size = 0u;
    size_t written = 0u;
    size_t ci;
    int ok = 0;

    if (!case_snapshot65_goldens()) goto done;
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
    if (!current_matches_v6(guarded + 1u, format6_golden, 0)) {
        fail("wire", "current reset did not project to historical golden");
        goto done;
    }
    if (!twx_snapshot_encode(machine, second) ||
        !current_matches_v6(second, format6_golden, 0)) {
        fail("wire", "repeated save differed from the complete golden image");
        goto done;
    }

    (void)memset(api_output, 0xa5, sizeof(api_output));
    if (twx_machine_snapshot_size(machine, &snapshot_size) != TWX_OK ||
        snapshot_size != TWX_SNAPSHOT_SIZE ||
        twx_machine_save_snapshot(machine, api_output + 1u,
                                  TWX_SNAPSHOT_SIZE, &written) != TWX_OK ||
        written != TWX_SNAPSHOT_SIZE || api_output[0] != 0xa5u ||
        api_output[sizeof(api_output) - 1u] != 0xa5u ||
        !current_matches_v6(api_output + 1u, format6_golden, 0)) {
        fail("wire", "public snapshot sizing, save or historical projection did not match");
        goto done;
    }
    if (api_output[9] != 8u || api_output[29] != 0x74u ||
        api_output[30] != 0x02u) {
        fail("wire", "public snapshot save did not report wire version 8 payload 628");
        goto done;
    }

    twx_test_stopped_timer_golden(stopped);
    if (twx_snapshot_decode(machine, format1_golden, sizeof(format1_golden)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(after, stopped, sizeof(after)) != 0) {
        fail("wire", "frozen format-1 snapshot did not restore and re-encode as v5");
        goto done;
    }

    (void)memcpy(legacy_v2, format1_golden, sizeof(format1_golden));
    legacy_v2[8] = 2u;
    legacy_v2[28] = 0x36u;
    legacy_v2[29] = 0x01u;
    legacy_v2[372] = 0u;
    legacy_v2[373] = 0u;
    twx_test_stopped_timer_golden(stopped);
    if (twx_snapshot_decode(machine, legacy_v2, sizeof(legacy_v2)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(after, stopped, sizeof(after)) != 0) {
        fail("wire", "frozen format-1 plus latch bytes did not restore as v5");
        goto done;
    }

    if (!format5_only_reader(format5_golden, sizeof(format5_golden)) ||
        format5_only_reader(format1_golden, sizeof(format1_golden)) ||
        format5_only_reader(legacy_v2, sizeof(legacy_v2)) ||
        format5_only_reader(format3_object_golden,
                            sizeof(format3_object_golden)) ||
        format5_only_reader(format4_full_golden,
                            sizeof(format4_full_golden))) {
        fail("wire", "format-5-only reader did not separate the five wires");
        goto done;
    }

    twx_test_stopped_timer_golden(stopped);
    if (!clock_once(machine) || !twx_snapshot_encode(machine, before) ||
        twx_snapshot_decode(machine, initial_golden,
                            sizeof(initial_golden)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(after, stopped, sizeof(after)) != 0) {
        fail("wire", "golden state did not restore into the stepped machine");
        goto done;
    }

    if (!clock_once(machine) || !twx_snapshot_encode(machine, before)) {
        fail("wire", "could not encode pre-refusal target");
        goto done;
    }
    (void)snapshot65_expected(refused, 0, 0, 0);
    refused[12] = 1u;
    if (twx_snapshot_decode(machine, refused, sizeof(refused)) !=
            TWX_SNAPSHOT_RESULT_INVALID ||
        !twx_snapshot_encode(machine, after) ||
        memcmp(before, after, sizeof(before)) != 0 ||
        guarded[0] != 0xa5u || guarded[sizeof(guarded) - 1u] != 0xa5u) {
        fail("wire", "reserved-field refusal changed target or canary");
        goto done;
    }

    /* Nonzero Group A/B fixed point: a Color machine loaded with the same zero
     * 4 KiB image carries the golden's digest prefix, and hand-assigned
     * appended state must be reproduced byte for byte. The bus latch is
     * authored 0x5A so the format-6 append is proven non-vacuous. */
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &state_machine) != TWX_OK ||
        state_machine == NULL ||
        twx_machine_load_cartridge(state_machine, TWX_CART_UNBANKED_4K,
                                   image, sizeof(image)) != TWX_OK) {
        fail("wire", "could not create the nonzero format-6 state machine");
        goto done;
    }
    state_machine->tia_audio_channels[0].divider_count = 0x1fu;
    state_machine->tia_audio_channels[0].noise_register = 0x15u;
    state_machine->tia_audio_channels[0].pulse_register = 0x0bu;
    state_machine->tia_audio_channels[0].divider_preres = 1u;
    state_machine->tia_audio_channels[0].divider_res = 0u;
    state_machine->tia_audio_channels[0].audc_latch = 1u;
    state_machine->tia_audio_channels[1].divider_count = 0u;
    state_machine->tia_audio_channels[1].noise_register = 0x1fu;
    state_machine->tia_audio_channels[1].pulse_register = 0x0fu;
    state_machine->tia_audio_channels[1].divider_preres = 0u;
    state_machine->tia_audio_channels[1].divider_res = 1u;
    state_machine->tia_audio_channels[1].audc_latch = 0u;
    state_machine->audio_output.resample_phase = 39374999u;
    state_machine->audio_output.filter_history[0] = 1;
    state_machine->audio_output.filter_history[15] = -1;
    /* In-domain Group B DC words: the input is a multiple of 128 and, with a
     * zero ring sum, yields level_q23 = 612 * 2^23 (level 612, a legal gain
     * multiple); the output is far inside +/-2^48. */
    state_machine->audio_output.dc_previous_input =
        INT64_C(0x0000009900000000);
    state_machine->audio_output.dc_previous_output =
        INT64_C(0x0000010203040506);
    state_machine->audio_output.preclamp_peak = 0x01020304u;
    state_machine->audio_output.preclamp_clip_count = 0xffffffffu;
    state_machine->bus_latch = 0x5au;
    if (!twx_snapshot_encode(state_machine, state_wire) ||
        !current_matches_v6(state_wire, format6_state_golden, 1)) {
        fail("wire",
             "nonzero appended state did not encode the format-6 state golden");
        goto done;
    }

    /* Decode-then-re-encode round trip: the authored format-6 state golden
     * must be accepted by the decoder and reproduced byte for byte, including
     * byte 561 = 0x5A, so a declaration-only golden or a decoder refusal cannot
     * satisfy this lane. A fresh Color machine loaded with the same zero-filled
     * image gives the matching cartridge identity. */
    {
        twx_machine *round_trip = NULL;
        if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &round_trip) != TWX_OK ||
            round_trip == NULL ||
            twx_machine_load_cartridge(round_trip, TWX_CART_UNBANKED_4K,
                                       image, sizeof(image)) != TWX_OK) {
            twx_machine_destroy(round_trip);
            fail("wire", "could not create the format-6 state round-trip machine");
            goto done;
        }
        if (twx_snapshot_decode(round_trip, format6_state_golden,
                                sizeof(format6_state_golden)) !=
                TWX_SNAPSHOT_RESULT_OK ||
            !twx_snapshot_encode(round_trip, state_wire) ||
            !current_matches_v6(state_wire, format6_state_golden, 1) ||
            state_wire[561] != 0x5au) {
            twx_machine_destroy(round_trip);
            fail("wire",
                 "format-6 state golden did not decode and re-encode exactly");
            goto done;
        }
        twx_machine_destroy(round_trip);
    }

    /* V5 re-encode: a decoder-valid format-5 record re-encodes to format 8 with
     * byte 561 = 0xFF and an unchanged prefix. format5_state_golden is never
     * decoded: it is an encode-only fixed point whose Group B DC words fail
     * audio_output_state_valid. */
    {
        twx_machine *legacy = NULL;
        if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &legacy) != TWX_OK ||
            legacy == NULL ||
            twx_machine_load_cartridge(legacy, TWX_CART_UNBANKED_4K,
                                       image, sizeof(image)) != TWX_OK) {
            twx_machine_destroy(legacy);
            fail("wire", "could not create the format-5 re-encode machine");
            goto done;
        }
        if (twx_snapshot_decode(legacy, format5_golden,
                                sizeof(format5_golden)) !=
                TWX_SNAPSHOT_RESULT_OK ||
            !twx_snapshot_encode(legacy, reencoded) ||
            reencoded[8] != 8u || reencoded[28] != 0x74u ||
            reencoded[29] != 0x02u || reencoded[561] != 0xffu ||
            !legacy_prefix_matches(reencoded, format5_golden,
                                   sizeof(format5_golden))) {
            twx_machine_destroy(legacy);
            fail("wire",
                 "format-5 record did not re-encode to format 8 with a 0xFF latch");
            goto done;
        }
        twx_machine_destroy(legacy);
    }

    /* Format 5 serializes the collision latches: a Color machine latches a
     * P0-M0 collision, encodes to the 561-byte wire, and a decode into a
     * fresh Color machine restores the same nonzero CX reads. */
    {
        const size_t wire_size = TWX_SNAPSHOT_SIZE;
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
        /* Format 6 carries the shared bus latch, so the decoded machine's full
         * CX residue (driven bits ORed with the restored latch) must match the
         * source byte for byte. */
        if ((twx_tia_read(color, 0x30u) & 0xc0u) == 0u) {
            fail("wire", "authored P0-M0 collision did not latch");
            goto done;
        }
        for (ci = 0u; ci < 8u; ++ci) {
            source_cx[ci] = twx_tia_read(color, (uint8_t)(0x30u + ci));
        }
        if (wire_size != 692u ||
            !twx_snapshot_encode(color, collision_wire) ||
            collision_wire[8] != 8u ||
            collision_wire[390] == 0u || collision_wire[391] != 0u) {
            fail("wire", "latched machine did not encode a format-8 mask");
            goto done;
        }
        if (twx_snapshot_decode(restored, collision_wire, wire_size) !=
            TWX_SNAPSHOT_RESULT_OK) {
            fail("wire", "format-8 collision record did not decode");
            goto done;
        }
        for (ci = 0u; ci < 8u; ++ci) {
            if (twx_tia_read(restored, (uint8_t)(0x30u + ci)) !=
                source_cx[ci]) {
                fail("wire", "decoded collision latches did not match the source");
                goto done;
            }
        }
        if ((source_cx[0] & 0xc0u) == 0u) {
            fail("wire", "format-4 CXM0P read was unexpectedly clear");
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(state_machine);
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
    /* A stopped timer is the all-zero tuple. Each row starts from the new
     * deterministic power-on state, clears it to stopped except one nonzero
     * field, and requires the stopped branch to reject it. */
    {"riot timer stopped value", {{197, 0}, {199, 0}, {201, 0}}, 3u,
     TWX_SNAPSHOT_RESULT_INVALID},
    {"riot timer stopped prescale", {{196, 0}, {197, 1}, {199, 0}, {201, 0}},
     4u, TWX_SNAPSHOT_RESULT_INVALID},
    {"riot timer stopped phase", {{196, 0}, {197, 0}, {199, 1}, {201, 0}}, 4u,
     TWX_SNAPSHOT_RESULT_INVALID},
    {"riot timer stopped interrupt",
     {{196, 0}, {197, 0}, {199, 0}, {201, 0}, {202, 1}}, 5u,
     TWX_SNAPSHOT_RESULT_INVALID},
    {"riot timer stopped underflow",
     {{196, 0}, {197, 0}, {199, 0}, {201, 0}, {203, 1}}, 5u,
     TWX_SNAPSHOT_RESULT_INVALID},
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
    ONE("format five payload extent", 28, 0x48),
    ONE("v5 channel 0 divider count range", 393, 32),
    ONE("v5 channel 0 noise register range", 394, 32),
    ONE("v5 channel 0 pulse register range", 395, 16),
    ONE("v5 channel 0 divider preres boolean", 396, 2),
    ONE("v5 channel 0 divider res boolean", 397, 2),
    ONE("v5 channel 0 audc latch boolean", 398, 2),
    ONE("v5 channel 1 divider count range", 399, 32),
    ONE("v5 channel 1 noise register range", 400, 32),
    ONE("v5 channel 1 pulse register range", 401, 16),
    ONE("v5 channel 1 divider preres boolean", 402, 2),
    ONE("v5 channel 1 divider res boolean", 403, 2),
    ONE("v5 channel 1 audc latch boolean", 404, 2),
    {"v5 resample phase at denominator",
     {{405, 0x98}, {406, 0xd0}, {407, 0x58}, {408, 0x02}}, 4u,
     TWX_SNAPSHOT_RESULT_INVALID},
    {"v5 channel 0 reset latch with nonzero count",
     {{393, 1}, {397, 1}}, 2u, TWX_SNAPSHOT_RESULT_INVALID},
    {"v5 channel 1 reset latch with nonzero count",
     {{399, 1}, {403, 1}}, 2u, TWX_SNAPSHOT_RESULT_INVALID},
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
                           uint8_t bytes[TWX_SNAPSHOT_SIZE])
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
    uint8_t before[TWX_SNAPSHOT_SIZE];
    uint8_t after[TWX_SNAPSHOT_SIZE];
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
                                const uint8_t bytes[TWX_SNAPSHOT_SIZE])
{
    uint8_t after[TWX_SNAPSHOT_SIZE];
    if (twx_snapshot_decode(target, bytes, TWX_SNAPSHOT_SIZE) !=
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

/* A refused decode must leave the caller's record untouched as well as the
 * live machine: the snapshot bytes are caller-owned input. The expected result
 * is a parameter so cross-region refusals (identity-mismatch) reuse the same
 * machine-and-buffer preservation proof as domain refusals (invalid). */
static int expect_result_preserves_record(const char *name,
                                          twx_machine *target,
                                          const uint8_t *bytes,
                                          size_t size,
                                          twx_snapshot_result expected)
{
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    size_t index;

    if (size != TWX_SNAPSHOT_SIZE) {
        (void)printf("# ORACLE_MISMATCH: %s: refusal helper needs one full record\n",
                     name);
        return 0;
    }
    (void)memcpy(offered, bytes, size);
    if (!expect_decode_result_unchanged(name, target, offered, size, expected)) {
        return 0;
    }
    for (index = 0u; index < size; ++index) {
        if (offered[index] != bytes[index]) {
            (void)printf("# ORACLE_MISMATCH: %s: refusal changed caller byte %zu\n",
                         name, index);
            return 0;
        }
    }
    return 1;
}

static int expect_refusal_preserves_record(const char *name,
                                           twx_machine *target,
                                           const uint8_t *bytes,
                                           size_t size)
{
    return expect_result_preserves_record(name, target, bytes, size,
                                          TWX_SNAPSHOT_RESULT_INVALID);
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
        0xa9, 0x05, 0x85, 0x17,       /* pending frequency 5 */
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
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    uint8_t actual[TWX_SNAPSHOT_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    unsigned int tick;
    int saw_timer_underflow = 0;
    int saw_audio_edge = 0;
    int saw_pending_audio = 0;
    int saw_group_a_populated = 0;
    int saw_aufd_decrease = 0;
    int aufd_decrease_applied = 0;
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
            target->bus_latch != source->bus_latch ||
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
        saw_group_a_populated |=
            source->tia_audio_channels[0].divider_res != 0u &&
            source->tia_audio_channels[0].divider_count == 0u &&
            (source->tia_audio_channels[0].pulse_register != 0u ||
             source->tia_audio_channels[0].noise_register != 0u);
        /* Once Group A is observably populated, author a mid-run AUDF
         * decrease. The next A latches frequency 1 while the counter is above
         * it, a clock-reachable state that the omitted counter-versus-
         * frequency relation would wrongly refuse. */
        if (saw_group_a_populated && !aufd_decrease_applied &&
            source->tia_audio_channels[0].divider_count >= 2u &&
            source->tia_audio_channels[0].divider_count <= 4u &&
            source->tia_audio_channels[0].effective_frequency == 5u) {
            twx_tia_write(source, 0x17u, 1u);
            aufd_decrease_applied = 1;
        }
        saw_aufd_decrease |=
            source->tia_audio_channels[0].effective_frequency == 1u &&
            source->tia_audio_channels[0].divider_count > 1u;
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
        !saw_group_a_populated || !saw_aufd_decrease ||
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

static void build_audio_stop_retired_guest(uint8_t image[TWX_ROM_SIZE],
                                           size_t leading_nops)
{
    static const uint8_t setup[] = {
        0xa9, 0x02, 0x85, 0x15,       /* legal Color AUDC0 mode 2 */
        0xa9, 0x01, 0x85, 0x19,       /* nonzero volume */
        0x4c, 0x00, 0xf0              /* bounded loop */
    };
    size_t i;

    (void)memset(image, 0xeau, TWX_ROM_SIZE);
    for (i = 0u; i < leading_nops && i < 0x00f0u; ++i) {
        image[i] = 0xeau;
    }
    (void)memcpy(image + leading_nops, setup, sizeof(setup));
    set_vector(image, 0xf000u);
}

static int case_audio_stop_retired(size_t leading_nops, const char *name)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    unsigned int tick;
    int ok = 0;

    build_audio_stop_retired_guest(image, leading_nops);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                               TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail(name, "could not create independent audio-retired instances");
        goto done;
    }
    /* Advance past the retired 114-clock edge. A legal AUDC value must run to
     * the budget with no unsupported execution. */
    for (tick = 0u; tick < 228u; ++tick) {
        const twx_input input = {0};
        twx_advance_result result;
        if (!advance_one_with_input(source, &input, &result) ||
            result.consumed_color_clocks != 1u ||
            result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            source->unsupported_execution) {
            fail(name, "legal AUDC=2 latched an unsupported stop");
            goto done;
        }
    }
    if (source->tia_audio_channels[0].effective_control != 2u ||
        !encode_snapshot(name, source, offered) ||
        !expect_valid_restore(name, target, offered)) {
        fail(name, "retired audio stop record did not round-trip");
        goto done;
    }
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_cpu_stop(void)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    uint8_t malformed[TWX_SNAPSHOT_SIZE];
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
    uint8_t offered[TWX_SNAPSHOT_SIZE];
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
    uint8_t base[TWX_SNAPSHOT_SIZE];
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    /* Legacy mirror controls decode the 393-byte format-4 golden; they must
     * not pass sizeof(offered) or the 561-byte extent gate rejects the record. */
    uint8_t legacy[TWX_SNAPSHOT_V4_SIZE];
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
    (void)memcpy(legacy, format4_full_golden, sizeof(legacy));
    legacy[386] = 0x5bu; /* differs from GRP0 0x5a */
    if (!expect_decode_result_unchanged("color new graphics mirrors GRP0",
                                        target, legacy, sizeof(format4_full_golden),
                                        TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(legacy, format4_full_golden, sizeof(legacy));
    legacy[387] = 0x00u; /* differs from GRP1 0x0f */
    if (!expect_decode_result_unchanged(
            "color player one new graphics mirrors GRP1", target, legacy,
            sizeof(format4_full_golden), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(legacy, format4_full_golden, sizeof(legacy));
    legacy[388] = 0x03u; /* differs from ENABL 0x02 */
    if (!expect_decode_result_unchanged("color ball new enable mirrors ENABL",
                                        target, legacy, sizeof(format4_full_golden),
                                        TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(legacy, format4_full_golden, sizeof(legacy));
    legacy[231] = 0x00u; /* GRP0 no longer equals latch 0x5a */
    if (!expect_decode_result_unchanged(
            "color GRP0 register mirrors new graphics", target, legacy,
            sizeof(format4_full_golden), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(legacy, format4_full_golden, sizeof(legacy));
    legacy[232] = 0x00u; /* GRP1 no longer equals latch 0x0f */
    if (!expect_decode_result_unchanged(
            "color GRP1 register mirrors new graphics", target, legacy,
            sizeof(format4_full_golden), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }
    (void)memcpy(legacy, format4_full_golden, sizeof(legacy));
    legacy[235] = 0x00u; /* ENABL no longer equals latch 0x02 */
    if (!expect_decode_result_unchanged(
            "color ENABL register mirrors new enable", target, legacy,
            sizeof(format4_full_golden), TWX_SNAPSHOT_RESULT_INVALID)) {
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

    /* Every legal AUDC value 0-15 is accepted with a nonzero volume: the
     * audio-domain mode gate is retired. */
    for (i = 0u; i < 16u; ++i) {
        const uint8_t control = (uint8_t)i;
        (void)memcpy(offered, base, sizeof(offered));
        offered[204u + 0x15u] = control;
        offered[204u + 0x19u] = 1u;
        offered[268] = control;
        offered[270] = 1u;
        offered[271] = control;
        offered[273] = 1u;
        if (!expect_valid_restore("Color legal audio mode", target,
                                  offered)) goto done;
    }

    /* A pending legal control is retained until its next phase A. */
    (void)memcpy(offered, base, sizeof(offered));
    offered[204u + 0x15u] = 2u;
    offered[204u + 0x19u] = 1u;
    offered[268] = 2u;
    offered[270] = 1u;
    if (!expect_valid_restore("pending legal audio before next A",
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
    uint8_t bytes[TWX_SNAPSHOT_SIZE];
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
     * emits format 5. The version at 8-9 and the payload extent at 28-31 are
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

/* Compare a format-5 re-encode against a legacy record's bytes, skipping the
 * wire version and payload extent that legitimately change. */
static int legacy_prefix_matches(const uint8_t *v5,
                                 const uint8_t *legacy,
                                 size_t legacy_size)
{
    size_t i;

    for (i = 0u; i < legacy_size; ++i) {
        if (i == 8u || i == 9u || (i >= 28u && i <= 31u)) {
            continue;
        }
        if (v5[i] != legacy[i]) {
            return 0;
        }
    }
    return 1;
}

static int appended_bytes_zero(const uint8_t *bytes, size_t begin, size_t end)
{
    size_t i;

    for (i = begin; i < end; ++i) {
        if (bytes[i] != 0u) {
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
    uint8_t reencoded[TWX_SNAPSHOT_SIZE];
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
    uint8_t base[TWX_SNAPSHOT_SIZE];
    uint8_t v1[TWX_SNAPSHOT_V1_SIZE];
    uint8_t v3[TWX_SNAPSHOT_V3_SIZE];
    uint8_t after[TWX_SNAPSHOT_SIZE];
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
    v1[231] = 0x5au;    /* GRP0: new latch */
    v1[241] = 0u;       /* VDELP0 clear */
    v1[293] = 0u;       /* captured old latch (delayed byte) */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[372] != 0u || after[386] != 0x5au) {
        fail("GRP/VDEL seed",
             "format-1 GRP0 new latch and delayed old latch were not both observable");
        goto done;
    }

    v1[241] = 1u;       /* VDELP0 set */
    v1[293] = 0x3cu;    /* player 0 delayed graphics */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) || after[372] != 0x3cu) {
        fail("GRP/VDEL seed", "format-1 delayed byte did not seed the old latch");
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

/* Format 1 has no latch field. The player record's second byte is the old
 * latch captured at save time, so a VDEL-clear record whose delayed bytes
 * differ from GRP must re-encode both the delayed old latches and the GRP new
 * latches. Derived from encode_player writing out[1] = old_graphics; never
 * from a captured run. */
static int case_format1_delayed_seed(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t base[TWX_SNAPSHOT_SIZE];
    uint8_t v1[TWX_SNAPSHOT_V1_SIZE];
    uint8_t after[TWX_SNAPSHOT_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target) ||
        !encode_snapshot("format-1 delayed seed baseline", source, base)) {
        fail("format-1 delayed seed",
             "could not create Color seeding instances");
        goto done;
    }

    (void)memcpy(v1, base, sizeof(v1));
    v1[8] = 1u;         /* version 1 */
    v1[28] = 0x34u;     /* payload 308 */
    v1[29] = 0x01u;
    v1[231] = 0x5au;    /* GRP0: new latch */
    v1[232] = 0x0fu;    /* GRP1: new latch */
    v1[241] = 0u;       /* VDELP0 clear */
    v1[242] = 0u;       /* VDELP1 clear */
    v1[293] = 0x3cu;    /* delayed byte != GRP0 */
    v1[298] = 0x66u;    /* delayed byte != GRP1 */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[372] != 0x3cu || after[373] != 0x66u ||
        after[386] != 0x5au || after[387] != 0x0fu ||
        after[388] != 0u || after[389] != 0u) {
        fail("format-1 delayed seed",
             "VDEL-clear format-1 old latch did not come from the delayed byte");
        goto done;
    }
    (void)puts("SNAPSHOT_FORMAT1_DELAYED_PASS");
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static int case_format1_diagnostic_grp(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t base[TWX_SNAPSHOT_SIZE];
    uint8_t v1[TWX_SNAPSHOT_V1_SIZE];
    uint8_t after[TWX_SNAPSHOT_SIZE];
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
    uint8_t reencoded[TWX_SNAPSHOT_SIZE];
    twx_machine *target = NULL;
    /* The decoded machine's latch is the 0xFF legacy seed, so every CX read
     * returns its driven bits ORed with the matching latch bits. The CXBLPF
     * mask is 0x80, so its D6 follows the latch and the cell is also 0xFF. */
    static const uint8_t expected_cx[8] = {
        0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu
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
        reencoded[8] != 8u || reencoded[28] != 0x74u ||
        reencoded[29] != 0x02u || reencoded[561] != 0xffu ||
        !legacy_prefix_matches(reencoded, format4_full_golden,
                               sizeof(format4_full_golden)) ||
        !appended_bytes_zero(reencoded, 393u, TWX_SNAPSHOT_V5_SIZE)) {
        fail("format4 golden",
             "nonzero format-4 golden did not re-encode as a format-8 fixed point");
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
    uint8_t after[TWX_SNAPSHOT_SIZE];
    twx_machine *target = NULL;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("legacy seed", "could not create Color legacy-seed target");
        goto done;
    }

    /* Format 1: new graphics from GRP, old graphics from the captured delayed
     * bytes (0x3c/0x66), which differ from the overridden GRP (0x11/0x22), and
     * the ball pair from ENABL. */
    (void)memcpy(v1, format4_full_golden, sizeof(v1));
    v1[8] = 1u;
    v1[28] = 0x34u;
    v1[29] = 0x01u;
    v1[231] = 0x11u; /* GRP0 */
    v1[232] = 0x22u; /* GRP1 */
    v1[235] = 0x03u; /* ENABL */
    v1[241] = 0u;    /* VDELP0 clear */
    v1[242] = 0u;    /* VDELP1 clear */
    v1[293] = 0x3cu; /* player 0 captured old latch */
    v1[298] = 0x66u; /* player 1 captured old latch */
    if (twx_snapshot_decode(target, v1, sizeof(v1)) != TWX_SNAPSHOT_RESULT_OK ||
        !twx_snapshot_encode(target, after) ||
        after[386] != 0x11u || after[387] != 0x22u ||
        after[372] != 0x3cu || after[373] != 0x66u ||
        after[388] != 0x03u || after[389] != 0x03u ||
        after[390] != 0u || after[391] != 0u || after[392] != 68u || after[561] != 0xffu ||
        !appended_bytes_zero(after, 393u, TWX_SNAPSHOT_V5_SIZE)) {
        fail("legacy seed", "format-1 seeds were not observable in a v5 encode");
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
        after[390] != 0u || after[391] != 0u || after[392] != 68u || after[561] != 0xffu ||
        !appended_bytes_zero(after, 393u, TWX_SNAPSHOT_V5_SIZE)) {
        fail("legacy seed", "format-2 seeds were not observable in a v5 encode");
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
        after[390] != 0u || after[391] != 0u || after[392] != 68u || after[561] != 0xffu ||
        !appended_bytes_zero(after, 393u, TWX_SNAPSHOT_V5_SIZE)) {
        fail("legacy seed", "format-3 seeds were not observable in a v5 encode");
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
    uint8_t wire[TWX_SNAPSHOT_SIZE];
    uint8_t v3[TWX_SNAPSHOT_V3_SIZE];
    uint8_t after[TWX_SNAPSHOT_SIZE];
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
    if ((twx_tia_read(target, 0x30u) & 0xc0u) == 0u) {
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
        if (cx_driven_bits(twx_tia_read(target, (uint8_t)(0x30u + i)), i) !=
            0u) {
            fail("stale latch", "a v3 restore left stale collision latches");
            goto done;
        }
    }
    if (!twx_snapshot_encode(target, after) || after[392] != 68u || after[561] != 0xffu ||
        !appended_bytes_zero(after, 393u, TWX_SNAPSHOT_V5_SIZE)) {
        fail("stale latch",
             "a v3 restore did not reset the comb or legacy-seed the appended groups");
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

static int case_format5_continuation(void)
{
    enum {
        MID_LATCH_CLOCKS = 160,
        MID_OBJECT_CLOCKS = 456,
        MID_WAVEFORM_CLOCKS = 1092,
        MID_WAVEFORM_TAIL = 160
    };
    uint8_t image[TWX_ROM_SIZE];
    uint8_t wire[TWX_SNAPSHOT_SIZE];
    uint8_t reencoded[TWX_SNAPSHOT_SIZE];
    uint8_t v3[TWX_SNAPSHOT_V3_SIZE];
    twx_av_sample av_a[MID_LATCH_CLOCKS];
    twx_av_sample av_b[MID_LATCH_CLOCKS];
    twx_av_sample av_obj_a[MID_OBJECT_CLOCKS];
    twx_av_sample av_obj_b[MID_OBJECT_CLOCKS];
    twx_av_sample av_obj_v3[MID_OBJECT_CLOCKS];
    twx_av_sample av_wave_a[MID_WAVEFORM_TAIL];
    twx_av_sample av_wave_b[MID_WAVEFORM_TAIL];
    twx_machine *source = NULL;
    twx_machine *restored = NULL;
    twx_machine *object_source = NULL;
    twx_machine *object_restored = NULL;
    twx_machine *object_v3 = NULL;
    twx_machine *wave_source = NULL;
    twx_machine *wave_restored = NULL;
    const uint8_t ball_color = (uint8_t)(0x1eu >> 1u);
    size_t i;
    int saw_lit_ball = 0;
    int saw_wave_high = 0;
    int saw_wave_low = 0;
    int ok = 0;

    park_image(image);

    /* Mid-latch: latch a P0-M0 collision and arm the 76-clock comb on the
     * first visible line, then save mid-line. */
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &restored)) {
        fail("format5 continuation", "could not create mid-latch instances");
        goto done;
    }
    twx_tia_write(source, 0x06u, 0x1Eu); /* COLUP0 */
    twx_tia_write(source, 0x1Bu, 0xFFu); /* GRP0 */
    twx_tia_write(source, 0x1Du, 0x02u); /* ENAM0 */
    for (i = 0u; i < 69u; ++i) {
        if (!clock_once(source)) {
            fail("format5 continuation", "mid-latch machine failed to advance");
            goto done;
        }
    }
    if ((source->tia_collisions & 0x0002u) == 0u) {
        fail("format5 continuation", "authored P0-M0 collision did not latch");
        goto done;
    }
    twx_tia_write(source, 0x2Au, 0x00u); /* early HMOVE arms the comb */
    if (source->tia_hblank_clocks != 76u ||
        !twx_snapshot_encode(source, wire) ||
        (wire[390] == 0u && wire[391] == 0u) || wire[392] != 76u) {
        fail("format5 continuation", "mid-latch wire lost the mask or comb");
        goto done;
    }
    if (twx_snapshot_decode(restored, wire, sizeof(wire)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        restored->tia_collisions != source->tia_collisions ||
        restored->bus_latch != source->bus_latch) {
        fail("format5 continuation", "mid-latch decode did not restore the mask or latch");
        goto done;
    }
    for (i = 0u; i < 8u; ++i) {
        /* Format 6 carries the latch, so the full CX byte must match. */
        if (twx_tia_read(restored, (uint8_t)(0x30u + i)) !=
            twx_tia_read(source, (uint8_t)(0x30u + i))) {
            fail("format5 continuation", "mid-latch CX reads diverged");
            goto done;
        }
    }
    if (!twx_snapshot_encode(restored, reencoded) ||
        memcmp(reencoded, wire, sizeof(wire)) != 0) {
        fail("format5 continuation", "mid-latch restore did not re-encode");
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
            fail("format5 continuation", "mid-latch tail diverged");
            goto done;
        }
    }

    /* Mid-object: ENABL 2 sets the ball new enable, and the following GRP1
     * write unconditionally cross-loads it into the ball old enable. Setting
     * VDELBL and then writing ENABL 0 updates only the new latch, leaving the
     * old latch at 2 while the ENABL register reads 0. */
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &object_source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &object_restored) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &object_v3)) {
        fail("format5 continuation", "could not create mid-object instances");
        goto done;
    }
    twx_tia_write(object_source, 0x1Fu, 0x02u); /* ENABL 2 sets new enable */
    twx_tia_write(object_source, 0x1Cu, 0x00u); /* GRP1 cross-loads old enable=2 */
    twx_tia_write(object_source, 0x27u, 0x01u); /* VDELBL set */
    twx_tia_write(object_source, 0x1Fu, 0x00u); /* new enable 0, old stays 2 */
    twx_tia_write(object_source, 0x08u, 0x1Eu); /* COLUPF lights the ball */
    if (object_source->tia_ball.new_enable != 0u ||
        object_source->tia_ball.old_enable != 2u ||
        object_source->tia_registers[0x1Fu] != 0u) {
        fail("format5 continuation", "VDELBL sequence did not split the latches");
        goto done;
    }
    for (i = 0u; i < 69u; ++i) {
        if (!clock_once(object_source)) {
            fail("format5 continuation", "mid-object machine failed to advance");
            goto done;
        }
    }
    if (!twx_snapshot_encode(object_source, wire) ||
        wire[388] != 0u || wire[389] != 2u ||
        wire[204u + 0x1Fu] != 0u) {
        fail("format5 continuation", "mid-object wire lost the old enable");
        goto done;
    }
    if (twx_snapshot_decode(object_restored, wire, sizeof(wire)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        object_restored->tia_ball.new_enable != 0u ||
        object_restored->tia_ball.old_enable != 2u) {
        fail("format5 continuation", "format-4 restore reseeded the ball enable");
        goto done;
    }

    (void)memcpy(v3, wire, sizeof(v3));
    v3[8] = 3u;
    v3[28] = 0x42u;
    v3[29] = 0x01u;
    if (twx_snapshot_decode(object_v3, v3, sizeof(v3)) !=
            TWX_SNAPSHOT_RESULT_OK ||
        object_v3->tia_ball.old_enable != 0u) {
        fail("format5 continuation", "format-3 restore did not reseed from ENABL");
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
            fail("format5 continuation", "mid-object tail diverged");
            goto done;
        }
        if (memcmp(av_obj_a, av_obj_v3,
                   MID_OBJECT_CLOCKS * sizeof(twx_av_sample)) == 0) {
            fail("format5 continuation",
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
            fail("format5 continuation", "restored tail never showed the ball color");
            goto done;
        }
    }

    /* Mid-waveform: AUDC0 mode 4 at divider 1, saved after 1092 clocks. Under
     * the documented schedule the first high half-period is [944, 1172), so the
     * save sits inside it with a populated Group A state (a nonzero pulse
     * register and divider_count <= 1). The appended audio-generator carrier
     * and output-stage state must restore exactly, the record must be a
     * 692-byte fixed point immediately after restore, and the 160-clock tail
     * crosses the falling edge at 1172. */
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &wave_source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &wave_restored)) {
        fail("format5 continuation", "could not create mid-waveform instances");
        goto done;
    }
    twx_tia_write(wave_source, 0x15u, 0x04u); /* AUDC0 pure tone */
    twx_tia_write(wave_source, 0x19u, 0x05u); /* AUDV0 volume 5 */
    twx_tia_write(wave_source, 0x17u, 0x01u); /* AUDF0 divider 1 */
    for (i = 0u; i < MID_WAVEFORM_CLOCKS; ++i) {
        if (!clock_once(wave_source)) {
            fail("format5 continuation", "mid-waveform machine failed to advance");
            goto done;
        }
    }
    {
        const twx_tia_audio_channel *wave_channel =
            &wave_source->tia_audio_channels[0];
        if (wave_channel->effective_control != 4u ||
            wave_channel->effective_volume != 5u ||
            wave_channel->effective_frequency != 1u ||
            wave_channel->pulse_register == 0u ||
            wave_channel->divider_count > 1u) {
            (void)printf("# ORACLE_MISMATCH: format5 continuation: "
                         "mid-waveform state control=%u volume=%u "
                         "frequency=%u pulse=%u divider_count=%u\n",
                         (unsigned int)wave_channel->effective_control,
                         (unsigned int)wave_channel->effective_volume,
                         (unsigned int)wave_channel->effective_frequency,
                         (unsigned int)wave_channel->pulse_register,
                         (unsigned int)wave_channel->divider_count);
            fail("format5 continuation", "1092 clocks were not mid-waveform");
            goto done;
        }
    }
    if (!encode_snapshot("mid-waveform", wave_source, wire) ||
        twx_snapshot_decode(wave_restored, wire, sizeof(wire)) !=
            TWX_SNAPSHOT_RESULT_OK) {
        fail("format5 continuation", "mid-waveform save/restore failed");
        goto done;
    }
    {
        const twx_tia_audio_channel *source_channel =
            &wave_source->tia_audio_channels[0];
        const twx_tia_audio_channel *restored_channel =
            &wave_restored->tia_audio_channels[0];
        const twx_audio_output_state *source_stage =
            &wave_source->audio_output;
        const twx_audio_output_state *restored_stage =
            &wave_restored->audio_output;
        int stage_equal =
            source_stage->resample_phase == restored_stage->resample_phase &&
            source_stage->dc_previous_input ==
                restored_stage->dc_previous_input &&
            source_stage->dc_previous_output ==
                restored_stage->dc_previous_output &&
            source_stage->preclamp_peak == restored_stage->preclamp_peak &&
            source_stage->preclamp_clip_count ==
                restored_stage->preclamp_clip_count;

        for (i = 0u; stage_equal && i < 16u; ++i) {
            stage_equal = source_stage->filter_history[i] ==
                          restored_stage->filter_history[i];
        }
        if (restored_channel->waveform != source_channel->waveform ||
            restored_channel->divider != source_channel->divider ||
            restored_channel->poly4_state != source_channel->poly4_state ||
            restored_channel->poly9_state != source_channel->poly9_state ||
            restored_channel->divider_count != source_channel->divider_count ||
            restored_channel->noise_register != source_channel->noise_register ||
            restored_channel->pulse_register != source_channel->pulse_register ||
            restored_channel->divider_preres != source_channel->divider_preres ||
            restored_channel->divider_res != source_channel->divider_res ||
            restored_channel->audc_latch != source_channel->audc_latch ||
            !stage_equal) {
            fail("format5 continuation",
                 "mid-waveform restore did not preserve the audio state");
            goto done;
        }
    }
    if (!encode_snapshot("mid-waveform fixed point", wave_restored,
                         reencoded) ||
        memcmp(reencoded, wire, sizeof(wire)) != 0) {
        fail("format5 continuation",
             "mid-waveform restore was not an immediate 692-byte fixed point");
        goto done;
    }
    {
        const twx_input input = {0};
        twx_advance_result result_a;
        twx_advance_result result_b;
        twx_output_buffers output_a = {
            av_wave_a, MID_WAVEFORM_TAIL, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        twx_output_buffers output_b = {
            av_wave_b, MID_WAVEFORM_TAIL, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
        };
        if (twx_machine_advance(wave_source, &input, MID_WAVEFORM_TAIL,
                                &output_a, &result_a) != TWX_OK ||
            twx_machine_advance(wave_restored, &input, MID_WAVEFORM_TAIL,
                                &output_b, &result_b) != TWX_OK ||
            result_a.requested_color_clocks != MID_WAVEFORM_TAIL ||
            result_a.consumed_color_clocks != MID_WAVEFORM_TAIL ||
            result_b.consumed_color_clocks != MID_WAVEFORM_TAIL ||
            result_a.stop_reason != result_b.stop_reason ||
            result_a.samples_written != result_b.samples_written ||
            result_a.observed_frame_boundaries !=
                result_b.observed_frame_boundaries ||
            !compare_continuation("mid-waveform tail", wave_source,
                                  wave_restored, MID_WAVEFORM_TAIL,
                                  av_wave_a, av_wave_b)) {
            fail("format5 continuation", "mid-waveform tail diverged");
            goto done;
        }
        for (i = 0u; i < MID_WAVEFORM_TAIL; ++i) {
            if (av_wave_a[i].audio_channel_0 == 5u) saw_wave_high = 1;
            if (av_wave_a[i].audio_channel_0 == 0u) saw_wave_low = 1;
        }
        if (!saw_wave_high || !saw_wave_low) {
            fail("format5 continuation",
                 "mid-waveform tail did not cross a waveform toggle");
            goto done;
        }
    }
    (void)puts("SNAPSHOT_FORMAT5_CONTINUATION_PASS");
    ok = 1;

done:
    twx_machine_destroy(wave_restored);
    twx_machine_destroy(wave_source);
    twx_machine_destroy(object_v3);
    twx_machine_destroy(object_restored);
    twx_machine_destroy(object_source);
    twx_machine_destroy(restored);
    twx_machine_destroy(source);
    return ok;
}

/* One mutant per appended format-5 field. A valid base record is copied and
 * exactly one field is overwritten with a different in-domain value. The
 * mutated record must decode, apply and re-encode byte-identically, must differ
 * from the base record, and its first differing byte must lie inside the
 * mutated field's span. That combination proves the decoder neither ignores nor
 * normalizes the field. An out-of-domain mutant must be refused and leave the
 * target machine byte-identical. */
typedef struct format5_mutant {
    const char *name;
    size_t offset;
    size_t width;
    uint64_t value;
} format5_mutant;

static void store_le_value(uint8_t *out, size_t width, uint64_t value)
{
    size_t i;

    for (i = 0u; i < width; ++i) {
        out[i] = (uint8_t)(value >> (8u * i));
    }
}

static uint64_t load_le_value(const uint8_t *in, size_t width)
{
    uint64_t value = 0u;
    size_t i;

    for (i = 0u; i < width; ++i) {
        value |= (uint64_t)in[i] << (8u * i);
    }
    return value;
}

static int run_format5_mutant(const char *name,
                              const uint8_t *image,
                              size_t image_size,
                              const uint8_t base[TWX_SNAPSHOT_SIZE],
                              const format5_mutant *mutant)
{
    uint8_t mutated[TWX_SNAPSHOT_SIZE];
    uint8_t reencoded[TWX_SNAPSHOT_SIZE];
    twx_machine *target = NULL;
    size_t first_diff = TWX_SNAPSHOT_SIZE;
    size_t i;
    int ok = 0;

    (void)memcpy(mutated, base, sizeof(mutated));
    store_le_value(mutated + mutant->offset, mutant->width, mutant->value);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, image_size, &target)) {
        fail(name, "could not create a fresh mutant target");
        goto done;
    }
    if (twx_snapshot_decode(target, mutated, sizeof(mutated)) !=
        TWX_SNAPSHOT_RESULT_OK) {
        fail(name, "in-domain mutant was refused");
        goto done;
    }
    if (!encode_snapshot(name, target, reencoded)) goto done;
    if (memcmp(reencoded, mutated, sizeof(reencoded)) != 0) {
        for (i = 0u; i < TWX_SNAPSHOT_SIZE; ++i) {
            if (reencoded[i] != mutated[i]) {
                (void)printf("# ORACLE_MISMATCH: %s: re-encode byte %zu "
                             "expected=%02x actual=%02x\n",
                             name, i, mutated[i], reencoded[i]);
                break;
            }
        }
        fail(name, "in-domain mutant did not re-encode byte-identically");
        goto done;
    }
    if (memcmp(reencoded, base, sizeof(reencoded)) == 0) {
        fail(name, "mutant did not change the record");
        goto done;
    }
    for (i = 0u; i < TWX_SNAPSHOT_SIZE; ++i) {
        if (reencoded[i] != base[i]) {
            first_diff = i;
            break;
        }
    }
    if (first_diff < mutant->offset ||
        first_diff >= mutant->offset + mutant->width) {
        fail(name, "first difference was outside the mutated field span");
        goto done;
    }
    ok = 1;

done:
    twx_machine_destroy(target);
    return ok;
}

static int case_format5_mutants(void)
{
    uint8_t image[TWX_ROM_SIZE];
    uint8_t base[TWX_SNAPSHOT_SIZE];
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    format5_mutant mutants[40];
    size_t mutant_count = 0u;
    size_t i;
    int ok = 0;

    /* Out-of-domain values: one step outside each bounded field's domain, the
     * resample-phase denominator itself, the exact Group B bound edges plus
     * one, and the full-width precision edges. Each must be refused. */
    static const format5_mutant out_of_domain[] = {
        {"v5 mutant ch0 divider count out of domain", 393u, 1u, 32u},
        {"v5 mutant ch0 noise register out of domain", 394u, 1u, 32u},
        {"v5 mutant ch0 pulse register out of domain", 395u, 1u, 16u},
        {"v5 mutant ch0 divider preres out of domain", 396u, 1u, 2u},
        {"v5 mutant ch0 divider res out of domain", 397u, 1u, 2u},
        {"v5 mutant ch0 audc latch out of domain", 398u, 1u, 2u},
        {"v5 mutant ch1 divider preres out of domain", 402u, 1u, 2u},
        {"v5 mutant ch1 divider res out of domain", 403u, 1u, 2u},
        {"v5 mutant ch1 audc latch out of domain", 404u, 1u, 2u},
        {"v5 mutant resample phase at denominator", 405u, 4u, 39375000u},
        {"v5 mutant filter history above 2^40", 409u, 8u,
         UINT64_C(0x0000010000000001)},
        {"v5 mutant filter history INT64_MIN", 409u, 8u,
         UINT64_C(0x8000000000000000)},
        {"v5 mutant filter history INT64_MAX", 409u, 8u,
         UINT64_C(0x7fffffffffffffff)},
        {"v5 mutant dc previous input above 2^46", 537u, 8u,
         UINT64_C(0x0000400000000001)},
        {"v5 mutant dc previous input INT64_MAX", 537u, 8u,
         UINT64_C(0x7fffffffffffffff)},
        {"v5 mutant dc previous output above 2^48", 545u, 8u,
         UINT64_C(0x0001000000000001)},
        {"v5 mutant dc previous output INT64_MAX", 545u, 8u,
         UINT64_C(0x7fffffffffffffff)}
    };

    park_image(image);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source)) {
        fail("format5 mutants", "could not create the mutant source");
        goto done;
    }
    twx_tia_write(source, 0x15u, 0x04u); /* AUDC0 pure tone */
    twx_tia_write(source, 0x19u, 0x05u); /* AUDV0 volume 5 */
    twx_tia_write(source, 0x17u, 0x01u); /* AUDF0 divider 1 */
    /* Keep Group A at its canonical reset pair (count 0, reset latch 0) so
     * each divider field has a single-field in-domain mutant under the new
     * reachability invariant. The nonzero-field proof is the state golden. */
    if (!clock_once(source)) {
        fail("format5 mutants", "mutant source failed to advance");
        goto done;
    }
    if (!encode_snapshot("format5 mutants", source, base)) goto done;

#define ADD_MUTANT(name_, offset_, width_, value_)                            \
    do {                                                                      \
        mutants[mutant_count].name = (name_);                                 \
        mutants[mutant_count].offset = (offset_);                             \
        mutants[mutant_count].width = (width_);                               \
        mutants[mutant_count].value = (value_);                               \
        mutant_count++;                                                       \
    } while (0)

    /* Group A: six named whole-byte fields per channel, offsets 393-404. */
    ADD_MUTANT("v5 mutant ch0 divider count", 393u, 1u, 17u);
    ADD_MUTANT("v5 mutant ch0 noise register", 394u, 1u, 9u);
    ADD_MUTANT("v5 mutant ch0 pulse register", 395u, 1u, 5u);
    ADD_MUTANT("v5 mutant ch0 divider preres", 396u, 1u, 1u);
    ADD_MUTANT("v5 mutant ch0 divider res", 397u, 1u, 1u);
    ADD_MUTANT("v5 mutant ch0 audc latch", 398u, 1u, 1u);
    ADD_MUTANT("v5 mutant ch1 divider count", 399u, 1u, 17u);
    ADD_MUTANT("v5 mutant ch1 noise register", 400u, 1u, 9u);
    ADD_MUTANT("v5 mutant ch1 pulse register", 401u, 1u, 5u);
    ADD_MUTANT("v5 mutant ch1 divider preres", 402u, 1u, 1u);
    ADD_MUTANT("v5 mutant ch1 divider res", 403u, 1u, 1u);
    ADD_MUTANT("v5 mutant ch1 audc latch", 404u, 1u, 1u);
    /* Group B: resample phase, sixteen filter-history slots, both DC words and
     * both pre-clamp counters. The ring identity couples filter_history and
     * dc_previous_input, so their in-domain mutants change exactly one reachable
     * level step (612 * Q23 in the ring, or 128 * 612 * Q23 in the input) and
     * stay consistent; the resample phase, output word and counters are
     * independent. */
    ADD_MUTANT("v5 mutant resample phase", 405u, 4u, 12345678u);
    for (i = 0u; i < 16u; ++i) {
        mutants[mutant_count].name = "v5 mutant filter history slot";
        mutants[mutant_count].offset = 409u + 8u * i;
        mutants[mutant_count].width = 8u;
        mutants[mutant_count].value =
            load_le_value(base + 409u + 8u * i, 8u) +
            UINT64_C(612) * UINT64_C(8388608);
        mutant_count++;
    }
    ADD_MUTANT("v5 mutant dc previous input", 537u, 8u,
               UINT64_C(128) * UINT64_C(612) * UINT64_C(8388608));
    ADD_MUTANT("v5 mutant dc previous output", 545u, 8u,
               UINT64_C(0xffff000000000000)); /* -2^48, the inclusive bound */
    ADD_MUTANT("v5 mutant preclamp peak", 553u, 4u, 0x01020304u);
    /* The DC output bound is independent of the ring identity, so its exact
     * limit is accepted while one step outside is refused by the table above. */
    ADD_MUTANT("v5 mutant dc previous output upper bound", 545u, 8u,
               UINT64_C(0x0001000000000000));
    /* Format-6 latch mutants. The one-clock base's byte 561 is the 0xFF
     * power-on seed, so both a zeroed and an in-domain nonzero value are
     * non-vacuous. Each must decode, re-encode byte-identically and first
     * differ inside byte 561. */
    ADD_MUTANT("v6 mutant bus latch zeroed", 561u, 1u, 0x00u);
    ADD_MUTANT("v6 mutant bus latch in domain", 561u, 1u, 0x5au);

#undef ADD_MUTANT

    for (i = 0u; i < mutant_count; ++i) {
        if (!run_format5_mutant(mutants[i].name, image, sizeof(image), base,
                                &mutants[i])) {
            goto done;
        }
    }

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("format5 mutants", "could not create the refusal target");
        goto done;
    }
    for (i = 0u; i < sizeof(out_of_domain) / sizeof(out_of_domain[0]); ++i) {
        (void)memcpy(offered, base, sizeof(offered));
        store_le_value(offered + out_of_domain[i].offset,
                       out_of_domain[i].width, out_of_domain[i].value);
        if (!expect_decode_result_unchanged(out_of_domain[i].name, target,
                                            offered, sizeof(offered),
                                            TWX_SNAPSHOT_RESULT_INVALID)) {
            goto done;
        }
    }
    /* The clip counter is reachable only with a peak above INT16_MAX, so a
     * lone count mutation is the encoder-impossible peak/clip relation. */
    (void)memcpy(offered, base, sizeof(offered));
    store_le_value(offered + 557u, 4u, 1u);
    if (!expect_decode_result_unchanged(
            "v5 mutant clip count without a clipped peak", target, offered,
            sizeof(offered), TWX_SNAPSHOT_RESULT_INVALID)) {
        goto done;
    }

    (void)puts("SNAPSHOT_FORMAT5_MUTANTS_PASS");
    ok = 1;

done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

/* Drive the real advance path with both TIA channels at their maximum reachable
 * level (volume 15, fastest pure tone, level 30), then prove every Group B word
 * stays inside its decode bound, the ring identity holds, the encoder-produced
 * save round-trips exactly, and the restored machine emits byte-identical PCM
 * on the next advance. This is the worst-case schedule the documented reachable
 * maxima describe. */
static int case_audio_level30_roundtrip(void)
{
    uint8_t image[TWX_ROM_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    uint8_t wire[TWX_SNAPSHOT_SIZE];
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    int16_t source_pcm[TWX_AUDIO_PCM_CAPACITY];
    int16_t target_pcm[TWX_AUDIO_PCM_CAPACITY];
    size_t source_count = 0u;
    size_t target_count = 0u;
    int64_t ring_sum = 0;
    int64_t level_q23;
    unsigned round;
    size_t i;
    int ok = 0;

    park_image(image);
    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &target)) {
        fail("audio-level30", "could not create the round-trip pair");
        goto done;
    }
    /* Both channels at volume 15 on the fastest pure tone: the reachable
     * maximum level is 30. */
    twx_tia_write(source, 0x15u, 0x04u); /* AUDC0 pure tone */
    twx_tia_write(source, 0x17u, 0x00u); /* AUDF0 fastest */
    twx_tia_write(source, 0x19u, 0x0fu); /* AUDV0 volume 15 */
    twx_tia_write(source, 0x16u, 0x04u); /* AUDC1 pure tone */
    twx_tia_write(source, 0x18u, 0x00u); /* AUDF1 fastest */
    twx_tia_write(source, 0x1au, 0x0fu); /* AUDV1 volume 15 */

    /* Eight maximum advances (~18 DC-blocker time constants) settle the stage
     * at the worst-case schedule. */
    for (round = 0u; round < 8u; ++round) {
        if (twx_machine_advance(source, &input,
                                TWX_MAX_ADVANCE_COLOR_CLOCKS, &output,
                                &result) != TWX_OK) {
            fail("audio-level30", "the maximum-level advance failed");
            goto done;
        }
    }

    for (i = 0u; i < 16u; ++i) {
        const int64_t slot = source->audio_output.filter_history[i];

        ring_sum += slot;
        if (slot < -(INT64_C(1) << 40) || slot > (INT64_C(1) << 40)) {
            fail("audio-level30", "a filter-history slot left its bound");
            goto done;
        }
    }
    if (source->audio_output.dc_previous_input < -(INT64_C(1) << 46) ||
        source->audio_output.dc_previous_input > (INT64_C(1) << 46) ||
        source->audio_output.dc_previous_output < -(INT64_C(1) << 48) ||
        source->audio_output.dc_previous_output > (INT64_C(1) << 48)) {
        fail("audio-level30", "a DC word left its bound");
        goto done;
    }
    level_q23 = source->audio_output.dc_previous_input / 128 + ring_sum;
    if (level_q23 < 0 || level_q23 % (int64_t)TWX_AUDIO_Q23 != 0 ||
        level_q23 / (int64_t)TWX_AUDIO_Q23 >
            (int64_t)TWX_AUDIO_LEVEL_MAX * (int64_t)TWX_AUDIO_LEVEL_GAIN) {
        fail("audio-level30", "the reachable ring identity did not hold");
        goto done;
    }
    /* Both channels are written identically, so the schedule toggles between
     * silence and the two-channel maximum (level 30). */
    {
        const int64_t level = level_q23 / (int64_t)TWX_AUDIO_Q23;

        if (level != 0 &&
            level != (int64_t)30 * (int64_t)TWX_AUDIO_LEVEL_GAIN) {
            fail("audio-level30",
                 "the schedule did not drive the two-channel maximum");
            goto done;
        }
    }

    if (!encode_snapshot("audio-level30", source, wire) ||
        !expect_valid_restore("audio-level30", target, wire)) {
        goto done;
    }

    /* After restore, the same subsequent advance must emit byte-identical
     * PCM. */
    if (twx_machine_advance(source, &input, 1024u, &output, &result) !=
            TWX_OK ||
        twx_machine_advance(target, &input, 1024u, &output, &result) !=
            TWX_OK) {
        fail("audio-level30", "the post-restore advance failed");
        goto done;
    }
    if (twx_machine_audio_read(source, source_pcm, TWX_AUDIO_PCM_CAPACITY,
                               &source_count, NULL) != TWX_OK ||
        twx_machine_audio_read(target, target_pcm, TWX_AUDIO_PCM_CAPACITY,
                               &target_count, NULL) != TWX_OK ||
        source_count != target_count ||
        memcmp(source_pcm, target_pcm,
               source_count * sizeof(int16_t)) != 0) {
        fail("audio-level30", "restored PCM diverged from the source");
        goto done;
    }

    (void)printf("SNAPSHOT_AUDIO_LEVEL30_PASS: samples=%zu\n", source_count);
    ok = 1;

done:
    twx_machine_destroy(source);
    twx_machine_destroy(target);
    return ok;
}

/* PAL continuation: the version-9 wire, the version x profile domain table,
 * the profile-resolved resample-phase bound and cross-region refusal. NTSC
 * writes version 8 with wire 0/1; PAL writes version 9 with wire 2, at the
 * same 692-byte extent. A record whose version and wire disagree is a timing
 * domain confusion (INVALID); a record from the other region is an identity
 * mismatch (MISMATCH). Both leave the machine and the caller buffer
 * byte-identical. */
static int case_pal_continuation(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t ntsc_record[TWX_SNAPSHOT_SIZE];
    uint8_t pal_record[TWX_SNAPSHOT_SIZE];
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    twx_machine *ntsc_source = NULL;
    twx_machine *ntsc_target = NULL;
    twx_machine *pal_source = NULL;
    twx_machine *pal_target = NULL;
    int ok = 0;

    if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &ntsc_source) ||
        !create_loaded_machine(TWX_PROFILE_NTSC_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &ntsc_target) ||
        !create_loaded_machine(TWX_PROFILE_PAL_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &pal_source) ||
        !create_loaded_machine(TWX_PROFILE_PAL_COLOR, TWX_CART_UNBANKED_4K,
                               image, sizeof(image), &pal_target) ||
        !encode_snapshot("NTSC v8 record", ntsc_source, ntsc_record) ||
        !encode_snapshot("PAL v9 record", pal_source, pal_record)) {
        fail("PAL continuation", "could not create the PAL/NTSC pair");
        goto done;
    }

    /* The version is selected from the profile wire, not the extent. */
    if (ntsc_record[8] != (uint8_t)TWX_SNAPSHOT_FORMAT_VERSION ||
        ntsc_record[9] != 0u || ntsc_record[16] != 1u ||
        pal_record[8] != (uint8_t)TWX_SNAPSHOT_FORMAT_VERSION_PAL ||
        pal_record[9] != 0u || pal_record[16] != 2u) {
        fail("PAL continuation", "wire version/profile selection is wrong");
        goto done;
    }

    /* Positive siblings: both records restore and re-encode byte-identically. */
    if (!expect_valid_restore("v8 + NTSC color wire", ntsc_target, ntsc_record) ||
        !expect_valid_restore("v9 + PAL wire", pal_target, pal_record)) {
        goto done;
    }

    /* Domain table: version 8 with the PAL wire is invalid. */
    (void)memcpy(offered, ntsc_record, sizeof(offered));
    offered[16] = 2u;
    if (!expect_refusal_preserves_record("v8 + PAL wire", ntsc_target, offered,
                                         sizeof(offered))) {
        goto done;
    }

    /* Domain table: version 9 with an NTSC wire is the mirror image. */
    (void)memcpy(offered, ntsc_record, sizeof(offered));
    offered[8] = (uint8_t)TWX_SNAPSHOT_FORMAT_VERSION_PAL;
    if (!expect_refusal_preserves_record("v9 + NTSC wire", ntsc_target, offered,
                                         sizeof(offered))) {
        goto done;
    }

    /* Profile-resolved phase bound: the PAL denominator refuses the exact
     * bound (39015834, LE 9a 55 53 02). The resampler advances by 528,000 per
     * clock, so encoder-reachable phases are multiples of
     * gcd(528000, 39015834) = 66. 39015768 = 66 * 591148 (LE 58 55 53 02) is
     * reachable, so restoring it proves a genuine PAL save round-trips.
     * 39015833 (LE 99 55 53 02) is not reachable and is kept only as a
     * boundary case for the validator's `<`. */
    (void)memcpy(offered, pal_record, sizeof(offered));
    store_le_value(offered + 405u, 4u, 39015834u);
    if (!expect_refusal_preserves_record("PAL phase at the denominator",
                                         pal_target, offered, sizeof(offered))) {
        goto done;
    }
    (void)memcpy(offered, pal_record, sizeof(offered));
    store_le_value(offered + 405u, 4u, 39015768u);
    if (!expect_valid_restore("PAL phase at an encoder-reachable value",
                              pal_target, offered)) {
        goto done;
    }
    (void)memcpy(offered, pal_record, sizeof(offered));
    store_le_value(offered + 405u, 4u, 39015833u);
    if (!expect_valid_restore("PAL phase boundary just below the denominator",
                              pal_target, offered)) {
        goto done;
    }

    /* Cross-region restore is an identity mismatch in both directions. */
    if (!expect_result_preserves_record("v7 PAL record into NTSC target",
                                        ntsc_target, pal_record,
                                        sizeof(pal_record),
                                        TWX_SNAPSHOT_RESULT_MISMATCH) ||
        !expect_result_preserves_record("v6 NTSC record into PAL target",
                                        pal_target, ntsc_record,
                                        sizeof(ntsc_record),
                                        TWX_SNAPSHOT_RESULT_MISMATCH)) {
        goto done;
    }

    ok = 1;
done:
    twx_machine_destroy(ntsc_target);
    twx_machine_destroy(ntsc_source);
    twx_machine_destroy(pal_target);
    twx_machine_destroy(pal_source);
    return ok;
}

static int case_snapshot65_legacy(void)
{
    static const size_t sizes[5] = {4096, 2048, 8192, 16384, 32768};
    static const size_t extents[7] = {372, 374, 386, 393, 561, 562, 562};
    uint8_t image[32768] = {0}, expected[692], record[692], saved[692];
    unsigned board, profile, version, accepted = 0;
    for (board = 0; board < 5; ++board) for (profile = 0; profile < 3; ++profile) {
        twx_machine *m = NULL;
        if (!create_loaded_machine((twx_profile_id)profile, (twx_cartridge_id)board,
                                   image, sizes[board], &m)) return 0;
        for (version = 1; version <= 7; ++version) {
            size_t extent = extents[version - 1], written = 0;
            unsigned payload = (unsigned)extent - 64u;
            int legal = version <= 5 || (version == 6 && profile < 2) || (version == 7 && profile == 2);
            if (!snapshot65_expected(expected, board, profile, 0)) { twx_machine_destroy(m); return 0; }
            memcpy(record, expected, sizeof record);
            record[8] = (uint8_t)version;
            record[28] = (uint8_t)payload; record[29] = (uint8_t)(payload >> 8);
            if (twx_machine_restore_snapshot(m, record, extent) != (legal ? TWX_OK : TWX_INVALID_SNAPSHOT)) {
                (void)printf("# legacy mismatch board=%u profile=%u version=%u\n", board, profile, version);
                twx_machine_destroy(m); return 0;
            }
            if (legal) {
                ++accepted;
                if (twx_machine_save_snapshot(m, saved, sizeof saved, &written) != TWX_OK ||
                    written != sizeof saved || memcmp(saved, expected, sizeof saved)) {
                    twx_machine_destroy(m); return fail("snapshot65 legacy", "legacy reset seeding changed");
                }
            }
        }
        twx_machine_destroy(m);
    }
    if (accepted != 90) return 0;
    puts("SNAPSHOT_LEGACY_PASS rows=7 boards=5 profiles=3 accepted=90");
    return 1;
}

static int case_snapshot65_refusals(void)
{
    uint8_t image[8192] = {0}, record[692], copy[692];
    twx_machine *m = NULL;
    unsigned board, i;
    if (!create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC, TWX_CART_UNBANKED_4K,
                               image, 4096, &m)) return 0;
    for (board = 5; board <= 8; ++board) {
        for (i = 1; i <= 7; ++i) {
            static const size_t sizes[7] = {372,374,386,393,561,562,562};
            size_t extent = sizes[i-1];
            snapshot65_expected(record, 0, 0, 0);
            record[8] = (uint8_t)i; record[20] = (uint8_t)board;
            record[28] = (uint8_t)(extent - 64); record[29] = (uint8_t)((extent - 64) >> 8);
            memcpy(copy, record, sizeof copy);
            if (!expect_decode_result_unchanged("legacy new-board representation", m, record, extent,
                                                TWX_SNAPSHOT_RESULT_INVALID) ||
                memcmp(copy, record, sizeof copy)) goto bad;
        }
    }
    snapshot65_expected(record, 0, 0, 0); record[32] ^= 1u; record[8] = 10;
    if (!expect_result_preserves_record("unknown before foreign identity", m, record, 692, TWX_SNAPSHOT_RESULT_UNSUPPORTED_VERSION)) goto bad;
    record[8] = 8; record[0] = 'X';
    if (!expect_result_preserves_record("magic before foreign identity", m, record, 692, TWX_SNAPSHOT_RESULT_INVALID)) goto bad;
    record[0] = 'T'; record[10] = 63;
    if (!expect_result_preserves_record("framing before foreign identity", m, record, 692, TWX_SNAPSHOT_RESULT_INVALID)) goto bad;
    record[10] = 64; record[16] = 2;
    if (!expect_result_preserves_record("domain before foreign identity", m, record, 692, TWX_SNAPSHOT_RESULT_INVALID)) goto bad;
    record[16] = 0; record[562] = 1;
    if (!expect_result_preserves_record("identity before state", m, record, 692, TWX_SNAPSHOT_RESULT_MISMATCH)) goto bad;
    record[32] ^= 1u;
    if (!expect_result_preserves_record("RAM on non-RAM board", m, record, 692, TWX_SNAPSHOT_RESULT_INVALID)) goto bad;
    record[562] = 0; record[690] = 1;
    if (!expect_result_preserves_record("unused selector", m, record, 692, TWX_SNAPSHOT_RESULT_INVALID)) goto bad;
    twx_machine_destroy(m); m = NULL;
    if (!create_loaded_machine(TWX_PROFILE_NTSC_DIAGNOSTIC, TWX_CART_BANKED_E0_8K, image, sizeof image, &m)) return 0;
    for (i = 0; i < 3; ++i) {
        snapshot65_expected(record, 8, 0, 0); record[i == 0 ? 371 : 689 + i] = 8;
        if (!expect_result_preserves_record("E0 selector out of range", m, record, 692, TWX_SNAPSHOT_RESULT_INVALID)) goto bad;
    }
    twx_machine_destroy(m);
    return 1;
bad:
    twx_machine_destroy(m);
    return 0;
}

static int case_domains(void)
{
    uint8_t image[TWX_ROM_SIZE] = {0};
    uint8_t base[TWX_SNAPSHOT_SIZE];
    uint8_t offered[TWX_SNAPSHOT_SIZE];
    uint8_t oversized[TWX_SNAPSHOT_SIZE + 1u];
    uint8_t banked_image[TWX_ROM_SIZE * 2u] = {0};
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    twx_machine *wave_source = NULL;
    twx_machine *wave_target = NULL;
    size_t i;
    int ok = 0;

    /* A buffer-size mismatch is not expressible as a byte edit, so the outer
     * extent gate and the version-versus-extent branches get their own table.
     * Each row pairs a version byte with an accepted extent that does not match
     * that version's row size, so the lookup-then-extent gate returns INVALID. */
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
        {"version 3 extent 393", 3u, 393u},
        {"version 5 extent 372", 5u, 372u},
        {"version 5 extent 374", 5u, 374u},
        {"version 5 extent 386", 5u, 386u},
        {"version 5 extent 393", 5u, 393u},
        {"version 6 extent 372", 6u, 372u},
        {"version 6 extent 374", 6u, 374u},
        {"version 6 extent 386", 6u, 386u},
        {"version 6 extent 393", 6u, 393u},
        {"version 6 extent 561", 6u, 561u},
        {"version 5 extent 562", 5u, 562u},
        {"version 6 extent 692", 6u, 692u},
        {"version 7 extent 692", 7u, 692u},
        {"version 8 extent 562", 8u, 562u},
        {"version 9 extent 562", 9u, 562u}
    };

    /* Each accepted boundary sits exactly one step inside its documented
     * domain. expect_valid_restore also proves the machine re-encodes the
     * mutated field, so a decoder that silently normalized it would fail. */
    static const struct boundary_case {
        const char *name;
        byte_edit edits[4];
        size_t edit_count;
    } valid_boundary_cases[] = {
        {"v5 channel 0 divider count upper bound", {{393, 31}}, 1u},
        {"v5 channel 0 noise register upper bound", {{394, 31}}, 1u},
        {"v5 channel 0 pulse register upper bound", {{395, 15}}, 1u},
        {"v5 channel 0 divider preres set", {{396, 1}}, 1u},
        {"v5 channel 0 divider res set", {{397, 1}}, 1u},
        {"v5 channel 0 audc latch set", {{398, 1}}, 1u},
        {"v5 channel 1 divider count upper bound", {{399, 31}}, 1u},
        {"v5 channel 1 noise register upper bound", {{400, 31}}, 1u},
        {"v5 channel 1 pulse register upper bound", {{401, 15}}, 1u},
        {"v5 channel 1 divider preres set", {{402, 1}}, 1u},
        {"v5 channel 1 divider res set", {{403, 1}}, 1u},
        {"v5 channel 1 audc latch set", {{404, 1}}, 1u},
        {"v5 resample phase upper bound",
         {{405, 0x97}, {406, 0xd0}, {407, 0x58}, {408, 0x02}}, 4u}
    };

    if (!case_snapshot65_legacy() || !case_snapshot65_refusals()) goto done;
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

    for (i = 0u; i < sizeof(valid_boundary_cases) /
                        sizeof(valid_boundary_cases[0]); ++i) {
        const struct boundary_case *test = &valid_boundary_cases[i];
        size_t edit;
        (void)memcpy(offered, base, sizeof(offered));
        for (edit = 0u; edit < test->edit_count; ++edit) {
            offered[test->edits[edit].offset] = test->edits[edit].value;
        }
        if (!expect_valid_restore(test->name, target, offered)) {
            goto done;
        }
    }

    /* Group B overflow-safety domains (T-39-04): one refusal per new bound at
     * exactly one step outside its inclusive range, plus the
     * encoder-impossible peak/clip relation. Each refusal must preserve the
     * live machine and the caller's record. */
    {
        static const struct group_b_refusal {
            const char *name;
            size_t offset;
            size_t width;
            uint64_t value;
        } group_b_refusals[] = {
            {"v5 filter history above 2^40", 409u, 8u,
             UINT64_C(0x0000010000000001)},
            {"v5 dc previous input above 2^46", 537u, 8u,
             UINT64_C(0x0000400000000001)},
            {"v5 dc previous output above 2^48", 545u, 8u,
             UINT64_C(0x0001000000000001)}
        };
        size_t refusal;

        for (refusal = 0u;
             refusal < sizeof(group_b_refusals) / sizeof(group_b_refusals[0]);
             ++refusal) {
            (void)memcpy(offered, base, sizeof(offered));
            store_le_value(offered + group_b_refusals[refusal].offset,
                           group_b_refusals[refusal].width,
                           group_b_refusals[refusal].value);
            if (!expect_refusal_preserves_record(
                    group_b_refusals[refusal].name, target, offered,
                    sizeof(offered))) {
                goto done;
            }
        }
    }

    /* WR-07: an in-bound but identity-inconsistent crafted ring must be refused
     * so the accepted and re-encodable state sets cannot diverge. All sixteen
     * slots at 2^40 with a 2^46 input reconstruct a level near 2.16e6; without
     * the identity check the next push would move a slot to about -1.47e13,
     * outside the 2^40 bound. */
    (void)memcpy(offered, base, sizeof(offered));
    for (i = 0u; i < 16u; ++i) {
        store_le_value(offered + 409u + 8u * i, 8u,
                       UINT64_C(0x0000010000000000));
    }
    store_le_value(offered + 537u, 8u, UINT64_C(0x0000400000000000));
    if (!expect_refusal_preserves_record("v5 inconsistent ring identity",
                                         target, offered, sizeof(offered))) {
        goto done;
    }

    (void)memcpy(offered, base, sizeof(offered));
    store_le_value(offered + 557u, 4u, 1u);
    if (!expect_refusal_preserves_record("v5 clip count with unclipped peak",
                                         target, offered, sizeof(offered))) {
        goto done;
    }

    /* The relation accepts a nonzero count once the peak proves a clip, so the
     * new bound does not refuse an encoder-produced clipped run. */
    (void)memcpy(offered, base, sizeof(offered));
    store_le_value(offered + 553u, 4u, 40000u);
    store_le_value(offered + 557u, 4u, 7u);
    if (!expect_valid_restore("v5 clip count with a clipped peak", target,
                              offered)) {
        goto done;
    }

    /* Positive sibling: a stage transient produced by real advances lies
     * inside every new bound and round-trips through the decoder. */
    {
        uint8_t wave_image[TWX_ROM_SIZE];
        size_t clock;

        park_image(wave_image);
        if (!create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                                   TWX_CART_UNBANKED_4K, wave_image,
                                   sizeof(wave_image), &wave_source) ||
            !create_loaded_machine(TWX_PROFILE_NTSC_COLOR,
                                   TWX_CART_UNBANKED_4K, wave_image,
                                   sizeof(wave_image), &wave_target)) {
            fail("domains", "could not create the encoder-produced stage pair");
            goto done;
        }
        twx_tia_write(wave_source, 0x15u, 0x04u); /* AUDC0 pure tone */
        twx_tia_write(wave_source, 0x19u, 0x05u); /* AUDV0 volume 5 */
        twx_tia_write(wave_source, 0x17u, 0x01u); /* AUDF0 divider 1 */
        for (clock = 0u; clock < 1200u; ++clock) {
            if (!clock_once(wave_source)) {
                fail("domains", "encoder-produced stage failed to advance");
                goto done;
            }
        }
        if (wave_source->audio_output.dc_previous_input == 0 &&
            wave_source->audio_output.dc_previous_output == 0) {
            fail("domains", "encoder-produced stage transient was empty");
            goto done;
        }
        if (!encode_snapshot("encoder-produced stage", wave_source, offered) ||
            !expect_valid_restore("encoder-produced stage", wave_target,
                                  offered)) {
            goto done;
        }
    }

    /* The maximum reachable two-channel schedule (level 30) is the case most
     * worth pinning inside the Group B bounds. */
    if (!case_audio_level30_roundtrip()) {
        goto done;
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
    offered[8] = 10u;
    if (!expect_decode_result_unchanged("unsupported snapshot version 10",
                                        target, offered, sizeof(offered),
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
    offered[20] = 9u;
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
    if (!expect_decode_result_unchanged("truncated format 6", target, base,
                                        sizeof(base) - 1u,
                                        TWX_SNAPSHOT_RESULT_INVALID) ||
        !expect_decode_result_unchanged("null snapshot", target, NULL,
                                        sizeof(base),
                                        TWX_SNAPSHOT_RESULT_INVALID)) goto done;
    (void)memcpy(oversized, base, sizeof(base));
    oversized[sizeof(base)] = 0u;
    if (!expect_decode_result_unchanged("oversized format 6", target,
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
        !case_format1_delayed_seed() ||
        !case_format1_diagnostic_grp() ||
        !case_format4_full_golden() || !case_legacy_seed_observable() ||
        !case_stale_latch_control() || !case_format5_continuation() ||
        !case_audio_stop_retired(0u, "early audio stop retired") ||
        !case_audio_stop_retired(9u, "late audio stop retired") ||
        !case_pal_continuation() ||
        !case_producer_boundaries() || !case_format5_mutants()) goto done;
    ok = 1;

done:
    twx_machine_destroy(wave_target);
    twx_machine_destroy(wave_source);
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
