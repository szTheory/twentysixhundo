#ifndef TWX_HOST_APP_H
#define TWX_HOST_APP_H
#include "host.h"
#include "video.h"
#include <stdio.h>
typedef struct twx_cli { const char *rom; twx_cartridge_id board; twx_presentation_region region; twx_palette_id palette; bool palette_selected; bool help; } twx_cli;
bool twx_cli_parse(int,char **,twx_cli *,FILE *);
void twx_usage(FILE *);
void twx_sdl_error(FILE *,const char *,const char *);
typedef struct twx_app_ops {
    bool (*init)(SDL_InitFlags);
    void (*quit)(void);
    SDL_AudioStream *(*open_audio)(SDL_AudioDeviceID,const SDL_AudioSpec *,SDL_AudioStreamCallback,void *);
    void (*destroy_audio)(SDL_AudioStream *);
    twx_video_ops video;
    int (*queued_audio)(SDL_AudioStream *);
    bool (*put_audio)(SDL_AudioStream *,const void *,int);
    bool (*pause_audio)(SDL_AudioStream *);
    bool (*clear_audio)(SDL_AudioStream *);
    bool (*resume_audio)(SDL_AudioStream *);
} twx_app_ops;
typedef struct twx_app {
    twx_video video;
    SDL_AudioStream *audio;
    twx_app_ops ops;
    bool attempted;
    const char *failure;
    uint64_t audio_epoch,submitted,queue_overflows,queue_highwater;
} twx_app;
twx_app_ops twx_app_defaults(void);
/* Automated callers can only request dummy. Overrides never escape the API
 * into product CLI flags, and fail before init if not dummy. */
bool twx_app_open(twx_app *,bool automated,const char *video,const char *audio,const twx_app_ops *);
/* Opens the window at the selected profile's crop size. twx_app_open stays the
 * 160x192 NTSC wrapper so every existing call site is unchanged. */
bool twx_app_open_geometry(twx_app *,bool automated,const char *video,const char *audio,
                           const twx_app_ops *,unsigned width,unsigned height);
bool twx_app_close(twx_app *);
/* Queue units are input bytes; device latency is not measured here. */
bool twx_app_audio(twx_app *,twx_host *,bool submit);
bool twx_app_audio_stop(twx_app *,twx_host *);
bool twx_sdl_handle(twx_host *,const SDL_Event *,uint64_t);
bool twx_sdl_events(twx_host *,twx_app *,unsigned *processed);
#ifdef TWX_HOST_TEST
/* Test-only clock seam. The paced starve control injects one scaled clock for
 * both the host deadline and event timestamps, so an event that re-bases the
 * host clock cannot move it to an unscaled real time. NULL means the real SDL
 * monotonic clock. */
extern uint64_t (*twx_sdl_test_now)(void);
#endif
bool twx_sdl_push(SDL_Event *,bool (*push)(SDL_Event *));
#endif
