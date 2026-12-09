#ifndef TWX_ORACLE_SST_JSON_H
#define TWX_ORACLE_SST_JSON_H

/*
 * Test-only bounded reader for one SingleStepTests-format test line.
 * Project-owned JSON subset: no escapes, no recursion, fixed-size output.
 */

#include <stddef.h>
#include <stdint.h>

#define SST_MAX_LINE 16384u
#define SST_MAX_RAM 64u
#define SST_MAX_CYCLES 16u

typedef enum sst_parse_status {
    SST_PARSE_OK = 0,
    SST_PARSE_TOO_LONG,
    SST_PARSE_SYNTAX,
    SST_PARSE_RANGE,
    SST_PARSE_SCHEMA,
    SST_PARSE_BOUNDS
} sst_parse_status;

typedef struct sst_ram_entry {
    uint16_t address;
    uint8_t value;
} sst_ram_entry;

typedef struct sst_state {
    uint16_t pc;
    uint8_t s;
    uint8_t a;
    uint8_t x;
    uint8_t y;
    uint8_t p;
    uint8_t ram_count;
    sst_ram_entry ram[SST_MAX_RAM];
} sst_state;

typedef struct sst_cycle {
    uint16_t address;
    uint8_t value;
    uint8_t is_write;
} sst_cycle;

typedef struct sst_test {
    uint8_t name_bytes[3];
    sst_state initial;
    sst_state final_state;
    uint8_t cycle_count;
    sst_cycle cycles[SST_MAX_CYCLES];
} sst_test;

/* Parses exactly one test line. On any status other than OK, *out is zeroed. */
sst_parse_status sst_parse_test_line(const char *line, size_t length, sst_test *out);

/* Stable upper-case token such as "SST_PARSE_RANGE". */
const char *sst_parse_status_name(sst_parse_status status);

#endif
