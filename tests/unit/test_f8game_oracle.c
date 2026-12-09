#include "f8game_oracle.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Standalone check of the reference model against the hand-derived anchors,
 * the LFSR table, the picture samples and the audio statement. The model never
 * sees emulator output. */

static const char *const cell_names[TWX_F8GAME_CELL_COUNT] = {
    "MODE", "POS", "TARGET", "SCORE", "RNG", "FRAME", "DELAY", "SOUND",
    "LASTB", "SPEED", "LOGICBANK", "PICKBANK", "DRAWBANK"};

static int mismatch_anchor(unsigned call, const char *cell, unsigned expected,
                           unsigned actual)
{
    (void)printf("ORACLE_MISMATCH: f8game anchor call=%u cell=%s "
                 "expected=0x%02x actual=0x%02x\n",
                 call, cell, expected, actual);
    return 1;
}

static int mismatch_picture(unsigned line, unsigned x, unsigned expected,
                            unsigned actual)
{
    (void)printf("ORACLE_MISMATCH: f8game picture line=%u x=%u "
                 "expected=%u actual=%u\n",
                 line, x, expected, actual);
    return 1;
}

static int mismatch_text(const char *detail)
{
    (void)printf("ORACLE_MISMATCH: f8game %s\n", detail);
    return 1;
}

int main(int argc, char **argv)
{
    static twx_f8game_state history[TWX_F8GAME_SCRIPT_CALLS];
    twx_f8game_anchor anchors[TWX_F8GAME_ANCHOR_COUNT];
    twx_f8game_pixel_anchor pixels[TWX_F8GAME_PIXEL_ANCHOR_COUNT];
    twx_f8game_state state = twx_f8game_boot();
    unsigned call;
    unsigned index;
    unsigned sound_frames = 0u;
    unsigned score_calls = 0u;
    int wrong_expectation = 0;
    int wrong_picture = 0;

    if (argc == 2 && strcmp(argv[1], "--wrong-expectation") == 0) {
        wrong_expectation = 1;
    } else if (argc == 2 && strcmp(argv[1], "--wrong-picture") == 0) {
        wrong_picture = 1;
    } else if (argc != 1) {
        (void)fprintf(stderr, "usage: f8game_oracle [--wrong-expectation|--wrong-picture]\n");
        return 2;
    }

    memcpy(anchors, twx_f8game_anchors, sizeof(anchors));
    memcpy(pixels, twx_f8game_pixels, sizeof(pixels));
    if (wrong_expectation) {
        anchors[3].cells[TWX_F8GAME_CELL_SCORE] ^= 0x01u;
    }
    if (wrong_picture) {
        pixels[3].code ^= 0x01u;
    }
    if (!twx_f8game_anchors_well_formed()) {
        return mismatch_text("anchor table order");
    }

    /* LFSR table. */
    {
        uint8_t value = twx_f8game_lfsr[0];

        for (index = 1u; index <= TWX_F8GAME_LFSR_STEPS; index++) {
            value = twx_f8game_lfsr_step(value);
            if (value != twx_f8game_lfsr[index]) {
                return mismatch_anchor(index, "LFSR", twx_f8game_lfsr[index],
                                       value);
            }
        }
    }

    /* Replay from boot, with invariants on every call. */
    for (call = 0u; call < TWX_F8GAME_SCRIPT_CALLS; call++) {
        twx_f8game_input input;
        const twx_f8game_state before = state;

        twx_f8game_script_input(call, &input);
        twx_f8game_step(&state, &input);
        history[call] = state;
        if (state.pos > 15u) {
            return mismatch_text("invariant POS above 15");
        }
        if (state.target > 15u) {
            return mismatch_text("invariant TARGET above 15");
        }
        if (state.score != before.score && input.reset == 0u) {
            if (state.pos != before.target) {
                return mismatch_text("invariant SCORE changed off target");
            }
            if (state.target == state.pos) {
                return mismatch_text("invariant TARGET equals POS after a pick");
            }
            score_calls++;
        }
        if (call < TWX_F8GAME_FRAMES_CHECKED &&
            twx_f8game_audio_active(&state)) {
            sound_frames++;
        }
    }

    /* Anchors. */
    for (index = 0u; index < TWX_F8GAME_ANCHOR_COUNT; index++) {
        uint8_t image[TWX_F8GAME_CELL_COUNT];
        unsigned cell;

        twx_f8game_cell_image(&history[anchors[index].call], image);
        for (cell = 0u; cell < TWX_F8GAME_CELL_COUNT; cell++) {
            if (image[cell] != anchors[index].cells[cell]) {
                return mismatch_anchor(anchors[index].call, cell_names[cell],
                                       anchors[index].cells[cell], image[cell]);
            }
        }
    }

    /* Pictures. */
    for (index = 0u; index < TWX_F8GAME_PIXEL_ANCHOR_COUNT; index++) {
        const unsigned actual = twx_f8game_expected_color(
            &history[pixels[index].call], pixels[index].line, pixels[index].x);

        if (actual != pixels[index].code) {
            return mismatch_picture(pixels[index].line, pixels[index].x,
                                    pixels[index].code, actual);
        }
    }

    /* Audio statement and coverage counts. */
    if (sound_frames != TWX_F8GAME_SOUND_FRAMES) {
        return mismatch_anchor(0u, "SOUND_FRAMES", TWX_F8GAME_SOUND_FRAMES,
                               sound_frames);
    }
    if (score_calls != TWX_F8GAME_SCRIPT_SCORES) {
        return mismatch_anchor(0u, "SCORES", TWX_F8GAME_SCRIPT_SCORES,
                               score_calls);
    }

    (void)printf("F8GAME_ORACLE_PASS anchors=%u pixels=%u calls=%u\n",
                 (unsigned)TWX_F8GAME_ANCHOR_COUNT,
                 (unsigned)TWX_F8GAME_PIXEL_ANCHOR_COUNT,
                 (unsigned)TWX_F8GAME_SCRIPT_CALLS);
    return 0;
}
