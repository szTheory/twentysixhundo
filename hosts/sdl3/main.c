#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "app.h"
#include <stdio.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif
#ifdef TWX_HOST_TEST
#include <stdlib.h>
extern unsigned twx_test_init_attempts,twx_test_window_attempts;
static void startup_attempts(void)
{ printf("SDL3_ATTEMPTS: init=%u window=%u\n",twx_test_init_attempts,twx_test_window_attempts); }
#endif
static volatile sig_atomic_t terminal_interrupt;
static void interrupt_requested(int signal_number)
{ (void)signal_number;terminal_interrupt=1; }
static bool term_supports_color(const char *term)
{
    if(!term || !*term) return false;
    size_t length=strlen(term);
    if((length>=6 && strcmp(term+length-6,"-color")==0) ||
       (length>=9 && strcmp(term+length-9,"-256color")==0)) return true;
    static const char *const common_color_terms[]={
        "alacritty","ansi","foot","gnome","konsole","linux","rxvt",
        "screen","tmux","wezterm","xterm","xterm-kitty"
    };
    for(size_t i=0;i<sizeof(common_color_terms)/sizeof(common_color_terms[0]);++i)
        if(strcmp(term,common_color_terms[i])==0) return true;
    return false;
}
static bool stdout_color_supported(FILE *out)
{
#if defined(__unix__) || defined(__APPLE__)
    const char *term=getenv("TERM");
    /* Conservative TERM policy avoids ANSI output on known monochrome types without terminfo. */
    return isatty(fileno(out)) && term_supports_color(term) && getenv("NO_COLOR")==NULL;
#else
    (void)out;
    return false;
#endif
}
static void print_controls(FILE *out)
{
    bool color=stdout_color_supported(out);
    fputs("Controls: Arrows move; hold Space to fire; hold R for guest Reset and S for guest Select; P pauses or resumes; F5 reboots; ",out);
    if(color) fputs("\033[97m",out);
    fputs("F6",out);
    if(color) fputs("\033[0m",out);
    fputs(" saves state; ",out);
    if(color) fputs("\033[97m",out);
    fputs("F7",out);
    if(color) fputs("\033[0m",out);
    fputs(" resumes saved state; drop a same-board ROM to replace; Esc quits.\n",out);
}
typedef struct main_context {
    twx_app *app;
} main_context;
static uint64_t now_ns(void *p) { (void)p; return SDL_GetTicksNS(); }
static uint64_t frequency(void *p) { (void)p; return SDL_GetPerformanceFrequency(); }
static void sleep_ns(void *p,uint64_t ns) { (void)p; SDL_DelayNS(ns); }
static bool events(void *p,twx_host *h) { return twx_sdl_events(h,((main_context *)p)->app,NULL); }
static bool audio(void *p,twx_host *h,bool submit)
{
    return twx_app_audio(((main_context *)p)->app,h,submit);
}

int main(int argc,char **argv)
{
#ifdef TWX_HOST_TEST
    if(atexit(startup_attempts)) return 1;
#endif
    twx_cli cli;
    if(!twx_cli_parse(argc,argv,&cli,stderr)) return 2;
    if(cli.help) {
        puts("Start game: twx_sdl3_host --rom PATH --board unbanked-4k|unbanked-2k|f8-8k|f6-16k|f4-32k|f8sc-8k|f6sc-16k|f4sc-32k|e0-8k [--region ntsc|pal] [--palette ntsc|pal]\n2600-ntsc-color-joystick-p0");
        print_controls(stdout);
        return 0;
    }
    if(signal(SIGINT,interrupt_requested)==SIG_ERR || signal(SIGTERM,interrupt_requested)==SIG_ERR) {
        fputs("Host stopped: terminal signal handling unavailable.\n",stderr);return 1;
    }
    twx_host host;
    if(!twx_host_open_region(&host,cli.rom,cli.board,cli.region)) {
        fprintf(stderr,"%s\n",twx_rom_message(host.rom_result,cli.board)); twx_usage(stderr); return 2;
    }
    /* Applied after the open memset and before the app starts, so the
     * presentation-only selection is never erased by host initialization. An
     * omitted flag (or --palette region) leaves the palette following the
     * region. */
    if(cli.palette_selected && !twx_host_select_palette(&host,cli.palette)) { twx_usage(stderr); return 2; }
    /* The selected row is the single source for the window geometry; the host
     * open already validated the region, so a NULL here is unreachable. */
    const twx_presentation_row *row=twx_presentation_row_for_region(cli.region);
    if(!row) { twx_host_close(&host); twx_usage(stderr); return 2; }
    /* One bounded, path-free warning when an explicit palette disagrees with
     * the selected region's default. It names no caller value, and the
     * test-only alternate transform is not a cross-region lookup table, so it
     * never warns. */
    if(cli.palette_selected && cli.palette != TWX_PALETTE_TEST_ALT &&
        cli.palette != row->default_palette)
        fputs("twentysixhundo: palette does not match the selected region; it affects presented colors only.\n",stderr);
#ifdef TWX_HOST_TEST
    /* The tracer can request the test-only test-alt value, so this line makes
     * the ordering observable: a selection moved before twx_host_open would be
     * erased to TWX_PALETTE_NTSC (0) by the open memset. */
    printf("SDL3_PALETTE_SELECTED: id=%u\n",(unsigned)host.presentation.palette_id);
#endif
    twx_app app;
    int result=1;
    uint64_t presented=0;
    main_context context={.app=&app};
    twx_turn_ops turn={now_ns,frequency,events,audio,sleep_ns,&context};
#ifdef TWX_HOST_TEST
    bool events_verified=false;
    if(!twx_app_open_geometry(&app,true,"dummy","dummy",NULL,row->crop_width,row->crop_height)) goto done;
#else
    if(!twx_app_open_geometry(&app,false,NULL,NULL,NULL,row->crop_width,row->crop_height)) goto done;
#endif
    /* SDL may install its own SIGINT/SIGTERM handlers during init on some
     * platforms. Re-install the host's handlers after SDL is up so a terminal
     * signal always sets terminal_interrupt and traverses normal teardown. */
    if(signal(SIGINT,interrupt_requested)==SIG_ERR || signal(SIGTERM,interrupt_requested)==SIG_ERR) {
        fputs("Host stopped: terminal signal handling unavailable.\n",stderr); goto done;
    }
    /* Announce the headless product path only after the handlers above are in
     * place, so an automated launcher that signals on this line never races
     * startup. Explicitly automated callers print the same line in app.c. */
    if(SDL_GetCurrentVideoDriver() && !strcmp(SDL_GetCurrentVideoDriver(),"dummy") &&
        SDL_GetCurrentAudioDriver() && !strcmp(SDL_GetCurrentAudioDriver(),"dummy")) {
        puts("SDL3_DUMMY_READY: dummy video/audio hidden software renderer");
        fflush(stdout);
    }
    /* The startup identity is the selected profile record, so the host cannot
     * advertise a region it did not open. */
    {
        twx_profile_info info;
        if(twx_profile_get(host.profile,&info)==TWX_OK) puts(info.name);
    }
    print_controls(stdout);
    if(!twx_video_draw(&app.video,&host.presentation)||!twx_video_present(&app.video)) { app.failure="renderer"; goto done; }
#ifdef TWX_HOST_TEST
    printf("SDL3_RUNTIME: %d.%d.%d\n",SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),SDL_VERSIONNUM_MINOR(SDL_GetVersion()),SDL_VERSIONNUM_MICRO(SDL_GetVersion()));
    SDL_Event key={0}; key.type=SDL_EVENT_KEY_DOWN; key.key.scancode=SDL_SCANCODE_RIGHT;
    if(!twx_sdl_push(&key,SDL_PushEvent)||!twx_sdl_events(&host,&app,NULL)||!host.input.joystick_right) goto done;
    key.type=SDL_EVENT_KEY_UP;
    if(!twx_sdl_push(&key,SDL_PushEvent)||!twx_sdl_events(&host,&app,NULL)||host.input.joystick_right) goto done;
    events_verified=true;
#endif
    uint64_t start=SDL_GetTicksNS();
    twx_host_rebase(&host,start);
    while(!host.quit && !terminal_interrupt) {
#ifdef TWX_HOST_TEST
        if(host.calls>=128 || host.guest_cc>=524288 || SDL_GetTicksNS()-start>5000000000ULL) break;
#endif
        if(!twx_host_turn(&host,&turn)) { if(host.stopped)fprintf(stderr,"%s\n",twx_host_error_message(host.error)); goto done; }
        if(host.presentation.frames>presented)presented=host.presentation.frames;
        app.failure="renderer";
        if(!twx_video_draw(&app.video,&host.presentation)||!twx_video_present(&app.video)) goto done;
#ifdef TWX_HOST_TEST
        if(presented && app.submitted) {
            SDL_Event quit={0}; quit.type=SDL_EVENT_QUIT;
            if(!twx_sdl_push(&quit,SDL_PushEvent)||!twx_sdl_events(&host,&app,NULL)||!host.quit||!events_verified) goto done;
        }
#endif
    }
#ifdef TWX_HOST_TEST
    if(!presented || !app.submitted) { fputs("MISSING_OUTPUT: complete frame and PCM required\n",stderr); goto done; }
    printf("HOST_OUTPUT: frames=%llu pcm=%llu overruns=%llu queue_overflows=%llu\n",
        (unsigned long long)presented,(unsigned long long)app.submitted,
        (unsigned long long)host.overruns,(unsigned long long)app.queue_overflows);
#endif
    result=0;
done:
    if(!twx_app_audio_stop(&app,&host))result=1;
    if(result && !host.stopped) twx_sdl_error(stderr,app.failure?app.failure:"video",SDL_GetError());
    if(host.overruns) fprintf(stderr,"Pacing overruns: %llu\n",(unsigned long long)host.overruns);
    if(app.queue_overflows)fprintf(stderr,"Audio input queue overflows: %llu\n",(unsigned long long)app.queue_overflows);
    if(!twx_app_close(&app)) {
        if(!result)twx_sdl_error(stderr,"audio",SDL_GetError());
        result=1;
    }
    twx_host_close(&host);
#ifdef TWX_HOST_TEST
    if(!result && !SDL_WasInit(0) && !host.machine) puts("SDL3_TRACER_PASS: complete-frame PCM events cleanup");
#endif
    return result;
}
