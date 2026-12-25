#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#define ROM_SIZE 4096u
#define INVARIANCE_CLOCKS 600u

/* Phase 54 INST-01: the opt-in unmodelled-I/O counter. Every expected value is
 * derived from the documented fallback sites, never from a captured run:
 *   - the TIA no-register read fallback is a read whose driven mask is 0
 *     ($xE/$xF); every modeled register drives at least one bit;
 *   - a modeled read (INPT5 $0D, INTIM $0284, TIMINT $0285) counts zero;
 *   - the RIOT write decode keeps the wider A0-A3 mask, so $0288-$028F and
 *     aliases reach the unmodeled write default, while a port write or a RAM
 *     write does not.
 * The counters are per-machine, never serialized, and do not change A/V,
 * snapshots or the deterministic work ratchet. */

static void image_begin(uint8_t image[ROM_SIZE], uint16_t entry)
{
    memset(image, 0xeau, ROM_SIZE);
    image[0xffcu] = (uint8_t)(entry & 0xffu);
    image[0xffdu] = (uint8_t)(entry >> 8);
}

/* A guest that paints a background colour and drives AUDC0/AUDF0/AUDV0 so the
 * invariance lane compares changing video samples and non-silent PCM, not a
 * constant frame. The program ends in a self-JMP at $F010. */
static void image_begin_audio(uint8_t image[ROM_SIZE])
{
    static const uint8_t program[] = {
        0xa9u, 0x1eu, /* LDA #$1E */
        0x85u, 0x09u, /* STA COLUBK */
        0xa9u, 0x0cu, /* LDA #$0C */
        0x85u, 0x15u, /* STA AUDC0 */
        0xa9u, 0x04u, /* LDA #$04 */
        0x85u, 0x17u, /* STA AUDF0 */
        0xa9u, 0x0fu, /* LDA #$0F */
        0x85u, 0x19u, /* STA AUDV0 */
        0x4cu, 0x10u, 0xf0u /* JMP $F010 */
    };
    size_t index;

    image_begin(image, 0xf000u);
    for (index = 0u; index < sizeof(program); index++) {
        image[index] = program[index];
    }
}

static bool machine_begin_image(twx_machine **machine,
                                const uint8_t image[ROM_SIZE])
{
    return twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) == TWX_OK &&
           *machine != NULL &&
           twx_machine_load_cartridge(*machine, TWX_CART_UNBANKED_4K, image,
                                      ROM_SIZE) == TWX_OK;
}

static bool machine_begin(twx_machine **machine)
{
    uint8_t image[ROM_SIZE];

    image_begin(image, 0xf000u);
    return machine_begin_image(machine, image);
}

/* Test 1: a fresh machine reports zero for both counters. Test 2: one direct
 * no-register read counts exactly one, and the RIOT unmodeled write default
 * counts while a port write and a RAM write do not. Test 3: a modeled read
 * counts zero. */
static bool test_positive(void)
{
    twx_machine *machine = NULL;
    twx_machine *other = NULL;
    twx_test_io_counter_stats stats;
    bool ok;

    ok = machine_begin(&machine);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    stats = twx_test_io_counter_query(machine);
    ok = stats.tia_no_register_reads == 0u && stats.riot_unmodeled_writes == 0u;

    /* One $0E read is the no-register fallback: exactly one count, and the
     * RIOT write counter is untouched. */
    (void)twx_bus_read(machine, 0x000eu);
    stats = twx_test_io_counter_query(machine);
    ok = ok && stats.tia_no_register_reads == 1u &&
         stats.riot_unmodeled_writes == 0u;

    /* N no-register reads count N, including the $1E A0-A3 alias. */
    (void)twx_bus_read(machine, 0x000fu);
    (void)twx_bus_read(machine, 0x001eu);
    stats = twx_test_io_counter_query(machine);
    ok = ok && stats.tia_no_register_reads == 3u;

    /* Modeled reads at both decodes leave both counters unchanged. */
    (void)twx_bus_read(machine, 0x000du); /* INPT5, mask 0x80 */
    (void)twx_bus_read(machine, 0x0284u); /* INTIM */
    stats = twx_test_io_counter_query(machine);
    ok = ok && stats.tia_no_register_reads == 3u &&
         stats.riot_unmodeled_writes == 0u;

    /* The RIOT write default ($0288) counts exactly one; a port write and a
     * RIOT RAM write do not. */
    twx_bus_write(machine, 0x0288u, 0x5au);
    stats = twx_test_io_counter_query(machine);
    ok = ok && stats.riot_unmodeled_writes == 1u;
    twx_bus_write(machine, 0x0280u, 0x5au); /* Port A latch */
    twx_bus_write(machine, 0x0080u, 0x5au); /* RIOT RAM */
    stats = twx_test_io_counter_query(machine);
    ok = ok && stats.riot_unmodeled_writes == 1u;

    /* A second fresh machine agrees after the same single read, so the count
     * is per-machine state rather than a global. */
    ok = ok && machine_begin(&other);
    if (ok) {
        (void)twx_bus_read(other, 0x000eu);
        stats = twx_test_io_counter_query(other);
        ok = stats.tia_no_register_reads == 1u &&
             stats.riot_unmodeled_writes == 0u;
    }
    twx_machine_destroy(other);
    twx_machine_destroy(machine);
    return ok;
}

/* Test 3 and Test 4: modeled reads count zero, and the NULL query is zero. */
static bool test_zero(void)
{
    twx_machine *machine = NULL;
    twx_test_io_counter_stats stats;
    bool ok;

    ok = machine_begin(&machine);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    (void)twx_bus_read(machine, 0x0000u); /* CXM0P, mask 0xC0 */
    (void)twx_bus_read(machine, 0x000du); /* INPT5, mask 0x80 */
    (void)twx_bus_read(machine, 0x0284u); /* INTIM */
    (void)twx_bus_read(machine, 0x0285u); /* TIMINT */
    stats = twx_test_io_counter_query(machine);
    ok = stats.tia_no_register_reads == 0u && stats.riot_unmodeled_writes == 0u;

    stats = twx_test_io_counter_query(NULL);
    ok = ok && stats.tia_no_register_reads == 0u &&
         stats.riot_unmodeled_writes == 0u;

    twx_machine_destroy(machine);
    return ok;
}

#ifdef TWX_ENABLE_IO_COUNTERS
/* Test 4: the counters are never serialized and do not change the work
 * ratchet, the captured video samples or the audio PCM. */
static bool test_invariance(void)
{
    uint8_t image[ROM_SIZE];
    twx_machine *with = NULL;
    twx_machine *zeroed = NULL;
    uint8_t snap_with[TWX_SNAPSHOT_SIZE];
    uint8_t snap_zeroed[TWX_SNAPSHOT_SIZE];
    size_t written = 0u;
    twx_test_work_stats work_with, work_zeroed;
    twx_av_sample samples_with[INVARIANCE_CLOCKS];
    twx_av_sample samples_zeroed[INVARIANCE_CLOCKS];
    twx_advance_result result_with, result_zeroed;
    int16_t pcm_with[TWX_AUDIO_PCM_CAPACITY];
    int16_t pcm_zeroed[TWX_AUDIO_PCM_CAPACITY];
    size_t pcm_with_written = 0u, pcm_zeroed_written = 0u;
    twx_output_buffers output_with, output_zeroed;
    const twx_input input = {0};
    bool ok;

    image_begin_audio(image);
    ok = machine_begin_image(&with, image) &&
         machine_begin_image(&zeroed, image);
    if (!ok) {
        twx_machine_destroy(with);
        twx_machine_destroy(zeroed);
        return false;
    }

    /* Encode once with nonzero counters and once zeroed: the 692-byte wire is
     * byte-identical and the deterministic work query is unchanged. */
    with->tia_no_register_reads = 7u;
    with->riot_unmodeled_writes = 9u;
    ok = twx_machine_save_snapshot(with, snap_with, sizeof(snap_with),
                                   &written) == TWX_OK &&
         written == (size_t)TWX_SNAPSHOT_SIZE;
    work_with = twx_test_work_query(with);
    with->tia_no_register_reads = 0u;
    with->riot_unmodeled_writes = 0u;
    ok = ok && twx_machine_save_snapshot(with, snap_zeroed, sizeof(snap_zeroed),
                                         &written) == TWX_OK &&
         written == (size_t)TWX_SNAPSHOT_SIZE;
    work_zeroed = twx_test_work_query(with);
    ok = ok && memcmp(snap_with, snap_zeroed, TWX_SNAPSHOT_SIZE) == 0;
    ok = ok && work_with.color_clocks == work_zeroed.color_clocks &&
         work_with.cpu_cycles == work_zeroed.cpu_cycles &&
         work_with.bus_accesses == work_zeroed.bus_accesses;

    /* Advance the same guest twice: nonzero counters first, zeroed second. */
    with->tia_no_register_reads = 7u;
    with->riot_unmodeled_writes = 9u;
    output_with.samples = samples_with;
    output_with.capacity_color_clocks = INVARIANCE_CLOCKS;
    output_with.requested_channels =
        (uint32_t)TWX_CAPTURE_VIDEO | (uint32_t)TWX_CAPTURE_AUDIO;
    output_zeroed = output_with;
    output_zeroed.samples = samples_zeroed;
    ok = ok && twx_machine_advance(with, &input, INVARIANCE_CLOCKS, &output_with,
                                   &result_with) == TWX_OK;
    ok = ok && twx_machine_advance(zeroed, &input, INVARIANCE_CLOCKS,
                                   &output_zeroed, &result_zeroed) == TWX_OK;
    ok = ok && result_with.stop_reason == result_zeroed.stop_reason &&
         result_with.samples_written == result_zeroed.samples_written &&
         result_with.samples_written > 0u &&
         result_with.valid_channels == result_zeroed.valid_channels &&
         memcmp(samples_with, samples_zeroed,
                result_with.samples_written * sizeof(twx_av_sample)) == 0;
    ok = ok && twx_machine_audio_read(with, pcm_with, TWX_AUDIO_PCM_CAPACITY,
                                      &pcm_with_written, NULL) == TWX_OK;
    ok = ok && twx_machine_audio_read(zeroed, pcm_zeroed, TWX_AUDIO_PCM_CAPACITY,
                                      &pcm_zeroed_written, NULL) == TWX_OK;
    ok = ok && pcm_with_written == pcm_zeroed_written &&
         memcmp(pcm_with, pcm_zeroed,
                pcm_with_written * sizeof(int16_t)) == 0;

    /* The counters really did differ across the two runs, so the comparison is
     * non-vacuous. */
    ok = ok && twx_test_io_counter_query(with).tia_no_register_reads == 7u &&
         twx_test_io_counter_query(zeroed).tia_no_register_reads == 0u;

    twx_machine_destroy(with);
    twx_machine_destroy(zeroed);
    return ok;
}
#else
/* Test 3: the option-off build still exposes the query and reports zero after
 * an unmodeled read and an unmodeled write. */
static bool test_option_off(void)
{
    twx_machine *machine = NULL;
    twx_test_io_counter_stats stats;
    bool ok;

    ok = machine_begin(&machine);
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    (void)twx_bus_read(machine, 0x000eu);
    (void)twx_bus_read(machine, 0x000fu);
    twx_bus_write(machine, 0x0288u, 0x5au);
    stats = twx_test_io_counter_query(machine);
    ok = stats.tia_no_register_reads == 0u && stats.riot_unmodeled_writes == 0u;
    twx_machine_destroy(machine);
    return ok;
}
#endif

static const char *marker_for(const char *name)
{
    if (strcmp(name, "positive") == 0) {
        return "IO_COUNTER_POSITIVE_PASS";
    }
    if (strcmp(name, "zero") == 0) {
        return "IO_COUNTER_ZERO_PASS";
    }
    if (strcmp(name, "invariance") == 0) {
        return "IO_COUNTER_INVARIANCE_PASS";
    }
    if (strcmp(name, "option_off") == 0) {
        return "IO_COUNTER_OPTION_OFF_PASS";
    }
    return NULL;
}

static bool run_case(const char *name)
{
    if (strcmp(name, "positive") == 0) {
        return test_positive();
    }
    if (strcmp(name, "zero") == 0) {
        return test_zero();
    }
#ifdef TWX_ENABLE_IO_COUNTERS
    if (strcmp(name, "invariance") == 0) {
        return test_invariance();
    }
#else
    if (strcmp(name, "option_off") == 0) {
        return test_option_off();
    }
#endif
    return false;
}

int main(int argc, char **argv)
{
#ifdef TWX_ENABLE_IO_COUNTERS
    const char *name = "positive";
    const char *usage =
        "usage: %s [--case=positive|zero|invariance]\n";
#else
    const char *name = "option_off";
    const char *usage = "usage: %s [--case=option_off]\n";
#endif
    const char *marker;

    if (argc == 2) {
        if (strncmp(argv[1], "--case=", 7) != 0) {
            (void)fprintf(stderr, usage, argv[0]);
            return 2;
        }
        name = argv[1] + 7;
    } else if (argc != 1) {
        (void)fprintf(stderr, usage, argv[0]);
        return 2;
    }
    marker = marker_for(name);
    if (marker == NULL || !run_case(name)) {
        (void)printf("not ok - io_counter %s\n"
                     "# ORACLE_MISMATCH: io_counter %s\n",
                     name, name);
        return 1;
    }
    (void)printf("ok - io_counter %s\n", name);
    (void)printf("%s\n", marker);
    return 0;
}
