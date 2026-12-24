#ifndef TWX_PALETTE_PAL_EXPECTATIONS_H
#define TWX_PALETTE_PAL_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Independent expected PAL presentation palette derived from the
 * project-authored integer-only Q16 formula. This table is not a captured
 * image and not a third-party palette array: no emulator, SDL readback or
 * copied table contributed to it. A later disagreement is resolved from the
 * documented formula (docs/video-presentation.md) and the frozen runtime table
 * (hosts/sdl3/presentation.c), never from a screenshot or an external table.
 *
 * The derivation is: Y = 32 * luma; the per-hue U and V colour-unit pairs are
 * listed in twx_palette_pal_chroma; and each channel is the BT.470 inverse
 *   R = Y + q(74711 * V)
 *   G = Y - (q(25867 * U) + q(38063 * V))
 *   B = Y + q(133235 * U)
 * clamped to 0..255, where q(a) = floor((a + 2^15) / 2^16) and the four
 * coefficients are the exact BT.470 decimals (1.140, 0.3947, 0.5808, 2.033)
 * scaled to Q16. The 128 twx_palette_pal_expected rows are the generator's
 * frozen emitted statement; twx_palette_pal_derive is the independent
 * re-derivation and never reads those rows. */

#define TWX_PAL_PALETTE_ENTRY_COUNT 128u

/* Measured FNV-1a 64 fingerprint of the 160x228 native-index card built from
 * twx_palette_pal_card_code. Pinned so a one-code tiling change is rejected by
 * the same comparison the positive lane uses. */
#define TWX_PALETTE_PAL_CARD_HASH UINT64_C(0x2251d32b04b06525)

/* The 16 hue colour-unit pairs. The four grey hues {0, 1, 14, 15} carry zero
 * chroma; the twelve chromatic hues are q(32 * cos angle), q(32 * sin angle)
 * for the documented hue angles. */
static const int twx_palette_pal_chroma[16][2] = {
    {0, 0},     /* hue 0 grey */
    {0, 0},     /* hue 1 grey */
    {-31, 8},   /* hue 2 */
    {-31, -8},  /* hue 3 */
    {-23, 23},  /* hue 4 */
    {-23, -23}, /* hue 5 */
    {-8, 31},   /* hue 6 */
    {-8, -31},  /* hue 7 */
    {8, 31},    /* hue 8 */
    {8, -31},   /* hue 9 */
    {23, 23},   /* hue 10 */
    {23, -23},  /* hue 11 */
    {31, 8},    /* hue 12 */
    {31, -8},   /* hue 13 */
    {0, 0},     /* hue 14 grey */
    {0, 0}      /* hue 15 grey */
};

/* q(a) = floor((a + 2^15) / 2^16) with an explicit floor so negative products
 * round the same way as the documented arithmetic shift. */
static inline int twx_palette_pal_q(int a)
{
    const int t = a + 32768;
    if (t >= 0) return t >> 16;
    return -(((-t) + 65535) >> 16);
}

static inline uint32_t twx_palette_pal_derive(uint8_t code)
{
    if (code >= TWX_PAL_PALETTE_ENTRY_COUNT) return 0;
    const unsigned hue = code >> 3;
    const unsigned luma = code & 7u;
    const int y = 32 * (int)luma;
    const int u = twx_palette_pal_chroma[hue][0];
    const int v = twx_palette_pal_chroma[hue][1];
    int r = y + twx_palette_pal_q(74711 * v);
    int g = y - (twx_palette_pal_q(25867 * u) + twx_palette_pal_q(38063 * v));
    int b = y + twx_palette_pal_q(133235 * u);
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

struct twx_palette_pal_entry {
    uint8_t code;
    uint32_t rgb;
};

static const struct twx_palette_pal_entry
    twx_palette_pal_expected[TWX_PAL_PALETTE_ENTRY_COUNT] = {
    {0, 0xff000000},
    {1, 0xff202020},
    {2, 0xff404040},
    {3, 0xff606060},
    {4, 0xff808080},
    {5, 0xffa0a0a0},
    {6, 0xffc0c0c0},
    {7, 0xffe0e0e0},
    {8, 0xff000000},
    {9, 0xff202020},
    {10, 0xff404040},
    {11, 0xff606060},
    {12, 0xff808080},
    {13, 0xffa0a0a0},
    {14, 0xffc0c0c0},
    {15, 0xffe0e0e0},
    {16, 0xff090700},
    {17, 0xff292700},
    {18, 0xff494701},
    {19, 0xff696721},
    {20, 0xff898741},
    {21, 0xffa9a761},
    {22, 0xffc9c781},
    {23, 0xffe9e7a1},
    {24, 0xff001100},
    {25, 0xff173100},
    {26, 0xff375101},
    {27, 0xff577121},
    {28, 0xff779141},
    {29, 0xff97b161},
    {30, 0xffb7d181},
    {31, 0xffd7f1a1},
    {32, 0xff1a0000},
    {33, 0xff3a1c00},
    {34, 0xff5a3c11},
    {35, 0xff7a5c31},
    {36, 0xff9a7c51},
    {37, 0xffba9c71},
    {38, 0xffdabc91},
    {39, 0xfffadcb1},
    {40, 0xff001600},
    {41, 0xff063600},
    {42, 0xff265611},
    {43, 0xff467631},
    {44, 0xff669651},
    {45, 0xff86b671},
    {46, 0xffa6d691},
    {47, 0xffc6f6b1},
    {48, 0xff230000},
    {49, 0xff431110},
    {50, 0xff633130},
    {51, 0xff835150},
    {52, 0xffa37170},
    {53, 0xffc39190},
    {54, 0xffe3b1b0},
    {55, 0xffffd1d0},
    {56, 0xff001500},
    {57, 0xff003510},
    {58, 0xff1d5530},
    {59, 0xff3d7550},
    {60, 0xff5d9570},
    {61, 0xff7db590},
    {62, 0xff9dd5b0},
    {63, 0xffbdf5d0},
    {64, 0xff230010},
    {65, 0xff430b30},
    {66, 0xff632b50},
    {67, 0xff834b70},
    {68, 0xffa36b90},
    {69, 0xffc38bb0},
    {70, 0xffe3abd0},
    {71, 0xffffcbf0},
    {72, 0xff000f10},
    {73, 0xff002f30},
    {74, 0xff1d4f50},
    {75, 0xff3d6f70},
    {76, 0xff5d8f90},
    {77, 0xff7dafb0},
    {78, 0xff9dcfd0},
    {79, 0xffbdeff0},
    {80, 0xff1a002f},
    {81, 0xff3a0a4f},
    {82, 0xff5a2a6f},
    {83, 0xff7a4a8f},
    {84, 0xff9a6aaf},
    {85, 0xffba8acf},
    {86, 0xffdaaaef},
    {87, 0xfffacaff},
    {88, 0xff00042f},
    {89, 0xff06244f},
    {90, 0xff26446f},
    {91, 0xff46648f},
    {92, 0xff6684af},
    {93, 0xff86a4cf},
    {94, 0xffa6c4ef},
    {95, 0xffc6e4ff},
    {96, 0xff09003f},
    {97, 0xff290f5f},
    {98, 0xff492f7f},
    {99, 0xff694f9f},
    {100, 0xff896fbf},
    {101, 0xffa98fdf},
    {102, 0xffc9afff},
    {103, 0xffe9cfff},
    {104, 0xff00003f},
    {105, 0xff17195f},
    {106, 0xff37397f},
    {107, 0xff57599f},
    {108, 0xff7779bf},
    {109, 0xff9799df},
    {110, 0xffb7b9ff},
    {111, 0xffd7d9ff},
    {112, 0xff000000},
    {113, 0xff202020},
    {114, 0xff404040},
    {115, 0xff606060},
    {116, 0xff808080},
    {117, 0xffa0a0a0},
    {118, 0xffc0c0c0},
    {119, 0xffe0e0e0},
    {120, 0xff000000},
    {121, 0xff202020},
    {122, 0xff404040},
    {123, 0xff606060},
    {124, 0xff808080},
    {125, 0xffa0a0a0},
    {126, 0xffc0c0c0},
    {127, 0xffe0e0e0}
};

/* A 16-column by 8-band colour card tiles the full 160x228 PAL picture exactly:
 * each column is 10 pixels wide and each band spans (y * 8) / 228, so the last
 * band is slightly taller and every one of the 128 codes appears. The
 * presentation owns the crop; a test reads this code per visible clock rather
 * than reimplementing the tiling. */
static inline uint8_t twx_palette_pal_card_code(unsigned x, unsigned y)
{
    return (uint8_t)((x / 10u) * 8u + ((y * 8u) / 228u));
}

#endif
