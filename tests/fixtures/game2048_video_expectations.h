#ifndef TWX_GAME2048_VIDEO_EXPECTATIONS_H
#define TWX_GAME2048_VIDEO_EXPECTATIONS_H

/* Literal source rows, stored bottom-first, from graphics.asm Tiles[0..32]
 * and Digits[0..4,20..24], pinned revision 35de3c1b3b7bc4c3aadc8cf7fe630050a6984761:
 * https://github.com/chesterbr/2048-2600/blob/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761/graphics.asm
 * Local correction changes no graphics. Generated-byte rights and attribution:
 * tests/fixtures/game2048/NOTICE.md. Rows are source data, never captured pixels.
 * Listing/kernel coordinates and bounded model derivation: docs/game2048-replay.md.
 * Relative to visible-section release16416+G*59736: score glyph lines45..49,
 * tile lines62..72 + row*21. Source RESP writes h111/129, selected5-clock
 * latency and signed HMP -1/+1 give h117/133, NUSIZ2 copies h149/165.
 * Score RESP h114/123, HMP -2/-1 give h121/129 and NUSIZ3 +16/+32.
 * GRP writes cross-load VDEL for all six score digits. Tile GRP0 overwrite
 * at h123 intentionally excludes first cell's last two pixels (source warning).
 * GridPF0/1/2=$00/$01/$99 with reflected right half selects playfield at
 * h[112,120),[128,136),[144,152),[160,168),[176,184). StartNewGame's `lda
 * GridColor` is A5 04 (not immediate): it reads TIA `$04`, so CXM0FB drives
 * no bits and the shared latch returns `$04`; COLUPF stores `$04`, whose
 * twx_tia_color right shift gives palette index 2 (RGB64/64/64). Zero glyph
 * bits expose that playfield or zero background; set player bits override it
 * even for an empty black tile.
 */
static const uint8_t TWX_GAME2048_TILE_ROWS[3][11] = {
    {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
    {0xff,0x81,0x81,0x9f,0x9f,0x81,0x81,0xf9,0x81,0x81,0xff},
    {0xff,0xf9,0xf9,0xf9,0xf9,0x81,0x81,0x99,0x99,0x99,0xff}
};
static const uint8_t TWX_GAME2048_DIGIT_ROWS[2][5] = {
    {0x7e,0x66,0x66,0x66,0x7e}, {0x06,0x06,0x7e,0x66,0x66}
};
static const unsigned TWX_GAME2048_TILE_H[4] = {117,133,149,165};
static const unsigned TWX_GAME2048_DIGIT_H[6] = {121,129,137,145,153,161};

/* Authored write schedule for the independent tia_audio_model replay, derived
 * from the pinned source listing (no output-derived phase). TurnNoiseSetup's
 * Right path takes817CPU cycles from the final SWCHA read to AUDC0: prefix89
 * + checks240 + advances321 + push149 + noise18. AUDF0 follows5CPU cycles
 * later;90 masks to26. The Up path takes932 cycles and writes AUDC0=4; AUDF0
 * stays26. Under the documented 456-tick epoch, AUDC/AUDF latch at the next A
 * phase (color clocks0/72) while AUDV takes effect immediately, and the
 * documented poly4/poly9 recurrences run from the zero start. On G2..G12 and
 * G15..G25 the timer-to-AUDV cost is63CPU cycles (VBLANK5, no-spawn8, RNG5,
 * unchanged switches15, released fire13 with zero-page INPT4/INPT5, animation
 * 17); the timer is8382CC before visible release, so AUDV0=visible-8193CC with
 * value AnimationCounter>>2. The consumer replays these clocks through
 * twx_audio_model_write/tick/level; no expected sample is emulator output.
 * POLY4_BITS is retained only as the synthetic source signal for the SDL3 PCM
 * conversion lane; no title oracle reads it. */
#define TWX_GAME2048_SHIFT_AUDC_CC (TWX_GAME2048_G01_SWCHA_START_CC + UINT64_C(2451))
#define TWX_GAME2048_MERGE_AUDC_CC (TWX_GAME2048_G14_SWCHA_START_CC + UINT64_C(2796))
static const uint8_t TWX_GAME2048_POLY4_BITS[15] =
    {1,1,1,1,0,0,0,1,0,0,1,1,0,1,0};

#endif
