#include "internal/twx_internal.h"

#include <string.h>

void twx_riot_restart(twx_machine *machine)
{
    memset(machine->riot_ram, 0, sizeof(machine->riot_ram));
    machine->riot_port_a_latch = 0u;
    machine->riot_port_a_ddr = 0u;
    machine->riot_port_b_latch = 0u;
    machine->riot_port_b_ddr = 0u;
    /* The R6532 RES clears the four I/O registers and disables interrupts, but
     * the interval timer is not one of those registers: it free-runs and its
     * reset value is not specified. The model chooses a deterministic
     * free-running power-on state: value $FF, divide-by-64 prescale, phase 1.
     * This is a documented model policy (docs/hardware-timing.md), not a
     * claimed hardware value. Any TIM1T/TIM8T/TIM64T/T1024T write overrides it
     * exactly as load_timer specifies. */
    machine->riot_timer_value = 0xffu;
    machine->riot_timer_prescale = 64u;
    machine->riot_timer_phase = 1u;
    machine->riot_timer_running = true;
    machine->riot_timer_interrupt_flag = false;
    machine->riot_timer_underflow_this_tick = false;
}

void twx_riot_tick(twx_machine *machine)
{
    machine->riot_timer_underflow_this_tick = false;
    if (!machine->riot_timer_running) {
        return;
    }

    if (machine->riot_timer_phase > 1u) {
        machine->riot_timer_phase--;
        return;
    }

    if (machine->riot_timer_value == 0u) {
        machine->riot_timer_value = 0xffu;
        machine->riot_timer_interrupt_flag = true;
        machine->riot_timer_underflow_this_tick = true;
        machine->riot_timer_prescale = 1u;
    } else {
        machine->riot_timer_value--;
    }
    machine->riot_timer_phase = machine->riot_timer_prescale;
}

static void load_timer(twx_machine *machine,
                       uint8_t value,
                       uint16_t prescale)
{
    machine->riot_timer_value = value;
    machine->riot_timer_prescale = prescale;
    /* The source waveform starts the first decrement on the next CPU clock. */
    machine->riot_timer_phase = 1u;
    machine->riot_timer_running = true;
    machine->riot_timer_interrupt_flag = false;
    machine->riot_timer_underflow_this_tick = false;
}

void twx_riot_write(twx_machine *machine, uint16_t address, uint8_t value)
{
    if ((address & 0x0200u) == 0u) {
        machine->riot_ram[address & 0x007fu] = value;
        return;
    }

    switch (address & 0x000fu) {
    case 0x00u:
        machine->riot_port_a_latch = value;
        break;
    case 0x01u:
        machine->riot_port_a_ddr = value;
        break;
    case 0x02u:
        machine->riot_port_b_latch = value;
        break;
    case 0x03u:
        machine->riot_port_b_ddr = value;
        break;
    case 0x04u:
        load_timer(machine, value, 1u);
        break;
    case 0x05u:
        load_timer(machine, value, 8u);
        break;
    case 0x06u:
        load_timer(machine, value, 64u);
        break;
    case 0x07u:
        load_timer(machine, value, 1024u);
        break;
    default:
#ifdef TWX_ENABLE_IO_COUNTERS
        /* Phase 54 INST-01: the RIOT write decode keeps the wider A0-A3 mask,
         * so cases 8-15 ($0288-$028F and aliases) are the unmodeled write
         * default. The RIOT RAM early return and cases 0-7 never reach here. */
        machine->riot_unmodeled_writes++;
#endif
        break;
    }
}

uint8_t twx_riot_read(twx_machine *machine, uint16_t address)
{
    uint8_t external;
    uint8_t driven;
    uint8_t value = 0u;

    if ((address & 0x0200u) == 0u) {
        return machine->riot_ram[address & 0x007fu];
    }

    /* Reads decode A0-A2, so every 3-bit value is a register: 0-3 the ports,
     * 4/6 INTIM and 5/7 TIMINT. No read fallback branch exists. Writes keep
     * the wider A0-A3 decode (a locked decision), so a write at $0288-$028F
     * or $0298-$029F decodes to an A3-set default and is dropped rather than
     * aliasing the low register. The $0294-$0297 timer loads are unaffected
     * because they map to the same cases under either mask. See the named
     * decode limit in docs/hardware-timing.md. */
    switch (address & 0x0007u) {
    case 0x00u:
        external = 0xffu;
        if (machine->input_snapshot.joystick_up) {
            external = (uint8_t)(external & (uint8_t)~0x10u);
        }
        if (machine->input_snapshot.joystick_down) {
            external = (uint8_t)(external & (uint8_t)~0x20u);
        }
        if (machine->input_snapshot.joystick_left) {
            external = (uint8_t)(external & (uint8_t)~0x40u);
        }
        if (machine->input_snapshot.joystick_right) {
            external = (uint8_t)(external & (uint8_t)~0x80u);
        }
        driven = machine->riot_port_a_ddr;
        value = (uint8_t)((machine->riot_port_a_latch & driven) |
                          (external & (uint8_t)~driven));
        break;
    case 0x01u:
        value = machine->riot_port_a_ddr;
        break;
    case 0x02u:
        /* The 2600 board uses Port B as console-switch input. Reset and Select
         * are active-low; other switch lines are not modeled and are held
         * high by this deterministic profile policy. The RIOT still supports
         * DDRB and output-latch operation as the R6532 device does. */
        external = 0xffu;
        if (machine->input_snapshot.console_reset) {
            external = (uint8_t)(external & (uint8_t)~0x01u);
        }
        if (machine->input_snapshot.console_select) {
            external = (uint8_t)(external & (uint8_t)~0x02u);
        }
        /* R6532 output-directed Port B pins read from their data register;
         * input-directed pins continue to expose their external pin level. */
        driven = machine->riot_port_b_ddr;
        value = (uint8_t)((machine->riot_port_b_latch & driven) |
                          (external & (uint8_t)~driven));
        break;
    case 0x03u:
        value = machine->riot_port_b_ddr;
        break;
    case 0x04u:
    case 0x06u:
        if (!machine->riot_timer_underflow_this_tick) {
            machine->riot_timer_interrupt_flag = false;
        }
        value = machine->riot_timer_value;
        break;
    case 0x05u:
    case 0x07u:
        value = machine->riot_timer_interrupt_flag ? 0x80u : 0u;
        break;
    }
    return value;
}
