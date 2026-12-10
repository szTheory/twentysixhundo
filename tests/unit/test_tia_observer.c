#include "internal/twx_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef bool (*observer_test_fn)(void);

typedef struct observer_test_case {
    const char *name;
    observer_test_fn run;
} observer_test_case;

static void initialize_observer(twx_machine *machine, twx_profile_id profile)
{
    machine->profile_id = profile;
    twx_tia_restart(machine);
}

static void tick_clocks(twx_machine *machine, uint32_t clocks)
{
    uint32_t clock;

    for (clock = 0u; clock < clocks; clock++) {
        twx_tia_tick(machine);
    }
}

static void tick_next_h0_sample(twx_machine *machine)
{
    do {
        twx_tia_tick(machine);
    } while (machine->horizontal_clock != 0u);
    twx_tia_tick(machine);
}

static bool test_diagnostic_complete_line_counter_saturates(void)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    bool ok;

    if (machine == NULL) {
        return false;
    }
    initialize_observer(machine, TWX_PROFILE_NTSC_DIAGNOSTIC);
    twx_tia_write(machine, 0u, 0x02u);
    tick_clocks(machine, 5u * TWX_COLOR_CLOCKS_PER_LINE);
    ok = machine->vsync_complete_lines == 3u &&
         machine->vsync_color_line_starts == 0u;
    twx_tia_write(machine, 0u, 0u);
    ok = ok && machine->frame_boundaries == 1u;

    initialize_observer(machine, TWX_PROFILE_NTSC_DIAGNOSTIC);
    twx_tia_write(machine, 0u, 0x02u);
    tick_clocks(machine, 2u * TWX_COLOR_CLOCKS_PER_LINE);
    twx_tia_write(machine, 0u, 0u);
    ok = ok && machine->frame_boundaries == 0u;
    free(machine);
    return ok;
}

static bool test_color_two_three_and_four_line_starts(void)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    uint32_t observations;
    bool ok = machine != NULL;

    if (!ok) {
        return false;
    }
    for (observations = 2u; observations <= 4u; observations++) {
        uint32_t observation;
        const uint32_t expected_count = observations < 3u ? observations : 3u;
        const uint64_t expected_boundaries = observations < 3u ? 0u : 1u;

        initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
        twx_tia_write(machine, 0u, 0x02u);
        twx_tia_tick(machine);
        for (observation = 1u; observation < observations; observation++) {
            tick_next_h0_sample(machine);
        }
        if (machine->vsync_color_line_starts != expected_count) {
            ok = false;
            break;
        }
        twx_tia_write(machine, 0u, 0u);
        if (machine->frame_boundaries != expected_boundaries) {
            ok = false;
            break;
        }
    }
    free(machine);
    return ok;
}

static bool test_color_low_sample_interrupts_qualification(void)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    bool ok;

    if (machine == NULL) {
        return false;
    }
    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    twx_tia_write(machine, 0u, 0x02u);
    twx_tia_tick(machine);
    tick_next_h0_sample(machine);
    ok = machine->vsync_color_line_starts == 2u;

    /* This authored low register sample interrupts the first two starts. */
    twx_tia_write(machine, 0u, 0u);
    twx_tia_tick(machine);
    ok = ok && machine->vsync_color_line_starts == 0u;
    twx_tia_write(machine, 0u, 0x02u);
    tick_next_h0_sample(machine);
    tick_next_h0_sample(machine);
    ok = ok && machine->vsync_color_line_starts == 2u;
    twx_tia_write(machine, 0u, 0u);
    ok = ok && machine->frame_boundaries == 0u;
    free(machine);
    return ok;
}

static bool test_color_partial_first_and_last_lines(void)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    bool ok;

    if (machine == NULL) {
        return false;
    }
    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    tick_clocks(machine, 137u);
    twx_tia_write(machine, 0u, 0x02u);
    tick_next_h0_sample(machine);
    tick_next_h0_sample(machine);
    tick_next_h0_sample(machine);
    ok = machine->vsync_color_line_starts == 3u;
    twx_tia_write(machine, 0u, 0u);
    ok = ok && machine->frame_boundaries == 1u;
    free(machine);
    return ok;
}

static bool test_color_observes_preincrement_h0_and_write_order(void)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    bool ok;

    if (machine == NULL) {
        return false;
    }

    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    twx_tia_write(machine, 0u, 0x02u);
    ok = machine->horizontal_clock == 0u &&
         machine->vsync_color_line_starts == 0u;
    twx_tia_tick(machine);
    ok = ok && machine->horizontal_clock == 1u &&
         machine->vsync_color_line_starts == 1u;

    /* A bus write after the h=0 sample waits for the following h=0 sample. */
    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    twx_tia_tick(machine);
    twx_tia_write(machine, 0u, 0x02u);
    ok = ok && machine->horizontal_clock == 1u &&
         machine->vsync_color_line_starts == 0u;
    tick_clocks(machine, TWX_COLOR_CLOCKS_PER_LINE - 1u);
    ok = ok && machine->horizontal_clock == 0u &&
         machine->vsync_color_line_starts == 0u;
    twx_tia_tick(machine);
    ok = ok && machine->vsync_color_line_starts == 1u;

    /* A write at h=227 takes effect after that sample, before the next h=0. */
    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    tick_clocks(machine, TWX_COLOR_CLOCKS_PER_LINE - 1u);
    ok = ok && machine->horizontal_clock == TWX_COLOR_CLOCKS_PER_LINE - 1u;
    twx_tia_write(machine, 0u, 0x02u);
    twx_tia_tick(machine);
    ok = ok && machine->horizontal_clock == 0u &&
         machine->vsync_color_line_starts == 0u;
    twx_tia_tick(machine);
    ok = ok && machine->horizontal_clock == 1u &&
         machine->vsync_color_line_starts == 1u;

    free(machine);
    return ok;
}

static bool test_color_falling_without_rise_is_ignored(void)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    bool ok;

    if (machine == NULL) {
        return false;
    }
    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    twx_tia_write(machine, 0u, 0u);
    tick_clocks(machine, 5u * TWX_COLOR_CLOCKS_PER_LINE);
    twx_tia_write(machine, 0u, 0u);
    ok = machine->frame_boundaries == 0u &&
         machine->vsync_color_line_starts == 0u;
    free(machine);
    return ok;
}

static bool test_color_profile_survives_reset_and_replacement(void)
{
    uint8_t replacement[TWX_ROM_2K_SIZE];
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    bool ok = machine != NULL;

    if (!ok) {
        return false;
    }
    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    twx_tia_write(machine, 0u, 0x02u);
    twx_tia_tick(machine);
    tick_next_h0_sample(machine);
    ok = machine->vsync_color_line_starts == 2u;
    twx_machine_restart_internal(machine);
    ok = ok && machine->profile_id == TWX_PROFILE_NTSC_COLOR &&
         machine->horizontal_clock == 0u &&
         machine->vsync_color_line_starts == 0u &&
         machine->frame_boundaries == 0u;

    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    twx_tia_write(machine, 0u, 0x02u);
    twx_tia_tick(machine);
    tick_next_h0_sample(machine);
    ok = ok && machine->vsync_color_line_starts == 2u;
    (void)memset(replacement, 0xeau, sizeof(replacement));
    ok = ok && twx_cartridge_commit(machine, TWX_CART_UNBANKED_2K, replacement,
                                    sizeof(replacement)) == TWX_OK &&
         machine->profile_id == TWX_PROFILE_NTSC_COLOR &&
         machine->horizontal_clock == 0u &&
         machine->vsync_color_line_starts == 0u &&
         machine->frame_boundaries == 0u;
    initialize_observer(machine, TWX_PROFILE_NTSC_COLOR);
    twx_tia_write(machine, 0u, 0x02u);
    twx_tia_tick(machine);
    tick_next_h0_sample(machine);
    tick_next_h0_sample(machine);
    ok = ok && machine->vsync_color_line_starts == 3u;
    twx_tia_write(machine, 0u, 0u);
    ok = ok && machine->frame_boundaries == 1u;
    free(machine);
    return ok;
}

int main(void)
{
    static const observer_test_case cases[] = {
        {"Diagnostic observer retains saturating complete-line policy",
         test_diagnostic_complete_line_counter_saturates},
        {"Color observer requires three uninterrupted h=0 starts",
         test_color_two_three_and_four_line_starts},
        {"Color low sample interrupts line-start qualification",
         test_color_low_sample_interrupts_qualification},
        {"Color observer accepts partial first and last lines",
         test_color_partial_first_and_last_lines},
        {"Color observer samples preincrement h=0 and ordered writes",
         test_color_observes_preincrement_h0_and_write_order},
        {"Color falling edge without a rise is ignored",
         test_color_falling_without_rise_is_ignored},
        {"Color profile survives reset and cartridge replacement",
         test_color_profile_survives_reset_and_replacement}
    };
    const size_t case_count = sizeof(cases) / sizeof(cases[0]);
    size_t index;
    bool all_passed = true;

    (void)printf("1..%zu\n", case_count);
    for (index = 0u; index < case_count; index++) {
        const bool passed = cases[index].run();

        (void)printf("%s %zu - %s\n", passed ? "ok" : "not ok",
                     index + 1u, cases[index].name);
        if (!passed) {
            all_passed = false;
        }
    }
    if (!all_passed) {
        (void)puts("# ORACLE_MISMATCH: TIA observer boundary policy differs");
    }
    return all_passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
