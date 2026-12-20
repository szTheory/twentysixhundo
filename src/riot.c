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
        break;
    }
}

uint8_t twx_riot_read(twx_machine *machine, uint16_t address)
{
    uint8_t external;
    uint8_t driven;
    uint8_t port;

    if ((address & 0x0200u) == 0u) {
        return machine->riot_ram[address & 0x007fu];
    }

    switch (address & 0x000fu) {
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
        port = (uint8_t)((machine->riot_port_a_latch & driven) |
                         (external & (uint8_t)~driven));
        return port;
    case 0x01u:
        return machine->riot_port_a_ddr;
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
        return (uint8_t)((machine->riot_port_b_latch & driven) |
                         (external & (uint8_t)~driven));
    case 0x03u:
        return machine->riot_port_b_ddr;
    case 0x04u:
        if (!machine->riot_timer_underflow_this_tick) {
            machine->riot_timer_interrupt_flag = false;
        }
        return machine->riot_timer_value;
    case 0x05u:
        return machine->riot_timer_interrupt_flag ? 0x80u : 0u;
    default:
        return 0xffu;
    }
}
