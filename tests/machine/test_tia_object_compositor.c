#include "internal/twx_internal.h"
#include "tia_object_anchors.h"
#include "tia_object_model.h"
#include "tia_object_scenarios.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef TWX_TIA_OBJECT_MODEL_SHA256
#define TWX_TIA_OBJECT_MODEL_SHA256 "unavailable"
#endif
#ifndef TWX_TIA_OBJECT_ANCHORS_SHA256
#define TWX_TIA_OBJECT_ANCHORS_SHA256 "unavailable"
#endif
#ifndef TWX_TIA_OBJECT_SCENARIOS_SHA256
#define TWX_TIA_OBJECT_SCENARIOS_SHA256 "unavailable"
#endif

/* Emulator-vs-model decoding lane. The machine is driven directly through
 * twx_tia_write/twx_tia_tick and sampled with twx_tia_color; the independent
 * Phase 19 model is driven with the same frozen scenario writes and sampled
 * with twx_tia_model_sample_at. Expectations never come from machine
 * internals: the only expected value is the model's raw color for the same
 * clock. The --controls path perturbs the lane after the unmutated run passes
 * so a vacuous comparison cannot hide behind a green result. */

enum {
    TWX_CONTROL_NONE = 0,
    TWX_CONTROL_ONE_CLOCK_SHIFT,
    TWX_CONTROL_WRONG_MOTION_DIRECTION,
    TWX_CONTROL_MISSING_COMB,
    TWX_CONTROL_CLEARED_MOTION,
    TWX_CONTROL_WRONG_EXPECTATION,
    TWX_CONTROL_MISSING_LATCH,
    TWX_CONTROL_REVERSED_REFP,
    TWX_CONTROL_SWAPPED_VDEL,
    TWX_CONTROL_MISSING_COLLISION_LATCH,
    TWX_CONTROL_CLEAR_ON_READ
};

typedef struct twx_lane_result {
    unsigned scenarios;
    unsigned clocks;
    unsigned mismatches;
    unsigned family_counts[TWX_TIA_FAMILY_COUNT];
} twx_lane_result;

static int family_selected(uint8_t family)
{
    switch (family) {
    case TWX_TIA_FAMILY_NUSIZ:
    case TWX_TIA_FAMILY_MISSILE_WIDTH:
    case TWX_TIA_FAMILY_BALL_WIDTH:
    case TWX_TIA_FAMILY_REFP:
    case TWX_TIA_FAMILY_VDEL:
    case TWX_TIA_FAMILY_COUNTER:
    case TWX_TIA_FAMILY_RESET:
    case TWX_TIA_FAMILY_HMOVE:
    case TWX_TIA_FAMILY_PRIORITY:
    case TWX_TIA_FAMILY_COLLISION:
    case TWX_TIA_FAMILY_MISSILE_COPY:
    case TWX_TIA_FAMILY_RESMP:
        return 1;
    default:
        return 0;
    }
}

static const char *family_name(uint8_t family)
{
    switch (family) {
    case TWX_TIA_FAMILY_NUSIZ:
        return "nusiz";
    case TWX_TIA_FAMILY_MISSILE_WIDTH:
        return "missile_width";
    case TWX_TIA_FAMILY_BALL_WIDTH:
        return "ball_width";
    case TWX_TIA_FAMILY_REFP:
        return "refp";
    case TWX_TIA_FAMILY_VDEL:
        return "vdel";
    case TWX_TIA_FAMILY_COUNTER:
        return "counter";
    case TWX_TIA_FAMILY_RESET:
        return "reset";
    case TWX_TIA_FAMILY_HMOVE:
        return "hmove";
    case TWX_TIA_FAMILY_PRIORITY:
        return "priority";
    case TWX_TIA_FAMILY_COLLISION:
        return "collision";
    case TWX_TIA_FAMILY_MISSILE_COPY:
        return "missile_copy";
    case TWX_TIA_FAMILY_RESMP:
        return "resmp";
    default:
        return "unknown";
    }
}

/* Minimum selected rows per family; a filter that silently drops rows fails. */
static const unsigned twx_lane_family_minimum[TWX_TIA_FAMILY_COUNT] = {
    [TWX_TIA_FAMILY_NUSIZ] = 8u,
    [TWX_TIA_FAMILY_MISSILE_WIDTH] = 4u,
    [TWX_TIA_FAMILY_BALL_WIDTH] = 4u,
    [TWX_TIA_FAMILY_REFP] = 4u,
    [TWX_TIA_FAMILY_VDEL] = 13u,
    [TWX_TIA_FAMILY_COUNTER] = 5u,
    [TWX_TIA_FAMILY_RESET] = 9u,
    [TWX_TIA_FAMILY_HMOVE] = 10u,
    [TWX_TIA_FAMILY_PRIORITY] = 4u,
    [TWX_TIA_FAMILY_COLLISION] = 15u,
    [TWX_TIA_FAMILY_MISSILE_COPY] = 8u,
    [TWX_TIA_FAMILY_RESMP] = 6u
};

/* Save and invert the five object counter phases. A $2A write applies the
 * signed HMxx displacement to each phase; replacing the result with
 * 2*saved - applied yields the opposite direction, and any deferred k=75/76
 * latch has its direction flipped instead. */
static void save_object_phases(const twx_machine *machine, uint8_t saved[5])
{
    saved[0] = machine->tia_players[0].phase;
    saved[1] = machine->tia_players[1].phase;
    saved[2] = machine->tia_missiles[0].phase;
    saved[3] = machine->tia_missiles[1].phase;
    saved[4] = machine->tia_ball.phase;
}

static void invert_object_motion(twx_machine *machine, const uint8_t saved[5])
{
    uint8_t *phase[5];
    uint8_t *delay[5];
    bool *left[5];
    size_t i;

    phase[0] = &machine->tia_players[0].phase;
    phase[1] = &machine->tia_players[1].phase;
    phase[2] = &machine->tia_missiles[0].phase;
    phase[3] = &machine->tia_missiles[1].phase;
    phase[4] = &machine->tia_ball.phase;
    delay[0] = &machine->tia_players[0].motion_delay;
    delay[1] = &machine->tia_players[1].motion_delay;
    delay[2] = &machine->tia_missiles[0].motion_delay;
    delay[3] = &machine->tia_missiles[1].motion_delay;
    delay[4] = &machine->tia_ball.motion_delay;
    left[0] = &machine->tia_players[0].motion_left;
    left[1] = &machine->tia_players[1].motion_left;
    left[2] = &machine->tia_missiles[0].motion_left;
    left[3] = &machine->tia_missiles[1].motion_left;
    left[4] = &machine->tia_ball.motion_left;

    for (i = 0u; i < 5u; ++i) {
        int value = 2 * (int)saved[i] - (int)*phase[i];

        value %= (int)TWX_TIA_ANCHOR_VISIBLE_CLOCKS;
        if (value < 0) {
            value += (int)TWX_TIA_ANCHOR_VISIBLE_CLOCKS;
        }
        *phase[i] = (uint8_t)value;
        if (*delay[i] == 1u) {
            *left[i] = !*left[i];
        }
    }
}

/* HMCLR clears the five HMxx registers but must leave a deferred more-motion
 * latch intact; zeroing the latches is the wrong behavior this control pins. */
static void clear_pending_motion(twx_machine *machine)
{
    size_t i;

    for (i = 0u; i < 2u; ++i) {
        machine->tia_players[i].motion_remaining = 0u;
        machine->tia_players[i].motion_delay = 0u;
        machine->tia_missiles[i].motion_remaining = 0u;
        machine->tia_missiles[i].motion_delay = 0u;
    }
    machine->tia_ball.motion_remaining = 0u;
    machine->tia_ball.motion_delay = 0u;
}

/* Apply every write scheduled for this exact line and clock and return how
 * many fired. run_scenario compares the total against the scenario's declared
 * write count so a row edited to an unreachable line or clock cannot be
 * silently skipped by both the machine and the model. */
static unsigned apply_writes(twx_machine *machine, twx_tia_model_state *state,
                             const twx_tia_object_scenario *scenario,
                             unsigned line, unsigned clock, int control)
{
    unsigned i;
    unsigned wrote = 0u;

    for (i = 0u; i < (unsigned)scenario->write_count; ++i) {
        const twx_tia_object_write *write = &scenario->writes[i];

        if ((unsigned)write->line == line && (unsigned)write->clock == clock) {
            uint8_t saved[5];
            const int invert =
                control == TWX_CONTROL_WRONG_MOTION_DIRECTION &&
                write->reg == 0x2Au;

            if (invert) {
                save_object_phases(machine, saved);
            }
            twx_tia_write(machine, write->reg, write->value);
            twx_tia_model_write(state, write->reg, write->value);
            if (invert) {
                invert_object_motion(machine, saved);
            }
            if (control == TWX_CONTROL_CLEARED_MOTION && write->reg == 0x2Bu) {
                clear_pending_motion(machine);
            }
            ++wrote;
        }
    }
    return wrote;
}

static void force_latch_old_equals_new(twx_machine *machine)
{
    size_t i;

    for (i = 0u; i < 2u; ++i) {
        machine->tia_players[i].old_graphics =
            machine->tia_players[i].new_graphics;
    }
    machine->tia_ball.old_enable = machine->tia_ball.new_enable;
}

/* Compare all eight public CX register reads against the frozen model's latched
 * collision mask. The model read and the public twx_tia_read use only their own
 * latched state, so this proves the documented D7/D6 bit assignment rather than
 * the machine's internal mask ordering. Each register is read twice and the two
 * reads must agree, so a machine that cleared latches on read fails without any
 * control; the clear-on-read control writes CXCLR between the reads. */
static void compare_collisions(twx_machine *machine,
                               const twx_tia_model_state *state,
                               const twx_tia_object_scenario *scenario,
                               unsigned clock, int control, twx_lane_result *out)
{
    unsigned reg;

    for (reg = 0x30u; reg <= 0x37u; ++reg) {
        const uint8_t actual = twx_tia_read(machine, (uint8_t)reg);
        const uint8_t expected = twx_tia_model_read(state, (uint8_t)reg);
        uint8_t second;

        if (control == TWX_CONTROL_CLEAR_ON_READ) {
            twx_tia_write(machine, TWX_TIA_REG_CXCLR, 0u);
        }
        second = twx_tia_read(machine, (uint8_t)reg);

        if (second != actual) {
            ++out->mismatches;
            (void)printf(
                "# ORACLE_MISMATCH: %s clock=%u collision_reg=0x%02X "
                "first=0x%02X second=0x%02X read-clears\n",
                scenario->name, clock, reg, (unsigned)actual,
                (unsigned)second);
        }
        if (actual != expected) {
            ++out->mismatches;
            (void)printf(
                "# ORACLE_MISMATCH: %s clock=%u collision_reg=0x%02X "
                "expected=0x%02X actual=0x%02X\n",
                scenario->name, clock, reg, (unsigned)expected,
                (unsigned)actual);
        }
    }
}

static void run_scenario(twx_machine *machine,
                         const twx_tia_object_scenario *scenario, int control,
                         twx_lane_result *out)
{
    const twx_tia_object_anchor *anchor =
        (unsigned)scenario->anchor < (unsigned)TWX_TIA_OBJECT_ANCHOR_COUNT
            ? &twx_tia_object_anchors[scenario->anchor]
            : NULL;
    twx_tia_model_state state;
    uint8_t previous_model_color = 0u;
    uint16_t latched_any = 0u;
    unsigned line;
    unsigned clock;
    unsigned writes_fired = 0u;
    int flipped = 0;

    twx_tia_model_reset(&state);
    if (anchor == NULL) {
        ++out->mismatches;
        (void)printf("# ORACLE_MISMATCH: %s anchor=%u out of range\n",
                     scenario->name, (unsigned)scenario->anchor);
        return;
    }
    for (line = 0u; line < (unsigned)scenario->lines; ++line) {
        for (clock = 0u; clock < (unsigned)TWX_TIA_MODEL_CLOCKS_PER_LINE;
             ++clock) {
            twx_tia_model_sample sample;
            uint8_t expected;
            uint8_t actual;
            uint8_t saved_refp0 = 0u;
            uint8_t saved_refp1 = 0u;
            uint8_t saved_old0 = 0u;
            uint8_t saved_new0 = 0u;
            uint8_t saved_old1 = 0u;
            uint8_t saved_new1 = 0u;
            const unsigned wrote = apply_writes(machine, &state, scenario,
                                                line, clock, control);
            writes_fired += wrote;

            if (control == TWX_CONTROL_MISSING_LATCH && wrote != 0) {
                force_latch_old_equals_new(machine);
            }

            sample = twx_tia_model_sample_at(&state);
            expected = sample.color;

            if (control == TWX_CONTROL_ONE_CLOCK_SHIFT && clock > 0u) {
                expected = previous_model_color;
            }
            if (control == TWX_CONTROL_WRONG_EXPECTATION && flipped == 0 &&
                clock == (unsigned)anchor->hblank) {
                expected = (uint8_t)(expected ^ 1u);
                flipped = 1;
            }

            if (control == TWX_CONTROL_REVERSED_REFP) {
                saved_refp0 = machine->tia_registers[0x0Bu];
                saved_refp1 = machine->tia_registers[0x0Cu];
                machine->tia_registers[0x0Bu] ^= 0x08u;
                machine->tia_registers[0x0Cu] ^= 0x08u;
            }
            if (control == TWX_CONTROL_SWAPPED_VDEL) {
                saved_old0 = machine->tia_players[0].old_graphics;
                saved_new0 = machine->tia_players[0].new_graphics;
                saved_old1 = machine->tia_players[1].old_graphics;
                saved_new1 = machine->tia_players[1].new_graphics;
                machine->tia_players[0].old_graphics = saved_new0;
                machine->tia_players[0].new_graphics = saved_old0;
                machine->tia_players[1].old_graphics = saved_new1;
                machine->tia_players[1].new_graphics = saved_old1;
            }

            if (control == TWX_CONTROL_MISSING_COMB) {
                machine->tia_hblank_clocks = TWX_HBLANK_COLOR_CLOCKS;
            }

            actual = twx_tia_color(machine);

            if (control == TWX_CONTROL_REVERSED_REFP) {
                machine->tia_registers[0x0Bu] = saved_refp0;
                machine->tia_registers[0x0Cu] = saved_refp1;
            }
            if (control == TWX_CONTROL_SWAPPED_VDEL) {
                machine->tia_players[0].old_graphics = saved_old0;
                machine->tia_players[0].new_graphics = saved_new0;
                machine->tia_players[1].old_graphics = saved_old1;
                machine->tia_players[1].new_graphics = saved_new1;
            }

            previous_model_color = sample.color;
            ++out->clocks;
            if (actual != expected) {
                ++out->mismatches;
                (void)printf(
                    "# ORACLE_MISMATCH: %s clock=%u expected=%u actual=%u\n",
                    scenario->name, clock, (unsigned)expected,
                    (unsigned)actual);
            }

            twx_tia_tick(machine);
            twx_tia_model_tick(&state);
            if (control == TWX_CONTROL_MISSING_COLLISION_LATCH) {
                machine->tia_collisions = 0u;
            }
            latched_any = (uint16_t)(latched_any | machine->tia_collisions);
            compare_collisions(machine, &state, scenario, clock, control, out);
        }
    }

    /* A collision row names one of the fifteen pairs. Prove that pair actually
     * latched at least once in this unmutated run, so a scenario that no longer
     * overlaps cannot pass both the machine and model on "no collision". */
    if (scenario->family == TWX_TIA_FAMILY_COLLISION &&
        (latched_any & anchor->collisions) != anchor->collisions) {
        ++out->mismatches;
        (void)printf(
            "# ORACLE_MISMATCH: %s collision pair never latched "
            "expected_mask=0x%04X latched_mask=0x%04X\n",
            scenario->name, (unsigned)anchor->collisions,
            (unsigned)latched_any);
    }

    if (writes_fired != (unsigned)scenario->write_count) {
        ++out->mismatches;
        (void)printf("# UNUSED_WRITE: %s fired=%u declared=%u\n",
                     scenario->name, writes_fired,
                     (unsigned)scenario->write_count);
    }
}

static int run_lane(int control, twx_lane_result *out)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    unsigned scenario_no = 0u;
    unsigned i;

    if (machine == NULL) {
        (void)fprintf(stderr,
                      "TIA_OBJECT_COMPOSITOR_FAIL: machine allocation failed\n");
        return 0;
    }
    memset(out, 0, sizeof(*out));
    machine->profile_id = TWX_PROFILE_NTSC_COLOR;

    for (i = 0u; i < (unsigned)TWX_TIA_OBJECT_SCENARIO_COUNT; ++i) {
        const twx_tia_object_scenario *scenario = &twx_tia_object_scenarios[i];
        const unsigned before = out->mismatches;

        if (!family_selected(scenario->family)) {
            continue;
        }
        ++scenario_no;
        ++out->scenarios;
        if ((unsigned)scenario->family < (unsigned)TWX_TIA_FAMILY_COUNT) {
            ++out->family_counts[scenario->family];
        }
        twx_tia_restart(machine);
        run_scenario(machine, scenario, control, out);
        if (control == TWX_CONTROL_NONE) {
            (void)printf("%s %u - %s\n",
                         out->mismatches == before ? "ok" : "not ok",
                         scenario_no, scenario->name);
        }
    }

    free(machine);
    return 1;
}

static int selected_scenario_count(void)
{
    unsigned i;
    unsigned count = 0u;

    for (i = 0u; i < (unsigned)TWX_TIA_OBJECT_SCENARIO_COUNT; ++i) {
        if (family_selected(twx_tia_object_scenarios[i].family)) {
            ++count;
        }
    }
    return (int)count;
}

static int run_controls(void)
{
    static const struct {
        const char *name;
        int control;
    } controls[] = {
        {"one-clock-shift", TWX_CONTROL_ONE_CLOCK_SHIFT},
        {"wrong-motion-direction", TWX_CONTROL_WRONG_MOTION_DIRECTION},
        {"missing-comb", TWX_CONTROL_MISSING_COMB},
        {"cleared-motion", TWX_CONTROL_CLEARED_MOTION},
        {"wrong-expectation", TWX_CONTROL_WRONG_EXPECTATION},
        {"missing-latch", TWX_CONTROL_MISSING_LATCH},
        {"reversed-refp", TWX_CONTROL_REVERSED_REFP},
        {"swapped-vdel", TWX_CONTROL_SWAPPED_VDEL},
        {"missing-collision-latch", TWX_CONTROL_MISSING_COLLISION_LATCH},
        {"clear-on-read", TWX_CONTROL_CLEAR_ON_READ}
    };
    twx_lane_result result;
    unsigned i;
    int rejected = 1;

    /* The unmutated lane must pass before any control is applied. */
    if (!run_lane(TWX_CONTROL_NONE, &result) || result.mismatches != 0u) {
        (void)fprintf(
            stderr,
            "TIA_OBJECT_COMPOSITOR_CONTROLS_FAIL: unmutated lane did not pass\n");
        return EXIT_FAILURE;
    }
    for (i = 0u; i < sizeof(controls) / sizeof(controls[0]); ++i) {
        if (!run_lane(controls[i].control, &result)) {
            return EXIT_FAILURE;
        }
        if (result.mismatches == 0u) {
            (void)printf("CONTROL_ACCEPTED: %s\n", controls[i].name);
            rejected = 0;
        }
    }
    if (rejected == 0) {
        return EXIT_FAILURE;
    }
    (void)printf("TIA_OBJECT_COMPOSITOR_CONTROLS_PASS: one-clock-shift "
                 "wrong-motion-direction missing-comb cleared-motion "
                 "wrong-expectation missing-latch reversed-refp swapped-vdel "
                 "missing-collision-latch clear-on-read rejected\n");
    return EXIT_SUCCESS;
}

int main(int argc, char **argv)
{
    twx_lane_result result;
    unsigned family;

    if (argc == 2 && strcmp(argv[1], "--controls") == 0) {
        return run_controls();
    }
    if (argc != 1) {
        (void)fprintf(stderr, "usage: %s [--controls]\n", argv[0]);
        return 2;
    }

    (void)printf("1..%d\n", selected_scenario_count());
    (void)printf("# model-sha256: %s\n", TWX_TIA_OBJECT_MODEL_SHA256);
    (void)printf("# anchors-sha256: %s\n", TWX_TIA_OBJECT_ANCHORS_SHA256);
    (void)printf("# scenarios-sha256: %s\n", TWX_TIA_OBJECT_SCENARIOS_SHA256);

    if (!run_lane(TWX_CONTROL_NONE, &result)) {
        return EXIT_FAILURE;
    }
    if (result.mismatches != 0u) {
        (void)printf("TIA_OBJECT_COMPOSITOR_FAIL: mismatches=%u\n",
                     result.mismatches);
        return EXIT_FAILURE;
    }
    for (family = 0u; family < (unsigned)TWX_TIA_FAMILY_COUNT; ++family) {
        if (!family_selected((uint8_t)family)) {
            continue;
        }
        if (result.family_counts[family] < twx_lane_family_minimum[family]) {
            (void)printf(
                "TIA_OBJECT_COMPOSITOR_FAIL: family %s coverage=%u minimum=%u\n",
                family_name((uint8_t)family), result.family_counts[family],
                twx_lane_family_minimum[family]);
            return EXIT_FAILURE;
        }
    }

    (void)printf(
        "TIA_OBJECT_COMPOSITOR_PASS: scenarios=%u clocks=%u "
        "counter=%u reset=%u hmove=%u "
        "nusiz=%u missile_widths=%u ball_widths=%u refp=%u vdel=%u "
        "priority=%u collision=%u missile_copies=%u resmp=%u\n",
        result.scenarios, result.clocks,
        result.family_counts[TWX_TIA_FAMILY_COUNTER],
        result.family_counts[TWX_TIA_FAMILY_RESET],
        result.family_counts[TWX_TIA_FAMILY_HMOVE],
        result.family_counts[TWX_TIA_FAMILY_NUSIZ],
        result.family_counts[TWX_TIA_FAMILY_MISSILE_WIDTH],
        result.family_counts[TWX_TIA_FAMILY_BALL_WIDTH],
        result.family_counts[TWX_TIA_FAMILY_REFP],
        result.family_counts[TWX_TIA_FAMILY_VDEL],
        result.family_counts[TWX_TIA_FAMILY_PRIORITY],
        result.family_counts[TWX_TIA_FAMILY_COLLISION],
        result.family_counts[TWX_TIA_FAMILY_MISSILE_COPY],
        result.family_counts[TWX_TIA_FAMILY_RESMP]);
    return EXIT_SUCCESS;
}
