#include <twentysixhundo/twentysixhundo.h>
#include "../fixtures/game2048_play_oracle.h"
#include "../fixtures/game2048_video_expectations.h"
#include "../fixtures/game2048_scenario_expectations.h"
#include "../fixtures/tia_audio_model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(TWX_CONSUMER_PATHS_RELOCATED) || TWX_CONSUMER_PATHS_RELOCATED != 1
#error "natural replay must consume the relocated installed package"
#endif

enum { CHUNK = 65536, CHANNELS = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO };
static const char *control;
static twx_av_sample samples[CHUNK + 1];
static uint64_t audio_checked, tile_checked, digit_checked, mask_checked;

/* Independent-model replay for the 2048 audio oracles. The machine samples
 * before the tick that advances the color clock, so a register write whose
 * bus clock is c is visible in sample c: apply it before observing that
 * sample, then tick the next horizontal clock. A backward clock resets the
 * model so repeated lane replays from power-on stay independent. */
static twx_audio_model_state natural_model;
static uint64_t natural_model_clock;
static twx_audio_model_state scenario_model;
static uint64_t scenario_model_clock;

static void natural_audio_write(uint64_t clock)
{
    unsigned turn;
    if (clock == TWX_GAME2048_SHIFT_AUDC_CC) {
        twx_audio_model_write(&natural_model, TWX_AUDIO_MODEL_AUDC, 1u);
    } else if (clock == TWX_GAME2048_SHIFT_AUDC_CC + UINT64_C(15)) {
        twx_audio_model_write(&natural_model, TWX_AUDIO_MODEL_AUDF, 26u);
    } else if (clock == TWX_GAME2048_MERGE_AUDC_CC) {
        twx_audio_model_write(&natural_model, TWX_AUDIO_MODEL_AUDC, 4u);
    }
    for (turn = 0; turn < 2u; ++turn) {
        const unsigned first = turn == 0u ? 2u : 15u;
        unsigned age;
        for (age = 0; age < 11u; ++age) {
            const uint64_t write = UINT64_C(16416) +
                (uint64_t)(first + age) * UINT64_C(59736) - UINT64_C(8193);
            if (clock == write) {
                twx_audio_model_write(&natural_model, TWX_AUDIO_MODEL_AUDV,
                                      (uint8_t)((11u - age) >> 2));
            }
        }
    }
}

static uint8_t natural_audio_level(uint64_t clock)
{
    uint8_t level;
    if (clock < natural_model_clock) {
        twx_audio_model_reset(&natural_model);
        natural_model_clock = 0u;
    }
    while (natural_model_clock < clock) {
        natural_audio_write(natural_model_clock);
        twx_audio_model_tick(&natural_model,
                             (unsigned)((natural_model_clock + 1u) % 228u));
        ++natural_model_clock;
    }
    natural_audio_write(clock);
    level = twx_audio_model_level(&natural_model);
    twx_audio_model_tick(&natural_model,
                         (unsigned)((clock + 1u) % 228u));
    natural_model_clock = clock + 1u;
    return level;
}

static void scenario_audio_write(int attained, uint64_t clock)
{
    if (!attained) {
        if (clock == SC_NOISE_AUDF_CC) {
            twx_audio_model_write(&scenario_model, TWX_AUDIO_MODEL_AUDF, 127u);
        } else if (clock == SC_NOISE_AUDC_CC) {
            twx_audio_model_write(&scenario_model, TWX_AUDIO_MODEL_AUDC, 8u);
        } else if (clock == SC_NOISE_AUDV_CC) {
            twx_audio_model_write(&scenario_model, TWX_AUDIO_MODEL_AUDV, 15u);
        } else if (clock == SC_NOISE_END_AUDV_CC) {
            twx_audio_model_write(&scenario_model, TWX_AUDIO_MODEL_AUDV, 0u);
        }
    } else {
        if (clock == SC_PARTY_CONTROL_CC) {
            twx_audio_model_write(&scenario_model, TWX_AUDIO_MODEL_AUDC, 4u);
        } else if (clock == SC_PARTY_FREQUENCY_CC) {
            twx_audio_model_write(&scenario_model, TWX_AUDIO_MODEL_AUDF, 1u);
        } else if (clock == SC_PARTY_AUDV_CC) {
            twx_audio_model_write(&scenario_model, TWX_AUDIO_MODEL_AUDV, 10u);
        }
    }
}

static uint8_t scenario_audio_level(int attained, uint64_t clock)
{
    uint8_t level;
    if (clock < scenario_model_clock) {
        twx_audio_model_reset(&scenario_model);
        scenario_model_clock = 0u;
    }
    while (scenario_model_clock < clock) {
        scenario_audio_write(attained, scenario_model_clock);
        twx_audio_model_tick(&scenario_model,
                             (unsigned)((scenario_model_clock + 1u) % 228u));
        ++scenario_model_clock;
    }
    scenario_audio_write(attained, clock);
    level = twx_audio_model_level(&scenario_model);
    twx_audio_model_tick(&scenario_model,
                         (unsigned)((clock + 1u) % 228u));
    scenario_model_clock = clock + 1u;
    return level;
}

static int fail(const char *kind, const char *detail)
{
    (void)fprintf(stderr, "%s: %s\n", kind, detail);
    return 1;
}
static int selected(const char *name)
{
    return control != NULL && strcmp(control, name) == 0;
}

/* Phase 21 documented comb: an early HMOVE extends HBLANK from 68 to 76
 * clocks on the line that issues it. The admitted 2048 kernel has only two
 * `sta HMOVE` sites: $FBD2 in the score setup (run for P0 and P1) and $FCAC
 * in the grid separator. Each follows a WSYNC and its 3-cycle store commits
 * at h=6, so all three executions are early and comb visible lines 40, 54 and
 * 144. Derived from docs/hardware-timing.md Motion and the source schedule in
 * docs/game2048-replay.md; not from a captured sample. */
static unsigned game2048_blank_end(unsigned line)
{
    return (line == 40u || line == 54u || line == 144u) ? 76u : 68u;
}

static int check_samples(uint64_t start, size_t count)
{
    if (selected("no-progress")) return 0;
    for (size_t i = 0; i < count; ++i) {
        const uint64_t clock = start + i;
        uint8_t level = natural_audio_level(clock);
        if (selected("wrong-audio") && clock == 127794) level ^= 1;
        if (samples[i].audio_channel_0 != level || samples[i].audio_channel_1 != 0) {
            (void)fprintf(stderr, "AUDIO_MISMATCH: CC=%llu actual=%u/%u expected=%u/0\n",
                          (unsigned long long)clock, samples[i].audio_channel_0,
                          samples[i].audio_channel_1, level);
            return 1;
        }
        ++audio_checked;
        if (clock < 16416) {
            const unsigned flags = (clock % 228 < 68 ? TWX_VIDEO_HBLANK : 0) |
                ((clock >= 5454 && clock < 5940) || (clock >= 7236 && clock < 7764)
                    ? TWX_VIDEO_VSYNC : 0);
            if (samples[i].video_flags != flags)
                return fail("PIXEL_MISMATCH", "initial source VSYNC and blank mask");
        }
        if (clock < 16416) continue;
        const unsigned g = (unsigned)((clock - 16416) / 59736);
        const unsigned local = (unsigned)((clock - 16416) % 59736);
        const unsigned line = local / 228, h = local % 228;
        const twx_av_sample *s = &samples[i];
        if (g >= 27) continue;
        if (g != 0 && g != 2 && g != 14 && g != 25 && g != 26) continue;
        /* Full191-line raw visibility mask, including the documented 68/76-clock HBLANK. */
        if (local < 191 * 228 &&
            s->video_flags != (h < game2048_blank_end(line) ? TWX_VIDEO_HBLANK : 0))
            return fail("PIXEL_MISMATCH", "visible/HBLANK/VBLANK/VSYNC mask");
        if (local < 191 * 228) ++mask_checked;
        if (line >= 45 && line < 50) {
            for (unsigned digit = 0; digit < 6; ++digit) {
                const unsigned x = TWX_GAME2048_DIGIT_H[digit];
                if (h >= x && h < x + 8) {
                    const unsigned value = g >= 25 && digit == 5 ? 1 : 0;
                    const uint8_t bits = TWX_GAME2048_DIGIT_ROWS[value][49 - line];
                    const uint8_t color = (bits & (0x80 >> (h - x))) ? 20 : 0;
                    if (s->color_code != color) {
                        (void)fprintf(stderr, "PIXEL_MISMATCH: score G%u line%u h%u actual=%u expected=%u\n",
                                      g, line, h, s->color_code, color);
                        return 1;
                    }
                    ++digit_checked;
                }
            }
        }
        for (unsigned row = 0; row < 4; ++row) {
            const unsigned top = 62 + 21 * row;
            if (line < top || line >= top + 11) continue;
            for (unsigned col = 0; col < 4; ++col) {
                const unsigned x = TWX_GAME2048_TILE_H[col];
                if (h < x || h >= x + (col == 0 ? 6 : 8)) continue;
                const uint8_t *board = g == 0 ? TWX_GAME2048_REPLAY_G0_BOARD :
                    g == 2 ? TWX_GAME2048_REPLAY_G1_BOARD :
                    g == 14 ? TWX_GAME2048_REPLAY_G13_BOARD :
                    g == 25 ? TWX_GAME2048_REPLAY_G25_BOARD : TWX_GAME2048_REPLAY_G26_BOARD;
                const uint8_t tile = board[row * 4 + col];
                const uint8_t bits = TWX_GAME2048_TILE_ROWS[tile][top + 10 - line];
                const uint8_t backdrop =
                    ((h >= 112 && h < 120) || (h >= 128 && h < 136) ||
                     (h >= 144 && h < 152) || (h >= 160 && h < 168) ||
                     (h >= 176 && h < 184)) ? 127 : 0;
                uint8_t color = (bits & (0x80 >> (h - x))) ?
                    (tile == 0 ? 0 : (uint8_t)((tile * 16 + 8) >> 1)) : backdrop;
                if (selected("wrong-pixel") && g == 0 && row == 0 && col == 1 && line == top && h == x)
                    color ^= 1;
                if (s->color_code != color) {
                    (void)fprintf(stderr, "PIXEL_MISMATCH: tile G%u row%u col%u line%u h%u actual=%u expected=%u\n",
                                  g, row, col, line, h, s->color_code, color);
                    return 1;
                }
                ++tile_checked;
            }
        }
    }
    return 0;
}
static twx_machine *load(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t *bytes = malloc(2048u);
    twx_machine *m = NULL;
    int good = f != NULL && bytes != NULL;
    if (good) good = fread(bytes, 1u, 2048u, f) == 2048u && fgetc(f) == EOF;
    if (f != NULL && fclose(f) != 0) good = 0;
    if (good) good = twx_machine_create(TWX_PROFILE_NTSC_COLOR, &m) == TWX_OK;
    if (good) good = twx_machine_load_cartridge(m, TWX_CART_UNBANKED_2K,
                                               bytes, 2048u) == TWX_OK;
    if (bytes != NULL) memset(bytes, 0xa5, 2048u);
    free(bytes);
    if (good) good = twx_machine_reset(m) == TWX_OK;
    if (!good) { twx_machine_destroy(m); m = NULL; }
    return m;
}

static int advance(twx_machine *m, uint64_t *now, uint64_t end)
{
    static const uint64_t edges[] = {
        TWX_GAME2048_FIRE_PRESS_START_CC, TWX_GAME2048_FIRE_RELEASE_CC,
        TWX_GAME2048_RIGHT_PRESS_START_CC, TWX_GAME2048_RIGHT_RELEASE_CC,
        TWX_GAME2048_UP_PRESS_START_CC, TWX_GAME2048_UP_RELEASE_CC
    };
    while (*now < end) {
        uint64_t next = end;
        twx_input input = {0};
        twx_advance_result result;
        twx_output_buffers output = { samples, CHUNK, CHANNELS };
        for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i)
            if (edges[i] > *now && edges[i] < next) next = edges[i];
        if (next - *now > CHUNK) next = *now + CHUNK;
        input.joystick_fire = *now >= edges[0] && *now < edges[1];
        input.joystick_right = *now >= edges[2] && *now < edges[3];
        input.joystick_up = *now >= edges[4] && *now < edges[5];
        if (selected("no-progress")) memset(&input, 0, sizeof(input));
        memset(samples, 0xa5, sizeof(samples));
        memset(&result, 0xa5, sizeof(result));
        if (selected("missing-output")) output.requested_channels = 0;
        const uint64_t count = next - *now;
        if (twx_machine_advance(m, &input, count, &output, &result) != TWX_OK)
            return fail("HARNESS_FAILURE", "advance refused");
        if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED)
            return fail("GUEST_STOP", "unsupported execution or guest fault");
        if (result.requested_color_clocks != count ||
            result.consumed_color_clocks != count ||
            result.guest_color_clock_after != next)
            return fail("TIME_MISMATCH", "requested/consumed/absolute extent");
        if (result.valid_channels != CHANNELS || result.samples_written != count)
            return fail("MISSING_OUTPUT", "full raw A/V prefix required");
        if (selected("tail-changed")) samples[count].color_code ^= 1;
        for (size_t i = (size_t)count * sizeof(samples[0]); i < sizeof(samples); ++i)
            if (((const unsigned char *)samples)[i] != 0xa5)
                return fail("TAIL_CHANGED", "capture changed unwritten tail");
        if (check_samples(*now, (size_t)count)) return 1;
        *now = next;
    }
    return 0;
}

static int checkpoint(twx_machine *m, const twx_game2048_source_state *expected,
                      unsigned frame)
{
    uint8_t ram[128];
    if (twx_machine_read_riot_ram(m, 0, ram, sizeof(ram)) != TWX_OK)
        return fail("HARNESS_FAILURE", "public RAM read");
    for (unsigned i = 0; i < TWX_GAME2048_CELL_TABLE_SIZE; ++i) {
        uint8_t value = expected->cells[i];
        const char *kind = "board";
        if (selected("wrong-board") && frame == 1 && i == 8) ++value;
        if (selected("wrong-spawn") && frame == 0 && i == 6) {
            ++value; kind = "spawn";
        }
        if (ram[i] != value) {
            (void)fprintf(stderr, "ORACLE_MISMATCH: %s G%u cell[%u]=%02x expected=%02x\n",
                          kind, frame, i, ram[i], value);
            return 1;
        }
    }
    if (ram[0x1e] != expected->random_number ||
        ram[0x1f] != expected->animation_counter ||
        ram[0x28] != expected->game_state) {
        (void)fprintf(stderr, "ORACLE_MISMATCH: state G%u RNG/animation/state=%u/%u/%u expected=%u/%u/%u\n",
                      frame, ram[0x1e], ram[0x1f], ram[0x28],
                      expected->random_number, expected->animation_counter,
                      expected->game_state);
        return 1;
    }
    for (unsigned i = 0; i < 3; ++i) {
        uint8_t score = expected->p0_score_bcd[i];
        if (selected("wrong-score") && frame == 25 && i == 2) ++score;
        if (ram[0x40 + i] != score || ram[0x43 + i] != expected->p1_score_bcd[i])
            return fail("ORACLE_MISMATCH", "score P0/P1 packed BCD");
    }
    return 0;
}

static int natural(twx_machine *m)
{
    twx_game2048_source_state expected = {0};
    uint64_t now = 0;
    twx_audio_model_reset(&natural_model);
    natural_model_clock = 0u;
    twx_game2048_init_board(expected.cells);
    expected.random_number = 1;
    expected.game_state = TWX_GAME2048_ADDING_RANDOM_TILE;
    for (unsigned g = 0; g < TWX_GAME2048_FRAME_COUNT; ++g) {
        const uint64_t end = TWX_GAME2048_G00_SWCHA_START_CC +
                             g * UINT64_C(59736) + TWX_GAME2048_CHECKPOINT_DELAY_CC;
        twx_game2048_direction direction;
        (void)twx_game2048_start_frame(&expected);
        const uint8_t swcha = g == 1 ? TWX_GAME2048_SWCHA_RIGHT :
                              g == 14 ? TWX_GAME2048_SWCHA_UP : TWX_GAME2048_SWCHA_NEUTRAL;
        if (twx_game2048_poll_joystick(&expected, swcha, &direction))
            (void)twx_game2048_apply_direction(&expected, direction);
        if (advance(m, &now, end)) return 1;
        if (selected("no-progress")) {
            uint8_t state;
            if (twx_machine_read_riot_ram(m, 0x28, &state, 1) != TWX_OK)
                return fail("HARNESS_FAILURE", "progress RAM read");
            if (state == 0) return fail("NO_PROGRESS", "Fire/start deadline reached in title");
        }
        if (checkpoint(m, &expected, g)) return 1;
    }
    if (audio_checked != now || tile_checked != 6600 || digit_checked != 1200 ||
        mask_checked != UINT64_C(217740))
        return fail("HARNESS_FAILURE", "declared raw sample coverage was incomplete");
    return 0;
}

static uint64_t scenario_visible(int attained) { return attained ? SC_ATTAINED_VISIBLE : SC_NO_MOVES_VISIBLE; }
static uint64_t scenario_poll(int attained, unsigned frame)
{ return scenario_visible(attained) + SC_VISIBLE_TO_POLL + frame * SC_PERIOD; }
static twx_input scenario_input(int attained, uint64_t clock)
{
    twx_input in = {0};
    in.joystick_fire = clock >= SC_FIRE_START && clock < SC_FIRE_END;
    if (attained) {
        in.joystick_left = clock >= scenario_poll(1, 1) - SC_PERIOD/2 &&
                           clock < scenario_poll(1, 1) + SC_PERIOD/2;
        in.joystick_down = clock >= scenario_poll(1, 14) - SC_PERIOD/2 &&
                           clock < scenario_poll(1, 14) + SC_PERIOD/2;
    }
    return in;
}
static int scenario_samples(int attained, uint64_t start, size_t count)
{
    for(size_t i=0;i<count;++i) {
        const uint64_t clock=start+i,visible=scenario_visible(attained);
        const twx_av_sample *s=&samples[i];
        const uint8_t model_level=scenario_audio_level(attained,clock);
        if(!attained) {
            if(clock>=SC_NOISE_FIRST_CC && clock<SC_NOISE_END_AUDV_CC) {
                uint8_t level=model_level;
                if(selected("scenario-audio") && clock==SC_NOISE_FIRST_CC) level^=1;
                if(s->audio_channel_0!=level || s->audio_channel_1!=0) {
                    (void)fprintf(stderr,"SCENARIO_AUDIO: mode8 CC=%llu actual%u expected%u\n",
                        (unsigned long long)clock,s->audio_channel_0,level); return 1;
                }
            }
        } else if(clock>=SC_PARTY_FIRST_CC && clock<SC_ATTAINED_VISIBLE+13*SC_PERIOD-8382) {
            if(s->audio_channel_1!=model_level) {
                (void)fprintf(stderr,"SCENARIO_AUDIO: party CC=%llu actual%u expected%u\n",
                    (unsigned long long)clock,s->audio_channel_1,model_level); return 1;
            }
        }
        if(clock<visible) continue;
        const unsigned g=(unsigned)((clock-visible)/SC_PERIOD);
        if(attained ? g!=12 : (g!=0 && g!=126 && g!=127)) continue;
        const unsigned local=(unsigned)((clock-visible)%SC_PERIOD), line=local/228,h=local%228;
        const uint8_t bg=attained || g==127?0:(uint8_t)((g+2)>>1);
        if(line<191 && s->video_flags!=(h<game2048_blank_end(line)?TWX_VIDEO_HBLANK:0))
            return fail("SCENARIO_PIXEL","source raw flags");
        if(line>=45 && line<50) {
            const uint8_t attained_digits[]={0,0,2,0,4,8},over_digits[]={0,0,0,1,2,3};
            for(unsigned d=0;d<6;++d) {
                const unsigned x=TWX_GAME2048_DIGIT_H[d];
                if(h>=x && h<x+8) {
                    const unsigned digit=attained?attained_digits[d]:over_digits[d];
                    const uint8_t color=(SC_DIGITS[digit][49-line]&(128>>(h-x)))?20:bg;
                    if(s->color_code!=color) return fail("SCENARIO_PIXEL","source score glyph");
                }
            }
        }
        for(unsigned row=0;row<(attained?1:4);++row) {
            const unsigned top=62+21*row;
            if(line<top || line>=top+11) continue;
            for(unsigned col=0;col<(attained?1:4);++col) {
                const unsigned x=TWX_GAME2048_TILE_H[col];
                if(h<x || h>=x+(col==0?6:8)) continue;
                const unsigned tile=attained?11:1+(row+col)%2;
                const uint8_t bits=attained?SC_TILE_2048[top+10-line]:TWX_GAME2048_TILE_ROWS[tile][top+10-line];
                const int pf=(h>=112&&h<120)||(h>=128&&h<136)||(h>=144&&h<152)||(h>=160&&h<168)||(h>=176&&h<184);
                const uint8_t color=(bits&(128>>(h-x)))?(uint8_t)((tile*16+8)>>1):(pf?(attained?0:127):bg);
                if(s->color_code!=color) return fail("SCENARIO_PIXEL","source tile/FX backdrop");
            }
        }
    }
    return 0;
}
static int scenario_advance(twx_machine *m, int attained, uint64_t *now, uint64_t end)
{
    const uint64_t edges[] = { SC_FIRE_START, SC_FIRE_END,
        scenario_poll(1, 1)-SC_PERIOD/2, scenario_poll(1, 1)+SC_PERIOD/2,
        scenario_poll(1, 14)-SC_PERIOD/2, scenario_poll(1, 14)+SC_PERIOD/2 };
    while (*now < end) {
        uint64_t next = end;
        for (unsigned i=0; i<sizeof(edges)/sizeof(edges[0]); ++i)
            if (edges[i] > *now && edges[i] < next) next=edges[i];
        if (next-*now>CHUNK) next=*now+CHUNK;
        twx_input in=scenario_input(attained,*now);
        twx_output_buffers out={samples,CHUNK,CHANNELS};
        twx_advance_result r;
        if (twx_machine_advance(m,&in,next-*now,&out,&r)!=TWX_OK ||
            r.stop_reason!=TWX_STOP_BUDGET_EXHAUSTED || r.consumed_color_clocks!=next-*now ||
            r.guest_color_clock_after!=next || r.samples_written!=next-*now)
            return fail("SCENARIO_EXECUTION", "fixed bounded source path");
        if(scenario_samples(attained,*now,(size_t)(next-*now))) return 1;
        *now=next;
    }
    return 0;
}
static int scenario(twx_machine *m, int attained)
{
    uint64_t now=0;
    twx_game2048_source_state expected={0};
    twx_audio_model_reset(&scenario_model);
    scenario_model_clock=0u;
    twx_game2048_init_board(expected.cells);
    expected.cells[5]=10; expected.cells[6]=10;
    expected.random_number=1; expected.game_state=TWX_GAME2048_WAITING_JOY_RELEASE;
    for (unsigned g=0;g<(attained?16:129);++g) {
        uint8_t ram[128];
        if (scenario_advance(m,attained,&now,scenario_poll(attained,g)+SC_CHECK_DELAY)) return 1;
        if(twx_machine_read_riot_ram(m,0,ram,sizeof(ram))!=TWX_OK)
            return fail("HARNESS_FAILURE","scenario RAM copy");
        if(attained) {
            twx_game2048_direction direction;
            (void)twx_game2048_start_frame(&expected);
            const uint8_t joy=g==1?0xb0:g==14?0xd0:0xf0;
            if(twx_game2048_poll_joystick(&expected,joy,&direction))
                (void)twx_game2048_apply_direction(&expected,direction);
            if(checkpoint(m,&expected,g)) return 1;
            if(g==1 && ram[5]!=0x8b) return fail("SCENARIO_STATE","merged exponent11 flag");
            if(selected("scenario-branch") && g==1 && ram[5]!=11)
                return fail("SCENARIO_STATE","wrong branch control");
            if(g==12 && (ram[5]!=11 || ram[0x4c]!=11 || ram[0x4d]!=2 ||
                ram[0x40]!=0 || ram[0x41]!=0x20 || ram[0x42]!=0x48))
                return fail("SCENARIO_SCORE","002048 and party start");
            if(g==14 && ram[0x28]!=5) return fail("SCENARIO_STATE","continued legal Down");
        } else {
            for(unsigned i=0;i<29;++i) {
                unsigned row=(i-5)/5,col=(i-5)%5;
                const uint8_t value=(i<5 || i>23 || col==4)?127:(uint8_t)(1+(row+col)%2);
                if(ram[i]!=value) return fail("SCENARIO_STATE","injected alternating board/sentinels");
            }
            if(ram[0x28]!=(g<127?6:7) || ram[0x4a]!=(g<127?g+1:128))
                return fail("SCENARIO_STATE","source GameOverFX counter deadline");
            const uint8_t score[]={0,1,0x23};
            if(memcmp(ram+0x40,score,3)||memcmp(ram+0x43,score,3))
                return fail("SCENARIO_SCORE","000123 high-score copy");
            if(selected("scenario-score") && ram[0x41]!=0)
                return fail("SCENARIO_SCORE","wrong score control");
        }
        if(ram[0x4e]!=1) return fail("SCENARIO_STATE","one-shot guard");
    }
    return 0;
}

/* case0 is the natural Fire/Right/Up replay; cases1/2 are explicitly injected.
 * Every mask and split uses the same already-derived input edges. */
static twx_input replay_input(unsigned which,uint64_t clock)
{
    if(which) return scenario_input(which==1,clock);
    twx_input in={0};
    in.joystick_fire=clock>=TWX_GAME2048_FIRE_PRESS_START_CC && clock<TWX_GAME2048_FIRE_RELEASE_CC;
    in.joystick_right=clock>=TWX_GAME2048_RIGHT_PRESS_START_CC && clock<TWX_GAME2048_RIGHT_RELEASE_CC;
    in.joystick_up=clock>=TWX_GAME2048_UP_PRESS_START_CC && clock<TWX_GAME2048_UP_RELEASE_CC;
    return in;
}
static size_t replay_edges(unsigned which,uint64_t *edges)
{
    edges[0]=SC_FIRE_START; edges[1]=SC_FIRE_END;
    if(which==1) {
        edges[2]=scenario_poll(1,1)-SC_PERIOD/2; edges[3]=scenario_poll(1,1)+SC_PERIOD/2;
        edges[4]=scenario_poll(1,14)-SC_PERIOD/2; edges[5]=scenario_poll(1,14)+SC_PERIOD/2;
    } else {
        edges[2]=TWX_GAME2048_RIGHT_PRESS_START_CC; edges[3]=TWX_GAME2048_RIGHT_RELEASE_CC;
        edges[4]=TWX_GAME2048_UP_PRESS_START_CC; edges[5]=TWX_GAME2048_UP_RELEASE_CC;
    }
    return which==2?2:6;
}
static int same_ram(twx_machine *a,twx_machine *b)
{
    uint8_t x[128],y[128];
    if(twx_machine_read_riot_ram(a,0,x,128)!=TWX_OK ||
       twx_machine_read_riot_ram(b,0,y,128)!=TWX_OK) return 0;
    return memcmp(x,y,128)==0;
}
static int checked_call(twx_machine *m,const twx_input *in,uint64_t now,size_t count,
                        unsigned mask,twx_av_sample *buffer,twx_advance_result *r)
{
    twx_output_buffers out={mask?buffer:NULL,mask?count:0,mask};
    if(selected("lifecycle-missing-output") && mask==CHANNELS) out.requested_channels=0;
    memset(buffer,0xa5,(count+1)*sizeof(*buffer));
    if(twx_machine_advance(m,in,count,&out,r)!=TWX_OK ||
       r->stop_reason!=TWX_STOP_BUDGET_EXHAUSTED || r->consumed_color_clocks!=count ||
       r->requested_color_clocks!=count || r->guest_color_clock_after!=now+count)
        return fail("LIFECYCLE_TIME","bounded consumed clock/stop reason");
    if(r->samples_written!=(mask?count:0) || r->valid_channels!=mask)
        return fail("LIFECYCLE_OUTPUT","capture prefix extent/mask");
    const unsigned char *tail=(const unsigned char *)(buffer+(mask?count:0));
    for(size_t i=0;i<(mask?sizeof(*buffer):(count+1)*sizeof(*buffer));++i)
        if(tail[i]!=0xa5) return fail("LIFECYCLE_OUTPUT","unwritten tail changed");
    return 0;
}
static int capture_replay(const char *path,unsigned which)
{
    twx_machine *reference=load(path),*variants[4]={0},*noise=load(path),*noise_reference=load(path);
    static twx_av_sample reference_samples[CHUNK+1],part[4094],noise_samples[4094];
    uint64_t now=0,edges[6],boundaries[4]={0},reference_boundaries=0;
    const unsigned frames=which==0?27:which==1?16:129;
    const size_t edge_count=replay_edges(which,edges);
    int bad=reference==NULL || noise==NULL || noise_reference==NULL;
    for(unsigned k=0;k<4;++k) { variants[k]=load(path); if(!variants[k]) bad=1; }
    if(bad) { fail("HARNESS_FAILURE","capture/isolation setup"); goto cleanup; }
    for(unsigned frame=0;frame<frames && !bad;++frame) {
        const uint64_t checkpoint_clock=(which?scenario_poll(which==1,frame):
            TWX_GAME2048_G00_SWCHA_START_CC+frame*SC_PERIOD)+SC_CHECK_DELAY;
        while(now<checkpoint_clock && !bad) {
            uint64_t next=checkpoint_clock;
            for(size_t e=0;e<edge_count;++e) if(edges[e]>now && edges[e]<next) next=edges[e];
            if(next-now>CHUNK) next=now+CHUNK;
            twx_input in=replay_input(which,now);
            twx_advance_result r;
            if(checked_call(reference,&in,now,(size_t)(next-now),CHANNELS,reference_samples,&r)) {bad=1;break;}
            reference_boundaries+=r.observed_frame_boundaries;
            for(unsigned k=0;k<4 && !bad;++k) {
                uint64_t pos=now;
                while(pos<next && !bad) {
                    uint64_t end=pos+4093;
                    if(end>next) end=next;
                    /* Adjacent h0/reference edges and score/tile pixel changes
                     * are sampled once per frame; input edges in every case. */
                    const uint64_t visible=which?scenario_visible(which==1):UINT64_C(16416);
                    const uint64_t cuts[]={114,228,SC_NOISE_FIRST_CC,SC_PARTY_FIRST_CC,
                        visible+frame*SC_PERIOD,visible+frame*SC_PERIOD+45*228+121,
                        visible+frame*SC_PERIOD+62*228+117};
                    for(size_t c=0;c<sizeof(cuts)/sizeof(cuts[0]);++c)
                        for(int delta=-1;delta<=1;++delta) {
                            const uint64_t cut=cuts[c]+delta;
                            if(cut>pos && cut<end) end=cut;
                        }
                    for(size_t e=0;e<edge_count;++e)
                        for(int delta=-1;delta<=1;++delta) {
                            const uint64_t cut=edges[e]+delta;
                            if(cut>pos && cut<end) end=cut;
                        }
                    const size_t count=(size_t)(end-pos);
                    twx_input part_input=in;
                    if(selected("stuck-input") && k==0 && pos>=6400) part_input.joystick_left=true;
                    if(checked_call(variants[k],&part_input,pos,count,k,part,&r)) {bad=1;break;}
                    boundaries[k]+=r.observed_frame_boundaries;
                    for(size_t i=0;i<count && k;++i) {
                        const twx_av_sample expected=reference_samples[pos-now+i];
                        if((k&TWX_CAPTURE_VIDEO) && (part[i].color_code!=expected.color_code || part[i].video_flags!=expected.video_flags)) bad=1;
                        if((k&TWX_CAPTURE_AUDIO) && (part[i].audio_channel_0!=expected.audio_channel_0 || part[i].audio_channel_1!=expected.audio_channel_1)) bad=1;
                        if(!(k&TWX_CAPTURE_VIDEO) && (part[i].color_code || part[i].video_flags)) bad=1;
                        if(!(k&TWX_CAPTURE_AUDIO) && (part[i].audio_channel_0 || part[i].audio_channel_1)) bad=1;
                    }
                    /* A different logical-input stream is deliberately interleaved
                     * while independent stateful peers are midway through calls. */
                    if(k==0) {
                        twx_input neutral={0}; twx_advance_result nr;
                        neutral.joystick_fire=pos>=SC_FIRE_START && pos<SC_FIRE_END;
                        twx_input isolated=neutral;
                        if(selected("isolation") && pos>=6400) isolated.joystick_left=true;
                        if(checked_call(noise,&isolated,pos,count,CHANNELS,noise_samples,&nr) ||
                           checked_call(noise_reference,&neutral,pos,count,CHANNELS,part,&nr) ||
                           memcmp(noise_samples,part,count*sizeof(*part))) bad=1;
                    }
                    pos=end;
                }
            }
            now=next;
        }
        for(unsigned k=0;k<4 && !bad;++k)
            if(!same_ram(reference,variants[k]) || boundaries[k]!=reference_boundaries) bad=1;
        if(!same_ram(noise,noise_reference)) bad=1;
    }
    /* Request all channels after the mask-specific history to expose latent drift. */
    if(!bad) {
        twx_input in=replay_input(which,now); twx_advance_result r;
        if(checked_call(reference,&in,now,4093,CHANNELS,reference_samples,&r)) bad=1;
        for(unsigned k=0;k<4 && !bad;++k) {
            if(checked_call(variants[k],&in,now,4093,CHANNELS,part,&r) ||
               memcmp(reference_samples,part,4093*sizeof(*part)) || !same_ram(reference,variants[k])) bad=1;
        }
    }
    if(bad) fail(selected("isolation")?"LIFECYCLE_ISOLATION":"LIFECYCLE_EQUIVALENCE",
                 "fixed inputs, capture masks, split edges, RAM, boundaries and common suffix");
cleanup:
    twx_machine_destroy(reference);twx_machine_destroy(noise);twx_machine_destroy(noise_reference);
    for(unsigned k=0;k<4;++k) twx_machine_destroy(variants[k]);
    return bad;
}

static int fixed_input(twx_machine *m,uint64_t *now,uint64_t end,twx_input in)
{
    while(*now<end) {
        const size_t n=(size_t)(end-*now>CHUNK?CHUNK:end-*now);
        twx_advance_result r;
        if(checked_call(m,&in,*now,n,CHANNELS,samples,&r)) return 1;
        *now+=n;
    }
    return 0;
}
static int guest_lifecycle(const char *path)
{
    twx_machine *m=load(path); uint64_t now=0; int bad=m==NULL;
    uint8_t ram[128]; const uint8_t score[]={0,1,0x23},zero[3]={0};
    if(bad) return fail("HARNESS_FAILURE","guest lifecycle load");
    bad=scenario_advance(m,0,&now,scenario_poll(0,128)+SC_CHECK_DELAY);
    const uint64_t origin=SC_NO_MOVES_VISIBLE;
    for(unsigned operation=0;operation<3 && !bad;++operation) {
        const unsigned frame=operation==0?130:operation==1?134:138;
        const uint64_t press=origin+frame*SC_PERIOD-12000;
        const uint64_t release=origin+frame*SC_PERIOD+20000;
        twx_input in={0};
        bad=fixed_input(m,&now,press,in);
        if(operation==0) in.joystick_fire=true;
        else if(operation==1) in.console_select=true;
        else in.console_reset=true;
        if(!bad) bad=fixed_input(m,&now,release,in);
        if(twx_machine_read_riot_ram(m,0,ram,128)!=TWX_OK) bad=1;
        if(!bad && operation==0) {
            const uint8_t *record=selected("score-preservation")?zero:score;
            if(memcmp(ram+0x40,zero,3)||memcmp(ram+0x43,record,3)) {
                fail("LIFECYCLE_SCORE","guest Fire clears P0 and preserves nonzero000123 P1");bad=1;
            }
        }
        if(!bad && operation>0 && (ram[0x24]!=1 || memcmp(ram+0x40,zero,3) || memcmp(ram+0x43,zero,3))) {
            fail("LIFECYCLE_SWITCH","Select toggles once; two-player Reset retains mode and clears scores");bad=1;
        }
        /* A held Select spans repeated source polls; no helper may reseed. */
        if(!bad && (ram[0x4e]!=1 || ram[0x28]==6 || ram[0x28]==7 ||
            (operation==0 && ram[0x24]!=0))) {
            fail("LIFECYCLE_SWITCH","restart bypass must preserve mode and avoid injected board");bad=1;
        }
        memset(&in,0,sizeof(in));
        if(!bad) bad=fixed_input(m,&now,release+SC_PERIOD,in);
        if(!bad && operation==1) {
            if(twx_machine_read_riot_ram(m,0x24,ram,1)!=TWX_OK || ram[0]!=1) {
                fail("LIFECYCLE_SWITCH","held/released Select must not toggle twice");bad=1;
            }
        }
    }
    twx_machine_destroy(m); return bad;
}
static int content_bytes(const char *path,uint8_t *bytes,size_t count)
{
    FILE *f=fopen(path,"rb"); if(!f) return 1;
    const int bad=fread(bytes,1,count,f)!=count || fgetc(f)!=EOF;
    return fclose(f)!=0 || bad;
}
static int common_prefix(twx_machine *a,twx_machine *b,uint64_t now,size_t n)
{
    static twx_av_sample other[CHUNK+1];
    twx_input in={0};twx_advance_result x,y;
    if(checked_call(a,&in,now,n,CHANNELS,samples,&x) ||
       checked_call(b,&in,now,n,CHANNELS,other,&y)) return 1;
    return memcmp(samples,other,n*sizeof(*samples)) ||
        x.observed_frame_boundaries!=y.observed_frame_boundaries || !same_ram(a,b);
}
static int native_lifecycle(const char *path,const char *diagnostic)
{
    twx_machine *a=load(path),*b=load(path),*legacy=NULL,*color=NULL;
    uint8_t bytes[4096]={0},ram[128]; uint64_t now=0; int bad=a==NULL || b==NULL;
    if(bad) goto cleanup;
    if(scenario_advance(a,0,&now,scenario_poll(0,128)+SC_CHECK_DELAY)) {bad=1;goto cleanup;}
    uint64_t peer=0;
    if(scenario_advance(b,0,&peer,now)) {bad=1;goto cleanup;}
    twx_input neutral={0};twx_av_sample output[2],saved[2];
    twx_advance_result result,saved_result;
    memset(output,0xa5,sizeof(output));memcpy(saved,output,sizeof(output));
    memset(&result,0xa5,sizeof(result));memcpy(&saved_result,&result,sizeof(result));
    twx_output_buffers out={output,2,CHANNELS};
    if(twx_machine_load_cartridge(a,(twx_cartridge_id)99,bytes,2048)!=TWX_UNSUPPORTED_CARTRIDGE ||
       twx_machine_load_cartridge(a,TWX_CART_UNBANKED_2K,bytes,2047)!=TWX_INVALID_IMAGE_SIZE ||
       twx_machine_advance(a,NULL,1,&out,&result)!=TWX_INVALID_ARGUMENT ||
       twx_machine_advance(a,&neutral,0,&out,&result)!=TWX_INVALID_ARGUMENT ||
       twx_machine_advance(a,&neutral,3,&out,&result)!=TWX_OUTPUT_TOO_SMALL) bad=1;
    out.requested_channels=4;
    if(twx_machine_advance(a,&neutral,1,&out,&result)!=TWX_INVALID_ARGUMENT ||
       memcmp(output,saved,sizeof(output)) || memcmp(&result,&saved_result,sizeof(result)) ||
       common_prefix(a,b,now,4093)) bad=1;
    if(bad) {fail("LIFECYCLE_REFUSAL","sentinels and future continuation");goto cleanup;}
    /* Native reset and same-image replacement must reproduce a fresh boot. */
    for(unsigned op=0;op<2 && !bad;++op) {
        if(content_bytes(path,bytes,2048)) {bad=1;break;}
        if(op==0 ? twx_machine_reset(a)!=TWX_OK :
            twx_machine_load_cartridge(a,TWX_CART_UNBANKED_2K,bytes,2048)!=TWX_OK) {bad=1;break;}
        memset(bytes,0x02,sizeof(bytes)); /* poison caller-owned cartridge immediately */
        if(twx_machine_read_riot_ram(a,0,ram,128)!=TWX_OK) bad=1;
        for(unsigned i=0;i<128;++i) if(ram[i]) bad=1;
        twx_machine_destroy(b); b=load(path);
        if(!b || common_prefix(a,b,0,6000)) {fail("LIFECYCLE_NATIVE_PREFIX","fresh reset/replacement prefix");bad=1;}
        now=6000;
        if(!bad && scenario_advance(a,0,&now,scenario_poll(0,0)+SC_CHECK_DELAY)) bad=1;
    }
    /* A 4KiB diagnostic is content, not a request to change this Color machine.
     * Compare all output/boundaries with a fresh Color instance on that image. */
    if(!bad && (content_bytes(diagnostic,bytes,4096) ||
       twx_machine_create(TWX_PROFILE_NTSC_COLOR,&color)!=TWX_OK ||
       twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC,&legacy)!=TWX_OK ||
       twx_machine_load_cartridge(a,TWX_CART_UNBANKED_4K,bytes,4096)!=TWX_OK ||
       twx_machine_load_cartridge(color,TWX_CART_UNBANKED_4K,bytes,4096)!=TWX_OK ||
       twx_machine_load_cartridge(legacy,TWX_CART_UNBANKED_4K,bytes,4096)!=TWX_OK)) bad=1;
    memset(bytes,0x02,sizeof(bytes));
    if(!bad && common_prefix(a,color,0,CHUNK)) {fail("LIFECYCLE_NATIVE_CROSS","Color4K comparison");bad=1;}
    /* The separate Diagnostic instance still executes its legacy profile. */
    if(!bad) {
        twx_advance_result r;
        if(checked_call(legacy,&neutral,0,CHUNK,CHANNELS,samples,&r) ||
           r.observed_frame_boundaries!=0 || samples[68].color_code!=31 ||
           twx_machine_read_riot_ram(legacy,0,ram,1)!=TWX_OK || ram[0]!=0xa5) {
            fail("LIFECYCLE_NATIVE_LEGACY","Diagnostic boot marker/raw color with no VSYNC boundary");bad=1;
        }
    }
    /* Generated duplicate probe, not another admitted title: SHA256
     * 6be5beb30518e3bed3060bc6f7ec4d78aac59105deae84d0947e59622d6bc5cf.
     * Bytes are exactly no-moves[0..2047] twice; underlying MIT/helper rights
     * remain tests/fixtures/game2048/scenarios/NOTICE.md.
     * The boot diagnostic uses only common capabilities. Map the exact admitted
     * no-moves bytes into both halves of4K (vectors/code retain their addresses)
     * to distinguish retained Color mode8 from Diagnostic at the same board. */
    if(!bad && content_bytes(path,bytes,2048)) bad=1;
    if(!bad) {
        memcpy(bytes+2048,bytes,2048);
        if(twx_machine_load_cartridge(a,TWX_CART_UNBANKED_4K,bytes,4096)!=TWX_OK ||
           twx_machine_load_cartridge(legacy,TWX_CART_UNBANKED_4K,bytes,4096)!=TWX_OK) bad=1;
        memset(bytes,0x02,sizeof(bytes));now=0;
        if(!bad && scenario_advance(a,0,&now,scenario_poll(0,1)+SC_CHECK_DELAY)) bad=1;
        uint64_t legacy_now=0;twx_input in={0};
        if(!bad && fixed_input(legacy,&legacy_now,SC_FIRE_START,in)) bad=1;
        in.joystick_fire=true;
        if(!bad && fixed_input(legacy,&legacy_now,SC_FIRE_END,in)) bad=1;
        memset(&in,0,sizeof(in));
        const size_t budget=(size_t)(SC_NOISE_FIRST_CC-SC_FIRE_END);
        twx_output_buffers unsupported={samples,CHUNK,CHANNELS};twx_advance_result r;
        memset(samples,0xa5,sizeof(samples));
        if(!bad && (twx_machine_advance(legacy,&in,budget,&unsupported,&r)!=TWX_OK ||
           r.stop_reason!=TWX_STOP_BUDGET_EXHAUSTED ||
           r.consumed_color_clocks!=budget || r.samples_written!=budget ||
           r.guest_color_clock_after!=SC_NOISE_FIRST_CC || r.valid_channels!=CHANNELS ||
           ((unsigned char *)(samples+budget))[0]!=0xa5)) {
            fail("LIFECYCLE_NATIVE_PROFILE","retained Color8 support and separate Diagnostic truthful prefix");bad=1;
        }
    }
    if(!bad && (content_bytes(path,bytes,2048) ||
       twx_machine_load_cartridge(a,TWX_CART_UNBANKED_2K,bytes,2048)!=TWX_OK)) bad=1;
    memset(bytes,0x02,sizeof(bytes));now=0;
    if(!bad && scenario_advance(a,0,&now,scenario_poll(0,1)+SC_CHECK_DELAY)) bad=1;
    if(bad) fail("LIFECYCLE_NATIVE","reset, copied replacement, retained Color profile and separate Diagnostic");
cleanup:
    twx_machine_destroy(a);twx_machine_destroy(b);twx_machine_destroy(color);twx_machine_destroy(legacy);
    return bad;
}
static int lifecycle(const char *natural_path,const char *attained,const char *no_moves,const char *diagnostic)
{
    if(selected("score-preservation")) return guest_lifecycle(no_moves);
    if(capture_replay(natural_path,0) || capture_replay(attained,1) || capture_replay(no_moves,2) ||
       guest_lifecycle(no_moves) || native_lifecycle(no_moves,diagnostic)) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    static const char *controls[] = { "wrong-board", "wrong-spawn", "wrong-score",
        "no-progress", "missing-output", "harness-failure", "timeout", "wrong-pixel", "wrong-audio", "tail-changed", "scenario-branch", "scenario-score", "scenario-audio", "score-preservation", "stuck-input", "isolation", "lifecycle-missing-output" };
    int known = 0;
    if (argc != 4 && argc != 7) return fail("HARNESS_FAILURE", "expected image --case/control selector and lifecycle inputs");
    if (strcmp(argv[2], "--control") == 0) {
        control = argv[3];
        for (size_t i = 0; i < sizeof(controls) / sizeof(controls[0]); ++i)
            if (strcmp(control, controls[i]) == 0) known = 1;
        if (!known) return fail("HARNESS_FAILURE", "unknown control selector");
    } else if (strcmp(argv[2], "--case") != 0 ||
        (strcmp(argv[3], "natural") != 0 && strcmp(argv[3],"attained") != 0 && strcmp(argv[3],"no-moves") != 0 && strcmp(argv[3],"lifecycle") != 0))
        return fail("HARNESS_FAILURE", "unknown natural case");
    if (selected("harness-failure")) {
        (void)fail("HARNESS_FAILURE", "deliberate harness-failure control"); return 2;
    }
    if (selected("timeout")) { for (;;) { volatile unsigned tick = 0; ++tick; } }
    if(strcmp(argv[3],"lifecycle")==0 || selected("score-preservation") || selected("stuck-input") || selected("isolation") || selected("lifecycle-missing-output")) {
        if(argc!=7) return fail("HARNESS_FAILURE","lifecycle needs all exact admitted images");
        const int result=lifecycle(argv[1],argv[4],argv[5],argv[6]);
        if(!result) puts("GAME2048_LIFECYCLE_PASS: natural and injected replay; masks/splits/isolation; nonzero guest high score; switches; native reset/replacement/refusal and copied ownership");
        return result;
    }
    twx_machine *m = load(argv[1]);
    if (m == NULL) return fail("CONTENT_INPUT_FAILURE", "exact 2048-byte image or machine setup failed");
    const int is_scenario=strcmp(argv[3],"attained")==0 || strcmp(argv[3],"no-moves")==0 || selected("scenario-branch") || selected("scenario-score") || selected("scenario-audio");
    const int result = is_scenario ? scenario(m,strcmp(argv[3],"attained")==0 || selected("scenario-branch")) : natural(m);
    twx_machine_destroy(m);
    if (result == 0) (void)puts(is_scenario ? "GAME2048_INJECTED_PASS: original source scenario logic" : "GAME2048_NATURAL_PASS: fixed Fire/Right/Up replay; complete board, sentinels, RNG, animation, state, P0/P1 BCD, source tile/digit pixels and exact mode1/4 raw audio");
    return result;
}
