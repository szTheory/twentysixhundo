#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#define ROM_SIZE 4096u
#define TAP_TEST_COUNT 6u
#define FLAG_CARRY 0x01u

/* Fixture admission: all probe bytes below are project-authored recipes.
 * Local use is based on authorship; redistribution remains reserved. Results
 * are derived from MOS Technology, MCS6500 Programming Manual (1976),
 * §§2.2.1.2/2.2.2.2 and §10.6, and Atari Domestic VCS Field Service Manual,
 * Table 4-1 and motherboard schematic. Rebuild command: the CTest lane
 * `cpu_bus_oracle`; the exact recipe-source SHA-256 is printed in the test log.
 * The selected examples do not assert undocumented decimal flags or invalid
 * BCD behavior. */

static void image_begin(uint8_t image[ROM_SIZE], uint16_t entry)
{
    memset(image, 0xeau, ROM_SIZE);
    image[0xffcu] = (uint8_t)(entry & 0xffu);
    image[0xffdu] = (uint8_t)(entry >> 8);
}

static bool machine_begin(twx_machine **machine,
                          const uint8_t image[ROM_SIZE])
{
    return twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) == TWX_OK &&
           *machine != NULL &&
           twx_machine_load_cartridge(*machine,
                                      TWX_CART_UNBANKED_4K,
                                      image,
                                      ROM_SIZE) == TWX_OK;
}

static bool advance_clocks(twx_machine *machine,
                           uint64_t clocks,
                           twx_output_buffers *output,
                           twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers empty = {NULL, 0u, 0u};
    if (output == NULL) {
        output = &empty;
    }
    return twx_machine_advance(machine, &input, clocks, output, result) ==
           TWX_OK;
}

static bool read_ram(twx_machine *machine, size_t offset, uint8_t *value)
{
    return twx_machine_read_riot_ram(machine, offset, value, 1u) == TWX_OK;
}

static bool test_decimal_binary_and_carry(void)
{
    static const uint8_t code[] = {
        0xf8u,                         /* SED */
        0x18u,                         /* CLC */
        0xa9u, 0x79u, 0x69u, 0x14u,   /* LDA #79; ADC #14 */
        0x85u, 0x80u,                 /* STA RIOT RAM[0] => 93 */
        0x38u,                         /* SEC */
        0xa9u, 0x44u, 0xe9u, 0x29u,   /* LDA #44; SBC #29 */
        0x85u, 0x82u,                 /* STA RIOT RAM[2] => 15 */
        0x90u, 0x04u,                 /* BCC skips marker if carry clear */
        0xa9u, 0x01u, 0x85u, 0x83u,   /* carry marker */
        0xd8u, 0x18u,                  /* CLD; CLC */
        0xa9u, 0x79u, 0x69u, 0x14u,   /* binary 79 + 14 => 8D */
        0x85u, 0x81u,                 /* STA RIOT RAM[1] */
        0x4cu, 0x1du, 0xf0u           /* JMP $F01D */
    };
    uint8_t image[ROM_SIZE];
    uint8_t observed[4] = {0u, 0u, 0u, 0u};
    twx_machine *machine = NULL;
    twx_advance_result result;
    size_t i;
    bool ok;

    image_begin(image, 0xf000u);
    memcpy(image, code, sizeof(code));
    ok = machine_begin(&machine, image) &&
         advance_clocks(machine, 900u, NULL, &result) &&
         result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
         result.consumed_color_clocks == 900u;
    for (i = 0u; ok && i < 4u; i++) {
        ok = read_ram(machine, i, &observed[i]);
    }
    ok = ok && observed[0] == 0x93u && observed[1] == 0x8du &&
         observed[2] == 0x15u && observed[3] == 0x01u;
    if (!ok) {
        (void)printf("# decimal actual: stop=%d consumed=%llu RAM=%02X,%02X,%02X,%02X\n",
                     (int)result.stop_reason,
                     (unsigned long long)result.consumed_color_clocks,
                     observed[0], observed[1], observed[2], observed[3]);
        (void)printf("# cpu actual: A=%02X P=%02X PC=%04X\n",
                     machine->accumulator, machine->status,
                     machine->program_counter);
        for (i = 0u; i < twx_test_trace_count(machine); i++) {
            twx_bus_trace_record record;
            if (twx_test_trace_get(machine, i, &record) && record.write &&
                (record.address == 0x0080u || record.address == 0x0081u ||
                 record.address == 0x0082u || record.address == 0x0083u)) {
                (void)printf("# write cycle=%llu address=%04X value=%02X\n",
                             (unsigned long long)record.cycle,
                             record.address, record.value);
            }
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool get_trace(twx_machine *machine,
                      size_t index,
                      uint64_t cycle,
                      uint16_t address,
                      uint8_t value,
                      twx_bus_device device,
                      bool write)
{
    twx_bus_trace_record record;
    return twx_test_trace_get(machine, index, &record) &&
           record.cycle == cycle && record.address == address &&
           record.value == value && record.device == device &&
           record.write == write;
}

static bool test_reset_and_cartridge_decode(void)
{
    static const uint16_t addresses[] = {
        0x0000u, 0x0000u, 0x0100u, 0x01ffu, 0x01feu, 0x1ffcu, 0x1ffdu
    };
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result;
    size_t i;
    bool ok;

    image_begin(image, 0xf000u);
    ok = machine_begin(&machine, image) &&
         advance_clocks(machine, 21u, NULL, &result) &&
         result.consumed_color_clocks == 21u &&
         twx_test_trace_count(machine) == 7u;
    for (i = 0u; ok && i < 7u; i++) {
        /* $0000/$0100 fold to CXM0P (A0-A3 = 0); the 0xFF seed leaves the
         * undriven low six bits set and no collision drives D7/D6, so the
         * read is (0 & 0xC0) | (0xFF & 0x3F) = 0x3F. */
        const uint8_t value = i == 5u ? 0x00u :
                              (i == 6u ? 0xf0u :
                               (i >= 3u ? 0x00u : 0x3fu));
        const twx_bus_device device = i >= 5u ? TWX_BUS_CARTRIDGE :
                                      (i >= 3u ? TWX_BUS_RIOT_RAM : TWX_BUS_TIA);
        ok = get_trace(machine,
                       i,
                       i + 1u,
                       addresses[i],
                       value,
                       device,
                       false);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool test_branch_cycle_shapes(bool wrong_expected_cycle)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result;
    bool ok;

    /* CLC; NOP; NOP; BCC $F0F0. The operand ends at $F0FF, so the branch
     * crosses from $F100 to $F0F0 and has both dummy reads. */
    image_begin(image, 0xf0fbu);
    image[0x0fbu] = 0x18u;
    image[0x0fcu] = 0xeau;
    image[0x0fdu] = 0xeau;
    image[0x0feu] = 0x90u;
    image[0x0ffu] = 0xf0u;
    image[0x0f0u] = 0x4cu;
    image[0x0f1u] = 0xf0u;
    image[0x0f2u] = 0xf0u;

    ok = machine_begin(&machine, image) &&
         advance_clocks(machine, 21u, NULL, &result);
    if (ok) {
        twx_test_trace_clear(machine);
        ok = advance_clocks(machine, 30u, NULL, &result) &&
             twx_test_trace_count(machine) == 10u &&
             get_trace(machine, 6u, 14u, 0x10feu, 0x90u,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 7u, 15u, 0x10ffu, 0xf0u,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 8u, 16u, 0x1100u, 0xeau,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 9u, 17u,
                       wrong_expected_cycle ? 0x10f0u : 0x11f0u,
                       0xeau, TWX_BUS_CARTRIDGE, false);
    }
    if (!ok && machine != NULL) {
        size_t i;
        (void)printf("# branch trace count=%zu\n", twx_test_trace_count(machine));
        for (i = 0u; i < twx_test_trace_count(machine); i++) {
            twx_bus_trace_record record;
            if (twx_test_trace_get(machine, i, &record)) {
                (void)printf("# trace[%zu] cycle=%llu address=%04X value=%02X rw=%c dev=%d\n",
                             i, (unsigned long long)record.cycle,
                             record.address, record.value,
                             record.write ? 'W' : 'R', (int)record.device);
            }
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool test_branch_not_taken_and_taken(void)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result;
    bool ok;

    /* CLC; BCS +2 is not taken and consumes only its opcode and offset reads. */
    image_begin(image, 0xf000u);
    image[0] = 0x18u;
    image[1] = 0xb0u;
    image[2] = 0x02u;
    image[3] = 0xa9u;
    image[4] = 0x42u;
    ok = machine_begin(&machine, image) &&
         advance_clocks(machine, 21u, NULL, &result);
    if (ok) {
        twx_test_trace_clear(machine);
        ok = advance_clocks(machine, 18u, NULL, &result) &&
             twx_test_trace_count(machine) == 6u &&
             get_trace(machine, 2u, 10u, 0x1001u, 0xb0u,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 3u, 11u, 0x1002u, 0x02u,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 4u, 12u, 0x1003u, 0xa9u,
                       TWX_BUS_CARTRIDGE, false);
    }
    twx_machine_destroy(machine);
    if (!ok) {
        return false;
    }

    /* SEC; BCS +3 takes a same-page dummy read at the fall-through PC. */
    machine = NULL;
    image_begin(image, 0xf000u);
    image[0] = 0x38u;
    image[1] = 0xb0u;
    image[2] = 0x03u;
    image[3] = 0xeau;
    image[4] = 0xeau;
    image[5] = 0xeau;
    image[6] = 0xa9u;
    image[7] = 0x57u;
    ok = machine_begin(&machine, image) &&
         advance_clocks(machine, 21u, NULL, &result);
    if (ok) {
        twx_test_trace_clear(machine);
        ok = advance_clocks(machine, 21u, NULL, &result) &&
             twx_test_trace_count(machine) == 7u &&
             get_trace(machine, 2u, 10u, 0x1001u, 0xb0u,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 3u, 11u, 0x1002u, 0x03u,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 4u, 12u, 0x1003u, 0xeau,
                       TWX_BUS_CARTRIDGE, false) &&
             get_trace(machine, 5u, 13u, 0x1006u, 0xa9u,
                       TWX_BUS_CARTRIDGE, false);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool test_rmw_and_device_aliases(void)
{
    static const uint8_t code[] = {
        0xa9u, 0x12u,                   /* LDA #$12 */
        0x85u, 0x80u,                   /* STA $80 */
        0x26u, 0x80u,                   /* ROL $80: read, old write, new write */
        0xadu, 0x80u, 0x01u, 0x85u, 0x81u, /* RIOT RAM mirror $0180 */
        0xa9u, 0x3eu, 0x8du, 0x49u, 0x00u, /* TIA COLUBK alias $0049 */
        0xadu, 0x4fu, 0x00u, 0x85u, 0x82u, /* LDA $004F abs: high operand $00 */
        0x4cu, 0x15u, 0xf0u
    };
    uint8_t image[ROM_SIZE];
    uint8_t observed[3] = {0u, 0u, 0u};
    twx_av_sample samples[300];
    twx_output_buffers output = {samples, 300u, TWX_CAPTURE_VIDEO};
    twx_machine *machine = NULL;
    twx_advance_result result;
    size_t write_count = 0u;
    size_t i;
    bool saw_ram_mirror_read = false;
    bool saw_tia_alias_write = false;
    bool saw_tia_read = false;
    bool ok;

    image_begin(image, 0xf000u);
    memcpy(image, code, sizeof(code));
    ok = machine_begin(&machine, image) &&
         advance_clocks(machine, 21u, NULL, &result);
    if (ok) {
        twx_test_trace_clear(machine);
        ok = advance_clocks(machine, 300u, &output, &result) &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             result.samples_written == 300u;
    }
    for (i = 0u; ok && i < twx_test_trace_count(machine); i++) {
        twx_bus_trace_record record;
        if (!twx_test_trace_get(machine, i, &record)) {
            ok = false;
            break;
        }
        if (record.write && record.address == 0x0080u) {
            write_count++;
        }
        if (!record.write && record.address == 0x0180u &&
            record.device == TWX_BUS_RIOT_RAM) {
            saw_ram_mirror_read = true;
        }
        if (record.write && record.address == 0x0049u &&
            record.device == TWX_BUS_TIA) {
            saw_tia_alias_write = true;
        }
        if (!record.write && record.address == 0x004fu &&
            record.device == TWX_BUS_TIA && record.value == 0x00u) {
            saw_tia_read = true;
        }
    }
    for (i = 0u; ok && i < 3u; i++) {
        ok = read_ram(machine, i, &observed[i]);
    }
    ok = ok && write_count == 3u &&
         get_trace(machine, 7u, 15u, 0x0080u, 0x12u,
                   TWX_BUS_RIOT_RAM, false) &&
         get_trace(machine, 8u, 16u, 0x0080u, 0x12u,
                   TWX_BUS_RIOT_RAM, true) &&
         get_trace(machine, 9u, 17u, 0x0080u, 0x24u,
                   TWX_BUS_RIOT_RAM, true) &&
         observed[0] == 0x24u &&
         observed[1] == 0x24u && observed[2] == 0x00u &&
         saw_ram_mirror_read && saw_tia_alias_write && saw_tia_read &&
         samples[200].color_code == 0x1fu;
    twx_machine_destroy(machine);
    return ok;
}

static bool test_unsupported_stop_prefix(void)
{
    uint8_t image[ROM_SIZE];
    twx_av_sample samples[100];
    twx_output_buffers output = {samples, 100u, TWX_CAPTURE_VIDEO};
    twx_machine *machine = NULL;
    twx_advance_result result;
    size_t i;
    bool ok;

    image_begin(image, 0xf000u);
    image[0] = 0x02u; /* unsupported opcode: no fabricated successful cycle */
    memset(samples, 0x5a, sizeof(samples));
    ok = machine_begin(&machine, image) &&
         advance_clocks(machine, 100u, &output, &result) &&
         result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION &&
         result.consumed_color_clocks == 24u &&
         result.samples_written == 24u;
    for (i = 24u; ok && i < 100u; i++) {
        const uint8_t *bytes = (const uint8_t *)&samples[i];
        size_t j;
        for (j = 0u; j < sizeof(samples[i]); j++) {
            ok = ok && bytes[j] == 0x5au;
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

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
    const bool wrong_cycle = argc == 2 && strcmp(argv[1], "--wrong-cycle") == 0;
    const bool decimal = test_decimal_binary_and_carry();
    const bool reset = test_reset_and_cartridge_decode();
    const bool branches = test_branch_cycle_shapes(wrong_cycle);
    const bool branch_basic = test_branch_not_taken_and_taken();
    const bool rmw_decode = test_rmw_and_device_aliases();
    const bool unsupported = test_unsupported_stop_prefix();
    const unsigned int failed =
        (!decimal ? 1u : 0u) + (!reset ? 1u : 0u) +
        (!branches ? 1u : 0u) + (!branch_basic ? 1u : 0u) +
        (!rmw_decode ? 1u : 0u) +
        (!unsupported ? 1u : 0u);

    (void)printf("1..%u\n", TAP_TEST_COUNT);
    (void)printf("# recipe-source-sha256: %s\n", TWX_ORACLE_SOURCE_SHA256);
    tap_result(1u, "normal_boot_decimal_binary_and_carry", decimal);
    tap_result(2u, "reset_vector_and_13_bit_cartridge_decode", reset);
    tap_result(3u, "branch_page_cross_cycles", branches);
    tap_result(4u, "branch_taken_and_not_taken_cycles", branch_basic);
    tap_result(5u, "rmw_order_and_tia_riot_aliases", rmw_decode);
    tap_result(6u, "unsupported_stop_preserves_valid_output_prefix", unsupported);
    if (wrong_cycle) {
        return branches ? 0 : 1;
    }
    return failed == 0u ? 0 : 1;
}
