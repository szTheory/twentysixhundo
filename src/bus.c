#include "internal/twx_internal.h"

static void trace_bus(twx_machine *machine,
                      uint16_t address,
                      uint8_t value,
                      twx_bus_device device,
                      bool write)
{
#ifdef TWX_TEST_TRACE
    if (machine->test_trace_count < 4096u) {
        twx_bus_trace_record *record =
            &machine->test_trace_records[machine->test_trace_count++];
        record->cycle = machine->cpu_cycle_count;
        record->address = address;
        record->value = value;
        record->device = device;
        record->write = write;
    } else {
        machine->test_trace_overflow = true;
    }
#else
    (void)machine;
    (void)address;
    (void)value;
    (void)device;
    (void)write;
#endif
}

#ifdef TWX_ENABLE_PC_TRACE
/* Append one access to the bounded PC ring. Mirrors the caller-owned
 * diagnostics ring contract (src/diagnostics.c): the record is written at the
 * head, the head advances modulo capacity, count saturates at capacity, and
 * overwrites counts each eviction so a full tail is never mistaken for the
 * whole run. The ring never enters the snapshot wire. */
static void trace_pc_bus(twx_machine *machine,
                         uint16_t address,
                         uint8_t value,
                         twx_bus_device device,
                         bool write)
{
    twx_pc_trace_record *record =
        &machine->pc_trace_records[machine->pc_trace_next];

    record->guest_color_clock = machine->guest_color_clock;
    record->pc = machine->program_counter;
    record->address = address;
    record->value = value;
    record->device = device;
    record->write = write;
    machine->pc_trace_next =
        (machine->pc_trace_next + 1u) % TWX_PC_TRACE_CAPACITY;
    if (machine->pc_trace_count < TWX_PC_TRACE_CAPACITY) {
        machine->pc_trace_count++;
    } else {
        machine->pc_trace_overwrites++;
    }
}
#endif

static twx_bus_device decode_device(uint16_t address)
{
    if ((address & 0x1000u) != 0u) {
        return TWX_BUS_CARTRIDGE;
    }
    if ((address & 0x0080u) == 0u) {
        return TWX_BUS_TIA;
    }
    if ((address & 0x0200u) == 0u) {
        return TWX_BUS_RIOT_RAM;
    }
    return TWX_BUS_RIOT_IO;
}

/* One range-guarded compare: an access whose folded address lies in the
 * board's hotspot window selects the bank numbered by its distance from the
 * first hotspot. Boards without a window have hotspot_count 0, so the
 * unsigned difference never passes. Only guest bus traffic reaches this. */
static void cartridge_hotspot(twx_machine *machine, uint16_t physical_address)
{
    const uint16_t index =
        (uint16_t)(physical_address - machine->cart_state.hotspot_first);

    if (index < machine->cart_state.hotspot_count) {
        machine->cart_state.bank = (uint8_t)index;
        machine->cart_state.bank_offset =
            (uint16_t)(index << machine->cart_state.bank_shift);
    }
}

static void e0_select(twx_machine *machine, uint16_t address)
{
    const twx_cartridge_board *board = twx_cartridge_board_find(machine->cartridge_board);
    size_t i;
    for (i = 0u; i < board->register_count; ++i) {
        const twx_cartridge_register *reg = &board->registers[i];
        if (address >= reg->first && address <= reg->last) {
            const uint8_t bank = (uint8_t)(address & 7u);
            if (i == 0u) {
                machine->cart_state.bank = bank;
                machine->cart_state.bank_offset = (uint16_t)((uint16_t)bank << board->bank_shift);
            } else {
                machine->cart_state.selectors[i - 1u] = bank;
            }
            break;
        }
    }
}

static size_t e0_rom_index(const twx_machine *machine, uint16_t address)
{
    const twx_cartridge_board *board = twx_cartridge_board_find(machine->cartridge_board);
    const unsigned window = (address & 0x0fffu) >> board->bank_shift;
    const uint8_t bank = window == 0u ? machine->cart_state.bank :
        window == 3u ? board->fixed_final_bank : machine->cart_state.selectors[window - 1u];
    return ((size_t)bank << board->bank_shift) | (address & board->mirror_mask);
}

static bool cartridge_ram_window(const twx_machine *machine, uint16_t address)
{
    return address >= 0x1000u && address <= 0x10ffu &&
        (machine->cartridge_board == TWX_CART_BANKED_F8SC_8K ||
         machine->cartridge_board == TWX_CART_BANKED_F6SC_16K ||
         machine->cartridge_board == TWX_CART_BANKED_F4SC_32K);
}

uint8_t twx_bus_read(twx_machine *machine, uint16_t address)
{
    const uint16_t physical_address = (uint16_t)(address & 0x1fffu);
    const twx_bus_device device = decode_device(physical_address);
    uint8_t value;

    switch (device) {
    case TWX_BUS_CARTRIDGE:
        if (machine->cartridge_board == TWX_CART_BANKED_E0_8K) {
            e0_select(machine, physical_address);
            value = machine->cartridge[e0_rom_index(machine, physical_address)];
        } else if (cartridge_ram_window(machine, physical_address)) {
            const uint16_t index = physical_address & 0x7fu;
            if (physical_address < 0x1080u) {
                machine->cart_ram[index] = machine->bus_latch;
            }
            value = machine->cart_ram[index];
        } else {
            cartridge_hotspot(machine, physical_address);
            value = machine->cartridge[machine->cart_state.bank_offset +
                                       (physical_address & machine->cartridge_mask)];
        }
        break;
    case TWX_BUS_TIA:
        value = twx_tia_read(machine, (uint8_t)physical_address);
        break;
    case TWX_BUS_RIOT_RAM:
    case TWX_BUS_RIOT_IO:
        value = twx_riot_read(machine, physical_address);
        break;
    default:
        value = 0xffu;
        break;
    }
    /* The latch takes the value this access places on the bus, so a later
     * unmodeled read returns it unchanged. This is the only read-side update. */
    machine->bus_latch = value;
    trace_bus(machine, physical_address, value, device, false);
#ifdef TWX_TEST_TRACE
    /* Unconditional test-only work counter: unlike the trace ring it counts
     * every access, including those beyond the 4,096-record bound. */
    machine->bus_access_count++;
#endif
#ifdef TWX_ENABLE_PC_TRACE
    trace_pc_bus(machine, physical_address, value, device, false);
#endif
    return value;
}

void twx_bus_write(twx_machine *machine, uint16_t address, uint8_t value)
{
    const uint16_t physical_address = (uint16_t)(address & 0x1fffu);
    const twx_bus_device device = decode_device(physical_address);

    switch (device) {
    case TWX_BUS_TIA:
        twx_tia_write(machine, (uint8_t)physical_address, value);
        break;
    case TWX_BUS_RIOT_RAM:
    case TWX_BUS_RIOT_IO:
        twx_riot_write(machine, physical_address, value);
        break;
    case TWX_BUS_CARTRIDGE:
        if (machine->cartridge_board == TWX_CART_BANKED_E0_8K) {
            e0_select(machine, physical_address);
        } else if (cartridge_ram_window(machine, physical_address)) {
            if (physical_address < 0x1080u) {
                machine->cart_ram[physical_address & 0x7fu] = value;
            }
        } else {
            cartridge_hotspot(machine, physical_address);
        }
        break;
    default:
        break;
    }
    /* A write drives its own value onto the bus. This is the only write-side
     * update; no per-device copy exists. */
    machine->bus_latch = value;
    trace_bus(machine, physical_address, value, device, true);
#ifdef TWX_TEST_TRACE
    /* Every guest write is a bus access; the counter is never bounded. */
    machine->bus_access_count++;
#endif
#ifdef TWX_ENABLE_PC_TRACE
    trace_pc_bus(machine, physical_address, value, device, true);
#endif
}

#ifdef TWX_TEST_TRACE
void twx_test_trace_clear(twx_machine *machine)
{
    machine->test_trace_count = 0u;
    machine->test_trace_overflow = false;
}

size_t twx_test_trace_count(const twx_machine *machine)
{
    return machine->test_trace_count;
}

bool twx_test_trace_get(const twx_machine *machine,
                        size_t index,
                        twx_bus_trace_record *record)
{
    if (record == NULL || index >= machine->test_trace_count) {
        return false;
    }
    *record = machine->test_trace_records[index];
    return true;
}
#endif

#ifdef TWX_ENABLE_PC_TRACE
void twx_pc_trace_clear(twx_machine *machine)
{
    machine->pc_trace_next = 0u;
    machine->pc_trace_count = 0u;
    machine->pc_trace_overwrites = 0u;
}

size_t twx_pc_trace_count(const twx_machine *machine)
{
    return machine->pc_trace_count;
}

uint64_t twx_pc_trace_overwrites(const twx_machine *machine)
{
    return machine->pc_trace_overwrites;
}

bool twx_pc_trace_get(const twx_machine *machine,
                      size_t index,
                      twx_pc_trace_record *record)
{
    size_t physical;

    if (record == NULL || index >= machine->pc_trace_count) {
        return false;
    }
    physical = (machine->pc_trace_next + TWX_PC_TRACE_CAPACITY -
                machine->pc_trace_count + index) %
               TWX_PC_TRACE_CAPACITY;
    *record = machine->pc_trace_records[physical];
    return true;
}
#endif
