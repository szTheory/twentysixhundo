#ifndef TWX_DIAGNOSTIC_RECIPE_INTERNAL_H
#define TWX_DIAGNOSTIC_RECIPE_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#define TWX_FIXTURE_ROM_SIZE 4096u
#define TWX_FIXTURE_MAX_IMAGE 32768u

typedef struct twx_fixture_span {
    const uint8_t *bytes;
    size_t offset;
    size_t length;
} twx_fixture_span;

typedef struct twx_fixture_layout {
    twx_fixture_span program;
    twx_fixture_span reset_vector;
} twx_fixture_layout;

typedef enum twx_fixture_result {
    TWX_FIXTURE_BUILD_OK = 0,
    TWX_FIXTURE_BUILD_INVALID,
    TWX_FIXTURE_BUILD_RANGE,
    TWX_FIXTURE_BUILD_OVERLAP
} twx_fixture_result;

twx_fixture_result twx_fixture_build_image(
    uint8_t *destination,
    size_t capacity,
    const twx_fixture_layout *layout);

typedef enum twx_fseries_board {
    TWX_FSERIES_BOARD_F8 = 0,
    TWX_FSERIES_BOARD_F6,
    TWX_FSERIES_BOARD_F4
} twx_fseries_board;

typedef enum twx_fseries_probe {
    TWX_FSERIES_PROBE_RESET_ANY = 0,
    TWX_FSERIES_PROBE_MAIN
} twx_fseries_probe;

/* Writes a bank-switched probe image and returns its size in bytes (8192,
 * 16384 or 32768). Returns 0 and writes nothing for a null destination, a
 * capacity below the image size, an unknown enumerator or a program that does
 * not fit before the trap code. */
size_t twx_fixture_build_fseries(
    uint8_t *destination,
    size_t capacity,
    twx_fseries_board board,
    twx_fseries_probe probe);

/* Writes the authored 4 KiB "frame-probe" guest and returns 4096 on success.
 * Returns 0 and writes nothing for a null destination, a capacity below 4096,
 * or a program/reset-vector layout the shared builder refuses. The guest is
 * assembled from hand-authored bytes at fixture-build time; no assembler or
 * emulator output contributes to the image. */
size_t twx_fixture_build_frame_probe(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "object-probe" guest and returns 4096 on success.
 * The guest writes COLUP0/GRP0 and drives every TIA object family through
 * public state, so the Color-class object/colour path is exercised. Returns 0
 * and writes nothing for a null destination or a capacity below 4096; the
 * builder assembles the image in a local buffer before touching the
 * destination, so a refusal leaves it unchanged. No assembler or emulator
 * output contributes to the image. */
size_t twx_fixture_build_object_probe(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "audio-probe" guest and returns 4096 on success.
 * The guest is the unchanged frame-probe playfield setup preceded by AUDC0=4,
 * AUDF0=31 and AUDV0=15 writes, assembled from hand-authored bytes at
 * fixture-build time. Same refusal contract as twx_fixture_build_frame_probe;
 * no assembler or emulator output contributes to the image. */
size_t twx_fixture_build_audio_probe(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "frame-stall" guest and returns 4096 on success.
 * The guest consumes clocks but never writes VSYNC. Same refusal contract as
 * twx_fixture_build_frame_probe. */
size_t twx_fixture_build_frame_stall(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "input-probe" guest and returns 4096 on success.
 * The guest disables input latching, configures the console switches as inputs,
 * writes a boot sentinel at $8A and two counters at $8B/$8C, then runs a
 * per-frame sample block and a four-region kernel: region 1 paints the first
 * packed switch sample, region 2 the mid-visible sample, region 3 the position
 * counter and region 4 the frame counter. The sample block is re-entered every
 * frame through a computed JMP. All bytes are hand-authored at fixture-build
 * time; no assembler or emulator output contributes to the image. Same refusal
 * contract as twx_fixture_build_frame_probe. */
size_t twx_fixture_build_input_probe(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "latency-probe" guest and returns 4096 on success.
 * The guest disables input latching, configures the console switches as inputs,
 * writes a boot sentinel at $8A and a frame counter at $8B, then runs a frame
 * loop whose sample block executes on the raster line after the VSYNC fall (a
 * `STA WSYNC` separates it from the boundary chunk). The sample block packs the
 * three active-low switch registers into $83 and the 192-line visible region
 * paints that code, so the first guest sample change and the first changed
 * output frame occur in the same retro_run call as the press. The frame loop is
 * re-entered through a computed JMP to its VSYNC-on head. All bytes are
 * hand-authored at fixture-build time; no assembler or emulator output
 * contributes to the image. Same refusal contract as
 * twx_fixture_build_frame_probe. */
size_t twx_fixture_build_latency_probe(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "openbus-frame" guest and returns 4096 on success.
 * The guest is the frame-probe playfield setup followed by a frame kernel that
 * performs one unmodeled TIA read through the guest bus (`LDA $0E` returns the
 * operand-fetch latch), records it at RIOT RAM $80, and then runs the same
 * three-line VSYNC / VBLANK / 192-line visible / overscan schedule as
 * frame-probe. The COLUPF $3E / COLUBK $00 / PF0 $10 playfield publishes at
 * least two distinct codes, so the neutral pass is non-uniform and the loop
 * reaches the call cap. Same refusal contract as twx_fixture_build_frame_probe;
 * no assembler or emulator output contributes to the image. */
size_t twx_fixture_build_openbus_frame(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "openbus-input" guest and returns 4096 on success.
 * The guest disables input latching, configures the console switches as inputs,
 * re-samples SWCHA $0280 and INPT4 $000C once per frame, advances a frame
 * counter and paints the fixed frame-probe playfield. The fixed picture keeps
 * the distinct-code and non-background counters independent of the sampled
 * value, so the neutral pass is non-uniform and the loop reaches the call cap.
 * Same refusal contract as twx_fixture_build_frame_probe. */
size_t twx_fixture_build_openbus_input(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "openbus-rmw-frame" guest and returns 4096 on
 * success. The guest runs a VSYNC frame loop whose body performs `INC $80`, a
 * read-modify-write on a bus-visible RIOT RAM location, and paints the
 * frame-probe playfield. The write-latch and RMW order are asserted in the
 * open-bus unit lane, not from this snapshot. Same refusal contract as
 * twx_fixture_build_frame_probe. */
size_t twx_fixture_build_openbus_rmw_frame(uint8_t *destination,
                                           size_t capacity);

/* Writes the authored 4 KiB "openbus-audio" guest and returns 4096 on success.
 * The guest prepends audible AUDC0/AUDF0/AUDV0 writes and one unmodeled TIA
 * read to the frame-probe playfield frame, so the neutral pass reaches the audio
 * rung at the call cap. Same refusal contract as
 * twx_fixture_build_frame_probe. */
size_t twx_fixture_build_openbus_audio(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "openbus-read-mask" guest and returns 4096 on
 * success. The guest reads $30 and $70 (never $00), stores both bytes at RIOT
 * RAM $80/$81 and paints them over the playfield. Same refusal contract as
 * twx_fixture_build_frame_probe. */
size_t twx_fixture_build_openbus_read_mask(uint8_t *destination,
                                           size_t capacity);

/* Writes the authored 4 KiB "openbus-alias" guest and returns 4096 on success.
 * The guest reads the TIA aliases $200E/$400E/$800E and the cartridge bytes
 * $F00E/$F03C, stores them at $80..$84 and paints two of them over the
 * playfield. Same refusal contract as twx_fixture_build_frame_probe. */
size_t twx_fixture_build_openbus_alias(uint8_t *destination, size_t capacity);

/* Writes the authored 4 KiB "openbus-riot-decode" guest and returns 4096 on
 * success. The guest writes TIM1T $42 at $0294, reads $0284/$0286/$028C/$028E/
 * $0294, stores them at $80..$84 and paints two of them over the playfield.
 * Same refusal contract as twx_fixture_build_frame_probe. */
size_t twx_fixture_build_openbus_riot_decode(uint8_t *destination,
                                             size_t capacity);

/* Writes the authored 4 KiB "openbus-cart-chain" guest and returns 4096 on
 * success. The guest runs `LDX #$F0; LDA $FF4C,X` so the discarded page-cross
 * dummy read is the cartridge byte at $FF3C, then reads INPT4 $000C and INTIM
 * $0284, stores the three results at $80..$82 and paints two of them over the
 * playfield. Same refusal contract as twx_fixture_build_frame_probe. */
size_t twx_fixture_build_openbus_cart_chain(uint8_t *destination,
                                            size_t capacity);

#endif
