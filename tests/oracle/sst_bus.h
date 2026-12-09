#ifndef TWX_ORACLE_SST_BUS_H
#define TWX_ORACLE_SST_BUS_H

/*
 * Test-only flat 64 KiB bus for the SingleStepTests oracle runner. It provides
 * the two bus symbols the CPU needs, so src/cpu6507.c runs unchanged against it.
 */

#include <stddef.h>
#include <stdint.h>

#define SST_BUS_LOG_CAPACITY 32u

typedef struct sst_bus_entry {
    uint16_t address;
    uint8_t value;
    uint8_t is_write;
} sst_bus_entry;

void sst_bus_clear_log(void);
size_t sst_bus_log_count(void);
int sst_bus_log_overflowed(void);
sst_bus_entry sst_bus_log_entry(size_t index);
void sst_bus_poke(uint16_t address, uint8_t value);
uint8_t sst_bus_peek(uint16_t address);

#endif
