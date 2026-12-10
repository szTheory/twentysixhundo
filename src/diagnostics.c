#include "internal/twx_internal.h"

#include <string.h>

static twx_diagnostic_cpu_stage map_cpu_stage(twx_cpu_stage stage)
{
    switch (stage) {
    case TWX_CPU_FETCH:
        return TWX_DIAG_STAGE_FETCH;
    case TWX_CPU_EXECUTE:
        return TWX_DIAG_STAGE_EXECUTE;
    case TWX_CPU_RESET:
    case TWX_CPU_STOPPED:
    default:
        return TWX_DIAG_STAGE_UNKNOWN;
    }
}

/* Append one event to the caller-owned ring. The canary/corrupt check runs
 * before any dereference of the caller's event array. Returns false and sets
 * corrupt on a mismatched or already-corrupt record. On success the event's
 * sequence is assigned from the monotonic counter. */
static bool twx_diagnostics_append(twx_diagnostics *diagnostics,
                                   twx_diagnostic_event *event)
{
    uint64_t sequence;

    if (diagnostics->canary != (uint32_t)TWX_DIAGNOSTICS_CANARY ||
        diagnostics->corrupt) {
        diagnostics->corrupt = true;
        return false;
    }
    sequence = diagnostics->sequence;
    event->sequence = sequence;
    diagnostics->events[diagnostics->next] = *event;
    diagnostics->next = (diagnostics->next + 1u) % diagnostics->capacity;
    if (diagnostics->count < diagnostics->capacity) {
        diagnostics->count++;
    } else {
        diagnostics->overwrites++;
    }
    if (diagnostics->sequence != UINT64_MAX) {
        diagnostics->sequence++;
    }
    return true;
}

twx_status twx_diagnostics_init(twx_diagnostics *diagnostics,
                                twx_diagnostic_event *events,
                                size_t capacity)
{
    if (diagnostics == NULL || events == NULL || capacity == 0u) {
        return TWX_INVALID_ARGUMENT;
    }
    memset(diagnostics, 0, sizeof(*diagnostics));
    diagnostics->events = events;
    diagnostics->capacity = capacity;
    diagnostics->canary = (uint32_t)TWX_DIAGNOSTICS_CANARY;
    return TWX_OK;
}

void twx_machine_set_diagnostics(twx_machine *machine,
                                 twx_diagnostics *diagnostics)
{
    if (machine == NULL) {
        return;
    }
    machine->diagnostics = diagnostics; /* NULL detaches. */
}

size_t twx_diagnostics_count(const twx_diagnostics *diagnostics)
{
    return diagnostics == NULL ? 0u : diagnostics->count;
}

uint64_t twx_diagnostics_overwrites(const twx_diagnostics *diagnostics)
{
    return diagnostics == NULL ? 0u : diagnostics->overwrites;
}

uint64_t twx_diagnostics_sequence(const twx_diagnostics *diagnostics)
{
    return diagnostics == NULL ? 0u : diagnostics->sequence;
}

bool twx_diagnostics_corrupt(const twx_diagnostics *diagnostics)
{
    return diagnostics == NULL || diagnostics->corrupt ||
           diagnostics->canary != (uint32_t)TWX_DIAGNOSTICS_CANARY;
}

twx_status twx_diagnostics_get_event(const twx_diagnostics *diagnostics,
                                     size_t index,
                                     twx_diagnostic_event *out)
{
    size_t physical;

    if (diagnostics == NULL || out == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (diagnostics->corrupt ||
        diagnostics->canary != (uint32_t)TWX_DIAGNOSTICS_CANARY) {
        return TWX_INVALID_ARGUMENT;
    }
    if (index >= diagnostics->count) {
        return TWX_INVALID_ARGUMENT;
    }
    physical = (diagnostics->next + diagnostics->capacity -
                diagnostics->count + index) %
               diagnostics->capacity;
    *out = diagnostics->events[physical];
    return TWX_OK;
}

twx_status twx_diagnostics_first_fault(const twx_diagnostics *diagnostics,
                                       twx_diagnostic_first_fault *out)
{
    if (diagnostics == NULL || out == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    if (diagnostics->corrupt ||
        diagnostics->canary != (uint32_t)TWX_DIAGNOSTICS_CANARY) {
        return TWX_INVALID_ARGUMENT;
    }
    *out = diagnostics->first_fault;
    return TWX_OK;
}

/* Capture one stop event at the decision point. The caller invokes this
 * immediately before the machine sets its stop flag (and, for CPU sites,
 * before it overwrites cpu_stage), so the recorded stage is the pre-stop
 * stage. The helper never mutates machine stop bookkeeping. */
void twx_diagnostics_capture_stop(twx_machine *machine,
                                  twx_diagnostic_domain domain,
                                  twx_stop_reason reason)
{
    twx_diagnostic_event event;
    twx_diagnostics *diagnostics;

    if (machine == NULL || machine->diagnostics == NULL) {
        return;
    }
    diagnostics = machine->diagnostics;
    if (diagnostics->canary != (uint32_t)TWX_DIAGNOSTICS_CANARY ||
        diagnostics->corrupt) {
        diagnostics->corrupt = true;
        return;
    }

    memset(&event, 0, sizeof event);
    event.sequence = 0u;
    event.guest_color_clock = machine->guest_color_clock;
    /* Only a CPU fetch fault is "the instruction that faulted": at a CPU
     * fetch the program counter has already advanced past the opcode. A TIA
     * or audio fault can land in the same FETCH interval but is not a fetch,
     * so it records the current program counter and last fetched opcode. */
    event.pc = (domain == TWX_DIAG_DOMAIN_CPU &&
                machine->cpu_stage == TWX_CPU_FETCH)
                   ? (uint16_t)(machine->program_counter - 1u)
                   : machine->program_counter;
    event.opcode = machine->opcode;
    event.detail = 0u;
    event.domain = domain;
    event.stage = map_cpu_stage(machine->cpu_stage);
    event.stop_reason = reason;

    if (!twx_diagnostics_append(diagnostics, &event)) {
        return;
    }
    if (!diagnostics->first_fault.present) {
        diagnostics->first_fault.present = true;
        diagnostics->first_fault.sequence = event.sequence;
        diagnostics->first_fault.guest_color_clock = event.guest_color_clock;
        diagnostics->first_fault.pc = event.pc;
        diagnostics->first_fault.opcode = event.opcode;
        diagnostics->first_fault.domain = event.domain;
        diagnostics->first_fault.stage = event.stage;
        diagnostics->first_fault.stop_reason = event.stop_reason;
    }
}
