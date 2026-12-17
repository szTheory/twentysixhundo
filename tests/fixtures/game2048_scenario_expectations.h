#ifndef TWX_GAME2048_SCENARIO_EXPECTATIONS_H
#define TWX_GAME2048_SCENARIO_EXPECTATIONS_H

/* Independently authored helpers, admitted against the pinned source/listing.
 * Fire read6351; original newgame273 CPU cycles including5-cycle replaced
 * tail. Hook JMP3 + initial helper58/140 =>329/411; one-player bypass13=>284.
 * First StartFrame7389/7635. Its three WSYNCs and timer setup19 cycles
 * give TIM64T8262/8490, visible16644/16872, first SWCHA60285/60513.
 * Original191-line kernel and35*64 overscan give59736CC periods.
 * The semantic checkpoint remains SWCHA+4236: even worst board detection
 * (16 ordinary cells+3sentinels) fits the44*64 VBlank timer zero window.
 * G1 Left merges10+10 into$8b; G2..G12 decrement11 then add002048.
 * G13 spawns; G14 Down is continued legal play. No-movesFX starts inG0,
 * increments its counter once per frame: G126=127, G127=128 =>GameOver.
 * Builder checks these equations before either installed run. No trace goldens.
 */
#define SC_ATTAINED_VISIBLE UINT64_C(16644)
#define SC_NO_MOVES_VISIBLE UINT64_C(16872)
#define SC_PERIOD UINT64_C(59736)
#define SC_VISIBLE_TO_POLL UINT64_C(43641)
#define SC_CHECK_DELAY UINT64_C(4236)
#define SC_FIRE_START UINT64_C(6200)
#define SC_FIRE_END UINT64_C(6400)
#define SC_RESTART_FRAME UINT64_C(130)
#define SC_SWITCH_FRAME UINT64_C(134)
#define SC_RESET_FRAME UINT64_C(138)
/* Listing spans: initial timer-to-AUDV0=916 CPU cycles; terminal=110;
 * first party timer-to-AUDV1=629. Under the documented 456-tick epoch the
 * register writes latch at the next A phase (color clocks0/72) while AUDV is
 * immediate; the model replay starts from the documented zero start. The
 * no-moves game-over path writes AUDF0=127, AUDC0=8 and AUDV0=15 in the
 * 916-cycle span, then AUDV0=0 at the terminal 110-cycle write. Its first
 * effective sample is the h72 A latch after the AUDV write. The party path
 * writes AUDC1=4, AUDF1=1 and AUDV1=10 at the 629-cycle span offsets; its
 * first effective sample is the next line's h0 A latch. SCENARIO_STATIC_PATHS
 * checks all three spans. */
#define SC_NOISE_AUDF_CC UINT64_C(11208)
#define SC_NOISE_AUDC_CC UINT64_C(11223)
#define SC_NOISE_AUDV_CC UINT64_C(11238)
#define SC_NOISE_FIRST_CC (((SC_NOISE_AUDV_CC / 228) * 228) + 72)
#define SC_NOISE_END_AUDV_CC (SC_NO_MOVES_VISIBLE + 127*SC_PERIOD - 8382 + 110*3)
#define SC_PARTY_CONTROL_CC (SC_ATTAINED_VISIBLE + 12*SC_PERIOD - 8382 + (629-14)*3)
#define SC_PARTY_FREQUENCY_CC (SC_ATTAINED_VISIBLE + 12*SC_PERIOD - 8382 + (629-8)*3)
#define SC_PARTY_AUDV_CC (SC_ATTAINED_VISIBLE + 12*SC_PERIOD - 8382 + 629*3)
#define SC_PARTY_FIRST_CC (((SC_PARTY_AUDV_CC / 228) + 1) * 228)

/* Literal source rows and the profile polynomial cycle (x^9+x^5+1). */
static const uint8_t SC_DIGITS[10][5]={
    {0x7e,0x66,0x66,0x66,0x7e},
    {0x7e,0x18,0x18,0x78,0x18},
    {0x7e,0x60,0x7e,0x6,0x7e},
    {0x7e,0x6,0x1e,0x6,0x7e},
    {0x6,0x6,0x7e,0x66,0x66},
    {0x7e,0x6,0x7e,0x60,0x7e},
    {0x7e,0x66,0x7e,0x60,0x7e},
    {0x6,0x6,0x6,0x6,0x7e},
    {0x7e,0x66,0x7e,0x66,0x7e},
    {0x7e,0x6,0x7e,0x66,0x7e},
};
static const uint8_t SC_TILE_2048[11]={0xd1,0xd5,0x11,0x55,0x51,0xff,0x11,0x75,0x15,0xd5,0x11};
static const uint8_t SC_POLY9[511]={
    1,1,1,1,1,1,1,1,1,0,0,0,0,0,1,1,1,1,0,1,1,1,1,1,0,0,0,1,0,1,1,1,0,0,1,1,0,0,1,0,0,0,0,0,1,0,0,1,
    0,1,0,0,1,1,1,0,1,1,0,1,0,0,0,1,1,1,1,0,0,1,1,1,1,1,0,0,1,1,0,1,1,0,0,0,1,0,1,0,1,0,0,1,0,0,0,1,
    1,1,0,0,0,1,1,0,1,1,0,1,0,1,0,1,1,1,0,0,0,1,0,0,1,1,0,0,0,1,0,0,0,1,0,0,0,0,0,0,0,0,1,0,0,0,0,1,
    0,0,0,1,1,0,0,0,0,1,0,0,1,1,1,0,0,1,0,1,0,1,0,1,1,0,0,0,0,1,1,0,1,1,1,1,0,1,0,0,1,1,0,1,1,1,0,0,
    1,0,0,0,1,0,1,0,0,0,0,1,0,1,0,1,1,0,1,0,0,1,1,1,1,1,1,0,1,1,0,0,1,0,0,1,0,0,1,0,1,1,0,1,1,1,1,1,
    1,0,0,1,0,0,1,1,0,1,0,1,0,0,1,1,0,0,1,1,0,0,0,0,0,0,0,1,1,0,0,0,1,1,0,0,1,0,1,0,0,0,1,1,0,1,0,0,
    1,0,1,1,1,1,1,1,1,0,1,0,0,0,1,0,1,1,0,0,0,1,1,1,0,1,0,1,1,0,0,1,0,1,1,0,0,1,1,1,1,0,0,0,1,1,1,1,
    1,0,1,1,1,0,1,0,0,0,0,0,1,1,0,1,0,1,1,0,1,1,0,1,1,1,0,1,1,0,0,0,0,0,1,0,1,1,0,1,0,1,1,1,1,1,0,1,
    0,1,0,1,0,1,0,0,0,0,0,0,1,0,1,0,0,1,0,1,0,1,1,1,1,0,0,1,0,1,1,1,0,1,1,1,0,0,0,0,0,0,1,1,1,0,0,1,
    1,1,0,1,0,0,1,0,0,1,1,1,1,0,1,0,1,1,1,0,1,0,1,0,0,0,1,0,0,1,0,0,0,0,1,1,0,0,1,1,1,0,0,0,0,1,0,1,
    1,1,1,0,1,1,0,1,1,0,0,1,1,0,1,0,0,0,0,1,1,1,0,1,1,1,1,0,0,0,0,
};

#endif
