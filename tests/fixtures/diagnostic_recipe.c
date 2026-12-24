#include "diagnostic_recipe_internal.h"
#include "diagnostic_expectations.h"

#include <stdio.h>
#include <string.h>

/* Source-backed guest manifest and map:
 *   F000: A9 A5       LDA #$A5
 *   F002: 85 80       STA $80       ; RIOT RAM byte 0
 *   F004: A9 3E       LDA #$3E
 *   F006: 85 09       STA $09       ; TIA COLUBK
 *   F008: 4C 08 F0    JMP $F008
 *   FFFC: 00 F0       reset vector $F000
 *
 * The source-backed timing oracle is the Atari Stella Programmer's Guide
 * (1979), pp. 3-5 and 48: 228 color clocks per line, with 68 blank clocks
 * and 160 picture clocks; the CPU cycle is three color clocks. Its TIA write
 * diagram keeps address/data valid through the falling edge of phi2. This
 * model samples the current TIA state at the start of each color clock and
 * commits the final CPU bus phase after that clock's sample. Thus the COLUBK
 * store completes at guest clock 51, and sample 68 is the first picture clock
 * and sees register value 0x3E. Color register bit 0 is unused, so raw
 * seven-bit color is (0x3E >> 1) == 0x1F.
 *
 * The reset/bus model additionally uses the MOS MCS6500 Programming Manual
 * reset sequence ordering (1976), pp. 124-126: two prefetch/discard reads,
 * three stack reads/decrements, then vector low and vector high. Reads
 * outside modeled cartridge/RAM remain 0xFF under the declared fallback
 * policy; no fixture expectation depends on those undriven values.
 *
 * The audio probes use the documented TIA generator model: the 456-master-tick
 * horizontal epoch with phase A at color clocks 0/72 and phase B at 32/144,
 * the compare-first modulo-32 AUDF divider, the split-phase AUDC/AUDF latch
 * with immediate AUDV, and the pulse register's top bit as the output level.
 * Sample-before-tick ordering means an event's post-tick level is first visible
 * in the next sample. The line-0 A at color clock 0 is skipped by the
 * increment-before-dispatch tick, so the first processed A is at clock 72; this
 * is a startup convention, not a recurrence difference. These are model
 * expectations, not measured hardware behavior. The two guest write schedules
 * and anchors are derived independently below from the instruction map and the
 * 3:1 clock ratio.
 *
 * The audio layouts start after the seven reset cycles at t=21. Base writes
 * marker/color, then AUDC0/AUDF0/AUDV0 at t=66/81/96 and AUDF1 at t=111; one
 * NOP makes the AUDC1/AUDV1 writes land at t=132/147. All four channel
 * first-high values converge under the documented schedule: the A at clock 72
 * latches AUDC0=4 with AUDF still 0 and shifts the pulse register at B 144,
 * then AUDF 31 latches at the next A (clock 228) for every channel, so the
 * documented recurrence places the first high sample at CC 11088. The variant
 * inserts three NOPs before channel 0 setup: AUDC0/AUDF0/AUDV0 land at
 * t=84/99/114. Channel 1's AUDF1 lands at 129; sixteen NOPs put its
 * AUDC1/AUDV1 at 240/255. Those offsets do not change the 11088 anchor because
 * the pre-latch state is the same zero start. After both initial channels are
 * configured, each guest reads SWCHA at $0280 and INPT4 at $000C into separate
 * RAM result slots. These fourteen cycles precede the derived padding, which
 * compensates so the later mute/restore stores land on the documented schedule
 * without shifting the first tone observations.
 * Both guests turn channel 0 volume off with a store completing at t=18504 and
 * restore it at t=19503, both inside the second high half-period [18384, 22032)
 * of the AUDF=31 schedule. Under sample-before-tick a store bus write is first
 * visible in the sample with the same index, so the first affected samples are
 * 18504 and 19503. This source-derived schedule implements the documented
 * model; these are deterministic model expectations, not hardware measurements.
 *
 * Source is original project-authored material. The local-use basis is
 * authorship for this project; redistribution rights are reserved.
 */
static const uint8_t boot_program[] = {
    0xa9u, 0xa5u, 0x85u, 0x80u, 0xa9u, 0x3eu,
    0x85u, 0x09u, 0x4cu, 0x08u, 0xf0u
};
static const uint8_t boot_reset_vector[] = {0x00u, 0xf0u};
static const uint8_t boot_variant_program[] = {
    0xa9u, 0x5au, 0x85u, 0x81u, 0xa9u, 0x6eu,
    0x85u, 0x09u, 0x4cu, 0x48u, 0xf0u
};
static const uint8_t boot_variant_reset_vector[] = {0x40u, 0xf0u};
static const uint8_t input_program[] = {
    0xa9u, 0x00u, 0x85u, 0x01u, /* disable VBLANK input latches */
    0xadu, 0x80u, 0x02u,       /* LDA $0280: read SWCHA */
    0x85u, 0x84u,              /* preserve the full electrical byte */
    0x29u, 0xf0u,              /* AND #$F0: isolate P0 direction lines */
    0x85u, 0x80u,              /* store masked SWCHA in RIOT RAM */
    0x18u, 0x69u, 0x10u,       /* derive direction marker */
    0x85u, 0x81u,              /* store direction progress marker */
    0x8du, 0x09u, 0x00u,       /* expose direction marker through COLUBK */
    0xadu, 0x0cu, 0x00u,       /* LDA $000C: read P0 fire at INPT4 */
    0x29u, 0x80u,              /* AND #$80: retain sourced fire bit */
    0x85u, 0x82u,              /* store INPT4 bit 7 */
    0x18u, 0x69u, 0x10u,       /* derive fire marker */
    0x85u, 0x83u,              /* store fire progress marker */
    0x8du, 0x09u, 0x00u,       /* expose fire marker through COLUBK */
    0xadu, 0x0du, 0x00u,       /* LDA $000D: read P1 fire at INPT5 */
    0x29u, 0x80u,              /* AND #$80 */
    0x85u, 0x85u,              /* store INPT5 bit 7 as disconnected */
    0x4cu, 0x04u, 0xf1u        /* JMP $F104: poll again */
};
static const uint8_t input_reset_vector[] = {0x00u, 0xf1u};
static const uint8_t input_variant_program[] = {
    0xa9u, 0x00u, 0x85u, 0x01u,
    0xadu, 0x80u, 0x02u, 0x85u, 0x84u, 0x29u, 0xf0u, 0x85u, 0x80u,
    0x18u, 0x69u, 0x10u, 0x85u, 0x81u, 0x8du, 0x09u, 0x00u,
    0xadu, 0x0cu, 0x00u, 0x29u, 0x80u, 0x85u, 0x82u,
    0x18u, 0x69u, 0x10u, 0x85u, 0x83u, 0x8du, 0x09u, 0x00u,
    0xadu, 0x0du, 0x00u, 0x29u, 0x80u, 0x85u, 0x85u,
    0x4cu, 0x04u, 0xf2u
};
static const uint8_t input_variant_reset_vector[] = {0x00u, 0xf2u};
static const uint8_t console_program[] = {
    0xa9u, 0xa5u, 0x85u, 0x8au,             /* preserve sentinel at $8A */
    0xa9u, 0x00u, 0x8du, 0x83u, 0x02u,     /* DDRB inputs */
    0xadu, 0x82u, 0x02u, 0x29u, 0x03u,     /* read SWCHB, mask Reset/Select */
    0x85u, 0x80u, 0x18u,                    /* save bits; clear carry */
    0x69u, 0x10u, 0x69u, 0x10u,             /* marker = $20 + switch bits */
    0x85u, 0x81u, 0x8du, 0x09u, 0x00u,     /* RAM marker and COLUBK */
    0x4cu, 0x09u, 0xf3u                     /* poll at $F309 */
};
static const uint8_t console_reset_vector[] = {0x00u, 0xf3u};
static const uint8_t console_variant_program[] = {
    0xa9u, 0x5au, 0x85u, 0x8cu,             /* preserve sentinel at $8C */
    0xa9u, 0x00u, 0x8du, 0x83u, 0x02u,     /* DDRB inputs */
    0xadu, 0x82u, 0x02u, 0x29u, 0x03u,     /* read SWCHB, mask Reset/Select */
    0x85u, 0x82u, 0x18u,                    /* save bits; clear carry */
    0x69u, 0x20u, 0x69u, 0x20u,             /* marker = $40 + switch bits */
    0x85u, 0x83u, 0x8du, 0x09u, 0x00u,     /* RAM marker and COLUBK */
    0x4cu, 0x89u, 0xf3u                     /* poll at $F389 */
};
static const uint8_t console_variant_reset_vector[] = {0x80u, 0xf3u};

/* The alternate source-authored program starts at F040:
 *   F040: A9 5A       LDA #$5A
 *   F042: 85 81       STA $81       ; RIOT RAM byte 1
 *   F044: A9 6E       LDA #$6E
 *   F046: 85 09       STA $09       ; TIA COLUBK
 *   F048: 4C 48 F0    JMP $F048
 *   FFFC: 40 F0       reset vector $F040
 *
 * The timing derivation and address/data edge policy are the same as the
 * boot recipe above: at sample 68 the raw color is (0x6E >> 1) == 0x37.
 */
static const twx_fixture_layout boot_layout = {
    {boot_program, 0x000u, sizeof(boot_program)},
    {boot_reset_vector, 0xffcu, sizeof(boot_reset_vector)}
};
static const twx_fixture_layout boot_variant_layout = {
    {boot_variant_program, 0x040u, sizeof(boot_variant_program)},
    {boot_variant_reset_vector, 0xffcu,
     sizeof(boot_variant_reset_vector)}
};
static const twx_fixture_layout input_layout = {
    {input_program, 0x100u, sizeof(input_program)},
    {input_reset_vector, 0xffcu, sizeof(input_reset_vector)}
};
static const twx_fixture_layout input_variant_layout = {
    {input_variant_program, 0x200u, sizeof(input_variant_program)},
    {input_variant_reset_vector, 0xffcu,
     sizeof(input_variant_reset_vector)}
};
static const twx_fixture_layout console_layout = {
    {console_program, 0x300u, sizeof(console_program)},
    {console_reset_vector, 0xffcu, sizeof(console_reset_vector)}
};
static const twx_fixture_layout console_variant_layout = {
    {console_variant_program, 0x380u, sizeof(console_variant_program)},
    {console_variant_reset_vector, 0xffcu,
     sizeof(console_variant_reset_vector)}
};

static int emit_bytes(uint8_t *program,
                      size_t capacity,
                      size_t *length,
                      const uint8_t *bytes,
                      size_t count)
{
    if (program == NULL || length == NULL || bytes == NULL ||
        *length > capacity || count > capacity - *length) {
        return 0;
    }
    (void)memcpy(program + *length, bytes, count);
    *length += count;
    return 1;
}

static int emit_sta_ram_public_offset(uint8_t *program,
                                      size_t capacity,
                                      size_t *length,
                                      uint8_t public_offset)
{
    const uint8_t instruction[] = {
        0x85u, (uint8_t)(0x80u + public_offset)
    };

    /* RIOT RAM public offset 0x7F is CPU address 0xFF, not TIA address 0x7F. */
    if (public_offset > 0x7fu) {
        return 0;
    }
    return emit_bytes(program, capacity, length, instruction,
                      sizeof(instruction));
}

static int emit_timer_read_marker(uint8_t *program,
                                  size_t capacity,
                                  size_t *length,
                                  uint16_t register_address,
                                  uint8_t public_offset)
{
    const uint8_t read[] = {
        0xadu, (uint8_t)(register_address & 0x00ffu),
        (uint8_t)(register_address >> 8u)
    };

    return emit_bytes(program, capacity, length, read, sizeof(read)) &&
           emit_sta_ram_public_offset(program, capacity, length,
                                      public_offset);
}

static int emit_timer_probe(uint8_t *program,
                            size_t capacity,
                            size_t *length,
                            uint16_t timer_address,
                            uint8_t count,
                            unsigned int prescale,
                            uint8_t public_offset)
{
    const uint8_t load[] = {
        0xa9u, count,
        0x8du, (uint8_t)(timer_address & 0x00ffu),
        (uint8_t)(timer_address >> 8u)
    };
    const uint8_t nop = 0xeau;
    const unsigned int interval_clocks =
        (unsigned int)count * prescale;
    unsigned int nop_count;

    /* The RAM scratch store takes three cycles and LDA abs takes four. Padding
     * the intervening interval by N*P-6 clocks puts the timer read bus phase
     * on the R6532's N*P+1 underflow edge, counted from the write phase. */
    if (interval_clocks < 6u || (interval_clocks & 1u) != 0u ||
        !emit_bytes(program, capacity, length, load, sizeof(load)) ||
        !emit_sta_ram_public_offset(program, capacity, length, 0x70u)) {
        return 0;
    }
    nop_count = (interval_clocks - 6u) / 2u;
    while (nop_count > 0u) {
        if (!emit_bytes(program, capacity, length, &nop, 1u)) {
            return 0;
        }
        nop_count--;
    }
    return emit_timer_read_marker(program, capacity, length, 0x0284u,
                                  public_offset) &&
           emit_timer_read_marker(program, capacity, length, 0x0285u,
                                  (uint8_t)(public_offset + 1u)) &&
           emit_timer_read_marker(program, capacity, length, 0x0285u,
                                  (uint8_t)(public_offset + 2u)) &&
           emit_timer_read_marker(program, capacity, length, 0x0284u,
                                  (uint8_t)(public_offset + 3u)) &&
           emit_timer_read_marker(program, capacity, length, 0x0285u,
                                  (uint8_t)(public_offset + 4u));
}

static int emit_timer_write_clear_probe(uint8_t *program,
                                        size_t capacity,
                                        size_t *length)
{
    const uint8_t start_zero_timer[] = {
        0xa9u, 0x00u, 0x8du, 0x94u, 0x02u, /* TIM1T underflows next tick */
        0xadu, 0x85u, 0x02u               /* observe D7 set */
    };
    const uint8_t reload_timer[] = {
        0xa9u, 0x01u, 0x8du, 0x97u, 0x02u, /* T1024T clears D7 */
        0xadu, 0x85u, 0x02u                /* observe D7 before new underflow */
    };

    return emit_bytes(program, capacity, length, start_zero_timer,
                      sizeof(start_zero_timer)) &&
           emit_sta_ram_public_offset(
               program, capacity, length,
               TWX_DIAG_TIMER_WRITE_FLAG_OFFSET) &&
           emit_bytes(program, capacity, length, reload_timer,
                      sizeof(reload_timer)) &&
           emit_sta_ram_public_offset(
               program, capacity, length,
               TWX_DIAG_TIMER_WRITE_CLEAR_OFFSET);
}

static int make_timer_program(uint8_t *program,
                              size_t capacity,
                              size_t *length,
                              uint16_t program_address,
                              int high_divisors,
                              uint8_t reset_vector[2],
                              twx_fixture_layout *layout)
{
    const uint8_t boot_marker[] = {
        0xa9u, (uint8_t)(high_divisors ? 0x5au : 0xa5u)
    };
    uint16_t loop_address;

    *length = 0u;
    if (high_divisors) {
        if (!emit_timer_probe(program, capacity, length,
                              0x0296u, 1u, 64u, 0x0au) ||
            !emit_timer_probe(program, capacity, length,
                              0x0297u, 1u, 1024u, 0x0fu) ||
            !emit_timer_write_clear_probe(program, capacity, length)) {
            return 0;
        }
    } else if (!emit_timer_probe(program, capacity, length,
                                 0x0294u, 8u, 1u, 0x00u) ||
               !emit_timer_probe(program, capacity, length,
                                 0x0295u, 2u, 8u, 0x05u)) {
        return 0;
    }
    if (!emit_bytes(program, capacity, length, boot_marker,
                    sizeof(boot_marker)) ||
        !emit_sta_ram_public_offset(program, capacity, length, 0x7fu)) {
        return 0;
    }
    loop_address = (uint16_t)(program_address + *length);
    {
        uint8_t loop_bytes[] = {
            0x4cu, (uint8_t)(loop_address & 0x00ffu),
            (uint8_t)(loop_address >> 8u)
        };
        if (!emit_bytes(program, capacity, length, loop_bytes,
                        sizeof(loop_bytes))) {
            return 0;
        }
    }

    reset_vector[0] = (uint8_t)(program_address & 0x00ffu);
    reset_vector[1] = (uint8_t)(program_address >> 8u);
    layout->program.bytes = program;
    layout->program.offset = program_address - 0xf000u;
    layout->program.length = *length;
    layout->reset_vector.bytes = reset_vector;
    layout->reset_vector.offset = 0xffcu;
    layout->reset_vector.length = 2u;
    return 1;
}

static int make_timed_wsync_program(uint8_t *program,
                                    size_t capacity,
                                    size_t *length,
                                    uint16_t program_address,
                                    int shifted_variant,
                                    uint8_t reset_vector[2],
                                    twx_fixture_layout *layout)
{
    const uint8_t setup[] = {
        0xa9u, 0x3eu, 0x85u, 0x09u, /* COLUBK = $3E at CPU cycle 12 */
        0xa9u, 0xffu,
        0x8du, 0x94u, 0x02u        /* TIM1T = $FF at CPU cycle 18 */
    };
    const uint8_t first_wsync_absolute[] = {0x8du, 0x02u, 0x00u};
    const uint8_t first_wsync_zero_page[] = {0x85u, 0x02u};
    const uint8_t first_timer_read[] = {0xadu, 0x84u, 0x02u};
    const uint8_t second_color_load[] = {0xa9u, 0x7au};
    const uint8_t second_color_zero_page[] = {0x85u, 0x09u};
    const uint8_t second_color_absolute[] = {0x8du, 0x09u, 0x00u};
    const uint8_t nop = 0xeau;
    const uint8_t second_wsync_rmw[] = {0x06u, 0x02u};
    const uint8_t second_timer_read[] = {0xadu, 0x84u, 0x02u};
    const uint8_t marker_load[] = {
        0xa9u, (uint8_t)(shifted_variant ? 0x5au : 0xa5u)
    };
    const uint8_t short_vsync_high[] = {0xa9u, 0x02u, 0x85u, 0x00u};
    const uint8_t short_vsync_low[] = {0xa9u, 0x00u, 0x85u, 0x00u};
    const uint8_t long_sync_start[] = {
        0xa9u, 0x02u, 0x85u, 0x01u, 0x85u, 0x00u
    };
    const uint8_t long_sync_end[] = {
        0xa9u, 0x00u, 0x85u, 0x00u,
        0xa9u, 0x00u, 0x85u, 0x01u
    };
    uint16_t loop_address;
    unsigned int nop_index;

    *length = 0u;
    if (!emit_bytes(program, capacity, length, setup, sizeof(setup)) ||
        !emit_bytes(program, capacity, length,
                    shifted_variant ? first_wsync_zero_page
                                    : first_wsync_absolute,
                    shifted_variant ? sizeof(first_wsync_zero_page)
                                    : sizeof(first_wsync_absolute)) ||
        !emit_bytes(program, capacity, length, first_timer_read,
                    sizeof(first_timer_read)) ||
        !emit_sta_ram_public_offset(
            program, capacity, length,
            TWX_DIAG_WSYNC_FIRST_TIMER_OFFSET) ||
        !emit_bytes(program, capacity, length, second_color_load,
                    sizeof(second_color_load)) ||
        !emit_bytes(program, capacity, length,
                    shifted_variant ? second_color_absolute
                                    : second_color_zero_page,
                    shifted_variant ? sizeof(second_color_absolute)
                                    : sizeof(second_color_zero_page))) {
        return 0;
    }

    /* Seventeen two-cycle NOPs put ASL $02's old-value write at H=$93
     * (base) or H=$96 (variant). Its following write completes in flight. */
    for (nop_index = 0u; nop_index < 17u; nop_index++) {
        if (!emit_bytes(program, capacity, length, &nop, sizeof(nop))) {
            return 0;
        }
    }
    if (!emit_bytes(program, capacity, length, second_wsync_rmw,
                    sizeof(second_wsync_rmw)) ||
        !emit_bytes(program, capacity, length, second_timer_read,
                    sizeof(second_timer_read)) ||
        !emit_sta_ram_public_offset(
            program, capacity, length,
            TWX_DIAG_WSYNC_SECOND_TIMER_OFFSET) ||
        !emit_bytes(program, capacity, length, marker_load,
                    sizeof(marker_load)) ||
        !emit_sta_ram_public_offset(
            program, capacity, length, TWX_DIAG_WSYNC_BOOT_MARKER_OFFSET) ||
        !emit_bytes(program, capacity, length, short_vsync_high,
                    sizeof(short_vsync_high)) ||
        !emit_bytes(program, capacity, length, short_vsync_low,
                    sizeof(short_vsync_low)) ||
        !emit_bytes(program, capacity, length, long_sync_start,
                    sizeof(long_sync_start))) {
        return 0;
    }

    /* The first VSYNC pulse spans H=48..62 and cannot complete a line. The
     * second starts at sample 543, stays high through complete lines, then
     * falls at sample 1464; VBLANK brackets it independently. */
    for (nop_index = 0u; nop_index < 151u; nop_index++) {
        if (!emit_bytes(program, capacity, length, &nop, sizeof(nop))) {
            return 0;
        }
    }
    if (!emit_bytes(program, capacity, length, long_sync_end,
                    sizeof(long_sync_end))) {
        return 0;
    }

    loop_address = (uint16_t)(program_address + *length);
    {
        const uint8_t loop_bytes[] = {
            0x4cu, (uint8_t)(loop_address & 0x00ffu),
            (uint8_t)(loop_address >> 8u)
        };
        if (!emit_bytes(program, capacity, length, loop_bytes,
                        sizeof(loop_bytes))) {
            return 0;
        }
    }

    reset_vector[0] = (uint8_t)(program_address & 0x00ffu);
    reset_vector[1] = (uint8_t)(program_address >> 8u);
    layout->program.bytes = program;
    layout->program.offset = program_address - 0xf000u;
    layout->program.length = *length;
    layout->reset_vector.bytes = reset_vector;
    layout->reset_vector.offset = 0xffcu;
    layout->reset_vector.length = 2u;
    return 1;
}

static int make_audio_program(uint8_t *program,
                              size_t capacity,
                              size_t *length,
                              uint16_t program_address,
                              int variant,
                              uint8_t reset_vector[2],
                              twx_fixture_layout *layout)
{
    const uint8_t marker[] = {
        0xa9u, (uint8_t)(variant ? 0x5au : 0xa5u)
    };
    const uint8_t color[] = {
        0xa9u, (uint8_t)(variant ? 0x6eu : 0x3eu)
    };
    const uint8_t channel_zero[] = {
        0xa9u, 0x04u, 0x85u, 0x15u, /* AUDC0 = 4 */
        0xa9u, 0x1fu, 0x85u, 0x17u, /* AUDF0 = 31 */
        0xa9u, 0x0fu                 /* AUDV0 = 15 */
    };
    const uint8_t channel_one_frequency[] = {
        0xa9u, 0x1fu, 0x85u, 0x18u  /* AUDF1 = 31 */
    };
    const uint8_t channel_one_control_and_volume[] = {
        0xa9u, 0x04u, 0x85u, 0x16u, /* AUDC1 = 4 */
        0xa9u, 0x0fu                 /* AUDV1 = 15 */
    };
    const uint8_t mute_channel_zero[] = {
        0xa9u, 0x00u, 0x85u, 0x19u  /* mute AUDV0 */
    };
    const uint8_t restore_channel_zero[] = {
        0xa9u, 0x0fu, 0x85u, 0x19u  /* restore AUDV0 */
    };
    const uint8_t nop = 0xeau;
    const uint8_t loop_opcode = 0x4cu;
    const uint8_t input_observation[] = {
        0xadu, 0x80u, 0x02u, 0x85u,
        (uint8_t)(0x80u +
                 (variant ? TWX_DIAG_AUDIO_VARIANT_INPUT_OFFSET
                          : TWX_DIAG_AUDIO_INPUT_OFFSET)),
        0xadu, 0x0cu, 0x00u, 0x85u,
        (uint8_t)(0x80u +
                 (variant ? TWX_DIAG_AUDIO_VARIANT_FIRE_OFFSET
                          : TWX_DIAG_AUDIO_FIRE_OFFSET))
    };
    const size_t setup_clock = variant ? 297u : 189u;
    size_t nop_index;
    size_t nop_count;
    uint16_t loop_address;

    *length = 0u;
    if (!emit_bytes(program, capacity, length, marker, sizeof(marker)) ||
        !emit_sta_ram_public_offset(
            program, capacity, length,
            variant ? TWX_DIAG_AUDIO_VARIANT_MARKER_OFFSET
                    : TWX_DIAG_AUDIO_MARKER_OFFSET) ||
        !emit_bytes(program, capacity, length, color, sizeof(color)) ||
        !emit_bytes(program, capacity, length,
                    (const uint8_t[]){0x85u, 0x09u}, 2u)) {
        return 0;
    }
    for (nop_index = 0u; nop_index < (variant ? 3u : 0u); nop_index++) {
        if (!emit_bytes(program, capacity, length, &nop, sizeof(nop))) {
            return 0;
        }
    }
    if (!emit_bytes(program, capacity, length, channel_zero,
                    sizeof(channel_zero)) ||
        !emit_bytes(program, capacity, length,
                    (const uint8_t[]){0x85u, 0x19u}, 2u) ||
        !emit_bytes(program, capacity, length, channel_one_frequency,
                    sizeof(channel_one_frequency))) {
        return 0;
    }
    for (nop_index = 0u; nop_index < (variant ? 16u : 1u); nop_index++) {
        if (!emit_bytes(program, capacity, length, &nop, sizeof(nop))) {
            return 0;
        }
    }
    if (!emit_bytes(program, capacity, length,
                    channel_one_control_and_volume,
                    sizeof(channel_one_control_and_volume)) ||
        !emit_bytes(program, capacity, length,
                    (const uint8_t[]){0x85u, 0x1au}, 2u)) {
        return 0;
    }

    /* Read the active-low SWCHA and INPT4 pins into distinct public RAM slots.
     * This adds fourteen CPU cycles after initial tone setup, before padding. */
    if (!emit_bytes(program, capacity, length, input_observation,
                    sizeof(input_observation))) {
        return 0;
    }

    /* NOP padding is derived from the source schedule above. After those
     * fourteen cycles, the mute store completes at t=18504 and the restore
     * store at t=19503. Both sit inside the second high half-period
     * [18384, 22032) of the documented AUDC0=4/AUDF0=31 schedule. */
    if (18504u < setup_clock + 15u ||
        (18504u - setup_clock - 15u) % 6u != 0u) {
        return 0;
    }
    nop_count = (18504u - setup_clock - 15u) / 6u;
    for (nop_index = 0u; nop_index < nop_count; nop_index++) {
        if (!emit_bytes(program, capacity, length, &nop, sizeof(nop))) {
            return 0;
        }
    }
    if (!emit_bytes(program, capacity, length, mute_channel_zero,
                    sizeof(mute_channel_zero))) {
        return 0;
    }
    /* The restore store must complete at 19503: one store plus the 15-clock
     * LDA/STA pair after an exact 164-NOP gap gives
     * 18504 + 164*6 + 15 = 19503. */
    if ((19503u - 18504u - 15u) % 6u != 0u) {
        return 0;
    }
    for (nop_index = 0u; nop_index < 164u; nop_index++) {
        if (!emit_bytes(program, capacity, length, &nop, sizeof(nop))) {
            return 0;
        }
    }
    if (!emit_bytes(program, capacity, length, restore_channel_zero,
                    sizeof(restore_channel_zero))) {
        return 0;
    }

    loop_address = (uint16_t)(program_address + *length);
    if (!emit_bytes(program, capacity, length, &loop_opcode,
                    sizeof(loop_opcode)) ||
        !emit_bytes(program, capacity, length,
                    (const uint8_t[]){
                        (uint8_t)(loop_address & 0x00ffu),
                        (uint8_t)(loop_address >> 8u)
                    }, 2u)) {
        return 0;
    }
    reset_vector[0] = (uint8_t)(program_address & 0x00ffu);
    reset_vector[1] = (uint8_t)(program_address >> 8u);
    layout->program.bytes = program;
    layout->program.offset = program_address - 0xf000u;
    layout->program.length = *length;
    layout->reset_vector.bytes = reset_vector;
    layout->reset_vector.offset = 0xffcu;
    layout->reset_vector.length = 2u;
    return 1;
}

static int make_riot_ports_program(uint8_t *program,
                                   size_t capacity,
                                   size_t *length,
                                   uint16_t program_address,
                                   uint8_t pattern_base,
                                   uint8_t reset_vector[2],
                                   twx_fixture_layout *layout)
{
    size_t index;
    size_t wait_offset;
    size_t port_offset;

    *length = 0u;
    for (index = 0u; index < 128u; index++) {
        const uint16_t alias = (uint16_t)(0x0880u + index);
        const uint8_t pattern =
            (uint8_t)(pattern_base + (uint8_t)(index * 37u));
        const uint8_t instructions[] = {
            0xa9u, pattern, 0x85u, (uint8_t)(0x80u + index),
            0xadu, (uint8_t)(alias & 0xffu), (uint8_t)(alias >> 8u),
            0x85u, (uint8_t)(0x80u + index)
        };
        if (!emit_bytes(program, capacity, length, instructions,
                        sizeof(instructions))) {
            return 0;
        }
    }

    /* Wait for guest Reset to be pressed before changing the test port state.
     * BEQ skips the three-byte self-loop jump only when SWCHB D0 is low. */
    wait_offset = *length;
    {
        const uint16_t wait_address =
            (uint16_t)(program_address + wait_offset);
        const uint8_t wait_loop[] = {
            0xadu, 0x82u, 0x02u, 0x29u, 0x01u, 0xf0u, 0x03u,
            0x4cu, (uint8_t)(wait_address & 0xffu),
            (uint8_t)(wait_address >> 8u)
        };
        if (!emit_bytes(program, capacity, length, wait_loop,
                        sizeof(wait_loop))) {
            return 0;
        }
    }

    port_offset = *length;
    {
        const uint8_t port_checks[] = {
            /* Port A latch writes while inputs leave P0/P1 pin levels intact. */
            0xa9u, 0x00u, 0x8du, 0x81u, 0x02u,
            0xa9u, 0x05u, 0x8du, 0x80u, 0x02u,
            0xadu, 0x80u, 0x02u, 0x85u, 0xf0u,
            0xadu, 0x81u, 0x02u, 0x85u, 0xf1u,
            /* Mixed P1 directions: D0/D2 outputs, D1/D3 released inputs. */
            0xa9u, 0x0au, 0x8du, 0x80u, 0x02u,
            0xa9u, 0x05u, 0x8du, 0x81u, 0x02u,
            0xadu, 0x80u, 0x02u, 0x85u, 0xf2u,
            0xadu, 0x81u, 0x02u, 0x85u, 0xf3u,
            /* All P1 lines output their source-authored latch value. */
            0xa9u, 0x09u, 0x8du, 0x80u, 0x02u,
            0xa9u, 0x0fu, 0x8du, 0x81u, 0x02u,
            0xadu, 0x80u, 0x02u, 0x85u, 0xf4u,
            0xadu, 0x81u, 0x02u, 0x85u, 0xf5u,
            /* Port B: latch writes do not drive pins while DDRB is input. */
            0xa9u, 0x00u, 0x8du, 0x83u, 0x02u,
            0xa9u, 0x20u, 0x8du, 0x82u, 0x02u,
            0xadu, 0x82u, 0x02u, 0x85u, 0xf6u,
            0xadu, 0x83u, 0x02u, 0x85u, 0xf7u,
            /* Retain latch=0 with DDRB D5 output; keep D0/D1 as inputs. */
            0xa9u, 0x00u, 0x8du, 0x82u, 0x02u,
            0xa9u, 0x20u, 0x8du, 0x83u, 0x02u,
            0xadu, 0x82u, 0x02u, 0x85u, 0xf8u,
            0xadu, 0x83u, 0x02u, 0x85u, 0xf9u,
            0xa9u, 0x00u, 0x8du, 0x83u, 0x02u,
            0xadu, 0x82u, 0x02u, 0x85u, 0xfau
        };
        const uint16_t port_address =
            (uint16_t)(program_address + port_offset);
        const uint8_t loop[] = {
            0x4cu, (uint8_t)(port_address & 0xffu),
            (uint8_t)(port_address >> 8u)
        };
        if (!emit_bytes(program, capacity, length, port_checks,
                        sizeof(port_checks)) ||
            !emit_bytes(program, capacity, length, loop, sizeof(loop))) {
            return 0;
        }
    }

    reset_vector[0] = (uint8_t)(program_address & 0xffu);
    reset_vector[1] = (uint8_t)(program_address >> 8u);
    layout->program.bytes = program;
    layout->program.offset = program_address - 0xf000u;
    layout->program.length = *length;
    layout->reset_vector.bytes = reset_vector;
    layout->reset_vector.offset = 0xffcu;
    layout->reset_vector.length = 2u;
    return 1;
}

static int fixture_span_in_range(const twx_fixture_span *span)
{
    return span->offset <= TWX_FIXTURE_ROM_SIZE &&
           span->length <= TWX_FIXTURE_ROM_SIZE - span->offset;
}

/* The fixed CLI descriptors and the focused adversarial test use this one
 * private image-building path. All descriptors are validated before the
 * destination is touched or a source pointer is read. */
twx_fixture_result twx_fixture_build_image(
    uint8_t *destination,
    size_t capacity,
    const twx_fixture_layout *layout)
{
    const twx_fixture_span *first;
    const twx_fixture_span *second;
    size_t program_end;
    size_t vector_end;
    size_t first_end;
    size_t second_end;

    if (destination == NULL || capacity != TWX_FIXTURE_ROM_SIZE ||
        layout == NULL || layout->program.bytes == NULL ||
        layout->program.length == 0u || layout->reset_vector.bytes == NULL ||
        layout->reset_vector.length == 0u) {
        return TWX_FIXTURE_BUILD_INVALID;
    }
    if (!fixture_span_in_range(&layout->program) ||
        !fixture_span_in_range(&layout->reset_vector)) {
        return TWX_FIXTURE_BUILD_RANGE;
    }
    if (layout->reset_vector.length != 2u) {
        return TWX_FIXTURE_BUILD_INVALID;
    }

    /* Ranges have been proven bounded above, so these ends cannot overflow. */
    program_end = layout->program.offset + layout->program.length;
    vector_end = layout->reset_vector.offset + layout->reset_vector.length;
    if (layout->program.offset < vector_end &&
        layout->reset_vector.offset < program_end) {
        return TWX_FIXTURE_BUILD_OVERLAP;
    }

    if (layout->program.offset < layout->reset_vector.offset) {
        first = &layout->program;
        second = &layout->reset_vector;
    } else {
        first = &layout->reset_vector;
        second = &layout->program;
    }
    first_end = first->offset + first->length;
    second_end = second->offset + second->length;

    /* Emit only the complement spans: prefix, intervening gap, and suffix. */
    if (first->offset != 0u) {
        (void)memset(destination, 0xeau, first->offset);
    }
    (void)memcpy(destination + first->offset, first->bytes, first->length);
    if (second->offset > first_end) {
        (void)memset(destination + first_end, 0xeau,
                     second->offset - first_end);
    }
    (void)memcpy(destination + second->offset, second->bytes, second->length);
    if (second_end < TWX_FIXTURE_ROM_SIZE) {
        (void)memset(destination + second_end, 0xeau,
                     TWX_FIXTURE_ROM_SIZE - second_end);
    }
    return TWX_FIXTURE_BUILD_OK;
}

/* F-series bank-switched probe images. Layout (image offset equals CPU address
 * minus $F000 within each 4096-byte bank; bank b starts at 4096*b):
 *   0x000-0xEEF  common program, identical in every bank
 *   0xEF0-0xEF6  trap code A9 EE 85 FE 4C F4 FE (LDA #$EE, STA $FE, JMP $FEF4)
 *   0xEF7-0xEFF  filler 0xEA
 *   0xF00        signature byte: board tag plus bank index
 *   0xF01-0xFF3  filler 0xEA
 *   0xFF4-0xFFB  eight per-bank tag bytes, 0xB0 plus the bank index
 *   0xFFC-0xFFF  reset vector, then an interrupt vector equal to it
 * The table below is the recipe's own copy of the board parameters. */
#define TWX_FSERIES_PROGRAM_LIMIT 0xef0u

typedef struct twx_fseries_params {
    size_t banks;
    uint8_t hotspot_low;
    uint8_t tag;
} twx_fseries_params;

static const twx_fseries_params twx_fseries_table[] = {
    {2u, 0xf8u, 0x80u},
    {4u, 0xf6u, 0x60u},
    {8u, 0xf4u, 0x40u}
};

static const uint8_t twx_fseries_reset_any_program[] = {
    0xadu, 0x00u, 0xffu,       /* F000 LDA $FF00 */
    0x85u, 0x80u,              /* F003 STA $80   */
    0xa9u, 0xa5u,              /* F005 LDA #$A5  */
    0x85u, 0xfeu,              /* F007 STA $FE   */
    0x4cu, 0x09u, 0xf0u        /* F009 JMP $F009 */
};

static const uint8_t twx_fseries_trap[] = {
    0xa9u, 0xeeu, 0x85u, 0xfeu, 0x4cu, 0xf4u, 0xfeu
};

/* Main F-series guest, emitted from the section rules written down in
 * fseries_guest_expectations.h. Every opcode below is a literal from the MOS
 * MCS6500 opcode table; nothing here is assembler or emulator output. */
#define FS_BIT_ABS 0x2cu
#define FS_STA_ABS 0x8du
#define FS_STA_ZP 0x85u
#define FS_STA_ABS_X 0x9du
#define FS_LDA_ABS 0xadu
#define FS_LDA_IMM 0xa9u
#define FS_LDX_IMM 0xa2u
#define FS_CMP_ABS_X 0xddu
#define FS_INC_ABS 0xeeu
#define FS_INC_ABS_X 0xfeu
#define FS_JMP_ABS 0x4cu

typedef struct twx_fseries_emitter {
    uint8_t *bytes;
    size_t length;
    size_t capacity;
    int overflow;
    uint8_t next_cell;
} twx_fseries_emitter;

static void fs_byte(twx_fseries_emitter *emitter, uint8_t value)
{
    if (emitter->length >= emitter->capacity) {
        emitter->overflow = 1;
        return;
    }
    emitter->bytes[emitter->length++] = value;
}

static void fs_abs(twx_fseries_emitter *emitter, uint8_t opcode,
                   unsigned address)
{
    fs_byte(emitter, opcode);
    fs_byte(emitter, (uint8_t)(address & 0xffu));
    fs_byte(emitter, (uint8_t)((address >> 8) & 0xffu));
}

static void fs_zp(twx_fseries_emitter *emitter, uint8_t opcode,
                  unsigned address)
{
    fs_byte(emitter, opcode);
    fs_byte(emitter, (uint8_t)(address & 0xffu));
}

/* "pair": LDA $FF00 then STA of the next result cell at zero page $80 + k. */
static void fs_pair(twx_fseries_emitter *emitter)
{
    fs_abs(emitter, FS_LDA_ABS, 0xff00u);
    fs_zp(emitter, FS_STA_ZP, 0x80u + emitter->next_cell);
    emitter->next_cell++;
}

static size_t fs_emit_main(uint8_t *destination, size_t capacity,
                           size_t banks, unsigned hotspot_low)
{
    twx_fseries_emitter emitter;
    unsigned b;
    unsigned state;
    unsigned loop_address;
    unsigned below = 0xff00u + hotspot_low - 1u;
    unsigned above = 0xff00u + hotspot_low + (unsigned)banks;
    const unsigned indexed_delta = hotspot_low + 1u;

    emitter.bytes = destination;
    emitter.length = 0u;
    emitter.capacity = capacity;
    emitter.overflow = 0;
    emitter.next_cell = 0u;

    /* S0 */
    fs_pair(&emitter);
    /* SB */
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_BIT_ABS, 0xff00u + hotspot_low + b);
        fs_pair(&emitter);
    }
    /* SW */
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_STA_ABS, 0xff00u + hotspot_low + b);
        fs_pair(&emitter);
    }
    /* SD */
    fs_zp(&emitter, FS_LDX_IMM, 0xffu);
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_CMP_ABS_X, 0x1f00u + indexed_delta + b);
        fs_pair(&emitter);
    }
    /* SS */
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_STA_ABS_X, 0x1f00u + indexed_delta + b);
        fs_pair(&emitter);
    }
    /* SE */
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_INC_ABS, 0xff00u + hotspot_low + b);
        fs_pair(&emitter);
    }
    /* scratch initialization */
    for (b = 0u; b < banks; b++) {
        fs_zp(&emitter, FS_LDA_IMM, 0x5au);
        fs_zp(&emitter, FS_STA_ZP, hotspot_low + b);
    }
    /* SF */
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_INC_ABS_X, 0x1f00u + indexed_delta + b);
        fs_pair(&emitter);
    }
    /* SG */
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_CMP_ABS_X, 0x1e00u + indexed_delta + b);
        fs_pair(&emitter);
    }
    /* SM */
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_BIT_ABS, 0x3f00u + hotspot_low + b);
        fs_pair(&emitter);
    }
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_STA_ABS, 0xdf00u + hotspot_low + b);
        fs_pair(&emitter);
    }
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_INC_ABS, 0x5f00u + hotspot_low + b);
        fs_pair(&emitter);
    }
    /* N: bank 0, then the last bank */
    for (state = 0u; state < 2u; state++) {
        const unsigned selected = state == 0u ? 0u : (unsigned)banks - 1u;

        fs_abs(&emitter, FS_BIT_ABS, 0xff00u + hotspot_low + selected);
        fs_abs(&emitter, FS_BIT_ABS, below);
        fs_pair(&emitter);
        fs_abs(&emitter, FS_BIT_ABS, above);
        fs_pair(&emitter);
        fs_abs(&emitter, FS_STA_ABS, below);
        fs_pair(&emitter);
        fs_abs(&emitter, FS_STA_ABS, above);
        fs_pair(&emitter);
    }
    /* SA */
    fs_abs(&emitter, FS_BIT_ABS, 0xff00u + hotspot_low);
    for (b = 0u; b < banks; b++) {
        fs_abs(&emitter, FS_BIT_ABS, 0x0f00u + hotspot_low + b);
    }
    fs_pair(&emitter);
    fs_abs(&emitter, FS_BIT_ABS, 0xf123u);
    fs_abs(&emitter, FS_STA_ABS, 0xf456u);
    fs_pair(&emitter);
    /* SZ */
    fs_abs(&emitter, FS_BIT_ABS, 0xff00u + hotspot_low);
    fs_zp(&emitter, FS_LDA_IMM, 0xa5u);
    fs_zp(&emitter, FS_STA_ZP, 0xfeu);
    loop_address = 0xf000u + (unsigned)emitter.length;
    fs_abs(&emitter, FS_LDA_ABS, 0xff00u);
    fs_zp(&emitter, FS_STA_ZP, 0xfdu);
    fs_abs(&emitter, FS_JMP_ABS, loop_address);

    return emitter.overflow ? 0u : emitter.length;
}

size_t twx_fixture_build_fseries(
    uint8_t *destination,
    size_t capacity,
    twx_fseries_board board,
    twx_fseries_probe probe)
{
    uint8_t program[TWX_FSERIES_PROGRAM_LIMIT];
    const twx_fseries_params *params;
    size_t program_length = 0u;
    size_t image_size;
    size_t bank;

    if (destination == NULL || (int)board < 0 ||
        (size_t)board >= sizeof(twx_fseries_table) /
                             sizeof(twx_fseries_table[0])) {
        return 0u;
    }
    params = &twx_fseries_table[board];
    image_size = params->banks * TWX_FIXTURE_ROM_SIZE;
    if (capacity < image_size) {
        return 0u;
    }
    if (probe == TWX_FSERIES_PROBE_RESET_ANY) {
        program_length = sizeof(twx_fseries_reset_any_program);
        (void)memcpy(program, twx_fseries_reset_any_program, program_length);
    } else if (probe == TWX_FSERIES_PROBE_MAIN) {
        program_length = fs_emit_main(program, sizeof(program), params->banks,
                                      params->hotspot_low);
        if (program_length == 0u) {
            return 0u;
        }
    } else {
        return 0u;
    }
    if (program_length > TWX_FSERIES_PROGRAM_LIMIT) {
        return 0u;
    }

    (void)memset(destination, 0xeau, image_size);
    for (bank = 0u; bank < params->banks; bank++) {
        uint8_t *base = destination + bank * TWX_FIXTURE_ROM_SIZE;
        size_t position;

        (void)memcpy(base, program, program_length);
        (void)memcpy(base + TWX_FSERIES_PROGRAM_LIMIT, twx_fseries_trap,
                     sizeof(twx_fseries_trap));
        base[0xf00u] = (uint8_t)(params->tag + bank);
        for (position = 0xff4u; position <= 0xffbu; position++) {
            base[position] = (uint8_t)(0xb0u + bank);
        }
        if (probe == TWX_FSERIES_PROBE_MAIN && bank + 1u != params->banks) {
            base[0xffcu] = 0xf0u; /* trap address $FEF0 */
            base[0xffdu] = 0xfeu;
        } else {
            base[0xffcu] = 0x00u; /* $F000 */
            base[0xffdu] = 0xf0u;
        }
        base[0xffeu] = base[0xffcu];
        base[0xfffu] = base[0xffdu];
    }
    return image_size;
}

/* Authored frame guests. Both are 4 KiB unbanked images assembled here from
 * hand-authored bytes; no assembler output and no emulator output contributes
 * to either image.
 *
 * The frame-probe guest writes a static playfield and then runs the verified
 * object-probe frame kernel with a bare STA WSYNC visible loop: three VSYNC
 * lines, thirty-eight VBLANK lines, 192 visible lines and twenty-nine overscan
 * lines. STA WSYNC aligns every line to its start, so the three-line VSYNC
 * pulse qualifies a frame boundary; because the visible loop writes no
 * registers, every visible row is identical by construction. The playfield
 * setup is COLUPF $3E, COLUBK $00, CTRLPF $00 (repeat, no reflect), PF0 $10
 * (the leftmost four playfield pixels), PF1 $00 and PF2 $00.
 *
 * The frame-stall guest writes COLUBK and parks on a self jump. It consumes
 * guest clocks but never writes VSYNC, so it drives the presentation's bounded
 * no-sync refusal instead of producing a frame.
 *
 * The expected frame-probe picture is derived independently in
 * tests/fixtures/frame_probe_expectations.h from these written registers and
 * the documented palette/crop policy, never from a captured screenshot.
 */
static const uint8_t frame_probe_setup[] = {
    0xa9u, 0x3eu, 0x85u, 0x08u, /* LDA #$3E; STA COLUPF */
    0xa9u, 0x00u, 0x85u, 0x09u, /* LDA #$00; STA COLUBK */
    0xa9u, 0x00u, 0x85u, 0x0au, /* LDA #$00; STA CTRLPF (repeat) */
    0xa9u, 0x10u, 0x85u, 0x0du, /* LDA #$10; STA PF0 (leftmost four bits) */
    0xa9u, 0x00u, 0x85u, 0x0eu, /* LDA #$00; STA PF1 */
    0xa9u, 0x00u, 0x85u, 0x0fu  /* LDA #$00; STA PF2 */
};
/* The audio-probe guest prepends three audio register writes to the unchanged
 * frame-probe playfield setup: AUDC0 $04 (pure tone), AUDF0 $1F (divider 31)
 * and AUDV0 $0F (volume 15). All three bus writes complete before the first
 * processed A at clock 72, so AUDC/AUDF latch there and the mode-4 recurrence
 * drives the first high at CC 14,624 under the documented 456-tick epoch.
 * The playfield bytes that follow are byte-identical to frame_probe_setup, so
 * the Phase 31 frame-probe image is unchanged. */
static const uint8_t audio_probe_setup[] = {
    0xa9u, 0x04u, 0x85u, 0x15u, /* LDA #$04; STA AUDC0 */
    0xa9u, 0x1fu, 0x85u, 0x17u, /* LDA #$1F; STA AUDF0 (31) */
    0xa9u, 0x0fu, 0x85u, 0x19u, /* LDA #$0F; STA AUDV0 (15) */
    0xa9u, 0x3eu, 0x85u, 0x08u, /* LDA #$3E; STA COLUPF */
    0xa9u, 0x00u, 0x85u, 0x09u, /* LDA #$00; STA COLUBK */
    0xa9u, 0x00u, 0x85u, 0x0au, /* LDA #$00; STA CTRLPF (repeat) */
    0xa9u, 0x10u, 0x85u, 0x0du, /* LDA #$10; STA PF0 (leftmost four bits) */
    0xa9u, 0x00u, 0x85u, 0x0eu, /* LDA #$00; STA PF1 */
    0xa9u, 0x00u, 0x85u, 0x0fu  /* LDA #$00; STA PF2 */
};
static const uint8_t frame_probe_kernel[] = {
    0xa9u, 0x02u, 0x85u, 0x00u, /* LDA #$02; STA VSYNC */
    0xa2u, 0x03u,              /* LDX #$03 */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* STA WSYNC; DEX; BNE */
    0xa9u, 0x00u, 0x85u, 0x00u, /* LDA #$00; STA VSYNC */
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x26u,              /* LDX #$26 (38) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x00u, 0x85u, 0x01u, /* LDA #$00; STA VBLANK */
    0xa2u, 0xc0u,              /* LDX #$C0 (192) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* bare STA WSYNC visible loop */
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x1du,              /* LDX #$1D (29) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
};
static const uint8_t frame_probe_reset_vector[] = {0x00u, 0xf0u};

static const uint8_t frame_stall_program[] = {
    0xa9u, 0x3eu, 0x85u, 0x09u, /* LDA #$3E; STA COLUBK */
    0x4cu, 0x04u, 0xf0u        /* JMP $F004 (self) */
};
static const uint8_t frame_stall_reset_vector[] = {0x00u, 0xf0u};

/* The "input-probe" guest samples the three active-low guest switch registers
 * twice per frame and paints a four-region picture. Unlike the frame guests it
 * must re-sample every frame, so its builder emits setup -> sample block ->
 * four-region kernel -> JMP back to the sample block. All bytes are authored
 * here from the MOS MCS6500 opcode table; no assembler or emulator output
 * contributes to the image.
 *
 * RAM map (public offsets; offset 0 is CPU $80):
 *   $80 SWCHA byte, $81 INPT4 & $80, $82 SWCHB & $03, $83 packed sample 1,
 *   $8A boot sentinel $A5, $8B frame counter, $8C position counter,
 *   $90..$93 the same four bytes sampled mid-visible.
 *
 * Packed code = ((SWCHA>>4)&$0F)<<3 | ((SWCHB&$03)<<1) | ((INPT4>>7)&1).
 * The TIA publishes COLUBK >> 1, so every region writes the code shifted left
 * by one; the published seven-bit code is then the raw packed value. */
static const uint8_t input_probe_setup[] = {
    0xa9u, 0x00u, 0x85u, 0x01u,       /* LDA #$00; STA VBLANK (disable latches) */
    0xa9u, 0x00u, 0x8du, 0x83u, 0x02u, /* LDA #$00; STA $0283 (DDRB inputs) */
    0xa9u, 0xa5u, 0x85u, 0x8au,       /* LDA #$A5; STA $8A (boot sentinel) */
    0xa9u, 0x00u, 0x85u, 0x8bu,       /* LDA #$00; STA $8B (frame counter) */
    0xa9u, 0x00u, 0x85u, 0x8cu        /* LDA #$00; STA $8C (position counter) */
};
/* Per-frame sample block, executed immediately before VSYNC. It reads the
 * switches once, packs the seven observed bits, advances the frame counter and
 * advances the position counter only while SWCHA D7 (D-pad Right) is low. */
static const uint8_t input_probe_sample[] = {
    0xadu, 0x80u, 0x02u, 0x85u, 0x80u,             /* LDA $0280; STA $80 */
    0xadu, 0x0cu, 0x00u, 0x29u, 0x80u, 0x85u, 0x81u, /* LDA $000C; AND #$80; STA $81 */
    0xadu, 0x82u, 0x02u, 0x29u, 0x03u, 0x85u, 0x82u, /* LDA $0282; AND #$03; STA $82 */
    0xa5u, 0x80u, 0x4au, 0x4au, 0x4au, 0x4au,       /* LDA $80; LSR A x4 */
    0x0au, 0x0au, 0x0au, 0x85u, 0x83u,             /* ASL A x3; STA $83 */
    0xa5u, 0x82u, 0x0au, 0x05u, 0x83u, 0x85u, 0x83u, /* LDA $82; ASL A; ORA $83; STA $83 */
    0xa5u, 0x81u, 0x4au, 0x4au, 0x4au, 0x4au,       /* LDA $81; LSR A x7 */
    0x4au, 0x4au, 0x4au, 0x05u, 0x83u, 0x85u, 0x83u, /* LSR A x3; ORA $83; STA $83 */
    0xe6u, 0x8bu,                                  /* INC $8B (frame counter) */
    0xadu, 0x80u, 0x02u, 0x29u, 0x80u, 0xd0u, 0x02u, /* LDA $0280; AND #$80; BNE +2 */
    0xe6u, 0x8cu                                   /* INC $8C (while Right held) */
};
/* Mid-visible copy of the sample block: the same four stores into $90..$93 and
 * no counter tail, so a second sample inside one frame paints the same code
 * without advancing the counters twice. */
static const uint8_t input_probe_sample_mid[] = {
    0xadu, 0x80u, 0x02u, 0x85u, 0x90u,             /* LDA $0280; STA $90 */
    0xadu, 0x0cu, 0x00u, 0x29u, 0x80u, 0x85u, 0x91u, /* LDA $000C; AND #$80; STA $91 */
    0xadu, 0x82u, 0x02u, 0x29u, 0x03u, 0x85u, 0x92u, /* LDA $0282; AND #$03; STA $92 */
    0xa5u, 0x90u, 0x4au, 0x4au, 0x4au, 0x4au,       /* LDA $90; LSR A x4 */
    0x0au, 0x0au, 0x0au, 0x85u, 0x93u,             /* ASL A x3; STA $93 */
    0xa5u, 0x92u, 0x0au, 0x05u, 0x93u, 0x85u, 0x93u, /* LDA $92; ASL A; ORA $93; STA $93 */
    0xa5u, 0x91u, 0x4au, 0x4au, 0x4au, 0x4au,       /* LDA $91; LSR A x7 */
    0x4au, 0x4au, 0x4au, 0x05u, 0x93u, 0x85u, 0x93u  /* LSR A x3; ORA $93; STA $93 */
};
/* Kernel head: 3 VSYNC lines, 38 VBLANK lines, then region 1 (48 visible
 * lines) painting the first sample code. */
static const uint8_t input_probe_kernel[] = {
    0xa9u, 0x02u, 0x85u, 0x00u,             /* LDA #$02; STA VSYNC */
    0xa2u, 0x03u,                           /* LDX #$03 */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,       /* STA WSYNC; DEX; BNE */
    0xa9u, 0x00u, 0x85u, 0x00u,             /* LDA #$00; STA VSYNC */
    0xa9u, 0x02u, 0x85u, 0x01u,             /* LDA #$02; STA VBLANK */
    0xa2u, 0x26u,                           /* LDX #$26 (38) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x00u, 0x85u, 0x01u,             /* LDA #$00; STA VBLANK */
    0xa5u, 0x83u, 0x0au, 0x85u, 0x09u,       /* LDA $83; ASL A; STA COLUBK */
    0xa2u, 0x30u,                           /* LDX #$30 (48) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
};
/* Kernel rest: region 2 (mid sample), region 3 (position), region 4 (frame)
 * and 29 overscan lines. The builder splices the mid sample block between the
 * kernel head and this span. */
static const uint8_t input_probe_kernel_rest[] = {
    0xa5u, 0x93u, 0x0au, 0x85u, 0x09u,       /* LDA $93; ASL A; STA COLUBK */
    0xa2u, 0x30u,
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa5u, 0x8cu, 0x29u, 0x7fu, 0x0au, 0x85u, 0x09u, /* LDA $8C; AND #$7F; ASL A; STA COLUBK */
    0xa2u, 0x30u,
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa5u, 0x8bu, 0x29u, 0x7fu, 0x0au, 0x85u, 0x09u, /* LDA $8B; AND #$7F; ASL A; STA COLUBK */
    0xa2u, 0x30u,
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x02u, 0x85u, 0x01u,             /* LDA #$02; STA VBLANK */
    0xa2u, 0x1du,                           /* LDX #$1D (29) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
};
static const uint8_t input_probe_reset_vector[] = {0x00u, 0xf0u};

static int make_input_probe_program(uint8_t *program,
                                    size_t capacity,
                                    size_t *length)
{
    uint8_t jump[3];
    size_t sample_offset;
    uint16_t target;

    if (!emit_bytes(program, capacity, length, input_probe_setup,
                    sizeof(input_probe_setup))) {
        return 0;
    }
    sample_offset = *length;
    if (!emit_bytes(program, capacity, length, input_probe_sample,
                    sizeof(input_probe_sample))) {
        return 0;
    }
    if (!emit_bytes(program, capacity, length, input_probe_kernel,
                    sizeof(input_probe_kernel))) {
        return 0;
    }
    if (!emit_bytes(program, capacity, length, input_probe_sample_mid,
                    sizeof(input_probe_sample_mid))) {
        return 0;
    }
    if (!emit_bytes(program, capacity, length, input_probe_kernel_rest,
                    sizeof(input_probe_kernel_rest))) {
        return 0;
    }
    if (sample_offset > 0xffffu - 0xf000u) {
        return 0;
    }
    target = (uint16_t)(0xf000u + sample_offset);
    jump[0] = 0x4cu;
    jump[1] = (uint8_t)(target & 0xffu);
    jump[2] = (uint8_t)(target >> 8u);
    return emit_bytes(program, capacity, length, jump, sizeof(jump));
}

static int make_frame_guest_program(uint8_t *program,
                                    size_t capacity,
                                    size_t *length,
                                    const uint8_t *setup,
                                    size_t setup_length)
{
    uint8_t jump[3];
    size_t frame_offset;
    uint16_t target;

    if (!emit_bytes(program, capacity, length, setup, setup_length)) {
        return 0;
    }
    frame_offset = *length;
    if (!emit_bytes(program, capacity, length, frame_probe_kernel,
                    sizeof(frame_probe_kernel))) {
        return 0;
    }
    if (frame_offset > 0xffffu - 0xf000u) {
        return 0;
    }
    target = (uint16_t)(0xf000u + frame_offset);
    jump[0] = 0x4cu;
    jump[1] = (uint8_t)(target & 0xffu);
    jump[2] = (uint8_t)(target >> 8u);
    return emit_bytes(program, capacity, length, jump, sizeof(jump));
}

static int make_frame_probe_program(uint8_t *program,
                                    size_t capacity,
                                    size_t *length)
{
    return make_frame_guest_program(program, capacity, length,
                                    frame_probe_setup,
                                    sizeof(frame_probe_setup));
}

static int make_audio_probe_program(uint8_t *program,
                                    size_t capacity,
                                    size_t *length)
{
    return make_frame_guest_program(program, capacity, length,
                                    audio_probe_setup,
                                    sizeof(audio_probe_setup));
}

/* Build one 4 KiB image from a program at offset 0 and a two-byte reset vector
 * at $FFFC through the shared validated layout builder. */
static size_t build_frame_image(uint8_t *destination,
                                size_t capacity,
                                const uint8_t *program,
                                size_t program_length,
                                const uint8_t *reset_vector)
{
    twx_fixture_layout layout;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    layout.program.bytes = program;
    layout.program.offset = 0u;
    layout.program.length = program_length;
    layout.reset_vector.bytes = reset_vector;
    layout.reset_vector.offset = 0xffcu;
    layout.reset_vector.length = 2u;
    if (twx_fixture_build_image(destination, TWX_FIXTURE_ROM_SIZE, &layout) !=
        TWX_FIXTURE_BUILD_OK) {
        return 0u;
    }
    return TWX_FIXTURE_ROM_SIZE;
}

size_t twx_fixture_build_frame_probe(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_frame_probe_program(program, sizeof(program), &length)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

size_t twx_fixture_build_audio_probe(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_audio_probe_program(program, sizeof(program), &length)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

size_t twx_fixture_build_frame_stall(uint8_t *destination, size_t capacity)
{
    return build_frame_image(destination, capacity, frame_stall_program,
                             sizeof(frame_stall_program),
                             frame_stall_reset_vector);
}

size_t twx_fixture_build_input_probe(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_input_probe_program(program, sizeof(program), &length)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             input_probe_reset_vector);
}

/* The "latency-probe" guest samples the three active-low guest switch registers
 * on the raster line after the VSYNC fall and paints the packed sample for the
 * whole 192-line visible region. The adapter's bounded loop ends a retro_run at
 * the frame boundary, so a call spans the whole frame period after that
 * boundary: the sample is the first chunk of the call that publishes the frame
 * it paints. A `STA WSYNC` separates the sample block from the VSYNC-off write;
 * without it the sample would sit in the boundary chunk, in the call that ends
 * at the boundary, and would paint a frame published one call later. All bytes
 * are authored here from the MOS MCS6500 opcode table; no assembler or emulator
 * output contributes to the image.
 *
 * RAM map (public offsets; offset 0 is CPU $80):
 *   $80 SWCHA byte, $83 packed sample, $8A boot sentinel $A5, $8B frame counter.
 *
 * Packed code = ((SWCHA>>4)&$0F)<<3 | ((SWCHB&$03)<<1) | ((INPT4>>7)&1).
 * The TIA publishes COLUBK >> 1, so the region writes the code shifted left by
 * one; the published seven-bit code is then the raw packed value. */
static const uint8_t latency_probe_setup[] = {
    0xa9u, 0x00u, 0x85u, 0x01u,       /* LDA #$00; STA VBLANK (disable latches) */
    0xa9u, 0x00u, 0x8du, 0x83u, 0x02u, /* LDA #$00; STA $0283 (DDRB inputs) */
    0xa9u, 0xa5u, 0x85u, 0x8au,       /* LDA #$A5; STA $8A (boot sentinel) */
    0xa9u, 0x00u, 0x85u, 0x8bu        /* LDA #$00; STA $8B (frame counter) */
};
/* Per-frame sample block, executed on the line after the VSYNC fall. It reads
 * the three switches once, packs the seven observed bits into $83 and advances
 * the frame counter. The block is 63 CPU cycles (189 color clocks), so it fits
 * inside one 228-clock raster line and cannot push the VBLANK loop onto a later
 * line. */
static const uint8_t latency_probe_sample[] = {
    0xadu, 0x80u, 0x02u, 0x85u, 0x80u,             /* LDA $0280; STA $80 */
    0xadu, 0x80u, 0x02u, 0x29u, 0xf0u,             /* LDA $0280; AND #$F0 */
    0x4au, 0x85u, 0x83u,                           /* LSR A; STA $83 */
    0xadu, 0x82u, 0x02u, 0x29u, 0x03u, 0x0au,      /* LDA $0282; AND #$03; ASL A */
    0x05u, 0x83u, 0x85u, 0x83u,                    /* ORA $83; STA $83 */
    0xadu, 0x0cu, 0x00u, 0x29u, 0x80u,             /* LDA $000C; AND #$80 */
    0x4au, 0x4au, 0x4au, 0x4au, 0x4au, 0x4au, 0x4au, /* LSR A x7 */
    0x05u, 0x83u, 0x85u, 0x83u,                    /* ORA $83; STA $83 */
    0xe6u, 0x8bu                                   /* INC $8B (frame counter) */
};
/* Frame-loop head: 3 VSYNC lines, the VSYNC-off write and the `STA WSYNC`
 * that separates the sample from the boundary chunk. The builder splices the
 * sample block here, then the remaining VBLANK, visible and overscan lines. */
static const uint8_t latency_probe_kernel_head[] = {
    0xa9u, 0x02u, 0x85u, 0x00u,             /* LDA #$02; STA VSYNC */
    0xa2u, 0x03u,                           /* LDX #$03 */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,       /* STA WSYNC; DEX; BNE */
    0xa9u, 0x00u, 0x85u, 0x00u,             /* LDA #$00; STA VSYNC */
    0x85u, 0x02u                            /* STA WSYNC (stall to the next line) */
};
/* Frame-loop rest: 37 VBLANK lines, 192 visible lines painting the packed code
 * and 29 overscan lines. The added WSYNC line and the reduced VBLANK count
 * keep the visible region starting at the same presentation row as the
 * input-probe's four-region kernel. */
static const uint8_t latency_probe_kernel_rest[] = {
    0xa9u, 0x02u, 0x85u, 0x01u,             /* LDA #$02; STA VBLANK */
    0xa2u, 0x25u,                           /* LDX #$25 (37) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,       /* 37 VBLANK lines */
    0xa9u, 0x00u, 0x85u, 0x01u,             /* LDA #$00; STA VBLANK */
    0xa5u, 0x83u, 0x0au, 0x85u, 0x09u,       /* LDA $83; ASL A; STA COLUBK */
    0xa2u, 0xc0u,                           /* LDX #$C0 (192) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,       /* 192 visible lines */
    0xa9u, 0x02u, 0x85u, 0x01u,             /* LDA #$02; STA VBLANK */
    0xa2u, 0x1du,                           /* LDX #$1D (29) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu        /* 29 overscan lines */
};
static const uint8_t latency_probe_reset_vector[] = {0x00u, 0xf0u};

static int make_latency_probe_program(uint8_t *program,
                                      size_t capacity,
                                      size_t *length)
{
    uint8_t jump[3];
    size_t loop_offset;
    uint16_t target;

    if (!emit_bytes(program, capacity, length, latency_probe_setup,
                    sizeof(latency_probe_setup))) {
        return 0;
    }
    loop_offset = *length;
    if (!emit_bytes(program, capacity, length, latency_probe_kernel_head,
                    sizeof(latency_probe_kernel_head))) {
        return 0;
    }
    if (!emit_bytes(program, capacity, length, latency_probe_sample,
                    sizeof(latency_probe_sample))) {
        return 0;
    }
    if (!emit_bytes(program, capacity, length, latency_probe_kernel_rest,
                    sizeof(latency_probe_kernel_rest))) {
        return 0;
    }
    if (loop_offset > 0xffffu - 0xf000u) {
        return 0;
    }
    target = (uint16_t)(0xf000u + loop_offset);
    jump[0] = 0x4cu;
    jump[1] = (uint8_t)(target & 0xffu);
    jump[2] = (uint8_t)(target >> 8u);
    return emit_bytes(program, capacity, length, jump, sizeof(jump));
}

size_t twx_fixture_build_latency_probe(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_latency_probe_program(program, sizeof(program), &length)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             latency_probe_reset_vector);
}

/* The "openbus-frame" guest is the authored observation for the TIA
 * no-register read. It is the frame-probe playfield setup followed by a frame
 * kernel that performs one unmodeled TIA read through the guest bus (`LDA $0E`:
 * the operand fetch leaves $0E in the shared latch and the read returns it),
 * records it at RIOT RAM $80, and then runs the same three-line VSYNC / VBLANK /
 * 192-line visible / overscan schedule as frame-probe. The playfield writes
 * COLUPF $3E, COLUBK $00, CTRLPF $00 and PF0 $10, so every visible row carries
 * the playfield color and the background: the neutral pass publishes at least
 * two distinct codes and the loop reaches the call cap. The expected rung is
 * derived from that instruction schedule, never from a run. */
static const uint8_t openbus_frame_kernel[] = {
    0xa9u, 0x02u, 0x85u, 0x00u, /* LDA #$02; STA VSYNC */
    0xa2u, 0x03u,              /* LDX #$03 */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* STA WSYNC; DEX; BNE */
    0xa9u, 0x00u, 0x85u, 0x00u, /* LDA #$00; STA VSYNC */
    0xa5u, 0x0eu,              /* LDA $0E (unmodeled TIA read: full latch) */
    0x85u, 0x80u,              /* STA $80 (record the read) */
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x26u,              /* LDX #$26 (38) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x00u, 0x85u, 0x01u, /* LDA #$00; STA VBLANK */
    0xa2u, 0xc0u,              /* LDX #$C0 (192) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x1du,              /* LDX #$1D (29) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
};

/* Emit a setup span, a kernel span and a JMP back to the kernel head. The
 * kernel head is the first byte after the setup, so the frame loops. */
static int make_openbus_program(uint8_t *program,
                                size_t capacity,
                                size_t *length,
                                const uint8_t *setup,
                                size_t setup_length,
                                const uint8_t *kernel,
                                size_t kernel_length)
{
    uint8_t jump[3];
    size_t kernel_offset;
    uint16_t target;

    if (!emit_bytes(program, capacity, length, setup, setup_length)) {
        return 0;
    }
    kernel_offset = *length;
    if (!emit_bytes(program, capacity, length, kernel, kernel_length)) {
        return 0;
    }
    if (kernel_offset > 0xffffu - 0xf000u) {
        return 0;
    }
    target = (uint16_t)(0xf000u + kernel_offset);
    jump[0] = 0x4cu;
    jump[1] = (uint8_t)(target & 0xffu);
    jump[2] = (uint8_t)(target >> 8u);
    return emit_bytes(program, capacity, length, jump, sizeof(jump));
}

size_t twx_fixture_build_openbus_frame(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_program(program, sizeof(program), &length,
                              frame_probe_setup, sizeof(frame_probe_setup),
                              openbus_frame_kernel,
                              sizeof(openbus_frame_kernel))) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

/* The "openbus-input" guest re-samples SWCHA $0280 and INPT4 $000C once per
 * frame and then paints the frame-probe playfield. It disables input latching,
 * configures the console switches as inputs and advances a frame counter, so
 * the guest reads the real input ports every frame. The visible region is the
 * fixed COLUPF $3E / COLUBK $00 / PF0 $10 picture, so the distinct-code and
 * non-background counters do not depend on the sampled value and the neutral
 * and scheduled passes agree: the neutral pass is non-uniform and the loop
 * reaches the call cap. The expected rung is derived from that schedule. */
static const uint8_t openbus_input_setup[] = {
    0xa9u, 0x00u, 0x85u, 0x01u,       /* LDA #$00; STA VBLANK (disable latches) */
    0xa9u, 0x00u, 0x8du, 0x83u, 0x02u, /* LDA #$00; STA $0283 (DDRB inputs) */
    0xa9u, 0xa5u, 0x85u, 0x8au,       /* LDA #$A5; STA $8A (boot sentinel) */
    0xa9u, 0x00u, 0x85u, 0x8bu,       /* LDA #$00; STA $8B (frame counter) */
    0xa9u, 0x3eu, 0x85u, 0x08u,       /* LDA #$3E; STA COLUPF */
    0xa9u, 0x00u, 0x85u, 0x09u,       /* LDA #$00; STA COLUBK */
    0xa9u, 0x00u, 0x85u, 0x0au,       /* LDA #$00; STA CTRLPF (repeat) */
    0xa9u, 0x10u, 0x85u, 0x0du,       /* LDA #$10; STA PF0 (leftmost four bits) */
    0xa9u, 0x00u, 0x85u, 0x0eu,       /* LDA #$00; STA PF1 */
    0xa9u, 0x00u, 0x85u, 0x0fu        /* LDA #$00; STA PF2 */
};
static const uint8_t openbus_input_sample[] = {
    0xadu, 0x80u, 0x02u, 0x85u, 0x80u, /* LDA $0280; STA $80 (SWCHA) */
    0xadu, 0x0cu, 0x00u, 0x85u, 0x81u, /* LDA $000C; STA $81 (INPT4) */
    0xe6u, 0x8bu                       /* INC $8B (frame counter) */
};

static int make_openbus_input_program(uint8_t *program,
                                      size_t capacity,
                                      size_t *length)
{
    uint8_t jump[3];
    size_t sample_offset;
    uint16_t target;

    if (!emit_bytes(program, capacity, length, openbus_input_setup,
                    sizeof(openbus_input_setup))) {
        return 0;
    }
    sample_offset = *length;
    if (!emit_bytes(program, capacity, length, openbus_input_sample,
                    sizeof(openbus_input_sample))) {
        return 0;
    }
    if (!emit_bytes(program, capacity, length, frame_probe_kernel,
                    sizeof(frame_probe_kernel))) {
        return 0;
    }
    if (sample_offset > 0xffffu - 0xf000u) {
        return 0;
    }
    target = (uint16_t)(0xf000u + sample_offset);
    jump[0] = 0x4cu;
    jump[1] = (uint8_t)(target & 0xffu);
    jump[2] = (uint8_t)(target >> 8u);
    return emit_bytes(program, capacity, length, jump, sizeof(jump));
}

size_t twx_fixture_build_openbus_input(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_input_program(program, sizeof(program), &length)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

/* The "openbus-rmw-frame" guest runs a VSYNC frame loop whose body performs one
 * read-modify-write on a bus-visible RIOT RAM location (`INC $80`: the read of
 * $0080, then the old write and the new write) and paints the frame-probe
 * playfield. The playfield gives two codes, so the neutral pass is non-uniform
 * and the loop reaches the call cap. The write-latch and RMW order themselves
 * are asserted in the open-bus unit lane and TWX_TEST_TRACE, not from this
 * snapshot. */
static const uint8_t openbus_rmw_frame_kernel[] = {
    0xa9u, 0x02u, 0x85u, 0x00u, /* LDA #$02; STA VSYNC */
    0xa2u, 0x03u,              /* LDX #$03 */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* STA WSYNC; DEX; BNE */
    0xa9u, 0x00u, 0x85u, 0x00u, /* LDA #$00; STA VSYNC */
    0xe6u, 0x80u,              /* INC $80 (RMW on bus-visible RIOT RAM) */
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x26u,              /* LDX #$26 (38) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x00u, 0x85u, 0x01u, /* LDA #$00; STA VBLANK */
    0xa2u, 0xc0u,              /* LDX #$C0 (192) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x1du,              /* LDX #$1D (29) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
};

size_t twx_fixture_build_openbus_rmw_frame(uint8_t *destination,
                                           size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_program(program, sizeof(program), &length,
                              frame_probe_setup, sizeof(frame_probe_setup),
                              openbus_rmw_frame_kernel,
                              sizeof(openbus_rmw_frame_kernel))) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

/* The "openbus-audio" guest prepends the audible AUDC0 $04 / AUDF0 $1F /
 * AUDV0 $0F writes to the frame-probe playfield and performs one unmodeled TIA
 * read (`LDA $0E`) before the frame loop. The audible schedule raises
 * audio_batches above zero and the playfield gives two codes, so the neutral
 * pass reaches the audio rung at the call cap. The expected rung is derived
 * from the schedule, never from a run. */
static const uint8_t openbus_audio_setup[] = {
    0xa9u, 0x04u, 0x85u, 0x15u, /* LDA #$04; STA AUDC0 */
    0xa9u, 0x1fu, 0x85u, 0x17u, /* LDA #$1F; STA AUDF0 (31) */
    0xa9u, 0x0fu, 0x85u, 0x19u, /* LDA #$0F; STA AUDV0 (15) */
    0xa9u, 0x3eu, 0x85u, 0x08u, /* LDA #$3E; STA COLUPF */
    0xa9u, 0x00u, 0x85u, 0x09u, /* LDA #$00; STA COLUBK */
    0xa9u, 0x00u, 0x85u, 0x0au, /* LDA #$00; STA CTRLPF (repeat) */
    0xa9u, 0x10u, 0x85u, 0x0du, /* LDA #$10; STA PF0 (leftmost four bits) */
    0xa9u, 0x00u, 0x85u, 0x0eu, /* LDA #$00; STA PF1 */
    0xa9u, 0x00u, 0x85u, 0x0fu, /* LDA #$00; STA PF2 */
    0xa5u, 0x0eu, 0x85u, 0x80u  /* LDA $0E (unmodeled read); STA $80 */
};

size_t twx_fixture_build_openbus_audio(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_program(program, sizeof(program), &length,
                              openbus_audio_setup,
                              sizeof(openbus_audio_setup),
                              frame_probe_kernel,
                              sizeof(frame_probe_kernel))) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

/* The four "decode" guests are the authored sweep observations LADDER-01
 * assigns to the read-register masks, the aliases, the RIOT decode and the
 * cartridge-to-TIA-to-RIOT chain. Each one writes the COLUPF $3E / COLUBK $00 /
 * PF0 $10 playfield, performs its reads into RIOT RAM, then paints one stored
 * byte over the first 96 visible lines and a second over the last 96. The
 * playfield alone publishes two codes, so every guest is non-uniform at the
 * call cap; the exact per-address values are asserted in the open-bus unit
 * lane, not read back from this snapshot. The expected rung is derived from the
 * instruction schedule below, never from a run. */
static const uint8_t openbus_playfield_setup[] = {
    0xa9u, 0x3eu, 0x85u, 0x08u, /* LDA #$3E; STA COLUPF */
    0xa9u, 0x00u, 0x85u, 0x09u, /* LDA #$00; STA COLUBK */
    0xa9u, 0x00u, 0x85u, 0x0au, /* LDA #$00; STA CTRLPF (repeat) */
    0xa9u, 0x10u, 0x85u, 0x0du, /* LDA #$10; STA PF0 (leftmost four bits) */
    0xa9u, 0x00u, 0x85u, 0x0eu, /* LDA #$00; STA PF1 */
    0xa9u, 0x00u, 0x85u, 0x0fu  /* LDA #$00; STA PF2 */
};

/* read-register masks: $30 and $70 decode to CXM0P; the operand residue is
 * stored at $80/$81. $00 is deliberately not used. */
static const uint8_t openbus_read_mask_setup[] = {
    0xa5u, 0x30u, 0x85u, 0x80u, /* LDA $30; STA $80 */
    0xa5u, 0x70u, 0x85u, 0x81u  /* LDA $70; STA $81 */
};

/* aliases: $200E/$400E/$800E are TIA aliases and $F00E/$F03C fold to the
 * cartridge image; the five reads are stored at $80..$84. */
static const uint8_t openbus_alias_setup[] = {
    0xadu, 0x0eu, 0x20u, 0x85u, 0x80u, /* LDA $200E; STA $80 */
    0xadu, 0x0eu, 0x40u, 0x85u, 0x81u, /* LDA $400E; STA $81 */
    0xadu, 0x0eu, 0x80u, 0x85u, 0x82u, /* LDA $800E; STA $82 */
    0xadu, 0x0eu, 0xf0u, 0x85u, 0x83u, /* LDA $F00E; STA $83 */
    0xadu, 0x3cu, 0xf0u, 0x85u, 0x84u  /* LDA $F03C; STA $84 */
};

/* RIOT decode: TIM1T $42 at $0294 then the five INTIM/TIMINT aliases, stored
 * at $80..$84. */
static const uint8_t openbus_riot_decode_setup[] = {
    0xa9u, 0x42u, 0x8du, 0x94u, 0x02u, /* LDA #$42; STA $0294 (TIM1T) */
    0xadu, 0x84u, 0x02u, 0x85u, 0x80u, /* LDA $0284; STA $80 */
    0xadu, 0x86u, 0x02u, 0x85u, 0x81u, /* LDA $0286; STA $81 */
    0xadu, 0x8cu, 0x02u, 0x85u, 0x82u, /* LDA $028C; STA $82 */
    0xadu, 0x8eu, 0x02u, 0x85u, 0x83u, /* LDA $028E; STA $83 */
    0xadu, 0x94u, 0x02u, 0x85u, 0x84u  /* LDA $0294; STA $84 */
};

/* cartridge-to-TIA-to-RIOT chain: LDX #$F0; LDA $FF4C,X discards the cartridge
 * byte at $FF3C into the latch, then the final $003C INPT4 read, an explicit
 * INPT4 $000C read and an INTIM $0284 read are stored at $80..$82. */
static const uint8_t openbus_cart_chain_setup[] = {
    0xa2u, 0xf0u,                      /* LDX #$F0 */
    0xbdu, 0x4cu, 0xffu, 0x85u, 0x80u, /* LDA $FF4C,X; STA $80 */
    0xadu, 0x0cu, 0x00u, 0x85u, 0x81u, /* LDA $000C; STA $81 */
    0xadu, 0x84u, 0x02u, 0x85u, 0x82u  /* LDA $0284; STA $82 */
};

static int emit_openbus_paint_kernel(uint8_t *program,
                                     size_t capacity,
                                     size_t *length,
                                     uint8_t first_offset,
                                     uint8_t second_offset)
{
    static const uint8_t head[] = {
        0xa9u, 0x02u, 0x85u, 0x00u, /* LDA #$02; STA VSYNC */
        0xa2u, 0x03u,              /* LDX #$03 */
        0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
        0xa9u, 0x00u, 0x85u, 0x00u, /* LDA #$00; STA VSYNC */
        0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
        0xa2u, 0x26u,              /* LDX #$26 (38) */
        0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
        0xa9u, 0x00u, 0x85u, 0x01u  /* LDA #$00; STA VBLANK */
    };
    static const uint8_t tail[] = {
        0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
        0xa2u, 0x1du,              /* LDX #$1D (29) */
        0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
    };
    const uint8_t first_region[] = {
        0xa5u, first_offset, 0x0au, 0x85u, 0x09u, /* LDA first; ASL A; STA COLUBK */
        0xa2u, 0x60u,                            /* LDX #$60 (96) */
        0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
    };
    const uint8_t second_region[] = {
        0xa5u, second_offset, 0x0au, 0x85u, 0x09u,
        0xa2u, 0x60u,
        0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
    };

    return emit_bytes(program, capacity, length, head, sizeof(head)) &&
           emit_bytes(program, capacity, length, first_region,
                      sizeof(first_region)) &&
           emit_bytes(program, capacity, length, second_region,
                      sizeof(second_region)) &&
           emit_bytes(program, capacity, length, tail, sizeof(tail));
}

static int make_openbus_decode_program(uint8_t *program,
                                       size_t capacity,
                                       size_t *length,
                                       const uint8_t *setup,
                                       size_t setup_length,
                                       uint8_t first_offset,
                                       uint8_t second_offset)
{
    uint8_t jump[3];
    size_t kernel_offset;
    uint16_t target;

    if (!emit_bytes(program, capacity, length, openbus_playfield_setup,
                    sizeof(openbus_playfield_setup)) ||
        !emit_bytes(program, capacity, length, setup, setup_length)) {
        return 0;
    }
    kernel_offset = *length;
    if (!emit_openbus_paint_kernel(program, capacity, length, first_offset,
                                   second_offset)) {
        return 0;
    }
    if (kernel_offset > 0xffffu - 0xf000u) {
        return 0;
    }
    target = (uint16_t)(0xf000u + kernel_offset);
    jump[0] = 0x4cu;
    jump[1] = (uint8_t)(target & 0xffu);
    jump[2] = (uint8_t)(target >> 8u);
    return emit_bytes(program, capacity, length, jump, sizeof(jump));
}

size_t twx_fixture_build_openbus_read_mask(uint8_t *destination,
                                           size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_decode_program(program, sizeof(program), &length,
                                     openbus_read_mask_setup,
                                     sizeof(openbus_read_mask_setup),
                                     0x80u, 0x81u)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

size_t twx_fixture_build_openbus_alias(uint8_t *destination, size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_decode_program(program, sizeof(program), &length,
                                     openbus_alias_setup,
                                     sizeof(openbus_alias_setup),
                                     0x80u, 0x83u)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

size_t twx_fixture_build_openbus_riot_decode(uint8_t *destination,
                                             size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_decode_program(program, sizeof(program), &length,
                                     openbus_riot_decode_setup,
                                     sizeof(openbus_riot_decode_setup),
                                     0x80u, 0x84u)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

size_t twx_fixture_build_openbus_cart_chain(uint8_t *destination,
                                            size_t capacity)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;

    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_openbus_decode_program(program, sizeof(program), &length,
                                     openbus_cart_chain_setup,
                                     sizeof(openbus_cart_chain_setup),
                                     0x80u, 0x81u)) {
        return 0u;
    }
    return build_frame_image(destination, capacity, program, length,
                             frame_probe_reset_vector);
}

typedef struct twx_stack_fragment {
    const uint8_t *bytes;
    size_t offset;
    size_t length;
} twx_stack_fragment;

/* Object probe: a project-authored 4 KiB unbanked guest that drives every
 * required TIA object family through public state and records the results in
 * RIOT RAM $80-$9F plus the $A0 completion marker.
 *
 * Every byte below is authored here. No assembler output and no emulator
 * output contributes to the image. The observation schedule is line-scripted:
 * each script begins with a zero-page STA WSYNC; after the release at the next
 * line's H=0 edge the j-th post-release CPU cycle completes at H=3*(j-1), so a
 * store's write commits on its last cycle. Blank-armed RESP/RESM/RESBL writes
 * therefore land at x=3 (player) and x=2 (missile/ball); two early HMOVEs
 * (HMM0=$80) move M0 right by 8 clocks each to x=18; the legal mid-line GRP0
 * write is padded to commit at H=75 (x=7). The frame loop then publishes a
 * stable 262-line picture (3 VSYNC + 38 VBLANK + 192 visible + 29 overscan)
 * with a single P0 block at x=3-10 in COLUP0 over the black background.
 *
 * The expected RAM cells and raw A/V anchors are authored independently in
 * tests/fixtures/tia_object_probe_expectations.h. The scripts are ordered so
 * that the header's line constants match: line 1 is the combed HMOVE line,
 * line 4 the first-pixel line, line 20 the copy line, line 64 the mid-line
 * write, line 85 normal priority, line 86 PFP, line 88 score, line 89 marker.
 */
static const uint8_t op_setup[] = {
    0xa9u, 0x1eu, 0x85u, 0x06u, /* LDA #$1E; STA COLUP0 */
    0xa9u, 0x2eu, 0x85u, 0x07u, /* LDA #$2E; STA COLUP1 */
    0xa9u, 0x3eu, 0x85u, 0x08u, /* LDA #$3E; STA COLUPF */
    0xa9u, 0x00u, 0x85u, 0x09u, /* LDA #$00; STA COLUBK */
    0xa9u, 0x80u, 0x85u, 0x22u, /* LDA #$80; STA HMM0 */
    0xa9u, 0x02u, 0x85u, 0x1du, /* LDA #$02; STA ENAM0 */
    0xa9u, 0x00u, 0x85u, 0x1bu, /* LDA #$00; STA GRP0 */
    0x85u, 0x1cu,              /* STA GRP1 */
    0x85u, 0x04u,              /* STA NUSIZ0 */
    0x85u, 0x05u,              /* STA NUSIZ1 */
    0x85u, 0x0au,              /* STA CTRLPF */
    0x85u, 0x0du,              /* STA PF0 */
    0x85u, 0x0eu,              /* STA PF1 */
    0x85u, 0x0fu,              /* STA PF2 */
    0x85u, 0x01u               /* STA VBLANK */
};
static const uint8_t op_s1[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x12u, 0x85u, 0x2au
};
static const uint8_t op_s2[] = {0x85u, 0x02u, 0x85u, 0x2au};
static const uint8_t op_s3[] = {
    0x85u, 0x02u, 0xa9u, 0xffu, 0x85u, 0x1bu
};
static const uint8_t op_copy_line[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x1du, 0xa9u, 0x01u, 0x85u, 0x04u,
    0x85u, 0x10u
};
static const uint8_t op_a0[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x00u, 0x85u, 0x1du, 0xa9u, 0x80u,
    0x85u, 0x1bu, 0x85u, 0x1cu
};
static const uint8_t op_a1[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x04u, 0x85u, 0x05u, 0x85u, 0x0cu
};
static const uint8_t op_a2[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x00u, 0x85u, 0x0bu, 0x85u, 0x10u,
    0x85u, 0x11u
};
static const uint8_t op_a3[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x08u, 0x85u, 0x0bu, 0x85u, 0x10u,
    0x85u, 0x11u
};
static const uint8_t op_read_cxppmm[] = {0x85u, 0x02u, 0xa5u, 0x37u, 0x85u};
static const uint8_t op_v0[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x00u, 0x85u, 0x1bu, 0x85u, 0x1cu,
    0x85u, 0x26u, 0x85u, 0x1du, 0x85u, 0x0bu, 0x85u, 0x0cu
};
static const uint8_t op_v1[] = {
    0x85u, 0x02u, 0xa9u, 0x30u, 0x85u, 0x0au, 0xa9u, 0x02u, 0x85u, 0x1fu,
    0xa9u, 0x01u, 0x85u, 0x26u
};
static const uint8_t op_v2[] = {
    0x85u, 0x02u, 0xa9u, 0xffu, 0x85u, 0x1cu, 0x85u, 0x10u, 0x85u, 0x11u
};
static const uint8_t op_read_cxp1fb[] = {0x85u, 0x02u, 0xa5u, 0x33u, 0x85u};
static const uint8_t op_v4[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x1bu
};
static const uint8_t op_v6[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x00u, 0x85u, 0x26u, 0x85u, 0x1bu,
    0x85u, 0x1cu, 0xa9u, 0x01u, 0x85u, 0x25u
};
static const uint8_t op_v7[] = {
    0x85u, 0x02u, 0xa9u, 0xffu, 0x85u, 0x1bu, 0x85u, 0x10u, 0x85u, 0x11u
};
static const uint8_t op_read_cxp0fb[] = {0x85u, 0x02u, 0xa5u, 0x32u, 0x85u};
static const uint8_t op_v9[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x1cu
};
static const uint8_t op_v14[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x1cu
};
static const uint8_t op_v11[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x01u, 0x85u, 0x27u, 0xa9u, 0x00u,
    0x85u, 0x25u, 0x85u, 0x1fu, 0x85u, 0x1bu, 0x85u, 0x1cu
};
static const uint8_t op_v12[] = {
    0x85u, 0x02u, 0xa9u, 0x02u, 0x85u, 0x1fu, 0xa9u, 0xffu, 0x85u, 0x1bu,
    0x85u, 0x10u, 0x85u, 0x11u
};
static const uint8_t op_w0[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x27u, 0x85u, 0x1fu, 0x85u, 0x1bu,
    0x85u, 0x1cu, 0x85u, 0x0du
};
static const uint8_t op_w1[] = {
    0x85u, 0x02u, 0xa9u, 0x40u, 0x85u, 0x0eu, 0xa9u, 0x00u, 0x85u, 0x0fu,
    0x85u, 0x0bu
};
static const uint8_t op_w2[] = {
    0x85u, 0x02u, 0x85u, 0x0cu, 0xa9u, 0x02u, 0x85u, 0x1du, 0xa9u, 0x00u,
    0x85u, 0x1eu
};
static const uint8_t op_read_cxm0fb[] = {0x85u, 0x02u, 0xa5u, 0x34u, 0x85u};
static const uint8_t op_b0[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x0eu, 0xa9u, 0x20u, 0x85u, 0x0du,
    0xa9u, 0x00u, 0x85u, 0x1du, 0x85u, 0x1eu, 0xa9u, 0x02u, 0x85u, 0x1fu
};
static const uint8_t op_read_cxblpf[] = {0x85u, 0x02u, 0xa5u, 0x36u, 0x85u};
static const uint8_t op_m0s[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x1bu, 0x85u, 0x0eu, 0xa9u, 0x40u,
    0x85u, 0x0du, 0x85u, 0x1fu
};
static const uint8_t op_m0w[] = {
    0x85u, 0x02u, 0x85u, 0x10u,
    0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau,
    0xa9u, 0xffu, 0x85u, 0x1bu
};
static const uint8_t op_m1s[] = {
    0x85u, 0x02u, 0xa9u, 0xffu, 0x85u, 0x1bu, 0xa9u, 0x00u, 0x85u, 0x0eu,
    0xa9u, 0x20u, 0x85u, 0x0du
};
static const uint8_t op_m1w[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0x85u, 0x10u,
    0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau,
    0xa5u, 0x80u, 0xa9u, 0x00u, 0x85u, 0x1bu
};
static const uint8_t op_h1[] = {
    0x85u, 0x02u, 0x85u, 0x2bu, 0x85u, 0x2au, 0xa9u, 0x01u, 0x85u, 0x04u
};
static const uint8_t op_h2[] = {
    0x85u, 0x02u, 0xa9u, 0x02u, 0x85u, 0x1du, 0xa9u, 0xffu, 0x85u, 0x1bu,
    0x85u, 0x10u
};
static const uint8_t op_read_cxm0p[] = {0x85u, 0x02u, 0xa5u, 0x30u, 0x85u};
static const uint8_t op_p0[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x00u, 0x85u, 0x1du, 0x85u, 0x1eu,
    0x85u, 0x04u, 0x85u, 0x05u
};
static const uint8_t op_p1[] = {
    0x85u, 0x02u, 0xa9u, 0xffu, 0x85u, 0x1bu, 0x85u, 0x1cu, 0x85u, 0x10u,
    0x85u, 0x11u
};
static const uint8_t op_m0[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x00u, 0x85u, 0x1bu, 0x85u, 0x1cu,
    0xa9u, 0x02u, 0x85u, 0x1du
};
static const uint8_t op_m1[] = {
    0x85u, 0x02u, 0x85u, 0x1eu, 0x85u, 0x12u, 0x85u, 0x13u
};
static const uint8_t op_rs0[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x02u, 0x85u, 0x28u, 0xa9u, 0x02u,
    0x85u, 0x1du, 0x85u, 0x1eu, 0x85u, 0x13u
};
static const uint8_t op_x0[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0xffu, 0x85u, 0x1bu, 0x85u, 0x1cu,
    0x85u, 0x10u, 0x85u, 0x11u
};
static const uint8_t op_x1[] = {
    0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u, 0x00u, 0x85u, 0x1bu, 0x85u, 0x1cu
};
static const uint8_t op_z0[] = {0x85u, 0x02u, 0x85u, 0x2cu};
static const uint8_t op_nrm[] = {
    0x85u, 0x02u, 0xa9u, 0x00u, 0x85u, 0x0au, 0x85u, 0x0du, 0xa9u, 0xffu,
    0x85u, 0x1bu, 0x85u, 0x1cu
};
static const uint8_t op_pfp[] = {
    0x85u, 0x02u, 0xa9u, 0x04u, 0x85u, 0x0au, 0xa9u, 0x10u, 0x85u, 0x0du
};
static const uint8_t op_score_setup[] = {
    0x85u, 0x02u, 0xa9u, 0x02u, 0x85u, 0x0au, 0xa9u, 0x10u, 0x85u, 0x0du
};
static const uint8_t op_score_pos[] = {0x85u, 0x02u, 0x85u, 0x10u, 0x85u, 0x11u};
static const uint8_t op_marker[] = {
    0x85u, 0x02u, 0xa9u, 0xa5u, 0x85u, 0xa0u
};
static const uint8_t op_picture_setup[] = {
    0xa9u, 0xffu, 0x85u, 0x1bu, /* LDA #$FF; STA GRP0 */
    0xa9u, 0x00u,              /* LDA #$00 */
    0x85u, 0x1cu,              /* STA GRP1 */
    0x85u, 0x0du,              /* STA PF0 */
    0x85u, 0x0eu,              /* STA PF1 */
    0x85u, 0x0fu,              /* STA PF2 */
    0x85u, 0x0au,              /* STA CTRLPF */
    0x85u, 0x04u,              /* STA NUSIZ0 */
    0x85u, 0x05u,              /* STA NUSIZ1 */
    0x85u, 0x1du,              /* STA ENAM0 */
    0x85u, 0x1eu,              /* STA ENAM1 */
    0x85u, 0x12u,              /* STA RESM0 */
    0x85u, 0x13u,              /* STA RESM1 */
    0x85u, 0x28u,              /* STA RESMP0 */
    0x85u, 0x29u,              /* STA RESMP1 */
    0x85u, 0x0bu,              /* STA REFP0 */
    0x85u, 0x0cu,              /* STA REFP1 */
    0x85u, 0x25u,              /* STA VDELP0 */
    0x85u, 0x26u,              /* STA VDELP1 */
    0x85u, 0x27u,              /* STA VDELBL */
    0x85u, 0x01u               /* STA VBLANK */
};
static const uint8_t object_probe_reset_vector[] = {0x00u, 0xf0u};
/* The 4 KiB unbanked object probe uses the same bounded fragment contract as
 * the edge image: subtraction-based bounds checks against the vector bytes,
 * half-open overlap checks, an $EA fill, fragment copies, and the reset vector
 * written last. The guest is authored, not assembled or captured. */
static int make_object_probe_image(uint8_t image[TWX_FIXTURE_ROM_SIZE])
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    size_t length = 0u;
    size_t frame_offset;
    size_t index;
    size_t other;
    twx_stack_fragment fragments[1];

#define OP_EMIT(bytes) \
    do { \
        if (!emit_bytes(program, sizeof(program), &length, (bytes), \
                        sizeof(bytes))) { \
            return 0; \
        } \
    } while (0)
#define OP_EMIT_READ(base, address) \
    do { \
        uint8_t op_read_address[1] = {(uint8_t)(address)}; \
        OP_EMIT(base); \
        OP_EMIT(op_read_address); \
    } while (0)

    OP_EMIT(op_setup);
    OP_EMIT(op_s1);
    OP_EMIT(op_s2);
    OP_EMIT(op_s3);
    for (index = 0u; index < 8u; index++) {
        uint8_t nusiz_setup[10] = {
            0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u,
            (uint8_t)(0x10u | index), 0x85u, 0x04u, 0x85u, 0x10u
        };
        uint8_t nusiz_read[6] = {
            0x85u, 0x02u, 0xa5u, 0x30u, 0x85u,
            (uint8_t)(0x80u + index)
        };
        OP_EMIT(nusiz_setup);
        OP_EMIT(nusiz_read);
    }
    OP_EMIT(op_copy_line);
    OP_EMIT(op_a0);
    OP_EMIT(op_a1);
    OP_EMIT(op_a2);
    OP_EMIT_READ(op_read_cxppmm, 0x88u);
    OP_EMIT(op_a3);
    OP_EMIT_READ(op_read_cxppmm, 0x89u);
    OP_EMIT(op_v0);
    OP_EMIT(op_v1);
    OP_EMIT(op_v2);
    OP_EMIT_READ(op_read_cxp1fb, 0x8au);
    OP_EMIT(op_v4);
    OP_EMIT_READ(op_read_cxp1fb, 0x8bu);
    OP_EMIT(op_v6);
    OP_EMIT(op_v7);
    OP_EMIT_READ(op_read_cxp0fb, 0x8cu);
    OP_EMIT(op_v9);
    OP_EMIT_READ(op_read_cxp0fb, 0x8du);
    OP_EMIT(op_v11);
    OP_EMIT(op_v12);
    OP_EMIT_READ(op_read_cxp0fb, 0x8eu);
    OP_EMIT(op_v14);
    OP_EMIT_READ(op_read_cxp0fb, 0x8fu);
    OP_EMIT(op_w0);
    OP_EMIT(op_w1);
    OP_EMIT(op_w2);
    for (index = 0u; index < 4u; index++) {
        uint8_t missile_width[8] = {
            0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u,
            (uint8_t)(index << 4), 0x85u, 0x04u
        };
        OP_EMIT(missile_width);
        OP_EMIT_READ(op_read_cxm0fb, 0x90u + index);
    }
    OP_EMIT(op_b0);
    for (index = 0u; index < 4u; index++) {
        uint8_t ball_width[10] = {
            0x85u, 0x02u, 0x85u, 0x2cu, 0xa9u,
            (uint8_t)(index << 4), 0x85u, 0x0au, 0x85u, 0x14u
        };
        OP_EMIT(ball_width);
        OP_EMIT_READ(op_read_cxblpf, 0x94u + index);
    }
    OP_EMIT(op_m0s);
    OP_EMIT(op_m0w);
    OP_EMIT_READ(op_read_cxp0fb, 0x98u);
    OP_EMIT(op_m1s);
    OP_EMIT(op_m1w);
    OP_EMIT_READ(op_read_cxp0fb, 0x99u);
    OP_EMIT(op_h1);
    OP_EMIT(op_h2);
    OP_EMIT_READ(op_read_cxm0p, 0x9au);
    OP_EMIT(op_p0);
    OP_EMIT(op_p1);
    OP_EMIT_READ(op_read_cxppmm, 0x9bu);
    OP_EMIT(op_m0);
    OP_EMIT(op_m1);
    OP_EMIT_READ(op_read_cxppmm, 0x9cu);
    OP_EMIT(op_rs0);
    OP_EMIT_READ(op_read_cxppmm, 0x9du);
    OP_EMIT(op_x0);
    OP_EMIT(op_x1);
    OP_EMIT_READ(op_read_cxppmm, 0x9eu);
    OP_EMIT(op_z0);
    OP_EMIT_READ(op_read_cxm0p, 0x9fu);
    OP_EMIT(op_nrm);
    OP_EMIT(op_pfp);
    OP_EMIT(op_score_setup);
    OP_EMIT(op_score_pos);
    OP_EMIT(op_marker);
    OP_EMIT(op_picture_setup);

    /* Stable 262-line frame: 3 VSYNC + 38 VBLANK + 192 visible + 29
     * overscan. Every visible line re-arms P0 at x=3 so the single P0 block
     * at x=3-10 in COLUP0 is reproduced on all 192 rows. */
    frame_offset = length;
    {
        static const uint8_t frame_head[] = {
            0xa9u, 0x02u, 0x85u, 0x00u, /* LDA #$02; STA VSYNC */
            0xa2u, 0x03u,              /* LDX #$03 */
            0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* STA WSYNC; DEX; BNE */
            0xa9u, 0x00u, 0x85u, 0x00u, /* LDA #$00; STA VSYNC */
            0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
            0xa2u, 0x26u,              /* LDX #$26 (38) */
            0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
            0xa9u, 0x00u, 0x85u, 0x01u, /* LDA #$00; STA VBLANK */
            0xa2u, 0xc0u,              /* LDX #$C0 (192) */
            0x85u, 0x02u, 0x85u, 0x10u, 0xcau, 0xd0u, 0xf9u,
            0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
            0xa2u, 0x1du,              /* LDX #$1D (29) */
            0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
        };
        uint8_t jump[3];
        const uint16_t target = (uint16_t)(0xf000u + frame_offset);

        OP_EMIT(frame_head);
        jump[0] = 0x4cu;
        jump[1] = (uint8_t)(target & 0xffu);
        jump[2] = (uint8_t)(target >> 8);
        OP_EMIT(jump);
    }
#undef OP_EMIT_READ
#undef OP_EMIT

    if (length == 0u || length > 0xffcu) {
        return 0;
    }
    fragments[0].bytes = program;
    fragments[0].offset = 0x000u;
    fragments[0].length = length;
    for (index = 0u; index < 1u; index++) {
        if (fragments[index].bytes == NULL || fragments[index].length == 0u ||
            fragments[index].offset >= 0xffcu ||
            fragments[index].length > 0xffcu - fragments[index].offset) {
            return 0;
        }
        for (other = index + 1u; other < 1u; other++) {
            if (fragments[index].offset <
                    fragments[other].offset + fragments[other].length &&
                fragments[other].offset <
                    fragments[index].offset + fragments[index].length) {
                return 0;
            }
        }
    }
    (void)memset(image, 0xeau, TWX_FIXTURE_ROM_SIZE);
    (void)memcpy(image + fragments[0].offset, fragments[0].bytes,
                 fragments[0].length);
    (void)memcpy(image + 0xffcu, object_probe_reset_vector,
                 sizeof(object_probe_reset_vector));
    return 1;
}

size_t twx_fixture_build_object_probe(uint8_t *destination, size_t capacity)
{
    if (destination == NULL || capacity < TWX_FIXTURE_ROM_SIZE) {
        return 0u;
    }
    if (!make_object_probe_image(destination)) {
        return 0u;
    }
    return TWX_FIXTURE_ROM_SIZE;
}

#ifndef TWX_FIXTURE_NO_MAIN
/* Stack and subroutine guest (variant "stack"). Every byte is authored by hand
 * from the MOS MCS6500 opcode table; no assembler output is used. Addresses
 * are CPU addresses; image offset equals address minus $F000. The expected
 * RIOT RAM is derived independently in stack_guest_expectations.h.
 *
 * Main (offset 0x000):
 *   F000: A2 FF       LDX #$FF
 *   F002: 9A          TXS
 *   F003: A9 12       LDA #$12
 *   F005: 20 00 F1    JSR $F100
 *   F008: 20 10 F1    JSR $F110
 *   F00B: 38          SEC
 *   F00C: F8          SED
 *   F00D: 08          PHP
 *   F00E: 18          CLC
 *   F00F: D8          CLD
 *   F010: A9 00       LDA #$00
 *   F012: 28          PLP
 *   F013: 08          PHP
 *   F014: 68          PLA
 *   F015: 85 83       STA $83
 *   F017: D8          CLD
 *   F018: A9 77       LDA #$77
 *   F01A: 00          BRK
 *   F01B: EA          padding byte skipped by the BRK return address
 *   F01C: A9 F3       LDA #$F3      ; forged RTI frame: PCH
 *   F01E: 48          PHA
 *   F01F: A9 30       LDA #$30      ; PCL
 *   F021: 48          PHA
 *   F022: A9 C3       LDA #$C3      ; status
 *   F024: 48          PHA
 *   F025: 40          RTI
 * sub_double (offset 0x100):
 *   F100: 0A          ASL A
 *   F101: 85 80       STA $80
 *   F103: 60          RTS
 * sub_nest (offset 0x110):
 *   F110: 48          PHA
 *   F111: 20 00 F1    JSR $F100
 *   F114: 85 81       STA $81
 *   F116: 68          PLA
 *   F117: 85 82       STA $82
 *   F119: 60          RTS
 * BRK/IRQ handler (offset 0x200):
 *   F200: BA          TSX
 *   F201: BD 01 01    LDA $0101,X
 *   F204: 85 84       STA $84
 *   F206: BD 02 01    LDA $0102,X
 *   F209: 85 85       STA $85
 *   F20B: BD 03 01    LDA $0103,X
 *   F20E: 85 86       STA $86
 *   F210: A9 A5       LDA #$A5
 *   F212: 85 89       STA $89
 *   F214: 40          RTI
 * Forged-RTI target (offset 0x330):
 *   F330: 08          PHP
 *   F331: 68          PLA
 *   F332: 85 87       STA $87
 *   F334: A9 40       LDA #$40
 *   F336: 85 90       STA $90
 *   F338: A9 F3       LDA #$F3
 *   F33A: 85 91       STA $91
 *   F33C: 6C 90 00    JMP ($0090)   ; to $F340
 * Indirect-load section (offset 0x340):
 *   F340: A9 80       LDA #$80
 *   F342: 85 92       STA $92
 *   F344: A9 F3       LDA #$F3
 *   F346: 85 93       STA $93       ; pointer $F380
 *   F348: A0 02       LDY #$02
 *   F34A: B1 92       LDA ($92),Y
 *   F34C: 85 94       STA $94
 *   F34E: A0 80       LDY #$80
 *   F350: B1 92       LDA ($92),Y   ; page crossing
 *   F352: 85 96       STA $96
 *   F354: A2 02       LDX #$02
 *   F356: A1 90       LDA ($90,X)
 *   F358: 85 95       STA $95
 *   F35A: A9 5A       LDA #$5A
 *   F35C: 85 88       STA $88       ; marker, RIOT RAM offset 0x08
 *   F35E: 4C 5E F3    JMP $F35E
 * Data: F380: C6 7D 2B 9E, F400: 5C.
 * Vectors: FFFC: 00 F0 (reset $F000); FFFE: 00 F2 (IRQ/BRK $F200).
 */

static const uint8_t stack_main[] = {
    0xa2u, 0xffu, 0x9au, 0xa9u, 0x12u, 0x20u, 0x00u, 0xf1u,
    0x20u, 0x10u, 0xf1u, 0x38u, 0xf8u, 0x08u, 0x18u, 0xd8u,
    0xa9u, 0x00u, 0x28u, 0x08u, 0x68u, 0x85u, 0x83u, 0xd8u,
    0xa9u, 0x77u, 0x00u, 0xeau, 0xa9u, 0xf3u, 0x48u, 0xa9u,
    0x30u, 0x48u, 0xa9u, 0xc3u, 0x48u, 0x40u
};
static const uint8_t stack_sub_double[] = {0x0au, 0x85u, 0x80u, 0x60u};
static const uint8_t stack_sub_nest[] = {
    0x48u, 0x20u, 0x00u, 0xf1u, 0x85u, 0x81u, 0x68u, 0x85u, 0x82u, 0x60u
};
static const uint8_t stack_handler[] = {
    0xbau, 0xbdu, 0x01u, 0x01u, 0x85u, 0x84u, 0xbdu, 0x02u, 0x01u,
    0x85u, 0x85u, 0xbdu, 0x03u, 0x01u, 0x85u, 0x86u, 0xa9u, 0xa5u,
    0x85u, 0x89u, 0x40u
};
static const uint8_t stack_forged_target[] = {
    0x08u, 0x68u, 0x85u, 0x87u, 0xa9u, 0x40u, 0x85u, 0x90u,
    0xa9u, 0xf3u, 0x85u, 0x91u, 0x6cu, 0x90u, 0x00u
};
static const uint8_t stack_indirect[] = {
    0xa9u, 0x80u, 0x85u, 0x92u, 0xa9u, 0xf3u, 0x85u, 0x93u,
    0xa0u, 0x02u, 0xb1u, 0x92u, 0x85u, 0x94u, 0xa0u, 0x80u,
    0xb1u, 0x92u, 0x85u, 0x96u, 0xa2u, 0x02u, 0xa1u, 0x90u,
    0x85u, 0x95u, 0xa9u, 0x5au, 0x85u, 0x88u, 0x4cu, 0x5eu, 0xf3u
};
static const uint8_t stack_data_a[] = {0xc6u, 0x7du, 0x2bu, 0x9eu};
static const uint8_t stack_data_b[] = {0x5cu};
static const uint8_t stack_reset_vector[] = {0x00u, 0xf0u};
static const uint8_t stack_irq_vector[] = {0x00u, 0xf2u};

/* Fragments are bound-checked against the vector bytes and overlap-checked
 * before any copy; the vectors are written last. */
static int make_stack_image(uint8_t image[TWX_FIXTURE_ROM_SIZE])
{
    static const twx_stack_fragment fragments[] = {
        {stack_main, 0x000u, sizeof(stack_main)},
        {stack_sub_double, 0x100u, sizeof(stack_sub_double)},
        {stack_sub_nest, 0x110u, sizeof(stack_sub_nest)},
        {stack_handler, 0x200u, sizeof(stack_handler)},
        {stack_forged_target, 0x330u, sizeof(stack_forged_target)},
        {stack_indirect, 0x340u, sizeof(stack_indirect)},
        {stack_data_a, 0x380u, sizeof(stack_data_a)},
        {stack_data_b, 0x400u, sizeof(stack_data_b)}
    };
    const size_t count = sizeof(fragments) / sizeof(fragments[0]);
    size_t index;
    size_t other;

    for (index = 0u; index < count; index++) {
        if (fragments[index].bytes == NULL || fragments[index].length == 0u ||
            fragments[index].offset >= 0xffcu ||
            fragments[index].length > 0xffcu - fragments[index].offset) {
            return 0;
        }
        for (other = index + 1u; other < count; other++) {
            if (fragments[index].offset <
                    fragments[other].offset + fragments[other].length &&
                fragments[other].offset <
                    fragments[index].offset + fragments[index].length) {
                return 0;
            }
        }
    }
    (void)memset(image, 0xeau, TWX_FIXTURE_ROM_SIZE);
    for (index = 0u; index < count; index++) {
        (void)memcpy(image + fragments[index].offset, fragments[index].bytes,
                     fragments[index].length);
    }
    (void)memcpy(image + 0xffcu, stack_reset_vector,
                 sizeof(stack_reset_vector));
    (void)memcpy(image + 0xffeu, stack_irq_vector, sizeof(stack_irq_vector));
    return 1;
}

/* Edge-opcode guest (variant "edge"). Every byte is authored by hand from the
 * MOS MCS6500 opcode table; no assembler output is used. Image offset equals
 * address minus $F000. The expected RIOT RAM is derived independently in
 * edge_guest_expectations.h, and the arrays below transcribe the trace in
 * that header. The first byte (CLD, $D8) is also the wrapped high byte of the
 * JMP ($30FF) pointer: the jump lands on $D840, image offset $840.
 */
static const uint8_t edge_main[] = {
    0xd8u,                    /* F000 CLD */
    0xa2u, 0xffu,             /* F001 LDX #$FF */
    0x9au,                    /* F003 TXS */
    0xa0u, 0x3du,             /* F004 LDY #$3D */
    0x98u,                    /* F006 TYA */
    0x85u, 0x96u,             /* F007 STA $96 */
    0x58u,                    /* F009 CLI */
    0x08u,                    /* F00A PHP */
    0x68u,                    /* F00B PLA */
    0x85u, 0x82u,             /* F00C STA $82 */
    0xa9u, 0x50u,             /* F00E LDA #$50 */
    0x18u,                    /* F010 CLC */
    0x69u, 0x50u,             /* F011 ADC #$50 */
    0x08u,                    /* F013 PHP */
    0x68u,                    /* F014 PLA */
    0x85u, 0x83u,             /* F015 STA $83 */
    0xb8u,                    /* F017 CLV */
    0x08u,                    /* F018 PHP */
    0x68u,                    /* F019 PLA */
    0x85u, 0x84u,             /* F01A STA $84 */
    0xf8u,                    /* F01C SED */
    0xa9u, 0x58u,             /* F01D LDA #$58 */
    0x18u,                    /* F01F CLC */
    0x6du, 0xc0u, 0xf3u,      /* F020 ADC $F3C0 */
    0x85u, 0x85u,             /* F023 STA $85 */
    0xa9u, 0x00u,             /* F025 LDA #$00 */
    0x69u, 0x00u,             /* F027 ADC #$00 */
    0x85u, 0x86u,             /* F029 STA $86 */
    0xd8u,                    /* F02B CLD */
    0xa9u, 0x17u,             /* F02C LDA #$17 */
    0x85u, 0x90u,             /* F02E STA $90 */
    0xa2u, 0x10u,             /* F030 LDX #$10 */
    0xa9u, 0x50u,             /* F032 LDA #$50 */
    0x38u,                    /* F034 SEC */
    0xf5u, 0x80u,             /* F035 SBC $80,X */
    0x85u, 0x87u,             /* F037 STA $87 */
    0xa0u, 0x20u,             /* F039 LDY #$20 */
    0xa9u, 0xf6u,             /* F03B LDA #$F6 */
    0x39u, 0xe0u, 0xf3u,      /* F03D AND $F3E0,Y */
    0x85u, 0x88u,             /* F040 STA $88 */
    0xa9u, 0x6bu,             /* F042 LDA #$6B */
    0x85u, 0x95u,             /* F044 STA $95 */
    0xa0u, 0x05u,             /* F046 LDY #$05 */
    0xb6u, 0x90u,             /* F048 LDX $90,Y */
    0x86u, 0x89u,             /* F04A STX $89 */
    0xa2u, 0x04u,             /* F04C LDX #$04 */
    0xbcu, 0xc4u, 0xf3u,      /* F04E LDY $F3C4,X */
    0x98u,                    /* F051 TYA */
    0x85u, 0x8au,             /* F052 STA $8A */
    0xa9u, 0x7eu,             /* F054 LDA #$7E */
    0xcdu, 0xc1u, 0xf3u,      /* F056 CMP $F3C1 */
    0x08u,                    /* F059 PHP */
    0x68u,                    /* F05A PLA */
    0x85u, 0x8bu,             /* F05B STA $8B */
    0xa2u, 0x10u,             /* F05D LDX #$10 */
    0xecu, 0xc2u, 0xf3u,      /* F05F CPX $F3C2 */
    0x08u,                    /* F062 PHP */
    0x68u,                    /* F063 PLA */
    0x85u, 0x8cu,             /* F064 STA $8C */
    0x38u,                    /* F066 SEC */
    0xa9u, 0x81u,             /* F067 LDA #$81 */
    0x2au,                    /* F069 ROL A */
    0x85u, 0x8du,             /* F06A STA $8D */
    0x2au,                    /* F06C ROL A */
    0x85u, 0x8eu,             /* F06D STA $8E */
    0x6au,                    /* F06F ROR A */
    0x85u, 0x8fu,             /* F070 STA $8F */
    0x6au,                    /* F072 ROR A */
    0x85u, 0x91u,             /* F073 STA $91 */
    0xa9u, 0xb5u,             /* F075 LDA #$B5 */
    0x85u, 0x92u,             /* F077 STA $92 */
    0x46u, 0x92u,             /* F079 LSR $92 */
    0xa5u, 0x92u,             /* F07B LDA $92 */
    0x85u, 0x93u,             /* F07D STA $93 */
    0x66u, 0x92u,             /* F07F ROR $92 */
    0xa9u, 0x0eu,             /* F081 LDA #$0E */
    0x85u, 0x80u,             /* F083 STA $80 */
    0xeeu, 0x80u, 0x01u,      /* F085 INC $0180 */
    0xa5u, 0x80u,             /* F088 LDA $80 */
    0x85u, 0x94u,             /* F08A STA $94 */
    0xa2u, 0xa0u,             /* F08C LDX #$A0 */
    0x1eu, 0xf0u, 0x00u,      /* F08E ASL $00F0,X */
    0xa9u, 0xd2u,             /* F091 LDA #$D2 */
    0xa2u, 0x05u,             /* F093 LDX #$05 */
    0x9du, 0xa0u, 0x01u,      /* F095 STA $01A0,X */
    0xa2u, 0x7cu,             /* F098 LDX #$7C */
    0xa0u, 0x03u,             /* F09A LDY #$03 */
    0x96u, 0xa0u,             /* F09C STX $A0,Y */
    0xa2u, 0x3eu,             /* F09E LDX #$3E */
    0x8eu, 0xa4u, 0x01u,      /* F0A0 STX $01A4 */
    0xa0u, 0xc5u,             /* F0A3 LDY #$C5 */
    0xa2u, 0x06u,             /* F0A5 LDX #$06 */
    0x94u, 0xa0u,             /* F0A7 STY $A0,X */
    0xa0u, 0x44u,             /* F0A9 LDY #$44 */
    0x8cu, 0xa7u, 0x01u,      /* F0AB STY $01A7 */
    0x6cu, 0xffu, 0x30u       /* F0AE JMP ($30FF) */
};
/* JMP ($30FF) pointer low byte at image offset $0FF; its high byte is read
 * from $3000, which is image offset 0 (the CLD byte $D8), so the jump goes to
 * $D840, image offset $840. */
static const uint8_t edge_pointer_low[] = {0x40u};
/* Decoy high byte at offset $100 for a CPU that does not wrap the pointer. */
static const uint8_t edge_pointer_decoy[] = {0xf3u};
/* Target of the (zp,X) pointer $3280, image offset $280. */
static const uint8_t edge_indirect_data[] = {0x9bu};
/* Decoy for AND $F3E0,Y without the page carry ($F300, offset $300). */
static const uint8_t edge_and_decoy[] = {0x0fu};
/* Parking loop at $F340 reached only by the non-wrapping pointer. */
static const uint8_t edge_wrong_path[] = {0x4cu, 0x40u, 0xf3u};
/* Operand table at $F3C0: ADC $46, CMP $7E, CPX $90, filler, then $C9 at $F3C8. */
static const uint8_t edge_operands[] = {
    0x46u, 0x7eu, 0x90u, 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0xc9u
};
/* AND $F3E0,Y with Y=$20 reads $F400 (offset $400). */
static const uint8_t edge_and_data[] = {0x3cu};
static const uint8_t edge_target[] = {
    0xa9u, 0xe1u,             /* F840 LDA #$E1 */
    0x85u, 0x98u,             /* F842 STA $98 */
    0xa9u, 0x80u,             /* F844 LDA #$80 */
    0x85u, 0x99u,             /* F846 STA $99 */
    0xa2u, 0xe0u,             /* F848 LDX #$E0 */
    0xd6u, 0xb9u,             /* F84A DEC $B9,X */
    0xa9u, 0x80u,             /* F84C LDA #$80 */
    0x85u, 0x80u,             /* F84E STA $80 */
    0xa9u, 0x32u,             /* F850 LDA #$32 */
    0x85u, 0x81u,             /* F852 STA $81 */
    0xa2u, 0xffu,             /* F854 LDX #$FF */
    0xa1u, 0x81u,             /* F856 LDA ($81,X) */
    0x85u, 0x97u,             /* F858 STA $97 */
    0xa2u, 0x80u,             /* F85A LDX #$80 */
    0x9au,                    /* F85C TXS */
    0xa9u, 0x6du,             /* F85D LDA #$6D */
    0x48u,                    /* F85F PHA */
    0xa9u, 0xa5u,             /* F860 LDA #$A5 */
    0x85u, 0xa0u,             /* F862 STA $A0 */
    0x4cu, 0x64u, 0xf8u       /* F864 JMP $F864 */
};
static const uint8_t edge_reset_vector[] = {0x00u, 0xf0u};


/* Fragments are bound-checked against the vector bytes and overlap-checked
 * before any copy; the vectors are written last. */
static int make_edge_image(uint8_t image[TWX_FIXTURE_ROM_SIZE])
{
    static const twx_stack_fragment fragments[] = {
        {edge_main, 0x000u, sizeof(edge_main)},
        {edge_pointer_low, 0x0ffu, sizeof(edge_pointer_low)},
        {edge_pointer_decoy, 0x100u, sizeof(edge_pointer_decoy)},
        {edge_indirect_data, 0x280u, sizeof(edge_indirect_data)},
        {edge_and_decoy, 0x300u, sizeof(edge_and_decoy)},
        {edge_wrong_path, 0x340u, sizeof(edge_wrong_path)},
        {edge_operands, 0x3c0u, sizeof(edge_operands)},
        {edge_and_data, 0x400u, sizeof(edge_and_data)},
        {edge_target, 0x840u, sizeof(edge_target)}
    };
    const size_t count = sizeof(fragments) / sizeof(fragments[0]);
    size_t index;
    size_t other;

    for (index = 0u; index < count; index++) {
        if (fragments[index].bytes == NULL || fragments[index].length == 0u ||
            fragments[index].offset >= 0xffcu ||
            fragments[index].length > 0xffcu - fragments[index].offset) {
            return 0;
        }
        for (other = index + 1u; other < count; other++) {
            if (fragments[index].offset <
                    fragments[other].offset + fragments[other].length &&
                fragments[other].offset <
                    fragments[index].offset + fragments[index].length) {
                return 0;
            }
        }
    }
    (void)memset(image, 0xeau, TWX_FIXTURE_ROM_SIZE);
    for (index = 0u; index < count; index++) {
        (void)memcpy(image + fragments[index].offset, fragments[index].bytes,
                     fragments[index].length);
    }
    (void)memcpy(image + 0xffcu, edge_reset_vector,
                 sizeof(edge_reset_vector));
    return 1;
}


int main(int argc, char **argv)
{
    uint8_t image[TWX_FIXTURE_MAX_IMAGE];
    size_t image_size = TWX_FIXTURE_ROM_SIZE;
    uint8_t riot_ports_program[2048];
    uint8_t riot_ports_reset_vector[2];
    uint8_t timer_program[2048];
    uint8_t timer_reset_vector[2];
    uint8_t timed_wsync_program[2048];
    uint8_t timed_wsync_reset_vector[2];
    uint8_t audio_program[TWX_FIXTURE_ROM_SIZE];
    uint8_t audio_reset_vector[2];
    size_t riot_ports_program_length = 0u;
    size_t timer_program_length = 0u;
    size_t timed_wsync_program_length = 0u;
    size_t audio_program_length = 0u;
    twx_fixture_layout riot_ports_layout;
    twx_fixture_layout timer_layout;
    twx_fixture_layout timed_wsync_layout;
    twx_fixture_layout audio_layout;
    const twx_fixture_layout *layout;
    twx_fixture_result build_result;
    FILE *output;
    size_t written;
    int close_result;

    if (argc == 2 && strcmp(argv[1], "--list-variants") == 0) {
        (void)printf("boot\nboot-variant\ninput\ninput-variant\n"
                     "console\nconsole-variant\nriot-ports\n"
                     "riot-ports-variant\nriot-timer\n"
                     "riot-timer-variant\ntimed-wsync\n"
                     "timed-wsync-variant\naudio\naudio-variant\nstack\nedge\n"
                     "object-probe\nframe-probe\naudio-probe\nframe-stall\n"
                     "input-probe\nlatency-probe\nopenbus-frame\n"
                     "openbus-input\nopenbus-rmw-frame\nopenbus-audio\n"
                     "openbus-read-mask\nopenbus-alias\n"
                     "openbus-riot-decode\nopenbus-cart-chain\n"
                     "f8-reset-any\nf8\nf6-reset-any\nf6\n"
                     "f4-reset-any\nf4\n");
        return 0;
    }
    if (argc != 3 || argv[1] == NULL || argv[1][0] == '\0' ||
        argv[2] == NULL) {
        (void)fprintf(stderr, "usage: diagnostic_recipe <output-file> <listed-variant>\n");
        return 2;
    }

    if (strcmp(argv[2], "boot") == 0) {
        layout = &boot_layout;
    } else if (strcmp(argv[2], "boot-variant") == 0) {
        layout = &boot_variant_layout;
    } else if (strcmp(argv[2], "input") == 0) {
        layout = &input_layout;
    } else if (strcmp(argv[2], "input-variant") == 0) {
        layout = &input_variant_layout;
    } else if (strcmp(argv[2], "console") == 0) {
        layout = &console_layout;
    } else if (strcmp(argv[2], "console-variant") == 0) {
        layout = &console_variant_layout;
    } else if (strcmp(argv[2], "riot-ports") == 0) {
        if (!make_riot_ports_program(riot_ports_program,
                                     sizeof(riot_ports_program),
                                     &riot_ports_program_length,
                                     0xf400u,
                                     0x31u,
                                     riot_ports_reset_vector,
                                     &riot_ports_layout)) {
            return 1;
        }
        layout = &riot_ports_layout;
    } else if (strcmp(argv[2], "riot-ports-variant") == 0) {
        if (!make_riot_ports_program(riot_ports_program,
                                     sizeof(riot_ports_program),
                                     &riot_ports_program_length,
                                     0xf600u,
                                     0xd7u,
                                     riot_ports_reset_vector,
                                     &riot_ports_layout)) {
            return 1;
        }
        layout = &riot_ports_layout;
    } else if (strcmp(argv[2], "riot-timer") == 0) {
        if (!make_timer_program(timer_program, sizeof(timer_program),
                                &timer_program_length, 0xf800u, 0,
                                timer_reset_vector, &timer_layout)) {
            return 1;
        }
        layout = &timer_layout;
    } else if (strcmp(argv[2], "riot-timer-variant") == 0) {
        if (!make_timer_program(timer_program, sizeof(timer_program),
                                &timer_program_length, 0xfa00u, 1,
                                timer_reset_vector, &timer_layout)) {
            return 1;
        }
        layout = &timer_layout;
    } else if (strcmp(argv[2], "timed-wsync") == 0) {
        if (!make_timed_wsync_program(
                timed_wsync_program, sizeof(timed_wsync_program),
                &timed_wsync_program_length, 0xf800u, 0,
                timed_wsync_reset_vector, &timed_wsync_layout)) {
            return 1;
        }
        layout = &timed_wsync_layout;
    } else if (strcmp(argv[2], "timed-wsync-variant") == 0) {
        if (!make_timed_wsync_program(
                timed_wsync_program, sizeof(timed_wsync_program),
                &timed_wsync_program_length, 0xfa00u, 1,
                timed_wsync_reset_vector, &timed_wsync_layout)) {
            return 1;
        }
        layout = &timed_wsync_layout;
    } else if (strcmp(argv[2], "audio") == 0) {
        if (!make_audio_program(audio_program, sizeof(audio_program),
                                &audio_program_length, 0xf000u, 0,
                                audio_reset_vector, &audio_layout)) {
            return 1;
        }
        layout = &audio_layout;
    } else if (strcmp(argv[2], "audio-variant") == 0) {
        if (!make_audio_program(audio_program, sizeof(audio_program),
                                &audio_program_length, 0xf200u, 1,
                                audio_reset_vector, &audio_layout)) {
            return 1;
        }
        layout = &audio_layout;
    } else if (strcmp(argv[2], "stack") == 0) {
        if (!make_stack_image(image)) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "edge") == 0) {
        if (!make_edge_image(image)) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "object-probe") == 0) {
        if (!make_object_probe_image(image)) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "frame-probe") == 0) {
        image_size = twx_fixture_build_frame_probe(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "audio-probe") == 0) {
        image_size = twx_fixture_build_audio_probe(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "frame-stall") == 0) {
        image_size = twx_fixture_build_frame_stall(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "input-probe") == 0) {
        image_size = twx_fixture_build_input_probe(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "latency-probe") == 0) {
        image_size = twx_fixture_build_latency_probe(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-frame") == 0) {
        image_size = twx_fixture_build_openbus_frame(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-input") == 0) {
        image_size = twx_fixture_build_openbus_input(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-rmw-frame") == 0) {
        image_size = twx_fixture_build_openbus_rmw_frame(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-audio") == 0) {
        image_size = twx_fixture_build_openbus_audio(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-read-mask") == 0) {
        image_size = twx_fixture_build_openbus_read_mask(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-alias") == 0) {
        image_size = twx_fixture_build_openbus_alias(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-riot-decode") == 0) {
        image_size =
            twx_fixture_build_openbus_riot_decode(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "openbus-cart-chain") == 0) {
        image_size = twx_fixture_build_openbus_cart_chain(image, sizeof(image));
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "f8-reset-any") == 0) {
        image_size = twx_fixture_build_fseries(
            image, sizeof(image), TWX_FSERIES_BOARD_F8,
            TWX_FSERIES_PROBE_RESET_ANY);
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "f8") == 0) {
        image_size = twx_fixture_build_fseries(
            image, sizeof(image), TWX_FSERIES_BOARD_F8,
            TWX_FSERIES_PROBE_MAIN);
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "f6-reset-any") == 0) {
        image_size = twx_fixture_build_fseries(
            image, sizeof(image), TWX_FSERIES_BOARD_F6,
            TWX_FSERIES_PROBE_RESET_ANY);
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "f6") == 0) {
        image_size = twx_fixture_build_fseries(
            image, sizeof(image), TWX_FSERIES_BOARD_F6,
            TWX_FSERIES_PROBE_MAIN);
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "f4-reset-any") == 0) {
        image_size = twx_fixture_build_fseries(
            image, sizeof(image), TWX_FSERIES_BOARD_F4,
            TWX_FSERIES_PROBE_RESET_ANY);
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else if (strcmp(argv[2], "f4") == 0) {
        image_size = twx_fixture_build_fseries(
            image, sizeof(image), TWX_FSERIES_BOARD_F4,
            TWX_FSERIES_PROBE_MAIN);
        if (image_size == 0u) {
            (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
            return 1;
        }
        layout = NULL;
    } else {
        (void)fprintf(stderr,
                      "diagnostic_recipe: unknown variant '%s'\n",
                      argv[2]);
        return 2;
    }

    build_result = layout == NULL
        ? TWX_FIXTURE_BUILD_OK
        : twx_fixture_build_image(image, TWX_FIXTURE_ROM_SIZE, layout);
    if (build_result != TWX_FIXTURE_BUILD_OK) {
        (void)fprintf(stderr, "diagnostic_recipe: invalid fixture layout\n");
        return 1;
    }

    output = fopen(argv[1], "wb");
    if (output == NULL) {
        (void)fprintf(stderr, "diagnostic_recipe: cannot open output\n");
        return 1;
    }
    written = fwrite(image, 1u, image_size, output);
    close_result = fclose(output);
    if (written != image_size || close_result != 0) {
        (void)fprintf(stderr, "diagnostic_recipe: incomplete output write\n");
        return 1;
    }
    return 0;
}
#endif
