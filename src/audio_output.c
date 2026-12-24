/* Core-owned band-limited audio output stage.
 *
 * One integer-only translation unit: a 64-phase, 16-tap Q23 impulse-ring
 * resampler driven by level deltas, a Q30 high-pass/DC blocker, and running
 * pre-clamp peak/clip counters. The persistent state is exactly the frozen
 * format-5 Group B record (resample_phase, filter_history[16], both DC words
 * and the counters); the per-call PCM scratch lives beside it in the machine
 * and is never serialized. No floating point, math header, libm or host
 * service is used here.
 *
 * Kernel provenance: the 64x16 table below is the Kaiser-beta8 cell-integral
 * recipe documented in muhtari/docs/hardware/audio.md. For phase p and tap j,
 * integrate sinc(x) * I0(8*sqrt(1-(x/7.5)^2)) / I0(8) over
 * [j-7-p/64-0.5, j-7-p/64+0.5] intersected with [-7.5, 7.5], with sinc(0)=1.
 * Round each cell with floor(area*8388608 + 0.5), then correct tap 7 for
 * p < 32 and tap 8 otherwise so every row sums exactly to 8388608 (Q23).
 * The canonical little-endian int32 byte stream of the regenerated table has
 * SHA-256 8fdfc75effc7565eff4996b71ad966f4c0d327909ede230d052dc58bc239d66e,
 * which matches the sibling's published fingerprint; the cells were
 * regenerated from the formula, not copied.
 */

#include "internal/twx_internal.h"

#include <string.h>

#define TWX_AUDIO_Q30 INT64_C(1073741824)
#define TWX_AUDIO_DC_POLE INT64_C(1070934451)

_Static_assert(TWX_AUDIO_Q23 == (INT64_C(1) << 23),
               "the ring identity divides by Q23 with a 23-bit shift");

/* PAL audio is exactly 48 kHz, proven by integer multiplication rather than a
 * decimal or floating-point check: 528000 * 3546894 == 39015834 * 48000. */
_Static_assert(TWX_AUDIO_RESAMPLE_STEP_PAL * UINT64_C(3546894) ==
                   (uint64_t)TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL * 48000u,
               "PAL audio must be exactly 48 kHz by integer identity");

/* Per-domain sample-count arithmetic. Two distinct quantities live here:
 *   - the FLOOR is what push() emits (phase += step; emit and subtract denom
 *     when phase >= denom). The resampler lane asserts those counts: PAL 808
 *     and NTSC 801 at 59,736 clocks.
 *   - the CEILING is ceil(units * step / denom), used only for bounds below.
 * Do not force the two to agree; they differ by design. */
#define TWX_AUDIO_CEIL_DIV(units, step, denom)                                 \
    (((uint64_t)(units) * (uint64_t)(step) + (uint64_t)(denom) - 1u) /          \
     (uint64_t)(denom))

/* Named oracles. The PAL 963 (312-line) and 887 (65,536-clock) values reuse the
 * arithmetic already frozen in tests/fixtures/pal_diagnostic/
 * pal_diagnostic_expectations.h; that header is hash-pinned and is not edited. */
enum {
    TWX_AUDIO_NTSC_CALL_SCRATCH_CEILING = 879,
    TWX_AUDIO_PAL_CALL_SCRATCH_CEILING = 887,
    TWX_AUDIO_NTSC_FRAME_262_CEILING = 802,
    TWX_AUDIO_NTSC_FRAME_352_CEILING = 1077,
    TWX_AUDIO_PAL_FRAME_262_CEILING = 809,
    TWX_AUDIO_PAL_FRAME_284_CEILING = 877,
    TWX_AUDIO_PAL_FRAME_312_CEILING = 963,
    TWX_AUDIO_PAL_FRAME_336_CEILING = 1037,
    TWX_AUDIO_PAL_FRAME_342_CEILING = 1056,
    TWX_AUDIO_PAL_FRAME_352_CEILING = 1087
};

/* (a) The sole capacity bound: the 65,536-clock per-call scratch ceiling must
 * fit the PCM scratch on both domains (NTSC 879, PAL 887). */
_Static_assert(TWX_AUDIO_CEIL_DIV(TWX_MAX_ADVANCE_COLOR_CLOCKS,
                                  TWX_AUDIO_RESAMPLE_STEP,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR) ==
                   TWX_AUDIO_NTSC_CALL_SCRATCH_CEILING,
               "the NTSC 65536-clock scratch ceiling is 879 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(TWX_MAX_ADVANCE_COLOR_CLOCKS,
                                  TWX_AUDIO_RESAMPLE_STEP_PAL,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                   TWX_AUDIO_PAL_CALL_SCRATCH_CEILING,
               "the PAL 65536-clock scratch ceiling is 887 samples");
_Static_assert(TWX_AUDIO_NTSC_CALL_SCRATCH_CEILING <= TWX_AUDIO_PCM_CAPACITY &&
                   TWX_AUDIO_PAL_CALL_SCRATCH_CEILING <= TWX_AUDIO_PCM_CAPACITY,
               "the maximum advance must fit the per-call PCM scratch");

/* (b) Per-frame ceiling-equality consistency asserts. These exceed 1,024, so
 * they are deliberately NOT capacity bounds; the larger accumulator capacity
 * belongs to the snapshot/continuation plan, not this file. */
_Static_assert(TWX_AUDIO_CEIL_DIV(262u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR) ==
                   TWX_AUDIO_NTSC_FRAME_262_CEILING,
               "the NTSC 262-line ceiling is 802 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(352u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR) ==
                   TWX_AUDIO_NTSC_FRAME_352_CEILING,
               "the NTSC 352-line ceiling is 1077 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(262u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP_PAL,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                   TWX_AUDIO_PAL_FRAME_262_CEILING,
               "the PAL 262-line ceiling is 809 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(284u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP_PAL,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                   TWX_AUDIO_PAL_FRAME_284_CEILING,
               "the PAL 284-line ceiling is 877 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(312u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP_PAL,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                   TWX_AUDIO_PAL_FRAME_312_CEILING,
               "the PAL 312-line ceiling is 963 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(336u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP_PAL,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                   TWX_AUDIO_PAL_FRAME_336_CEILING,
               "the PAL 336-line ceiling is 1037 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(342u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP_PAL,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                   TWX_AUDIO_PAL_FRAME_342_CEILING,
               "the PAL 342-line ceiling is 1056 samples");
_Static_assert(TWX_AUDIO_CEIL_DIV(352u * TWX_COLOR_CLOCKS_PER_LINE,
                                  TWX_AUDIO_RESAMPLE_STEP_PAL,
                                  TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                   TWX_AUDIO_PAL_FRAME_352_CEILING,
               "the PAL 352-line ceiling is 1087 samples");

static const int32_t twx_audio_kernel[TWX_AUDIO_RESAMPLE_PHASES]
                                     [TWX_AUDIO_RESAMPLE_TAPS] = {
    { 1957, -7011, 17811, -37820, 75090, -164986, 667267, 7283992, 667267, -164986, 75090, -37820, 17811, -7011, 1957, 0 },
    { 1791, -6135, 15015, -30727, 59262, -130421, 562788, 7281341, 774721, -200003, 91109, -45008, 20652, -7905, 2141, -13 },
    { 1629, -5280, 12270, -23745, 43661, -96384, 461367, 7273400, 885060, -235396, 107283, -52275, 23531, -8815, 2330, -28 },
    { 1473, -4445, 9583, -16889, 28321, -62945, 363081, 7260167, 998189, -271082, 123573, -59602, 26443, -9740, 2524, -43 },
    { 1323, -3635, 6957, -10173, 13274, -30173, 268000, 7241676, 1114008, -306980, 139939, -66973, 29379, -10677, 2722, -59 },
    { 1178, -2848, 4399, -3611, -1448, 1867, 176188, 7217945, 1232409, -343002, 156342, -74370, 32334, -11624, 2925, -76 },
    { 1039, -2088, 1913, 2784, -15816, 33114, 87706, 7189010, 1353281, -379060, 172740, -81772, 35298, -12578, 3131, -94 },
    { 906, -1355, -497, 9001, -29802, 63510, 2603, 7154916, 1476506, -415063, 189090, -89162, 38265, -13537, 3339, -112 },
    { 779, -649, -2826, 15027, -43379, 92999, -79073, 7115710, 1601961, -450917, 205349, -96518, 41226, -14499, 3550, -132 },
    { 658, 27, -5072, 20852, -56523, 121532, -157285, 7071452, 1729518, -486526, 221472, -103821, 44173, -15460, 3763, -152 },
    { 543, 674, -7229, 26466, -69211, 149061, -231998, 7022203, 1859043, -521793, 237415, -111050, 47097, -16418, 3977, -172 },
    { 434, 1291, -9297, 31861, -81422, 175541, -303187, 6968042, 1990398, -556618, 253131, -118184, 49990, -17370, 4191, -193 },
    { 332, 1876, -11271, 37029, -93136, 200933, -370830, 6909035, 2123443, -590899, 268576, -125201, 52843, -18312, 4405, -215 },
    { 236, 2431, -13150, 41962, -104334, 225200, -434914, 6845279, 2258028, -624535, 283701, -132081, 55646, -19242, 4618, -237 },
    { 146, 2954, -14932, 46654, -115003, 248309, -495431, 6776860, 2394005, -657420, 298461, -138800, 58391, -20156, 4829, -259 },
    { 62, 3446, -16614, 51098, -125125, 270231, -552379, 6703878, 2531217, -689450, 312809, -145338, 61068, -21052, 5038, -281 },
    { -15, 3905, -18197, 55291, -134691, 290940, -605762, 6626443, 2669506, -720519, 326697, -151672, 63668, -21925, 5243, -304 },
    { -87, 4334, -19679, 59228, -143687, 310414, -655589, 6544659, 2808710, -750519, 340079, -157781, 66181, -22772, 5443, -326 },
    { -153, 4730, -21058, 62907, -152106, 328635, -701878, 6458647, 2948665, -779344, 352908, -163642, 68598, -23591, 5638, -348 },
    { -213, 5095, -22336, 66323, -159939, 345587, -744650, 6368535, 3089201, -806886, 365136, -169234, 70909, -24376, 5826, -370 },
    { -267, 5429, -23512, 69477, -167181, 361259, -783931, 6274443, 3230149, -833037, 376719, -174534, 73104, -25125, 6007, -392 },
    { -316, 5733, -24585, 72366, -173828, 375642, -819756, 6176511, 3371335, -857690, 387610, -179522, 75175, -25835, 6180, -412 },
    { -360, 6006, -25557, 74991, -179878, 388732, -852161, 6074877, 3512584, -880737, 397765, -184177, 77112, -26501, 6344, -432 },
    { -398, 6249, -26429, 77352, -185329, 400528, -881190, 5969683, 3653720, -902072, 407140, -188476, 78905, -27120, 6496, -451 },
    { -432, 6464, -27201, 79450, -190182, 411030, -906891, 5861079, 3794563, -921589, 415692, -192401, 80545, -27688, 6638, -469 },
    { -460, 6650, -27875, 81287, -194439, 420245, -929318, 5749218, 3934934, -939183, 423378, -195931, 82023, -28202, 6767, -486 },
    { -485, 6808, -28452, 82866, -198104, 428179, -948528, 5634259, 4074652, -954751, 430157, -199046, 83331, -28659, 6882, -501 },
    { -505, 6940, -28934, 84190, -201182, 434844, -964583, 5516354, 4213537, -968190, 435992, -201729, 84459, -29054, 6983, -514 },
    { -520, 7045, -29324, 85262, -203680, 440253, -977551, 5395677, 4351407, -979400, 440842, -203960, 85400, -29385, 7067, -525 },
    { -532, 7126, -29622, 86086, -205605, 444423, -987502, 5272391, 4488080, -988283, 444672, -205724, 86145, -29648, 7135, -534 },
    { -541, 7182, -29832, 86668, -206967, 447374, -994511, 5146667, 4623375, -994742, 447447, -207002, 86686, -29840, 7185, -541 },
    { -545, 7215, -29956, 87013, -207775, 449126, -998655, 5018672, 4757113, -998684, 449135, -207779, 87015, -29957, 7215, -545 },
    { -547, 7226, -29997, 87127, -208042, 449704, -1000018, 4889113, 4888589, -1000018, 449704, -208042, 87127, -29997, 7226, -547 },
    { -545, 7215, -29957, 87015, -207779, 449135, -998684, 4757113, 5018672, -998655, 449126, -207775, 87013, -29956, 7215, -545 },
    { -541, 7185, -29840, 86686, -207002, 447447, -994742, 4623375, 5146667, -994511, 447374, -206967, 86668, -29832, 7182, -541 },
    { -534, 7135, -29648, 86145, -205724, 444672, -988283, 4488080, 5272391, -987502, 444423, -205605, 86086, -29622, 7126, -532 },
    { -525, 7067, -29385, 85400, -203960, 440842, -979400, 4351407, 5395677, -977551, 440253, -203680, 85262, -29324, 7045, -520 },
    { -514, 6983, -29054, 84459, -201729, 435992, -968190, 4213537, 5516354, -964583, 434844, -201182, 84190, -28934, 6940, -505 },
    { -501, 6882, -28659, 83331, -199046, 430157, -954751, 4074652, 5634259, -948528, 428179, -198104, 82866, -28452, 6808, -485 },
    { -486, 6767, -28202, 82023, -195931, 423378, -939183, 3934934, 5749218, -929318, 420245, -194439, 81287, -27875, 6650, -460 },
    { -469, 6638, -27688, 80545, -192401, 415692, -921589, 3794563, 5861079, -906891, 411030, -190182, 79450, -27201, 6464, -432 },
    { -451, 6496, -27120, 78905, -188476, 407140, -902072, 3653720, 5969683, -881190, 400528, -185329, 77352, -26429, 6249, -398 },
    { -432, 6344, -26501, 77112, -184177, 397765, -880737, 3512584, 6074877, -852161, 388732, -179878, 74991, -25557, 6006, -360 },
    { -412, 6180, -25835, 75175, -179522, 387610, -857690, 3371335, 6176511, -819756, 375642, -173828, 72366, -24585, 5733, -316 },
    { -392, 6007, -25125, 73104, -174534, 376719, -833037, 3230149, 6274443, -783931, 361259, -167181, 69477, -23512, 5429, -267 },
    { -370, 5826, -24376, 70909, -169234, 365136, -806886, 3089201, 6368535, -744650, 345587, -159939, 66323, -22336, 5095, -213 },
    { -348, 5638, -23591, 68598, -163642, 352908, -779344, 2948665, 6458647, -701878, 328635, -152106, 62907, -21058, 4730, -153 },
    { -326, 5443, -22772, 66181, -157781, 340079, -750519, 2808710, 6544659, -655589, 310414, -143687, 59228, -19679, 4334, -87 },
    { -304, 5243, -21925, 63668, -151672, 326697, -720519, 2669506, 6626443, -605762, 290940, -134691, 55291, -18197, 3905, -15 },
    { -281, 5038, -21052, 61068, -145338, 312809, -689450, 2531217, 6703878, -552379, 270231, -125125, 51098, -16614, 3446, 62 },
    { -259, 4829, -20156, 58391, -138800, 298461, -657420, 2394005, 6776860, -495431, 248309, -115003, 46654, -14932, 2954, 146 },
    { -237, 4618, -19242, 55646, -132081, 283701, -624535, 2258028, 6845279, -434914, 225200, -104334, 41962, -13150, 2431, 236 },
    { -215, 4405, -18312, 52843, -125201, 268576, -590899, 2123443, 6909035, -370830, 200933, -93136, 37029, -11271, 1876, 332 },
    { -193, 4191, -17370, 49990, -118184, 253131, -556618, 1990398, 6968042, -303187, 175541, -81422, 31861, -9297, 1291, 434 },
    { -172, 3977, -16418, 47097, -111050, 237415, -521793, 1859043, 7022203, -231998, 149061, -69211, 26466, -7229, 674, 543 },
    { -152, 3763, -15460, 44173, -103821, 221472, -486526, 1729518, 7071452, -157285, 121532, -56523, 20852, -5072, 27, 658 },
    { -132, 3550, -14499, 41226, -96518, 205349, -450917, 1601961, 7115710, -79073, 92999, -43379, 15027, -2826, -649, 779 },
    { -112, 3339, -13537, 38265, -89162, 189090, -415063, 1476506, 7154916, 2603, 63510, -29802, 9001, -497, -1355, 906 },
    { -94, 3131, -12578, 35298, -81772, 172740, -379060, 1353281, 7189010, 87706, 33114, -15816, 2784, 1913, -2088, 1039 },
    { -76, 2925, -11624, 32334, -74370, 156342, -343002, 1232409, 7217945, 176188, 1867, -1448, -3611, 4399, -2848, 1178 },
    { -59, 2722, -10677, 29379, -66973, 139939, -306980, 1114008, 7241676, 268000, -30173, 13274, -10173, 6957, -3635, 1323 },
    { -43, 2524, -9740, 26443, -59602, 123573, -271082, 998189, 7260167, 363081, -62945, 28321, -16889, 9583, -4445, 1473 },
    { -28, 2330, -8815, 23531, -52275, 107283, -235396, 885060, 7273400, 461367, -96384, 43661, -23745, 12270, -5280, 1629 },
    { -13, 2141, -7905, 20652, -45008, 91109, -200003, 774721, 7281341, 562788, -130421, 59262, -30727, 15015, -6135, 1791 }
};

const int32_t *twx_audio_output_kernel_data(void)
{
    return &twx_audio_kernel[0][0];
}

/* Round a rational to nearest, ties away from zero, without libm. The
 * denominator is always positive. */
static int64_t twx_round_div_nearest(int64_t numerator, int64_t denominator)
{
    uint64_t magnitude;
    int64_t rounded;

    magnitude = numerator < 0 ? UINT64_C(0) - (uint64_t)numerator
                              : (uint64_t)numerator;
    rounded = (int64_t)((magnitude + (uint64_t)denominator / 2u) /
                        (uint64_t)denominator);
    return numerator < 0 ? -rounded : rounded;
}

/* Floor division by 2^shift for a possibly-negative numerator. Clock-reachable
 * states make the ring-identity numerator non-negative, but a decoded untrusted
 * state that violates it must still avoid implementation-defined signed right
 * shift. */
static int64_t twx_floor_div_pow2(int64_t value, unsigned shift)
{
    const uint64_t divisor = UINT64_C(1) << shift;
    uint64_t magnitude;

    if (value >= 0) {
        return value / (int64_t)divisor;
    }
    magnitude = UINT64_C(0) - (uint64_t)value;
    return -(int64_t)((magnitude + divisor - 1u) / divisor);
}

void twx_audio_output_row(uint32_t phase,
                          uint32_t denominator,
                          int32_t out[TWX_AUDIO_RESAMPLE_TAPS])
{
    /* Documented precondition: phase < denominator. The persistent phase is
     * validated on decode and maintained by push(), but this is a test seam,
     * so fail closed rather than index past the 64-row table: an all-zero row
     * contributes nothing to the ring. The denominator is the machine's
     * per-profile value, so it drives the row index and the interpolation
     * fraction, not just the emit threshold. */
    if ((uint64_t)phase >= (uint64_t)denominator) {
        memset(out, 0, TWX_AUDIO_RESAMPLE_TAPS * sizeof(out[0]));
        return;
    }

    {
        const uint64_t numerator =
            (uint64_t)phase * TWX_AUDIO_RESAMPLE_PHASES;
        const uint32_t row = (uint32_t)(numerator / denominator);
        const uint64_t fraction = numerator % denominator;
        int64_t sum = 0;
        unsigned j;

        for (j = 0u; j < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
            const int32_t current = twx_audio_kernel[row][j];
            /* Phase 64 is phase 0 shifted one tap right, with kernel[0][-1] = 0. */
            const int32_t next = row == TWX_AUDIO_RESAMPLE_PHASES - 1u
                ? (j == 0u ? 0 : twx_audio_kernel[0][j - 1u])
                : twx_audio_kernel[row + 1u][j];
            const int64_t interpolated = twx_round_div_nearest(
                ((int64_t)next - (int64_t)current) * (int64_t)fraction,
                (int64_t)denominator);

            out[j] = (int32_t)((int64_t)current + interpolated);
            sum += out[j];
        }
        /* The derived integrator/previous-level identity depends on an exact
         * row sum; correct the documented tap for this half of the phase
         * period. */
        out[phase < denominator / 2u ? 7u : 8u] +=
            (int32_t)(TWX_AUDIO_Q23 - sum);
    }
}

void twx_audio_output_push(twx_machine *machine, uint32_t level)
{
    twx_audio_output_state *state = &machine->audio_output;
    int64_t ring_sum = 0;
    int64_t current;
    int64_t previous_current;
    int32_t row[TWX_AUDIO_RESAMPLE_TAPS];
    unsigned j;

    /* Documented level domain: 0..TWX_AUDIO_LEVEL_MAX. Production passes at
     * most 30 (two 4-bit channels); the clip-control lane drives 60. Clamp
     * above the domain so delta * (int64_t)row[j] cannot overflow int64. */
    if (level > (uint32_t)TWX_AUDIO_LEVEL_MAX) {
        level = (uint32_t)TWX_AUDIO_LEVEL_MAX;
    }
    current = (int64_t)level * (int64_t)TWX_AUDIO_LEVEL_GAIN;
    for (j = 0u; j < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
        ring_sum += state->filter_history[j];
    }
    /* Derived, not stored: the frozen wire has no integrator or previous-level
     * field. Each delta adds delta*Q23 in total, so this identity is exact.
     * Use floor division rather than a signed right shift (Q23 == 2^23). */
    previous_current = twx_floor_div_pow2(
        state->dc_previous_input / 128 + ring_sum, 23u);

    if (current != previous_current) {
        const int64_t delta = current - previous_current;

        twx_audio_output_row(state->resample_phase, machine->audio_denominator,
                             row);
        for (j = 0u; j < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
            state->filter_history[j] += delta * (int64_t)row[j];
        }
    }

    state->resample_phase += machine->audio_step;
    if (state->resample_phase >= machine->audio_denominator) {
        int64_t integrator;
        int64_t x;
        int64_t y;
        int64_t feedback;
        int64_t pcm;
        int16_t sample;

        state->resample_phase -= machine->audio_denominator;

        integrator = state->dc_previous_input / 128 + state->filter_history[0];
        for (j = 0u; j + 1u < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
            state->filter_history[j] = state->filter_history[j + 1u];
        }
        state->filter_history[TWX_AUDIO_RESAMPLE_TAPS - 1u] = 0;

        x = integrator * 128;
        /* Quotient/remainder feedback keeps the product below 2^60. */
        feedback =
            (state->dc_previous_output / TWX_AUDIO_Q30) * TWX_AUDIO_DC_POLE +
            ((state->dc_previous_output % TWX_AUDIO_Q30) * TWX_AUDIO_DC_POLE) /
                TWX_AUDIO_Q30;
        y = x - state->dc_previous_input + feedback;
        state->dc_previous_input = x;
        state->dc_previous_output = y;

        pcm = twx_round_div_nearest(y, TWX_AUDIO_Q30);
        {
            const uint64_t magnitude =
                pcm < 0 ? UINT64_C(0) - (uint64_t)pcm : (uint64_t)pcm;
            if (magnitude > (uint64_t)state->preclamp_peak) {
                state->preclamp_peak = (uint32_t)magnitude;
            }
        }
        if (pcm > INT16_MAX) {
            ++state->preclamp_clip_count;
            sample = INT16_MAX;
        } else if (pcm < INT16_MIN) {
            ++state->preclamp_clip_count;
            sample = INT16_MIN;
        } else {
            sample = (int16_t)pcm;
        }
        if (machine->audio_pcm_count < TWX_AUDIO_PCM_CAPACITY) {
            machine->audio_pcm[machine->audio_pcm_count] = sample;
            ++machine->audio_pcm_count;
        }
    }
}
