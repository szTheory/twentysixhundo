#ifndef TWX_GAME2048_HOST_EXPECTATIONS_H
#define TWX_GAME2048_HOST_EXPECTATIONS_H
#include "game2048_play_expectations.h"
#include "game2048_video_expectations.h"
#include "game2048_scenario_expectations.h"

/* Source/listing derivation, independent of native or host captured output:
 * https://github.com/chesterbr/2048-2600/blob/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761/2048.asm
 * See admitted local correction/rights in game2048/NOTICE.md and timing in
 * docs/game2048-replay.md. All y below are relative to visible release.
 * P0 glyph45..49; cleanup releases51; grid setup+pointer/color waits place
 * first tile62..72. Three21-line row intervals put last tile125..135.
 * RowScanline's trailing WSYNC releases136. FinishGrid's GridBottomHeight=5
 * waits release137..141. The same ScoreSetup then releases142 (copy),143
 * (RESP),144 (HMP); pointer loop+alignment ends148. DrawScoreLoop's first
 * WSYNC releases149, then its five descending Y glyph rows are149..153.
 * Both scores reuse RESP h114/123, latency5 and HMP -2/-1, NUSIZ3, VDEL:
 * h121+8*d => crop x53+8*d. No frame-derived coordinates or pixel goldens.
 * In OnePlayerGame, noncurrent P1 uses CurrentBGColor (hidden), until
 * GameOver selects InactiveScoreColor=$04 (raw2, RGB64/64/64). Natural
 * replay tests that hidden state; the separately source-seeded no-moves
 * fixture supplies visible P1=000123 after G127. It is not natural play.
 */
enum { TWX_HOST_P0_Y=45, TWX_HOST_P1_Y=149, TWX_HOST_SCORE_X=53 };
static const unsigned TWX_HOST_TILE_X[4]={49,65,81,97};
/* Original authored digital palette literals, never learned from output. */
static const uint32_t TWX_HOST_BLACK=UINT32_C(0xff000000);
static const uint32_t TWX_HOST_TILE2=UINT32_C(0xffb09040);
static const uint32_t TWX_HOST_TILE4=UINT32_C(0xffc07848);
static const uint32_t TWX_HOST_BACKDROP=UINT32_C(0xff404040);
static const uint32_t TWX_HOST_INACTIVE=UINT32_C(0xff404040);
#endif
