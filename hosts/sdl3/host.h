#ifndef TWX_HOST_H
#define TWX_HOST_H
#include <twentysixhundo/twentysixhundo.h>
#include "presentation.h"
#include "rom.h"
#include "state_file.h"
#define TWX_HOST_CHUNK 4096u
#define TWX_HOST_AUDIO_CAPACITY 1024u
#define TWX_HOST_STATE_SIZE_V1 372u
#define TWX_HOST_STATE_SIZE_V2 374u
#define TWX_HOST_STATE_SIZE_V3 386u
#define TWX_HOST_STATE_SIZE_V4 393u
#define TWX_HOST_STATE_SIZE_V5 561u
#define TWX_HOST_STATE_SIZE_V6 562u
#define TWX_HOST_STATE_SIZE_V8 692u
#define TWX_HOST_STATE_SIZE_CURRENT TWX_HOST_STATE_SIZE_V8
#define TWX_HOST_STATE_SIZE_MAX TWX_HOST_STATE_SIZE_V8
#define TWX_HOST_DIAGNOSTIC_EVENTS 32u
enum {
    TWX_HOST_STATE_NONE,
    TWX_HOST_STATE_SAVED,
    TWX_HOST_STATE_SAVE_FAILED,
    TWX_HOST_STATE_RESUMED,
    TWX_HOST_STATE_MISSING,
    TWX_HOST_STATE_RESUME_FAILED
};
typedef enum twx_host_error {
    TWX_HOST_OK, TWX_HOST_UNSUPPORTED, TWX_HOST_FAULT, TWX_HOST_NO_PROGRESS,
    TWX_HOST_HARNESS_FAILURE, TWX_HOST_ORACLE_MISMATCH, TWX_HOST_CLOCK_FAILURE
} twx_host_error;
typedef struct twx_host {
    twx_machine *machine;
    twx_input input;
    twx_presentation presentation;
    uint64_t guest_cc, calls, native_boundaries;
    /* Anchored pacing tracks an absolute monotonic anchor (anchor_ns/anchor_cc)
     * and derives the deadline target from it. `remainder` is a zeroed
     * compatibility field; the bounded check in twx_host_clock refuses an
     * externally corrupted or uninitialized host state. Anchored pacing never
     * writes it. */
    uint64_t now_ns, remainder, debt, overruns;
    uint64_t anchor_ns, anchor_cc, underflows, wakeups;
    bool quit, paused, clock_initialized, slept_last_turn;
    twx_cartridge_id board;
    /* The machine profile selected at open. The presentation region is the
     * public identity; this is the resolved core profile it maps to. */
    twx_profile_id profile;
    twx_file_ops files;
    twx_rom_result rom_result;
    twx_status (*load)(twx_machine *,twx_cartridge_id,const uint8_t *,size_t);
    uint64_t audio_epoch;
    int16_t audio_pcm[TWX_HOST_AUDIO_CAPACITY];
    float audio_float[TWX_HOST_AUDIO_CAPACITY];
    size_t audio_pcm_count;
    bool focus_lost, refused, stopped;
    twx_host_error error;
    twx_status (*advance)(twx_machine *,const twx_input *,uint64_t,twx_output_buffers *,twx_advance_result *);
    twx_status (*reset)(twx_machine *);
    const char *state_directory;
    const twx_state_file_ops *state_ops;
    int state_action;
    twx_input first_advance_input;
    uint8_t physical_down, held_key_suppression;
    bool first_advance_pending, guest_clock_pending;
    twx_diagnostic_event diagnostic_events[TWX_HOST_DIAGNOSTIC_EVENTS];
    twx_diagnostics diagnostics;
} twx_host;
bool twx_host_open(twx_host *host, const char *path, twx_cartridge_id board);
/* Selects the machine profile and the presentation region together. The
 * legacy twx_host_open stays the NTSC wrapper so every existing call site is
 * unchanged. An invalid region is refused before the ROM is read. */
bool twx_host_open_region(twx_host *host, const char *path, twx_cartridge_id board,
                          twx_presentation_region region);
bool twx_host_select_palette(twx_host *host, twx_palette_id id);
bool twx_host_advance(twx_host *host, uint64_t budget);
bool twx_host_replace(twx_host *host, const char *path);
bool twx_host_key(twx_host *,int scancode,bool down,bool repeat,uint64_t now);
void twx_host_focus(twx_host *,bool gained,uint64_t now);
const char *twx_host_title(const twx_host *);
const char *twx_host_error_message(twx_host_error);
bool twx_host_first_fault_message(const twx_host *, char *out, size_t capacity);
void twx_host_close(twx_host *host);
bool twx_host_clock(twx_host *host, uint64_t now_ns);
void twx_host_rebase(twx_host *host, uint64_t now_ns);
typedef struct twx_turn_ops {
    uint64_t (*now_ns)(void *);
    uint64_t (*frequency)(void *);
    bool (*events)(void *,twx_host *);
    bool (*audio)(void *,twx_host *,bool submit);
    void (*sleep_ns)(void *,uint64_t);
    void *context;
} twx_turn_ops;
bool twx_host_turn(twx_host *,const twx_turn_ops *);
#endif
