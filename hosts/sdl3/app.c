#include "app.h"
#include <string.h>
#include <math.h>
_Static_assert(sizeof(float)==4,"SDL F32 input requires a32-bit float");
#ifdef TWX_HOST_TEST
unsigned twx_test_init_attempts;
uint64_t (*twx_sdl_test_now)(void);
static bool observed_init(SDL_InitFlags flags)
{ ++twx_test_init_attempts; return SDL_Init(flags); }
#else
#define observed_init SDL_Init
#endif

void twx_usage(FILE *out)
{
    fputs("No game loaded\nStart with --rom PATH and --board unbanked-4k, unbanked-2k, f8-8k, f6-16k, f4-32k, f8sc-8k, f6sc-16k, f4sc-32k or e0-8k, and optionally --region ntsc|pal and --palette ntsc|pal. The palette follows the region by default. No window opens until both are valid.\n",out);
}
/* Region allowlist: the exact lowercase literals ntsc and pal. An unmodeled
 * value is refused with one fixed path-free line that names the standards this
 * host does not model; the caller-supplied value is never echoed. */
static bool region_parse(const char *name,twx_presentation_region *region)
{
    if(!strcmp(name,"ntsc")) { *region=TWX_PRESENTATION_NTSC; return true; }
    if(!strcmp(name,"pal")) { *region=TWX_PRESENTATION_PAL; return true; }
    return false;
}
/* Presentation-only allowlist: the exact lowercase literals region, ntsc and
 * pal. `region` follows the region default and marks no explicit selection;
 * ntsc and pal are explicit and presentation-only, so neither can express a
 * region. A refusal uses one fixed line and never echoes the caller-supplied
 * value. The tracer build additionally accepts a test-only test-alt value so a
 * test can observe that the selection is applied after twx_host_open. */
static bool palette_parse(const char *name,twx_palette_id *id,bool *selected)
{
    if(!strcmp(name,"region")) { *id=TWX_PALETTE_NTSC; *selected=false; return true; }
    if(!strcmp(name,"ntsc")) { *id=TWX_PALETTE_NTSC; *selected=true; return true; }
    if(!strcmp(name,"pal")) { *id=TWX_PALETTE_PAL; *selected=true; return true; }
#ifdef TWX_HOST_TEST
    if(!strcmp(name,"test-alt")) { *id=TWX_PALETTE_TEST_ALT; *selected=true; return true; }
#endif
    return false;
}
bool twx_cli_parse(int argc,char **argv,twx_cli *cli,FILE *err)
{
    *cli=(twx_cli){0};
    if(argc==2 && !strcmp(argv[1],"--help")) { cli->help=true; return true; }
    bool board=false,palette=false,region=false;
    for(int i=1;i<argc;++i) {
        if(!strcmp(argv[i],"--rom") && !cli->rom && i+1<argc && strncmp(argv[i+1],"--",2)) cli->rom=argv[++i];
        else if(!strcmp(argv[i],"--board") && !board && i+1<argc) {
            const char *name=argv[++i]; board=true;
            if(!twx_board_parse(name,&cli->board)) { fprintf(err,"%s\n",twx_rom_message(TWX_ROM_BOARD,0)); twx_usage(err); return false; }
        }
        else if(!strcmp(argv[i],"--region") && !region && i+1<argc) {
            const char *name=argv[++i]; region=true;
            if(!region_parse(name,&cli->region)) {
                fputs("Unsupported region; choose ntsc or pal. SECAM, PAL-M and automatic detection are not modeled.\n",err);
                twx_usage(err); return false;
            }
        }
        else if(!strcmp(argv[i],"--palette") && !palette && i+1<argc) {
            const char *name=argv[++i]; palette=true;
            if(!palette_parse(name,&cli->palette,&cli->palette_selected)) { fputs("Unsupported palette; choose region, ntsc or pal.\n",err); twx_usage(err); return false; }
        } else { twx_usage(err); return false; }
    }
    if(!cli->rom || !*cli->rom || !board) { twx_usage(err); return false; }
    return true;
}
void twx_sdl_error(FILE *out,const char *operation,const char *error)
{
    fprintf(out,"SDL %s operation failed: ",operation);
    /* SDL strings stay in the terminal. Normalize embedded newlines so one
     * failure is one diagnostic; terminal wrapping handles long text. */
    if(error) for(size_t i=0;error[i] && i<4096;++i) fputc(error[i]=='\n'||error[i]=='\r'?' ':error[i],out);
    fputs(". Check the local SDL3 device/setup and restart the host.\n",out);
}
twx_app_ops twx_app_defaults(void)
{
    return (twx_app_ops){observed_init,SDL_Quit,SDL_OpenAudioDeviceStream,SDL_DestroyAudioStream,twx_video_defaults(),
        SDL_GetAudioStreamQueued,SDL_PutAudioStreamData,SDL_PauseAudioStreamDevice,SDL_ClearAudioStream,SDL_ResumeAudioStreamDevice};
}
bool twx_app_close(twx_app *a)
{
    bool ok=true;
    if(a->audio) {
        bool paused=a->ops.pause_audio(a->audio),cleared=a->ops.clear_audio(a->audio);
        if(!paused || !cleared) { a->failure="audio";ok=false; }
        a->ops.destroy_audio(a->audio); a->audio=NULL;
    }
    twx_video_close(&a->video);
    if(a->attempted) { a->ops.quit(); a->attempted=false; }
    return ok;
}
static bool audio_failure(twx_app *a,twx_host *h)
{
    a->failure="audio";h->audio_pcm_count=0u;++h->audio_epoch;
    h->debt=h->remainder=0;h->input=(twx_input){0};
    /* Every partial failure exits through the same owning cleanup. No
     * reopened device or physical backend fallback is attempted. */
    (void)twx_app_close(a);return false;
}
bool twx_app_audio(twx_app *a,twx_host *h,bool submit)
{
    a->failure="audio";
    if(!a->audio)return false;
    if(a->audio_epoch!=h->audio_epoch) {
        bool paused=a->ops.pause_audio(a->audio),cleared=a->ops.clear_audio(a->audio);
        if(!paused || !cleared)return audio_failure(a,h);
        a->audio_epoch=h->audio_epoch;
    }
    if(!submit || !h->audio_pcm_count)return true;
    const size_t count=h->audio_pcm_count;
    if(count>64 || a->submitted>UINT64_MAX-count)return audio_failure(a,h);
    for(size_t i=0;i<count;++i)
        if(!isfinite(h->audio_float[i]) || h->audio_float[i]<-1.0f || h->audio_float[i]>1.0f)return audio_failure(a,h);
    const int bytes=(int)(count*sizeof(float));
    int queued=a->ops.queued_audio(a->audio);
    if(queued<0)return audio_failure(a,h);
    if(queued>19200-bytes) {
        if(a->queue_overflows==UINT64_MAX)return audio_failure(a,h);
        ++a->queue_overflows;
        if(!a->ops.clear_audio(a->audio))return audio_failure(a,h);
        queued=0;
    }
    if(!a->ops.put_audio(a->audio,h->audio_float,bytes))return audio_failure(a,h);
    a->submitted+=count;
    uint64_t input_bytes=(uint64_t)queued+(unsigned)bytes;
    if(input_bytes>a->queue_highwater)a->queue_highwater=input_bytes;
    /* The first successful copied block prefills the initially paused
     * stream. A subsequent lifecycle clear leaves it paused until new PCM. */
    h->audio_pcm_count=0;
    if(!a->ops.resume_audio(a->audio))return audio_failure(a,h);
    return true;
}
bool twx_app_audio_stop(twx_app *a,twx_host *h)
{
    h->audio_pcm_count=0u;++h->audio_epoch;
    h->debt=h->remainder=0;h->input=(twx_input){0};
    return !a->audio || twx_app_audio(a,h,false);
}
bool twx_app_open(twx_app *a,bool automated,const char *video,const char *audio,const twx_app_ops *ops)
{
    return twx_app_open_geometry(a,automated,video,audio,ops,TWX_HOST_WIDTH,TWX_HOST_HEIGHT);
}
bool twx_app_open_geometry(twx_app *a,bool automated,const char *video,const char *audio,
                           const twx_app_ops *ops,unsigned width,unsigned height)
{
    const bool explicit_automated = automated;
    memset(a,0,sizeof *a); a->ops=ops?*ops:twx_app_defaults(); a->failure="video";
    if(!a->ops.init || !a->ops.quit || !a->ops.open_audio || !a->ops.destroy_audio ||
        !a->ops.queued_audio || !a->ops.put_audio || !a->ops.pause_audio || !a->ops.clear_audio || !a->ops.resume_audio) return false;
    if(automated) {
        if(!video || !audio || strcmp(video,"dummy") || strcmp(audio,"dummy")) return false;
        if(SDL_setenv_unsafe("SDL_VIDEO_DRIVER","dummy",1) || SDL_setenv_unsafe("SDL_AUDIO_DRIVER","dummy",1)) return false;
        if(!SDL_getenv("SDL_VIDEO_DRIVER") || !SDL_getenv("SDL_AUDIO_DRIVER") ||
            strcmp(SDL_getenv("SDL_VIDEO_DRIVER"),"dummy") || strcmp(SDL_getenv("SDL_AUDIO_DRIVER"),"dummy")) return false;
    }
    a->failure="init";
    a->attempted=true;
    /* The host owns SIGINT/SIGTERM (main.c installs terminal_interrupt);
     * SDL's default handlers would replace them, so a terminal signal would
     * kill the process instead of traversing the normal teardown. */
    (void)SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS,"1");
    if(!a->ops.init(SDL_INIT_VIDEO|SDL_INIT_AUDIO)) goto fail;
    /* Selecting dummy explicitly is also useful for ordinary terminal runs.
     * Keep this path headless even without a test-only entry point. */
    const char *selected_video=SDL_GetCurrentVideoDriver();
    const char *selected_audio=SDL_GetCurrentAudioDriver();
    if(selected_video && selected_audio && !strcmp(selected_video,"dummy") && !strcmp(selected_audio,"dummy")) automated=true;
    if(automated && (!SDL_GetCurrentVideoDriver() || !SDL_GetCurrentAudioDriver() ||
        strcmp(SDL_GetCurrentVideoDriver(),"dummy") || strcmp(SDL_GetCurrentAudioDriver(),"dummy"))) goto fail;
    a->failure="window";
    if(!twx_video_open_geometry(&a->video,automated,&a->ops.video,width,height)) { a->failure=a->video.failure; goto fail; }
    a->failure="renderer";
    if(automated && (!(SDL_GetWindowFlags(a->video.window)&SDL_WINDOW_HIDDEN) ||
        !SDL_GetRendererName(a->video.renderer) || strcmp(SDL_GetRendererName(a->video.renderer),"software"))) goto fail;
    a->failure="audio";
    const SDL_AudioSpec spec={SDL_AUDIO_F32,1,48000};
    a->audio=a->ops.open_audio(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,NULL,NULL);
    if(!a->audio) goto fail;
    if(automated && explicit_automated) {
        puts("SDL3_DUMMY_READY: dummy video/audio hidden software renderer");
        fflush(stdout);
    }
    return true;
fail:
    {
        /* SDL_Quit may clear the thread's error; retain bounded diagnostic
         * text for the caller after common partial-startup cleanup. */
        char error[4097];
        snprintf(error,sizeof error,"%s",SDL_GetError());
        twx_app_close(a);
        SDL_SetError("%s",error);
        return false;
    }
}
bool twx_sdl_handle(twx_host *h,const SDL_Event *e,uint64_t now)
{
    switch(e->type) {
    case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: h->quit=true; break;
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
        return twx_host_key(h,e->key.scancode,e->type==SDL_EVENT_KEY_DOWN,e->key.repeat,now);
    case SDL_EVENT_WINDOW_FOCUS_LOST: twx_host_focus(h,false,now); break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: twx_host_focus(h,true,now); break;
    case SDL_EVENT_DROP_FILE:
        /* Borrowed SDL storage; synchronously finish reading before PollEvent
         * can pump again. Never retain or free event.drop.data. */
        if(!twx_host_replace(h,e->drop.data)) {
            const char *reason=twx_rom_message(h->rom_result,h->board);
            fprintf(stderr,"ROM replacement refused: %s%s\n",reason,reason[strlen(reason)-1]=='.'?"":".");
        }
        break;
    default: break;
    }
    return true;
}
static uint64_t sdl_now_ns(void)
{
#ifdef TWX_HOST_TEST
    if(twx_sdl_test_now) return twx_sdl_test_now();
#endif
    return SDL_GetTicksNS();
}
bool twx_sdl_events(twx_host *h,twx_app *a,unsigned *processed)
{
    SDL_Event event; unsigned n=0;
    while(n<64 && !h->quit && SDL_PollEvent(&event)) {
        ++n;
        if(!twx_sdl_handle(h,&event,sdl_now_ns())) {
            if(h->stopped) fprintf(stderr,"%s\n",twx_host_error_message(h->error));
            if(a->audio)(void)twx_app_audio(a,h,false);
            return false;
        }
    }
    if(processed) *processed=n;
    if(h->quit && !twx_app_audio_stop(a,h))return false;
    if(a->audio && !twx_app_audio(a,h,false))return false;
    a->failure="window";
    return SDL_SetWindowTitle(a->video.window,twx_host_title(h));
}
bool twx_sdl_push(SDL_Event *e,bool (*push)(SDL_Event *))
{
    if(!push || !push(e)) { fputs("HARNESS_FAILURE: SDL event push failed\n",stderr); return false; }
    return true;
}
