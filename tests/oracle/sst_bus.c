#include "sst_bus.h"

#include "internal/twx_internal.h"

static uint8_t flat_ram[65536];
static sst_bus_entry access_log[SST_BUS_LOG_CAPACITY];
static size_t access_count;
static int access_overflow;

static void log_access(uint16_t address, uint8_t value, uint8_t is_write)
{
    if (access_count < SST_BUS_LOG_CAPACITY) {
        access_log[access_count].address = address;
        access_log[access_count].value = value;
        access_log[access_count].is_write = is_write;
        access_count++;
    } else {
        access_overflow = 1;
    }
}

uint8_t twx_bus_read(twx_machine *machine, uint16_t address)
{
    uint8_t value = flat_ram[address];
    (void)machine;
    log_access(address, value, 0u);
    return value;
}

void twx_bus_write(twx_machine *machine, uint16_t address, uint8_t value)
{
    (void)machine;
    flat_ram[address] = value;
    log_access(address, value, 1u);
}

void sst_bus_clear_log(void)
{
    access_count = 0u;
    access_overflow = 0;
}

size_t sst_bus_log_count(void)
{
    return access_count;
}

int sst_bus_log_overflowed(void)
{
    return access_overflow;
}

sst_bus_entry sst_bus_log_entry(size_t index)
{
    sst_bus_entry empty = {0u, 0u, 0u};
    return index < access_count ? access_log[index] : empty;
}

void sst_bus_poke(uint16_t address, uint8_t value)
{
    flat_ram[address] = value;
}

uint8_t sst_bus_peek(uint16_t address)
{
    return flat_ram[address];
}
