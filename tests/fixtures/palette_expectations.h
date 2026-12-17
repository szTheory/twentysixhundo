#ifndef TWX_PALETTE_EXPECTATIONS_H
#define TWX_PALETTE_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Independent expected presentation palette derived from the project-authored
 * 16-hue x 8-luminance offset formula. This table is not a captured image: no
 * emulator, SDL readback or third-party palette array contributed to it. A
 * later disagreement is resolved from the documented formula and the frozen
 * runtime table, never from a screenshot or an external table.
 *
 * For code `hue * 8 + luma`, each RGB channel is clamp(32 * luma + offset).
 * The 16x3 offsets below are the documented generator input; the derived
 * values are listed in twx_palette_expected so a test can compare the formula,
 * the frozen runtime table and the documented table independently. */

#define TWX_PALETTE_ENTRY_COUNT 128u

static const int twx_palette_offsets[16][3] = {
    {0, 0, 0}, {48, 16, -64}, {64, -8, -56}, {64, -32, -32},
    {64, -40, 16}, {48, -48, 48}, {16, -40, 64}, {-16, -24, 64},
    {-48, -8, 64}, {-64, 16, 64}, {-64, 32, 32}, {-48, 48, 0},
    {-32, 48, -32}, {-16, 48, -48}, {0, 40, -64}, {16, 32, -64}
};

static inline uint32_t twx_palette_derive(uint8_t code)
{
    if (code >= TWX_PALETTE_ENTRY_COUNT) return 0;
    uint32_t rgb = 0xff000000u;
    for (unsigned channel = 0; channel < 3; ++channel) {
        int value = 32 * (int)(code & 7u) +
                    twx_palette_offsets[code >> 3][channel];
        if (value < 0) value = 0;
        if (value > 255) value = 255;
        rgb |= (uint32_t)value << (16 - 8 * channel);
    }
    return rgb;
}

struct twx_palette_entry {
    uint8_t code;
    uint32_t rgb;
};

static const struct twx_palette_entry
    twx_palette_expected[TWX_PALETTE_ENTRY_COUNT] = {
    {0, 0xff000000},
    {1, 0xff202020},
    {2, 0xff404040},
    {3, 0xff606060},
    {4, 0xff808080},
    {5, 0xffa0a0a0},
    {6, 0xffc0c0c0},
    {7, 0xffe0e0e0},
    {8, 0xff301000},
    {9, 0xff503000},
    {10, 0xff705000},
    {11, 0xff907020},
    {12, 0xffb09040},
    {13, 0xffd0b060},
    {14, 0xfff0d080},
    {15, 0xfffff0a0},
    {16, 0xff400000},
    {17, 0xff601800},
    {18, 0xff803808},
    {19, 0xffa05828},
    {20, 0xffc07848},
    {21, 0xffe09868},
    {22, 0xffffb888},
    {23, 0xffffd8a8},
    {24, 0xff400000},
    {25, 0xff600000},
    {26, 0xff802020},
    {27, 0xffa04040},
    {28, 0xffc06060},
    {29, 0xffe08080},
    {30, 0xffffa0a0},
    {31, 0xffffc0c0},
    {32, 0xff400010},
    {33, 0xff600030},
    {34, 0xff801850},
    {35, 0xffa03870},
    {36, 0xffc05890},
    {37, 0xffe078b0},
    {38, 0xffff98d0},
    {39, 0xffffb8f0},
    {40, 0xff300030},
    {41, 0xff500050},
    {42, 0xff701070},
    {43, 0xff903090},
    {44, 0xffb050b0},
    {45, 0xffd070d0},
    {46, 0xfff090f0},
    {47, 0xffffb0ff},
    {48, 0xff100040},
    {49, 0xff300060},
    {50, 0xff501880},
    {51, 0xff7038a0},
    {52, 0xff9058c0},
    {53, 0xffb078e0},
    {54, 0xffd098ff},
    {55, 0xfff0b8ff},
    {56, 0xff000040},
    {57, 0xff100860},
    {58, 0xff302880},
    {59, 0xff5048a0},
    {60, 0xff7068c0},
    {61, 0xff9088e0},
    {62, 0xffb0a8ff},
    {63, 0xffd0c8ff},
    {64, 0xff000040},
    {65, 0xff001860},
    {66, 0xff103880},
    {67, 0xff3058a0},
    {68, 0xff5078c0},
    {69, 0xff7098e0},
    {70, 0xff90b8ff},
    {71, 0xffb0d8ff},
    {72, 0xff001040},
    {73, 0xff003060},
    {74, 0xff005080},
    {75, 0xff2070a0},
    {76, 0xff4090c0},
    {77, 0xff60b0e0},
    {78, 0xff80d0ff},
    {79, 0xffa0f0ff},
    {80, 0xff002020},
    {81, 0xff004040},
    {82, 0xff006060},
    {83, 0xff208080},
    {84, 0xff40a0a0},
    {85, 0xff60c0c0},
    {86, 0xff80e0e0},
    {87, 0xffa0ffff},
    {88, 0xff003000},
    {89, 0xff005020},
    {90, 0xff107040},
    {91, 0xff309060},
    {92, 0xff50b080},
    {93, 0xff70d0a0},
    {94, 0xff90f0c0},
    {95, 0xffb0ffe0},
    {96, 0xff003000},
    {97, 0xff005000},
    {98, 0xff207020},
    {99, 0xff409040},
    {100, 0xff60b060},
    {101, 0xff80d080},
    {102, 0xffa0f0a0},
    {103, 0xffc0ffc0},
    {104, 0xff003000},
    {105, 0xff105000},
    {106, 0xff307010},
    {107, 0xff509030},
    {108, 0xff70b050},
    {109, 0xff90d070},
    {110, 0xffb0f090},
    {111, 0xffd0ffb0},
    {112, 0xff002800},
    {113, 0xff204800},
    {114, 0xff406800},
    {115, 0xff608820},
    {116, 0xff80a840},
    {117, 0xffa0c860},
    {118, 0xffc0e880},
    {119, 0xffe0ffa0},
    {120, 0xff102000},
    {121, 0xff304000},
    {122, 0xff506000},
    {123, 0xff708020},
    {124, 0xff90a040},
    {125, 0xffb0c060},
    {126, 0xffd0e080},
    {127, 0xfff0ffa0}
};

/* A 16-column by 8-row color chart tiles the 160x192 crop exactly: each cell
 * is 10 pixels wide and 24 rows tall, and the cell code is hue * 8 + luma.
 * The presentation owns the crop; a test feeds this code per visible clock and
 * reads the published codes[]/pixels[] planes instead of reimplementing it. */
static inline uint8_t twx_palette_card_code(unsigned x, unsigned y)
{
    return (uint8_t)((x / 10u) * 8u + (y / 24u));
}

#endif
