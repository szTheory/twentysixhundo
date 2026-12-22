#include <twentysixhundo/twentysixhundo.h>

#include <stdio.h>
#include <string.h>

/* Phase 54 LADDER-04: the Release-build installed-consumer lane.
 *
 * This executable links the relocated production package (twentysixhundo::core)
 * and never the test core, so it cannot define or require TWX_TEST_TRACE. The
 * guest below proves the unmodeled-read latch is production behavior: an
 * unmodeled read observes the shared bus latch, and the guest stores that
 * observed byte into RIOT RAM where the public API can copy it. A latch
 * compiled only under TWX_TEST_TRACE would instead return the old 0xFF
 * constant fallback and this lane would observe 0xFF.
 *
 * The hand-authored 4 KiB guest is:
 *   F000: LDX #$F0        ; A2 F0
 *   F002: LDA $FF4C,X     ; BD 4C FF  (X=$F0 crosses into page zero: the
 *                         ;              dummy read is at $FF3C and the real
 *                         ;              read is at $003C)
 *   F005: STA $80         ; 85 80     (RIOT RAM address $80 == offset 0)
 *   F007: JMP $F000       ; 4C 00 F0
 *
 * The dummy read at $FF3C is a cartridge byte set to $00, so the latch becomes
 * $00. The real read at $003C decodes to TIA INPT4 (A0-A3 == $C): its driven
 * D7 is 1 while fire is released, and its other seven bits come from the
 * latch ($00), so the read returns $80. The guest stores $80 at RIOT RAM
 * offset 0, which is the only valid observation: the guest stores address $80,
 * and offset $80 is outside the API's 0..127 range. The old constant $FF
 * fallback would store $FF instead. */

enum {
    TWX_OPEN_BUS_IMAGE_SIZE = 4096,
    TWX_OPEN_BUS_ENTRY = 0xf000,
    TWX_OPEN_BUS_DUMMY_OFFSET = 0x0f3c, /* 4 KiB board offset for $FF3C */
    TWX_OPEN_BUS_BUDGET = 256,
    TWX_OPEN_BUS_STEP = 32
};

static int fail(const char *message)
{
    (void)fprintf(stderr, "INSTALLED_OPEN_BUS_READ_FAIL: %s\n", message);
    return 1;
}

static void build_image(uint8_t image[TWX_OPEN_BUS_IMAGE_SIZE])
{
    static const uint8_t program[] = {
        0xa2u, 0xf0u,        /* F000: LDX #$F0 */
        0xbdu, 0x4cu, 0xffu, /* F002: LDA $FF4C,X */
        0x85u, 0x80u,        /* F005: STA $80 */
        0x4cu, 0x00u, 0xf0u  /* F007: JMP $F000 */
    };

    memset(image, 0xeau, TWX_OPEN_BUS_IMAGE_SIZE);
    memcpy(image, program, sizeof(program));
    image[TWX_OPEN_BUS_DUMMY_OFFSET] = 0x00u;
    image[0xffcu] = (uint8_t)(TWX_OPEN_BUS_ENTRY & 0xffu);
    image[0xffdu] = (uint8_t)(TWX_OPEN_BUS_ENTRY >> 8);
}

int main(void)
{
    uint8_t image[TWX_OPEN_BUS_IMAGE_SIZE];
    twx_machine *machine = NULL;
    const twx_input input = {false, false, false, false, false, false, false};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    uint8_t observed = 0u;
    uint64_t consumed = 0u;
    twx_status status;

    build_image(image);
    status = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine);
    if (status != TWX_OK || machine == NULL) {
        return fail("twx_machine_create failed");
    }
    status = twx_machine_load_cartridge(machine,
                                        TWX_CART_UNBANKED_4K,
                                        image,
                                        sizeof(image));
    memset(image, 0, sizeof(image));
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("4 KiB cartridge load failed");
    }
    status = twx_machine_reset(machine);
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("native reset after cartridge load failed");
    }

    while (consumed < TWX_OPEN_BUS_BUDGET) {
        status = twx_machine_advance(machine,
                                     &input,
                                     TWX_OPEN_BUS_STEP,
                                     &output,
                                     &result);
        if (status != TWX_OK ||
            result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            result.consumed_color_clocks != TWX_OPEN_BUS_STEP) {
            twx_machine_destroy(machine);
            return fail("advance did not consume its exact bounded interval");
        }
        consumed += result.consumed_color_clocks;
        if (twx_machine_read_riot_ram(machine, 0u, &observed, 1u) != TWX_OK) {
            twx_machine_destroy(machine);
            return fail("RIOT RAM offset 0 could not be copied");
        }
        if (observed == 0x80u) {
            break;
        }
    }

    if (observed != 0x80u) {
        (void)fprintf(stderr,
                      "INSTALLED_OPEN_BUS_READ_FAIL: observed=0x%02X expected=0x80\n",
                      (unsigned int)observed);
        twx_machine_destroy(machine);
        return 1;
    }
    twx_machine_destroy(machine);
    (void)printf("INSTALLED_OPEN_BUS_READ_PASS: observed=0x%02X\n",
                 (unsigned int)observed);
    return 0;
}
