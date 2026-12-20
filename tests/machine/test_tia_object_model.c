#include "tia_object_anchors.h"
#include "tia_object_model.h"
#include "tia_object_scenarios.h"

#include <inttypes.h>
#include <stdio.h>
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

/* Negative-control mutations. Each one perturbs the frozen model or its
 * expectation just enough to prove the checker is not vacuous. */
enum {
    TWX_CONTROL_NONE = 0,
    TWX_CONTROL_ONE_CLOCK_SHIFT,
    TWX_CONTROL_WRONG_EXPECTATION,
    TWX_CONTROL_MISSING_LATCH,
    TWX_CONTROL_DROP_COMB,
    TWX_CONTROL_SWAP_PRIORITY
};

static unsigned control_diagnostics;

static int fail(const char *message)
{
    fprintf(stderr, "TIA_OBJECT_MODEL_FAIL: %s\n", message);
    return 0;
}

static void apply_writes(twx_tia_model_state *state,
                         const twx_tia_object_scenario *scenario,
                         unsigned line, unsigned clock, int mutation)
{
    unsigned i;

    for (i = 0u; i < (unsigned)scenario->write_count; ++i) {
        const twx_tia_object_write *write = &scenario->writes[i];
        const unsigned write_clock =
            mutation == TWX_CONTROL_ONE_CLOCK_SHIFT
                ? (unsigned)write->clock + 1u
                : (unsigned)write->clock;
        if ((unsigned)write->line == line && write_clock == clock) {
            twx_tia_model_write(state, write->reg, write->value);
        }
    }
}

static int run_is_lit(const twx_tia_object_anchor *anchor, unsigned clock,
                      uint8_t *first_x, uint8_t *run_width, uint8_t *copies,
                      uint8_t *spacing)
{
    if (anchor->change_clock != 0xFFu && clock >= (unsigned)anchor->change_clock) {
        *first_x = anchor->second_first_x;
        *run_width = anchor->second_run_width;
        *copies = anchor->second_copies;
        *spacing = anchor->second_spacing;
    } else {
        *first_x = anchor->first_x;
        *run_width = anchor->run_width;
        *copies = anchor->copies;
        *spacing = anchor->spacing;
    }
    return *copies != 0u;
}

static int expected_lit(const twx_tia_object_anchor *anchor, unsigned clock)
{
    uint8_t first_x;
    uint8_t run_width;
    uint8_t copies;
    uint8_t spacing;
    unsigned copy;
    unsigned x;

    if (clock < (unsigned)anchor->hblank) {
        return 0;
    }
    if (!run_is_lit(anchor, clock, &first_x, &run_width, &copies, &spacing)) {
        return 0;
    }
    x = clock - TWX_TIA_MODEL_HBLANK_CLOCKS;
    for (copy = 0u; copy < (unsigned)copies; ++copy) {
        /* Copy starts and their distance from the object position both wrap
         * modulo the 160-clock visible line, matching the 40-count counter. */
        const unsigned start =
            (first_x + copy * (unsigned)spacing) %
            TWX_TIA_MODEL_VISIBLE_CLOCKS;
        const unsigned rel =
            (x + TWX_TIA_MODEL_VISIBLE_CLOCKS - start) %
            TWX_TIA_MODEL_VISIBLE_CLOCKS;
        if (rel < (unsigned)run_width) {
            return 1;
        }
    }
    return 0;
}

static int compare_clock(const twx_tia_object_scenario *scenario,
                         const twx_tia_object_anchor *anchor, unsigned clock,
                         const twx_tia_model_sample *sample, int mutation)
{
    const int blank = clock < (unsigned)anchor->hblank ? 1 : 0;
    const int lit = expected_lit(anchor, clock);
    uint8_t expected_color =
        (blank || !lit) ? anchor->background : anchor->color;
    const uint8_t expected_tier =
        (blank || !lit) ? (uint8_t)TWX_TIA_TIER_BACKGROUND
                        : anchor->tier;

    /* Flip one expected pixel at the first visible clock. */
    if (mutation == TWX_CONTROL_WRONG_EXPECTATION &&
        clock == (unsigned)anchor->hblank) {
        expected_color = (uint8_t)(expected_color ^ 0x01u);
    }

    if (sample->blank != (uint8_t)blank || sample->color != expected_color ||
        sample->tier != expected_tier) {
        ++control_diagnostics;
        (void)printf(
            "# ORACLE_MISMATCH: %s clock=%u expected=%u actual=%u "
            "tier_expected=%u tier_actual=%u blank_expected=%u "
            "blank_actual=%u\n",
            scenario->name, clock, (unsigned)expected_color,
            (unsigned)sample->color, (unsigned)expected_tier,
            (unsigned)sample->tier, (unsigned)blank,
            (unsigned)sample->blank);
        return 0;
    }
    if (anchor->counter_clock != 0xFFu &&
        clock == (unsigned)anchor->counter_clock) {
        if (sample->count != anchor->expected_count ||
            sample->quarter != anchor->expected_quarter) {
            ++control_diagnostics;
            (void)printf(
                "# ORACLE_MISMATCH: %s clock=%u counter_expected=%u/%u "
                "counter_actual=%u/%u\n",
                scenario->name, clock, (unsigned)anchor->expected_count,
                (unsigned)anchor->expected_quarter, (unsigned)sample->count,
                (unsigned)sample->quarter);
            return 0;
        }
    }
    return 1;
}

static int run_scenario(const twx_tia_object_scenario *scenario, int mutation)
{
    twx_tia_model_state state;
    const twx_tia_object_anchor *anchor;
    twx_tia_model_sample last = {0u, 0u, 0u, 0u, 0u, 0u};
    unsigned line;
    unsigned clock;
    int ok = 1;

    if ((unsigned)scenario->anchor >= (unsigned)TWX_TIA_OBJECT_ANCHOR_COUNT) {
        ++control_diagnostics;
        (void)printf("# ORACLE_MISMATCH: %s anchor=%u out of range\n",
                     scenario->name, (unsigned)scenario->anchor);
        return 0;
    }
    if (scenario->write_count > TWX_TIA_OBJECT_MAX_WRITES) {
        ++control_diagnostics;
        (void)printf("# ORACLE_MISMATCH: %s writes=%u exceed the row\n",
                     scenario->name, (unsigned)scenario->write_count);
        return 0;
    }
    anchor = &twx_tia_object_anchors[scenario->anchor];
    twx_tia_model_reset(&state);

    for (line = 0u; line < (unsigned)scenario->lines; ++line) {
        for (clock = 0u; clock < TWX_TIA_MODEL_CLOCKS_PER_LINE; ++clock) {
            twx_tia_model_sample sample;
            apply_writes(&state, scenario, line, clock, mutation);
            if (mutation == TWX_CONTROL_DROP_COMB) {
                state.comb = 0u; /* ignore the HMOVE comb extension */
            }
            sample = twx_tia_model_sample_at(&state);
            if (mutation == TWX_CONTROL_SWAP_PRIORITY) {
                /* The model folds missiles into their player tier; swapping
                 * the two object tiers swaps the missile priority outcome. */
                if (sample.tier == TWX_TIA_TIER_P1_M1) {
                    sample.tier = TWX_TIA_TIER_P0_M0;
                } else if (sample.tier == TWX_TIA_TIER_P0_M0) {
                    sample.tier = TWX_TIA_TIER_P1_M1;
                }
            }
            if (line + 1u == (unsigned)scenario->lines) {
                if (!compare_clock(scenario, anchor, clock, &sample,
                                   mutation)) {
                    ok = 0;
                }
                last = sample;
            }
            twx_tia_model_tick(&state);
            if (mutation == TWX_CONTROL_MISSING_LATCH) {
                state.collisions = 0u; /* drop collision-latch persistence */
            }
        }
    }

    if (last.collisions != anchor->collisions) {
        ++control_diagnostics;
        (void)printf(
            "# ORACLE_MISMATCH: %s clock=%u collisions_expected=%u "
            "collisions_actual=%u\n",
            scenario->name, (unsigned)TWX_TIA_MODEL_CLOCKS_PER_LINE - 1u,
            (unsigned)anchor->collisions, (unsigned)last.collisions);
        ok = 0;
    }
    return ok;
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
    case TWX_TIA_FAMILY_COLLISION:
        return "collision";
    case TWX_TIA_FAMILY_COUNTER:
        return "counter";
    case TWX_TIA_FAMILY_RESET:
        return "reset";
    case TWX_TIA_FAMILY_HMOVE:
        return "hmove";
    case TWX_TIA_FAMILY_PRIORITY:
        return "priority";
    case TWX_TIA_FAMILY_PLAYFIELD:
        return "playfield";
    case TWX_TIA_FAMILY_MISSILE_COPY:
        return "missile_copy";
    case TWX_TIA_FAMILY_RESMP:
        return "resmp";
    default:
        return "unknown";
    }
}

static const unsigned family_minimum[TWX_TIA_FAMILY_COUNT] = {
    [TWX_TIA_FAMILY_NUSIZ] = 8u,
    [TWX_TIA_FAMILY_MISSILE_WIDTH] = 4u,
    [TWX_TIA_FAMILY_BALL_WIDTH] = 4u,
    [TWX_TIA_FAMILY_REFP] = 4u,
    [TWX_TIA_FAMILY_VDEL] = 13u,
    [TWX_TIA_FAMILY_COLLISION] = 15u,
    [TWX_TIA_FAMILY_COUNTER] = 0u,
    [TWX_TIA_FAMILY_RESET] = 0u,
    [TWX_TIA_FAMILY_HMOVE] = 0u,
    [TWX_TIA_FAMILY_PRIORITY] = 0u,
    [TWX_TIA_FAMILY_PLAYFIELD] = 4u,
    [TWX_TIA_FAMILY_MISSILE_COPY] = 8u,
    [TWX_TIA_FAMILY_RESMP] = 6u
};

static int run_all_scenarios(int mutation)
{
    unsigned i;
    int failures = 0;

    for (i = 0u; i < (unsigned)TWX_TIA_OBJECT_SCENARIO_COUNT; ++i) {
        if (!run_scenario(&twx_tia_object_scenarios[i], mutation)) {
            ++failures;
        }
    }
    return failures;
}

static int run_controls(void)
{
    static const struct {
        const char *name;
        int mutation;
    } controls[] = {
        {"one-clock-shift", TWX_CONTROL_ONE_CLOCK_SHIFT},
        {"wrong-expectation", TWX_CONTROL_WRONG_EXPECTATION},
        {"missing-latch", TWX_CONTROL_MISSING_LATCH},
        {"drop-comb", TWX_CONTROL_DROP_COMB},
        {"swap-priority", TWX_CONTROL_SWAP_PRIORITY}
    };
    unsigned i;
    int rejected = 1;

    /* The unmutated scenarios must pass before any mutation is applied. */
    control_diagnostics = 0u;
    if (run_all_scenarios(TWX_CONTROL_NONE) != 0 || control_diagnostics != 0u) {
        fprintf(stderr,
                "TIA_OBJECT_MODEL_CONTROLS_FAIL: unmutated scenarios did not pass\n");
        return 1;
    }
    for (i = 0u; i < sizeof(controls) / sizeof(controls[0]); ++i) {
        control_diagnostics = 0u;
        (void)run_all_scenarios(controls[i].mutation);
        if (control_diagnostics == 0u) {
            (void)printf("CONTROL_ACCEPTED: %s\n", controls[i].name);
            rejected = 0;
        }
    }
    if (rejected == 0) {
        return 1;
    }
    (void)printf("TIA_OBJECT_MODEL_CONTROLS_PASS: one-clock-shift "
                 "wrong-expectation missing-latch drop-comb swap-priority "
                 "rejected\n");
    return 0;
}

static int run_cx_mapping(void)
{
    static const struct {
        uint8_t reg;
        uint8_t collision;
        uint8_t expected;
    } rows[] = {
        {TWX_TIA_REG_CXM0P, TWX_TIA_COLLISION_P1_M0, 0x80u},
        {TWX_TIA_REG_CXM0P, TWX_TIA_COLLISION_P0_M0, 0x40u},
        {TWX_TIA_REG_CXM1P, TWX_TIA_COLLISION_P0_M1, 0x80u},
        {TWX_TIA_REG_CXM1P, TWX_TIA_COLLISION_P1_M1, 0x40u},
        {TWX_TIA_REG_CXP0FB, TWX_TIA_COLLISION_P0_PF, 0x80u},
        {TWX_TIA_REG_CXP0FB, TWX_TIA_COLLISION_P0_BL, 0x40u},
        {TWX_TIA_REG_CXP1FB, TWX_TIA_COLLISION_P1_PF, 0x80u},
        {TWX_TIA_REG_CXP1FB, TWX_TIA_COLLISION_P1_BL, 0x40u},
        {TWX_TIA_REG_CXM0FB, TWX_TIA_COLLISION_M0_PF, 0x80u},
        {TWX_TIA_REG_CXM0FB, TWX_TIA_COLLISION_M0_BL, 0x40u},
        {TWX_TIA_REG_CXM1FB, TWX_TIA_COLLISION_M1_PF, 0x80u},
        {TWX_TIA_REG_CXM1FB, TWX_TIA_COLLISION_M1_BL, 0x40u},
        {TWX_TIA_REG_CXBLPF, TWX_TIA_COLLISION_BL_PF, 0x80u},
        {TWX_TIA_REG_CXPPMM, TWX_TIA_COLLISION_P0_P1, 0x80u},
        {TWX_TIA_REG_CXPPMM, TWX_TIA_COLLISION_M0_M1, 0x40u}
    };
    twx_tia_model_state state;
    unsigned i;
    unsigned reg;

    /* A swapped D7/D6 assignment would fail these exact-value comparisons. */
    for (i = 0u; i < sizeof(rows) / sizeof(rows[0]); ++i) {
        state = (twx_tia_model_state){0};
        state.collisions = (uint16_t)(1u << rows[i].collision);
        if (twx_tia_model_read(&state, rows[i].reg) != rows[i].expected) {
            fprintf(stderr,
                    "TIA_OBJECT_MODEL_FAIL: CX mapping reg=0x%02X bit=%u "
                    "expected=0x%02X actual=0x%02X\n",
                    (unsigned)rows[i].reg, (unsigned)rows[i].collision,
                    (unsigned)rows[i].expected,
                    (unsigned)twx_tia_model_read(&state, rows[i].reg));
            return 0;
        }
    }
    /* Negative control: an empty collision mask reads zero in every CX
     * register, so a hard-wired or misindexed bit cannot pass. */
    for (reg = TWX_TIA_REG_CXM0P; reg <= TWX_TIA_REG_CXPPMM; ++reg) {
        state = (twx_tia_model_state){0};
        if (twx_tia_model_read(&state, (uint8_t)reg) != 0u) {
            fprintf(stderr,
                    "TIA_OBJECT_MODEL_FAIL: CX mapping reg=0x%02X read 0x%02X "
                    "with an empty collision mask\n",
                    reg, (unsigned)twx_tia_model_read(&state, (uint8_t)reg));
            return 0;
        }
    }
    (void)printf("# cx-mapping: all eight CX registers verified\n");
    return 1;
}

int main(int argc, char **argv)
{
    unsigned i;
    unsigned f;
    unsigned passed = 0u;
    unsigned failed = 0u;
    unsigned family_counts[TWX_TIA_FAMILY_COUNT] = {0};

    if (argc == 2 && strcmp(argv[1], "--controls") == 0) {
        return run_controls();
    }
    if (argc != 1) {
        fprintf(stderr, "usage: %s [--controls]\n", argv[0]);
        return 2;
    }

    (void)printf("1..%u\n", (unsigned)TWX_TIA_OBJECT_SCENARIO_COUNT);
    (void)printf("# model-sha256: %s\n", TWX_TIA_OBJECT_MODEL_SHA256);
    (void)printf("# anchors-sha256: %s\n", TWX_TIA_OBJECT_ANCHORS_SHA256);
    (void)printf("# scenarios-sha256: %s\n", TWX_TIA_OBJECT_SCENARIOS_SHA256);

    if (!run_cx_mapping()) {
        return fail("CX collision register mapping disagreed");
    }

    for (i = 0u; i < (unsigned)TWX_TIA_OBJECT_SCENARIO_COUNT; ++i) {
        const twx_tia_object_scenario *scenario = &twx_tia_object_scenarios[i];
        const int ok = run_scenario(scenario, TWX_CONTROL_NONE);
        if ((unsigned)scenario->family < (unsigned)TWX_TIA_FAMILY_COUNT) {
            ++family_counts[scenario->family];
        }
        (void)printf("%s %u - %s\n", ok ? "ok" : "not ok", i + 1u,
                     scenario->name);
        if (ok) {
            ++passed;
        } else {
            ++failed;
        }
    }

    for (f = 0u; f < (unsigned)TWX_TIA_FAMILY_COUNT; ++f) {
        if (family_counts[f] < family_minimum[f]) {
            (void)printf(
                "TIA_OBJECT_MODEL_FAIL: family %s coverage=%u minimum=%u\n",
                family_name((uint8_t)f), family_counts[f], family_minimum[f]);
            failed = 1u;
        }
    }

    if (failed != 0u) {
        return fail("one or more scenarios disagreed with their anchor");
    }
    (void)printf(
        "TIA_OBJECT_MODEL_PASS: scenarios=%u anchors=%u policy=%u "
        "nusiz=%u missile_widths=%u ball_widths=%u refp=%u vdel=%u "
        "collisions=%u\n",
        passed, (unsigned)TWX_TIA_OBJECT_ANCHOR_COUNT,
        (unsigned)TWX_TIA_MODEL_POLICY_COUNT,
        family_counts[TWX_TIA_FAMILY_NUSIZ],
        family_counts[TWX_TIA_FAMILY_MISSILE_WIDTH],
        family_counts[TWX_TIA_FAMILY_BALL_WIDTH],
        family_counts[TWX_TIA_FAMILY_REFP],
        family_counts[TWX_TIA_FAMILY_VDEL],
        family_counts[TWX_TIA_FAMILY_COLLISION]);
    return 0;
}
