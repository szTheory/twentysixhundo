#include "internal/twx_internal.h"
#include "../fixtures/e0_guest.h"
#include "../fixtures/e0_guest_expectations.h"

#include <stdio.h>
#include <string.h>

static int fail(const char *field)
{
    fprintf(stderr, "E0_GUEST_FAIL field=%s\n", field);
    return 0;
}

static int run_guest(e0_observation *obs)
{
    static const uint16_t reset_addresses[] = {0, 0, 0x100, 0x1ff, 0x1fe};
    static const uint8_t reset_values[] = {0x3f, 0x3f, 0x3f, 0, 0};
    static const char digits[] = "0123456789abcdef";
    uint8_t guarded[E0_IMAGE_SIZE + 2], digest[32];
    char hex[65];
    twx_machine *machine = NULL;
    twx_advance_result result;
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0, 0};
    unsigned phase = 0, operand_count = 0, total_phases = 0, hotspots = 0;
    size_t i;
    int ok = 0;
    memset(guarded, 0x6d, sizeof guarded);
    if (e0_build_guest(NULL, E0_IMAGE_SIZE) ||
        e0_build_guest(guarded + 1, E0_IMAGE_SIZE - 1) ||
        e0_build_guest(guarded + 1, E0_IMAGE_SIZE + 1)) return fail("construction_refusal");
    for (i = 0; i < sizeof guarded; ++i)
        if (guarded[i] != 0x6d) return fail("construction_refusal_mutated");
    if (!e0_build_guest(guarded + 1, E0_IMAGE_SIZE) ||
        guarded[0] != 0x6d || guarded[sizeof guarded - 1] != 0x6d)
        return fail("construction");
    twx_sha256(guarded + 1, E0_IMAGE_SIZE, digest);
    for (i = 0; i < 32; ++i) {
        hex[2*i] = digits[digest[i] >> 4];
        hex[2*i+1] = digits[digest[i] & 15];
    }
    hex[64] = 0;
    if (strcmp(hex, TWX_E0_IMAGE_SHA256)) return fail("admission_digest");
    if (strcmp(TWX_E0_BOARD, "e0-8k") || TWX_E0_EXTENT != E0_IMAGE_SIZE ||
        TWX_CART_BANKED_E0_8K != 8) return fail("admission_identity");
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK || !machine)
        return fail("create");
    if (twx_machine_load_cartridge(machine, TWX_CART_BANKED_E0_8K,
                                   guarded + 1, E0_IMAGE_SIZE) != TWX_OK) {
        fail("load"); goto done;
    }
    if (twx_machine_advance(machine, &input, 300, &output, &result) != TWX_OK ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.requested_color_clocks != 300 || result.consumed_color_clocks != 300 ||
        machine->test_trace_overflow) { fail("advance_or_trace"); goto done; }
    memset(obs, 0, sizeof *obs);
    obs->color_clocks = (unsigned)result.consumed_color_clocks;
    if (twx_machine_read_riot_ram(machine, 0, obs->riot, E0_RIOT_BYTES) != TWX_OK) {
        fail("riot_read"); goto done;
    }
    if (twx_test_trace_count(machine) != 100) { fail("trace_count"); goto done; }
    for (i = 0; i < 100; ++i) {
        twx_bus_trace_record tr;
        e0_event event;
        if (!twx_test_trace_get(machine, i, &tr) || tr.cycle != i + 1) {
            fail("trace_sequence"); goto done;
        }
        if (i < 5) {
            if (tr.address != reset_addresses[i] || tr.write || tr.value != reset_values[i]) {
                fail("reset"); goto done;
            }
            continue;
        }
        event = (e0_event){(uint16_t)(tr.address >= 0x1000 ? tr.address | 0xe000 : tr.address),
                           (uint16_t)tr.cycle, tr.value, (uint8_t)tr.write};
        if (i < 7) {
            if (obs->vector_count >= E0_VECTORS) { fail("vector_count"); goto done; }
            obs->vectors[obs->vector_count++] = event;
            continue;
        }
        if (phase == 0) {
            if (obs->fetch_count >= E0_FETCHES || tr.write) { fail("fetch_count"); goto done; }
            obs->fetches[obs->fetch_count++] = event;
            switch (tr.value) {
            case 0xad: case 0x8d: operand_count = 2; total_phases = 4; break;
            case 0x85: operand_count = 1; total_phases = 3; break;
            case 0xa9: operand_count = 1; total_phases = 2; break;
            default: fail("opcode"); goto done;
            }
        } else if (phase <= operand_count) {
            if (obs->operand_count >= E0_OPERANDS || tr.write) { fail("operand_count"); goto done; }
            obs->operands[obs->operand_count++] = event;
        } else {
            if (obs->data_count >= E0_DATA) { fail("data_count"); goto done; }
            obs->data[obs->data_count++] = event;
            if (tr.address == 0x1fe7 || tr.address == 0x1fe9 || tr.address == 0x1ff2) ++hotspots;
            if (tr.write && tr.address == 0x90) {
                if (++obs->marker_count != 1) { fail("marker_count"); goto done; }
                obs->marker = event;
            }
        }
        phase = (phase + 1) % total_phases;
    }
    if (phase || hotspots != 3) { fail("missing_progress"); goto done; }
    ok = 1;
done:
    twx_machine_destroy(machine);
    return ok;
}

int main(int argc, char **argv)
{
    static const char *names[] = {"startup", "neighbor", "fixed"};
    static const unsigned indexes[] = {0, 10, 11};
    static const unsigned fields[] = {0x80, 0x8a, 0x8b};
    e0_observation expected = e0_expected_observation(), actual;
    unsigned variant = 3, mismatch, i;
    if (argc == 2) {
        for (i = 0; i < 3; ++i) if (!strcmp(argv[1], names[i])) variant = i;
        if (variant == 3) return 2;
    } else if (argc != 1) return 2;
    if (!run_guest(&actual)) return 1;
    mismatch = e0_expected_matches(&expected, &actual);
    if (mismatch != E0_MATCH) {
        fprintf(stderr, "E0_GUEST_FAIL field=model_%x\n", mismatch); return 1;
    }
    if (variant == 3) {
        puts("E0_GUEST_PASS board=e0-8k clocks=300 fetches=27 hotspot_data=3");
    } else {
        expected.riot[indexes[variant]] = variant == 0 ? 0xa7 : 0xa0;
        mismatch = e0_expected_matches(&expected, &actual);
        if (mismatch != fields[variant]) {
            fprintf(stderr, "E0_CONTROL_FAIL model=%s field=%x\n", names[variant], mismatch); return 1;
        }
        printf("E0_CONTROL_REJECTED model=%s field=%02X\n", names[variant], mismatch);
    }
    return 0;
}
