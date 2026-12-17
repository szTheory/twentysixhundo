#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

/* Phase 41 TITLE-01: the opt-in core PC ring bus trace. This lane links
 * twx_title_core, compiled with only TWX_ENABLE_PC_TRACE=1, so it cannot call
 * any twx_test_trace_* accessor (those are declared only under TWX_TEST_TRACE).
 * That compile-time separation is itself part of the independence proof: the
 * linear trace is untouched and remains exercised by cpu_2048_direct. */

enum {
    IMAGE_SIZE = 4096,
    ADVANCE_CLOCKS = 228,
    WRAP_CHUNKS = 160
};

/* Project-authored diagnostic guest assembled from documented 6507
 * instructions. No upstream binary, game or firmware is used. */
static void build_program(uint8_t image[IMAGE_SIZE])
{
    size_t index = 0u;
    uint16_t loop_address;

    memset(image, 0xeau, IMAGE_SIZE);
    image[index++] = 0xa9u; image[index++] = 0xa5u; /* LDA #$A5 */
    image[index++] = 0x85u; image[index++] = 0x80u; /* STA $80 */
    image[index++] = 0xa9u; image[index++] = 0x3eu; /* LDA #$3E */
    image[index++] = 0x85u; image[index++] = 0x09u; /* STA COLUBK */
    loop_address = (uint16_t)(0xf000u + index);
    image[index++] = 0x4cu;                          /* JMP loop */
    image[index++] = (uint8_t)(loop_address & 0xffu);
    image[index++] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static bool begin_machine(twx_machine **machine,
                          const uint8_t image[IMAGE_SIZE])
{
    *machine = NULL;
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) != TWX_OK ||
        *machine == NULL) {
        return false;
    }
    if (twx_machine_load_cartridge(*machine, TWX_CART_UNBANKED_4K, image,
                                   IMAGE_SIZE) != TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
        return false;
    }
    return true;
}

static bool advance_clocks(twx_machine *machine, uint64_t clocks)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;

    return twx_machine_advance(machine, &input, clocks, &output, &result) ==
               TWX_OK &&
           result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result.consumed_color_clocks == clocks;
}

static int run_capture(void)
{
    uint8_t image[IMAGE_SIZE];
    twx_machine *machine = NULL;
    twx_pc_trace_record record;
    size_t index;
    size_t count;
    size_t size = 0u;
    uint64_t last_clock = 0u;
    bool saw_rom_pc = false;
    bool saw_read = false;
    bool saw_write = false;
    int status = 1;

    build_program(image);
    if (!begin_machine(&machine, image)) {
        (void)printf("# TITLE_PC_TRACE_FAIL machine_create\n");
        return 1;
    }
    twx_pc_trace_clear(machine);
    if (!advance_clocks(machine, ADVANCE_CLOCKS)) {
        (void)printf("# TITLE_PC_TRACE_FAIL advance\n");
        goto cleanup;
    }

    count = twx_pc_trace_count(machine);
    if (count == 0u) {
        (void)printf("# TITLE_PC_TRACE_FAIL empty\n");
        goto cleanup;
    }
    for (index = 0u; index < count; index++) {
        if (!twx_pc_trace_get(machine, index, &record)) {
            (void)printf("# TITLE_PC_TRACE_FAIL get index=%zu\n", index);
            goto cleanup;
        }
        if (index != 0u && record.guest_color_clock < last_clock) {
            (void)printf("# TITLE_PC_TRACE_FAIL order index=%zu\n", index);
            goto cleanup;
        }
        last_clock = record.guest_color_clock;
        if (record.pc >= 0xf000u && record.pc <= 0xffffu) {
            saw_rom_pc = true;
        }
        if (record.write) {
            saw_write = true;
        } else {
            saw_read = true;
        }
    }
    if (!saw_rom_pc || !saw_read || !saw_write) {
        (void)printf("# TITLE_PC_TRACE_FAIL coverage pc=%u read=%u write=%u\n",
                     (unsigned)saw_rom_pc, (unsigned)saw_read,
                     (unsigned)saw_write);
        goto cleanup;
    }

    if (twx_machine_snapshot_size(machine, &size) != TWX_OK ||
        size != (size_t)TWX_SNAPSHOT_V5_SIZE || size != 561u) {
        (void)printf("# TITLE_PC_TRACE_FAIL snapshot size=%zu\n", size);
        goto cleanup;
    }

    (void)printf("TITLE_PC_TRACE_PASS records=%zu\n", count);
    status = 0;

cleanup:
    twx_machine_destroy(machine);
    return status;
}

static int run_wrap(void)
{
    uint8_t image[IMAGE_SIZE];
    uint8_t populated[TWX_SNAPSHOT_V5_SIZE];
    uint8_t cleared[TWX_SNAPSHOT_V5_SIZE];
    twx_machine *machine = NULL;
    twx_pc_trace_record record;
    twx_pc_trace_record first;
    size_t written = 0u;
    size_t size = 0u;
    uint64_t first_access_clock;
    uint64_t last_clock = 0u;
    size_t index;
    int chunk;
    int status = 1;

    build_program(image);
    if (!begin_machine(&machine, image)) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL machine_create\n");
        return 1;
    }
    twx_pc_trace_clear(machine);

    /* Capture the very first access clock before the ring can wrap. */
    if (!advance_clocks(machine, ADVANCE_CLOCKS) ||
        twx_pc_trace_count(machine) == 0u ||
        !twx_pc_trace_get(machine, 0u, &first)) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL first_access\n");
        goto cleanup;
    }
    first_access_clock = first.guest_color_clock;

    for (chunk = 1; chunk < WRAP_CHUNKS; chunk++) {
        if (!advance_clocks(machine, ADVANCE_CLOCKS)) {
            (void)printf("# TITLE_PC_TRACE_WRAP_FAIL advance chunk=%d\n",
                         chunk);
            goto cleanup;
        }
    }

    /* Count saturates at capacity, overwrites count every evicted record, and
     * the oldest retained record is strictly newer than the first access. */
    if (twx_pc_trace_count(machine) != (size_t)TWX_PC_TRACE_CAPACITY ||
        twx_pc_trace_overwrites(machine) == 0u ||
        !twx_pc_trace_get(machine, 0u, &record) ||
        record.guest_color_clock <= first_access_clock) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL saturation count=%zu "
                     "overwrites=%llu oldest=%llu first=%llu\n",
                     twx_pc_trace_count(machine),
                     (unsigned long long)twx_pc_trace_overwrites(machine),
                     (unsigned long long)record.guest_color_clock,
                     (unsigned long long)first_access_clock);
        goto cleanup;
    }

    /* The retained tail is still oldest-to-newest after the wrap. */
    for (index = 0u; index < (size_t)TWX_PC_TRACE_CAPACITY; index++) {
        if (!twx_pc_trace_get(machine, index, &record)) {
            (void)printf("# TITLE_PC_TRACE_WRAP_FAIL get index=%zu\n", index);
            goto cleanup;
        }
        if (index != 0u && record.guest_color_clock < last_clock) {
            (void)printf("# TITLE_PC_TRACE_WRAP_FAIL order index=%zu\n",
                         index);
            goto cleanup;
        }
        last_clock = record.guest_color_clock;
    }

    /* Out-of-range and null-record reads are refused. */
    if (twx_pc_trace_get(machine, (size_t)TWX_PC_TRACE_CAPACITY, &record) ||
        twx_pc_trace_get(machine, 0u, NULL)) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL refusal\n");
        goto cleanup;
    }

    /* The ring is outside the format-5 wire: a populated ring and a cleared
     * ring encode byte-identical 561-byte snapshots. */
    if (twx_machine_snapshot_size(machine, &size) != TWX_OK ||
        size != (size_t)TWX_SNAPSHOT_V5_SIZE || size != 561u) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL snapshot_size=%zu\n", size);
        goto cleanup;
    }
    if (twx_machine_save_snapshot(machine, populated, sizeof(populated),
                                  &written) != TWX_OK ||
        written != (size_t)TWX_SNAPSHOT_V5_SIZE) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL save_populated\n");
        goto cleanup;
    }
    twx_pc_trace_clear(machine);
    if (twx_pc_trace_count(machine) != 0u ||
        twx_pc_trace_overwrites(machine) != 0u) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL clear\n");
        goto cleanup;
    }
    if (twx_machine_save_snapshot(machine, cleared, sizeof(cleared),
                                  &written) != TWX_OK ||
        written != (size_t)TWX_SNAPSHOT_V5_SIZE ||
        memcmp(populated, cleared, sizeof(populated)) != 0) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL independence\n");
        goto cleanup;
    }

    /* A reset starts a fresh capture: a populated ring is empty afterwards. */
    if (!advance_clocks(machine, ADVANCE_CLOCKS) ||
        twx_pc_trace_count(machine) == 0u) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL repopulate\n");
        goto cleanup;
    }
    if (twx_machine_reset(machine) != TWX_OK ||
        twx_pc_trace_count(machine) != 0u ||
        twx_pc_trace_overwrites(machine) != 0u) {
        (void)printf("# TITLE_PC_TRACE_WRAP_FAIL reset count=%zu "
                     "overwrites=%llu\n",
                     twx_pc_trace_count(machine),
                     (unsigned long long)twx_pc_trace_overwrites(machine));
        goto cleanup;
    }

    (void)printf("TITLE_PC_TRACE_WRAP_PASS capacity=%u overwrites=%llu\n",
                 (unsigned)TWX_PC_TRACE_CAPACITY,
                 (unsigned long long)twx_pc_trace_overwrites(machine));
    status = 0;

cleanup:
    twx_machine_destroy(machine);
    return status;
}

int main(void)
{
    if (run_capture() != 0) {
        return 1;
    }
    return run_wrap();
}
