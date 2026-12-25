#include "host.h"
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_scancode.h>

static void clear_restore_pending(twx_host *h)
{
    h->first_advance_input=(twx_input){0};
    h->first_advance_pending=false;
    h->guest_clock_pending=false;
    h->held_key_suppression=0;
}

/* Clear the host-owned ring for a fresh session. The record and event array
 * live in the host struct, which outlives the machine attachment. */
static bool host_diagnostics_init(twx_host *h)
{
    return twx_diagnostics_init(&h->diagnostics, h->diagnostic_events,
                                TWX_HOST_DIAGNOSTIC_EVENTS) == TWX_OK;
}

static const char *state_directory(twx_host *h,char **owned_directory)
{
    *owned_directory=NULL;
    if(h->state_directory) return h->state_directory;
    *owned_directory=SDL_GetPrefPath("twentysixhundo","twentysixhundo");
    return *owned_directory;
}

static bool supported_snapshot_extent(size_t size)
{
    return size==TWX_HOST_STATE_SIZE_V1 || size==TWX_HOST_STATE_SIZE_V2 ||
        size==TWX_HOST_STATE_SIZE_V3 || size==TWX_HOST_STATE_SIZE_V4 ||
        size==TWX_HOST_STATE_SIZE_V5 || size==TWX_HOST_STATE_SIZE_V6 ||
        size==TWX_HOST_STATE_SIZE_V8;
}

/* TWX_SNAPSHOT_MISMATCH also covers a wrong cartridge identity, which must stay
 * silent. The public snapshot contract documents the 16-bit little-endian
 * format version at offset 8, and formats 6/8 and 7/9 name the NTSC and PAL timing
 * domains. A refused record is cross-region only when its documented domain
 * differs from the live machine's profile. */
static bool snapshot_is_cross_region(const uint8_t *bytes,size_t size,twx_profile_id profile)
{
    unsigned version;
    if(size<10) return false;
    version=(unsigned)bytes[8] | ((unsigned)bytes[9]<<8);
    if(version==7u || version==TWX_SNAPSHOT_FORMAT_VERSION_PAL) return profile!=TWX_PROFILE_PAL_COLOR;
    if(version==6u || version==TWX_SNAPSHOT_FORMAT_VERSION) return profile==TWX_PROFILE_PAL_COLOR;
    return false;
}

static twx_input snapshot_input(const uint8_t *bytes)
{
    return (twx_input){bytes[364]!=0,bytes[365]!=0,bytes[366]!=0,
        bytes[367]!=0,bytes[368]!=0,bytes[369]!=0,bytes[370]!=0};
}

bool twx_host_open_region(twx_host *h, const char *path, twx_cartridge_id board,
                          twx_presentation_region region)
{
    uint8_t bytes[TWX_ROM_BUFFER];
    const twx_profile_id profile=twx_presentation_profile_for_region(region);
    memset(h, 0, sizeof(*h));
    h->board=board; h->files=twx_file_defaults(); h->load=twx_machine_load_cartridge;
    h->advance=twx_machine_advance; h->reset=twx_machine_reset;
    /* The sentinel means the region has no modeled profile. Refuse before the
     * ROM is read so an unmodeled region cannot even open a content file. */
    if(profile==(twx_profile_id)-1) { h->rom_result=TWX_ROM_NATIVE; return false; }
    size_t n=0;
    h->rom_result=twx_rom_read(path,board,bytes,&n,&h->files);
    if(h->rom_result!=TWX_ROM_OK) return false;
    if(twx_machine_create(profile, &h->machine) != TWX_OK) { h->rom_result=TWX_ROM_NATIVE; return false; }
    if (h->load(h->machine, board, bytes, n) != TWX_OK) {
        h->rom_result=TWX_ROM_NATIVE;
        twx_host_close(h); return false;
    }
    if (!host_diagnostics_init(h)) {
        h->rom_result=TWX_ROM_NATIVE;
        twx_host_close(h); return false;
    }
    twx_machine_set_diagnostics(h->machine, &h->diagnostics);
    /* The machine and the presentation row are selected from the same region,
     * so they cannot disagree. This must run after the open memset, which
     * clears the presentation's region byte. */
    twx_presentation_select_region(&h->presentation, region);
    h->profile=profile;
    return true;
}
bool twx_host_open(twx_host *h, const char *path, twx_cartridge_id board)
{
    return twx_host_open_region(h,path,board,TWX_PRESENTATION_NTSC);
}
/* Presentation-only selection. Applied by the caller after twx_host_open,
 * because the open memsets the host (and its presentation) first. */
bool twx_host_select_palette(twx_host *h,twx_palette_id id)
{
    if(!h) return false;
    twx_presentation_select_palette(&h->presentation,id);
    return true;
}
bool twx_host_replace(twx_host *h,const char *path)
{
    uint8_t bytes[TWX_ROM_BUFFER]; size_t n=0;
    h->state_action=TWX_HOST_STATE_NONE;
    h->rom_result=twx_rom_read(path,h->board,bytes,&n,&h->files);
    if(h->rom_result!=TWX_ROM_OK) { h->refused=true; return false; }
    if(h->load(h->machine,h->board,bytes,n)!=TWX_OK) { h->rom_result=TWX_ROM_NATIVE; h->refused=true; return false; }
    if(!host_diagnostics_init(h)) { h->rom_result=TWX_ROM_NATIVE; h->refused=true; return false; }
    twx_machine_set_diagnostics(h->machine,&h->diagnostics);
    clear_restore_pending(h);
    h->physical_down=0;
    h->input=(twx_input){0}; h->guest_cc=h->calls=h->native_boundaries=0;
    h->debt=h->remainder=0; h->clock_initialized=false; h->slept_last_turn=false;
    twx_presentation_reset(&h->presentation); h->audio_pcm_count=0u; ++h->audio_epoch;
    h->refused=false; h->stopped=false; h->error=TWX_HOST_OK;
    return true;
}
static const char *diagnostic_stage_name(twx_diagnostic_cpu_stage stage)
{
    switch(stage) {
    case TWX_DIAG_STAGE_FETCH: return "fetch";
    case TWX_DIAG_STAGE_DECODE: return "decode";
    case TWX_DIAG_STAGE_EXECUTE: return "execute";
    case TWX_DIAG_STAGE_READ: return "read";
    case TWX_DIAG_STAGE_WRITE: return "write";
    case TWX_DIAG_STAGE_INTERRUPT: return "interrupt";
    case TWX_DIAG_STAGE_UNKNOWN:
    default: return "unknown";
    }
}

static const char *diagnostic_reason_name(twx_stop_reason reason)
{
    switch(reason) {
    case TWX_STOP_BUDGET_EXHAUSTED: return "budget";
    case TWX_STOP_UNSUPPORTED_EXECUTION: return "unsupported";
    case TWX_STOP_GUEST_FAULT: return "guest-fault";
    default: return "unknown";
    }
}

static const char *diagnostic_domain_name(twx_diagnostic_domain domain)
{
    switch(domain) {
    case TWX_DIAG_DOMAIN_CPU: return "cpu";
    case TWX_DIAG_DOMAIN_TIA: return "tia";
    case TWX_DIAG_DOMAIN_RIOT: return "riot";
    case TWX_DIAG_DOMAIN_CARTRIDGE: return "cartridge";
    case TWX_DIAG_DOMAIN_AUDIO: return "audio";
    case TWX_DIAG_DOMAIN_HOST: return "host";
    case TWX_DIAG_DOMAIN_UNKNOWN:
    default: return "unknown";
    }
}

/* Format the recorded first fault as one bounded fixed-text line. Only
 * numeric/hex fields and short enum names reach the buffer; no ROM path,
 * state directory, caller string or event dump is ever included. */
bool twx_host_first_fault_message(const twx_host *h,char *out,size_t capacity)
{
    const twx_diagnostic_first_fault *fault;

    if(h==NULL || out==NULL || capacity==0u) return false;
    fault=&h->diagnostics.first_fault;
    if(!fault->present) return false;
    (void)snprintf(out,capacity,
        "FIRST_FAULT: pc=%04x opcode=%02x stage=%s clock=%llu reason=%s domain=%s seq=%llu",
        (unsigned)fault->pc,(unsigned)fault->opcode,
        diagnostic_stage_name(fault->stage),
        (unsigned long long)fault->guest_color_clock,
        diagnostic_reason_name(fault->stop_reason),
        diagnostic_domain_name(fault->domain),
        (unsigned long long)fault->sequence);
    return true;
}

static bool stop(twx_host *h,twx_host_error error)
{
    clear_restore_pending(h);
    h->error=error; h->stopped=true; h->debt=h->remainder=0; h->slept_last_turn=false;
    h->input=(twx_input){0}; h->audio_pcm_count=0u; ++h->audio_epoch;
    /* The single stop transition is the only print site. A clock, oracle,
     * no-progress or harness stop never presents a stale first fault. */
    if((error==TWX_HOST_UNSUPPORTED || error==TWX_HOST_FAULT) &&
        h->diagnostics.first_fault.present) {
        char line[160];
        if(twx_host_first_fault_message(h,line,sizeof line)) fprintf(stderr,"%s\n",line);
    }
    return false;
}
bool twx_host_advance(twx_host *h, uint64_t budget)
{
    twx_av_sample samples[TWX_HOST_CHUNK];
    twx_output_buffers output = {samples, TWX_HOST_CHUNK, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_advance_result r={0};
    if (!budget || budget > TWX_HOST_CHUNK) return false;
    if(h->stopped) return false;
    if(h->paused || h->quit) return true;
    if((!h->guest_clock_pending && h->guest_cc>UINT64_MAX-budget) ||
        h->calls==UINT64_MAX) return stop(h,TWX_HOST_ORACLE_MISMATCH);
    memset(samples,0xa5,sizeof samples);
    const twx_input input_snapshot=h->first_advance_pending?h->first_advance_input:h->input;
    if(h->advance(h->machine,&input_snapshot,budget,&output,&r)!=TWX_OK) return stop(h,TWX_HOST_HARNESS_FAILURE);
    if (r.requested_color_clocks != budget || r.consumed_color_clocks > budget ||
        (h->guest_clock_pending ? r.guest_color_clock_after<r.consumed_color_clocks :
            r.guest_color_clock_after != h->guest_cc + r.consumed_color_clocks) ||
        r.samples_written != r.consumed_color_clocks ||
        r.valid_channels != (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        (r.stop_reason!=TWX_STOP_BUDGET_EXHAUSTED && r.stop_reason!=TWX_STOP_UNSUPPORTED_EXECUTION && r.stop_reason!=TWX_STOP_GUEST_FAULT) ||
        h->native_boundaries>UINT64_MAX-r.observed_frame_boundaries) return stop(h,TWX_HOST_ORACLE_MISMATCH);
    for(size_t i=r.samples_written;i<TWX_HOST_CHUNK;++i) {
        const twx_av_sample canary={0xa5,0xa5,0xa5,0xa5};
        if(memcmp(samples+i,&canary,sizeof canary))return stop(h,TWX_HOST_ORACLE_MISMATCH);
    }
    if(r.samples_written && !twx_presentation_consume(&h->presentation,samples,r.samples_written)) return stop(h,TWX_HOST_ORACLE_MISMATCH);
    {
        /* The core owns the band-limited stage: the host copies its int16
         * stream once and scales it to the float32 device format. No host
         * resampler, filter or second conversion path exists. A host without
         * an attached machine (only the synthetic test-double lanes) has no
         * core stream to copy. */
        if(h->machine!=NULL) {
            twx_audio_output_info audio_info;
            if(twx_machine_audio_read(h->machine,h->audio_pcm,TWX_HOST_AUDIO_CAPACITY,
                &h->audio_pcm_count,&audio_info)!=TWX_OK) return stop(h,TWX_HOST_ORACLE_MISMATCH);
            for(size_t i=0;i<h->audio_pcm_count;++i)
                h->audio_float[i]=(float)h->audio_pcm[i]/32768.0f;
        } else {
            h->audio_pcm_count=0u;
        }
    }
    {
        /* resume_state seeds guest_clock_pending because the restored native
         * machine carries an absolute guest clock while the host pacing epoch
         * starts at zero. Re-anchor to the adopted clock on the first accepted
         * advance; otherwise the anchored target stays a whole saved session
         * behind and the host sleeps without advancing until wall time catches
         * up. The debt for this turn was computed against the old epoch and is
         * still owed, so it is deliberately left for the turn loop to consume. */
        const bool adopted_absolute_clock =
            h->guest_clock_pending && h->clock_initialized;
        h->guest_cc=r.guest_color_clock_after;
        h->guest_clock_pending=false;
        if(adopted_absolute_clock) {
            h->anchor_ns=h->now_ns; h->anchor_cc=h->guest_cc;
        }
    }
    h->first_advance_pending=false;
    h->first_advance_input=(twx_input){0};
    ++h->calls; h->native_boundaries += r.observed_frame_boundaries;
    if(h->native_boundaries < h->presentation.boundaries ||
        h->native_boundaries - h->presentation.boundaries > 1) return stop(h,TWX_HOST_ORACLE_MISMATCH);
    if(r.stop_reason==TWX_STOP_UNSUPPORTED_EXECUTION) return stop(h,TWX_HOST_UNSUPPORTED);
    if(r.stop_reason==TWX_STOP_GUEST_FAULT) return stop(h,TWX_HOST_FAULT);
    if(!r.consumed_color_clocks) return stop(h,TWX_HOST_NO_PROGRESS);
    if(r.consumed_color_clocks!=budget) return stop(h,TWX_HOST_ORACLE_MISMATCH);
    return true;
}
static void clear_controls(twx_host *h,uint64_t now)
{
    if(!h->first_advance_pending) h->input=(twx_input){0};
    twx_host_rebase(h,now);
    h->audio_pcm_count=0u; ++h->audio_epoch;
}

static bool resume_state(twx_host *h)
{
    uint8_t bytes[TWX_HOST_STATE_SIZE_MAX+1];
    size_t current_size=0,size=0;
    char *owned_directory=NULL;
    const char *directory=NULL;

    if(h->audio_epoch==UINT64_MAX ||
        twx_machine_snapshot_size(h->machine,&current_size)!=TWX_OK ||
        current_size!=TWX_HOST_STATE_SIZE_CURRENT) {
        h->state_action=TWX_HOST_STATE_RESUME_FAILED;
        return true;
    }
    directory=state_directory(h,&owned_directory);
    twx_state_file_result file_result=directory?
        twx_state_file_read_bounded(directory,bytes,sizeof bytes,&size,h->state_ops):
        TWX_STATE_FILE_REFUSED;
    SDL_free(owned_directory);
    if(file_result==TWX_STATE_FILE_MISSING) {
        h->state_action=TWX_HOST_STATE_MISSING;
        return true;
    }
    if(file_result!=TWX_STATE_FILE_OK || !supported_snapshot_extent(size)) {
        h->state_action=TWX_HOST_STATE_RESUME_FAILED;
        return true;
    }
    /* Keep the restore status distinct so a cross-region snapshot is refused
     * with one fixed path-free line. A wrong cartridge identity also returns
     * MISMATCH but is not a region refusal, so it stays silent. Every other
     * refusal stays silent too. The core leaves the machine and the caller
     * buffer unchanged on every refusal, so this path neither retries, unloads
     * nor partially restores. */
    const twx_status restore_status=twx_machine_restore_snapshot(h->machine,bytes,size);
    if(restore_status!=TWX_OK) {
        if(restore_status==TWX_SNAPSHOT_MISMATCH &&
            snapshot_is_cross_region(bytes,size,h->profile))
            fputs("twentysixhundo: resume refused; the saved state is for a different television region. The game is unchanged.\n",stderr);
        h->state_action=TWX_HOST_STATE_RESUME_FAILED;
        return true;
    }

    /* The machine stays attached to &h->diagnostics across a restore, so a
     * resumed session must re-initialize the host-owned ring here, exactly as
     * open, replacement and F5 do. Otherwise a fault captured before the
     * resume survives into the restored non-faulted state and a later stop
     * prints that stale record. */
    if(!host_diagnostics_init(h)) {
        h->state_action=TWX_HOST_STATE_RESUME_FAILED;
        return stop(h,TWX_HOST_HARNESS_FAILURE);
    }

    const twx_input restored_input=snapshot_input(bytes);
    twx_presentation_reset(&h->presentation);
    h->audio_pcm_count=0u;
    h->input=restored_input;
    h->first_advance_input=restored_input;
    h->first_advance_pending=true;
    h->guest_clock_pending=true;
    h->held_key_suppression=h->physical_down;
    h->guest_cc=h->calls=h->native_boundaries=0;
    h->now_ns=h->remainder=h->debt=0;
    h->clock_initialized=false;
    h->slept_last_turn=false;
    ++h->audio_epoch;
    h->refused=false;
    h->stopped=false;
    h->error=TWX_HOST_OK;
    h->state_action=TWX_HOST_STATE_RESUMED;
    return true;
}

static bool *mapped_control(twx_input *input,int scancode,uint8_t *bit)
{
    switch(scancode) {
    case SDL_SCANCODE_UP:      *bit=1u<<0; return &input->joystick_up;
    case SDL_SCANCODE_DOWN:    *bit=1u<<1; return &input->joystick_down;
    case SDL_SCANCODE_LEFT:    *bit=1u<<2; return &input->joystick_left;
    case SDL_SCANCODE_RIGHT:   *bit=1u<<3; return &input->joystick_right;
    case SDL_SCANCODE_SPACE:   *bit=1u<<4; return &input->joystick_fire;
    case SDL_SCANCODE_R:       *bit=1u<<5; return &input->console_reset;
    case SDL_SCANCODE_S:       *bit=1u<<6; return &input->console_select;
    default: *bit=0; return NULL;
    }
}

bool twx_host_key(twx_host *h,int scancode,bool down,bool repeat,uint64_t now)
{
    if(down && repeat) return true;
    if(down && scancode==SDL_SCANCODE_ESCAPE) { h->quit=true; return true; }
    if(down && scancode==SDL_SCANCODE_P) {
        h->state_action=TWX_HOST_STATE_NONE;
        h->paused=!h->paused; h->focus_lost=false; h->refused=false;
        clear_controls(h,now); return true;
    }
    if(down && scancode==SDL_SCANCODE_F5) {
        h->state_action=TWX_HOST_STATE_NONE;
        if(h->reset(h->machine)!=TWX_OK) return stop(h,TWX_HOST_HARNESS_FAILURE);
        if(!host_diagnostics_init(h)) return stop(h,TWX_HOST_HARNESS_FAILURE);
        clear_restore_pending(h);
        h->physical_down=0;
        clear_controls(h,now); twx_presentation_reset(&h->presentation);
        h->guest_cc=h->calls=h->native_boundaries=0;
        h->stopped=false; h->error=TWX_HOST_OK; h->refused=false;
        return true;
    }
    if(down && scancode==SDL_SCANCODE_F7) {
        return resume_state(h);
    }
    if(down && scancode==SDL_SCANCODE_F6) {
        uint8_t bytes[TWX_HOST_STATE_SIZE_MAX];
        size_t size=0,written=0;
        bool ok=twx_machine_snapshot_size(h->machine,&size)==TWX_OK &&
            size==TWX_HOST_STATE_SIZE_CURRENT && size<=sizeof bytes &&
            twx_machine_save_snapshot(h->machine,bytes,sizeof bytes,&written)==TWX_OK &&
            written==size;
        char *owned_directory=NULL;
        const char *directory=ok?state_directory(h,&owned_directory):NULL;
        if(ok) ok=directory!=NULL;
        if(ok) ok=twx_state_file_write(directory,bytes,size,h->state_ops);
        SDL_free(owned_directory);
        h->refused=false;
        h->state_action=ok?TWX_HOST_STATE_SAVED:TWX_HOST_STATE_SAVE_FAILED;
        return true;
    }

    uint8_t bit=0;
    bool *control=mapped_control(&h->input,scancode,&bit);
    if(control) {
        if(down) {
            if(h->physical_down&bit) return true;
            h->physical_down|=bit;
        } else {
            if(!(h->physical_down&bit)) return true;
            h->physical_down&=(uint8_t)~bit;
            if(h->held_key_suppression&bit) {
                h->held_key_suppression&=(uint8_t)~bit;
                return true;
            }
        }
        if(h->paused) return true;
        *control=down;
    }
    return true;
}
void twx_host_focus(twx_host *h,bool gained,uint64_t now)
{
    h->state_action=TWX_HOST_STATE_NONE;
    if(!gained) { h->paused=true; h->focus_lost=true; h->refused=false; clear_controls(h,now); }
}
const char *twx_host_title(const twx_host *h)
{
    if(h->state_action==TWX_HOST_STATE_SAVED) return "twentysixhundo — State saved";
    if(h->state_action==TWX_HOST_STATE_SAVE_FAILED) return "twentysixhundo — Save failed; previous state kept";
    if(h->state_action==TWX_HOST_STATE_RESUMED) return "twentysixhundo — State resumed";
    if(h->state_action==TWX_HOST_STATE_MISSING) return "twentysixhundo — No saved state — press F6 to save";
    if(h->state_action==TWX_HOST_STATE_RESUME_FAILED) return "twentysixhundo — Resume refused; game unchanged";
    if(h->refused) return "twentysixhundo — ROM replacement refused.";
    if(h->focus_lost) return "twentysixhundo — Paused after focus loss — press P to resume";
    return h->paused?"twentysixhundo — Paused — press P to resume":"twentysixhundo — Running";
}
const char *twx_host_error_message(twx_host_error e)
{
    switch(e) {
    case TWX_HOST_UNSUPPORTED: return "Guest stopped: unsupported execution. Use a supported ROM for the selected board.";
    case TWX_HOST_FAULT: return "Guest stopped: guest fault. Restart with the admitted NTSC ROM; retain this error if it repeats.";
    case TWX_HOST_NO_PROGRESS: return "Guest stopped: no progress. Restart the host; retain this error if it repeats.";
    case TWX_HOST_ORACLE_MISMATCH: return "Host stopped: invalid native output. Restart the host; retain this error if it repeats.";
    case TWX_HOST_CLOCK_FAILURE: return "Host stopped: monotonic clock failed or reversed. Restart the host.";
    default: return "Host stopped: native operation failed. Restart the host; retain this error if it repeats.";
    }
}
void twx_host_rebase(twx_host *h, uint64_t now)
{
    /* An ordinary rebase re-anchors wall time to the current guest clock. The
     * cumulative overruns/underflows/wakeups counters deliberately survive. */
    h->anchor_ns = now; h->anchor_cc = h->guest_cc;
    h->now_ns = now; h->clock_initialized = true; h->debt = h->remainder = 0;
    h->slept_last_turn = false;
}
bool twx_host_clock(twx_host *h, uint64_t now)
{
    /* Re-resolve the row every call: the open memset clears the presentation,
     * so a cached pointer could be stale across a host lifecycle. */
    const twx_presentation_row *row =
        twx_presentation_row_for_region((twx_presentation_region)h->presentation.region);
    if (!row) return stop(h,TWX_HOST_CLOCK_FAILURE);
    const uint64_t den_ns = (uint64_t)row->pacing_den * UINT64_C(1000000000);
    if (!h->clock_initialized || h->paused) { twx_host_rebase(h, now); return true; }
    if (now < h->now_ns || h->remainder>=den_ns) return stop(h,TWX_HOST_CLOCK_FAILURE);
    const bool slept = h->slept_last_turn;
    h->slept_last_turn = false;
    uint64_t delta = now - h->now_ns; h->now_ns = now;
    if (delta > 100000000) {
        if (slept) {
            if(h->wakeups==UINT64_MAX) return stop(h,TWX_HOST_CLOCK_FAILURE);
            ++h->wakeups;
        }
        if(h->overruns==UINT64_MAX) return stop(h,TWX_HOST_CLOCK_FAILURE);
        ++h->overruns; twx_host_rebase(h, now); h->audio_pcm_count=0u; ++h->audio_epoch; return true;
    }
    /* Absolute anchored target, split so neither the multiplication nor the
     * addition can overflow uint64. */
    const uint64_t elapsed = now - h->anchor_ns;
    const uint64_t seconds = elapsed / den_ns;
    const uint64_t rem = elapsed % den_ns;
    if (seconds > UINT64_MAX / row->pacing_num) return stop(h,TWX_HOST_CLOCK_FAILURE);
    const uint64_t whole = seconds * row->pacing_num;
    if (h->anchor_cc > UINT64_MAX - whole) return stop(h,TWX_HOST_CLOCK_FAILURE);
    const uint64_t target_whole = h->anchor_cc + whole;
    const uint64_t fractional = (rem * row->pacing_num) / den_ns;
    if (target_whole > UINT64_MAX - fractional) return stop(h,TWX_HOST_CLOCK_FAILURE);
    const uint64_t target_cc = target_whole + fractional;
    const uint64_t behind = target_cc > h->guest_cc ? target_cc - h->guest_cc : 0;
    if (slept) {
        if (behind == 0) {
            if(h->underflows==UINT64_MAX) return stop(h,TWX_HOST_CLOCK_FAILURE);
            ++h->underflows;
        } else {
            if(h->wakeups==UINT64_MAX) return stop(h,TWX_HOST_CLOCK_FAILURE);
            ++h->wakeups;
        }
    }
    if (behind > row->frame_color_clocks) {
        /* One full frame behind: rebase wall time instead of skipping guest
         * execution. */
        if(h->overruns==UINT64_MAX) return stop(h,TWX_HOST_CLOCK_FAILURE);
        ++h->overruns; twx_host_rebase(h, now); h->audio_pcm_count=0u; ++h->audio_epoch;
        return true;
    }
    h->debt = behind;
    return true;
}
bool twx_host_turn(twx_host *h,const twx_turn_ops *ops)
{
    if(!ops || !ops->now_ns || !ops->frequency || !ops->events || !ops->audio ||
        !ops->sleep_ns || !ops->frequency(ops->context)) return stop(h,TWX_HOST_CLOCK_FAILURE);
    const twx_presentation_row *row =
        twx_presentation_row_for_region((twx_presentation_region)h->presentation.region);
    if (!row) return stop(h,TWX_HOST_CLOCK_FAILURE);
    if(h->stopped)return false;
    if(!ops->events(ops->context,h))return false;
    if(h->quit)return true;
    if(!twx_host_clock(h,ops->now_ns(ops->context)))return false;
    if(!ops->audio(ops->context,h,false))return false;
    for(unsigned chunk=0;chunk<4 && h->debt && !h->quit;++chunk) {
        if(!ops->events(ops->context,h))return false;
        if(h->quit || h->paused || !h->debt)break;
        uint64_t budget=h->debt>TWX_HOST_CHUNK?TWX_HOST_CHUNK:h->debt;
        if(!twx_host_advance(h,budget)) {
            /* A truthful stopped prefix has already been parsed. Discard all
             * pending PCM and notify the device path before returning. */
            (void)ops->audio(ops->context,h,false);return false;
        }
        h->debt-=budget;
        if(!ops->audio(ops->context,h,true))return false;
    }
    if(!h->debt && !h->quit) {
        /* Sleep toward the next frame deadline remainder. The remainder is
         * derived from the bounded next_frame_cc - guest_cc delta, never from
         * the unbounded next_frame_cc - anchor_cc, so the product below cannot
         * overflow however long the session runs. The multiply-then-divide
         * order is deliberate: a precomputed quotient would truncate and move
         * NTSC's existing sleep values. */
        const uint64_t frame_index = h->guest_cc / row->frame_color_clocks;
        if (frame_index >= UINT64_MAX / row->frame_color_clocks) return stop(h,TWX_HOST_CLOCK_FAILURE);
        const uint64_t next_frame_cc = (frame_index + 1u) * row->frame_color_clocks;
        const uint64_t remaining_cc = next_frame_cc - h->guest_cc;
        uint64_t sleep = (remaining_cc * ((uint64_t)row->pacing_den * UINT64_C(1000000000))) /
            row->pacing_num;
        if (sleep < UINT64_C(1000000)) sleep = UINT64_C(1000000);
        if (sleep > UINT64_C(4000000)) sleep = UINT64_C(4000000);
        ops->sleep_ns(ops->context, sleep);
        h->slept_last_turn = true;
    }
    return true;
}
void twx_host_close(twx_host *h)
{
    twx_machine_set_diagnostics(h->machine, NULL);
    twx_machine_destroy(h->machine); h->machine = NULL;
}
