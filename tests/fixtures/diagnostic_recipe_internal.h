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

#endif
