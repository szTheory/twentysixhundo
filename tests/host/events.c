#define _POSIX_C_SOURCE 200809L
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define REQUIRE(x,m) do { if(!(x)) { fprintf(stderr,"EVENT_MISMATCH: %s\n",m); return 1; } } while(0)
static char save_dir[4096],save_path[8192];
static void cleanup_save_dir(void)
{
    if(*save_path) (void)unlink(save_path);
    if(*save_dir) (void)rmdir(save_dir);
}
static bool make_save_dir(void)
{
    const char *tmp=getenv("TMPDIR");
    if(!tmp || !*tmp) return false;
    int n=snprintf(save_dir,sizeof save_dir,"%s/twx-phase13-events-XXXXXX",tmp);
    if(n<0 || (size_t)n>=sizeof save_dir || !mkdtemp(save_dir)) { save_dir[0]=0; return false; }
    n=snprintf(save_path,sizeof save_path,"%s/continue.tws",save_dir);
    if(n<0 || (size_t)n>=sizeof save_path || atexit(cleanup_save_dir)!=0) {
        cleanup_save_dir(); save_dir[0]=save_path[0]=0; return false;
    }
    return true;
}
static bool read_saved_state(uint8_t *bytes,size_t capacity,size_t *size)
{
    FILE *f=fopen(save_path,"rb"); if(!f) return false;
    *size=fread(bytes,1,capacity,f);
    int extra=fgetc(f); bool ok=!ferror(f) && extra==EOF;
    return fclose(f)==0 && ok;
}
static unsigned stage,initializations,quits,windows,renderers,audios,window_frees,renderer_frees,audio_frees;
static bool policy_ok=true;
static FILE *capture;
static int saved_stderr=-1;
static bool capture_begin(void)
{
    fflush(stderr);
    capture=tmpfile();
    saved_stderr=dup(STDERR_FILENO);
    return capture && saved_stderr>=0 && dup2(fileno(capture),STDERR_FILENO)>=0;
}
static bool capture_end(char *text,size_t capacity,size_t *length)
{
    fflush(stderr);
    bool ok=dup2(saved_stderr,STDERR_FILENO)>=0;
    close(saved_stderr); saved_stderr=-1;
    rewind(capture);
    *length=fread(text,1,capacity-1,capture); text[*length]=0;
    ok=ok && !ferror(capture) && feof(capture);
    fclose(capture); capture=NULL;
    return ok;
}
static bool init(SDL_InitFlags flags)
{
    ++initializations;
    policy_ok=SDL_getenv("SDL_VIDEO_DRIVER")&&SDL_getenv("SDL_AUDIO_DRIVER")&&
        !strcmp(SDL_getenv("SDL_VIDEO_DRIVER"),"dummy")&&!strcmp(SDL_getenv("SDL_AUDIO_DRIVER"),"dummy");
    if(!policy_ok) return false;
    bool ok=SDL_Init(flags);
    return ok && (stage!=1 || SDL_SetError("injected initialization failure"));
}
static void quit(void) { ++quits; SDL_Quit(); }
static SDL_Window *window(const char *t,int w,int h,SDL_WindowFlags flags)
{
    if(stage==2) { SDL_SetError("injected window failure"); return NULL; }
    if(!(flags&SDL_WINDOW_HIDDEN)) { policy_ok=false; return NULL; }
    SDL_Window *p=SDL_CreateWindow(t,w,h,flags); if(p) ++windows; return p;
}
static SDL_Renderer *renderer(SDL_Window *w,const char *name)
{
    if(stage==3) { SDL_SetError("injected renderer failure"); return NULL; }
    if(!name || strcmp(name,"software")) { policy_ok=false; return NULL; }
    SDL_Renderer *p=SDL_CreateRenderer(w,name); if(p) ++renderers; return p;
}
static SDL_AudioStream *audio(SDL_AudioDeviceID id,const SDL_AudioSpec *spec,SDL_AudioStreamCallback cb,void *data)
{
    if(stage==4) { SDL_SetError("injected audio failure"); return NULL; }
    SDL_AudioStream *p=SDL_OpenAudioDeviceStream(id,spec,cb,data); if(p) ++audios; return p;
}
static void destroy_window(SDL_Window *p) { ++window_frees; SDL_DestroyWindow(p); }
static void destroy_renderer(SDL_Renderer *p) { ++renderer_frees; SDL_DestroyRenderer(p); }
static void destroy_audio(SDL_AudioStream *p) { ++audio_frees; SDL_DestroyAudioStream(p); }
static bool push_failure(SDL_Event *e) { (void)e; return SDL_SetError("injected push failure"); }
static bool push(Uint32 type,int code,bool repeat)
{
    SDL_Event e={0}; e.type=type; e.key.scancode=code; e.key.repeat=repeat;
    return twx_sdl_push(&e,SDL_PushEvent);
}
static bool same_input(twx_input a,twx_input b)
{
    return a.joystick_up==b.joystick_up&&a.joystick_down==b.joystick_down&&
        a.joystick_left==b.joystick_left&&a.joystick_right==b.joystick_right&&
        a.joystick_fire==b.joystick_fire&&a.console_reset==b.console_reset&&
        a.console_select==b.console_select;
}
static bool snapshot(twx_host *host,uint8_t bytes[TWX_HOST_STATE_SIZE_CURRENT])
{
    size_t size=0,written=0;
    return twx_machine_snapshot_size(host->machine,&size)==TWX_OK&&
        size==TWX_HOST_STATE_SIZE_CURRENT&&
        twx_machine_save_snapshot(host->machine,bytes,TWX_HOST_STATE_SIZE_CURRENT,&written)==TWX_OK&&
        written==size;
}
static bool write_state(const uint8_t *bytes,size_t size)
{
    FILE *f=fopen(save_path,"wb"); if(!f)return false;
    bool ok=fwrite(bytes,1,size,f)==size;
    return fclose(f)==0&&ok;
}
static uint64_t little_u64(const uint8_t *p)
{
    uint64_t value=0;
    for(unsigned i=0;i<8;++i)value|=(uint64_t)p[i]<<(8*i);
    return value;
}
static twx_input snapshot_input(const uint8_t *bytes)
{
    return (twx_input){bytes[364]!=0,bytes[365]!=0,bytes[366]!=0,bytes[367]!=0,
        bytes[368]!=0,bytes[369]!=0,bytes[370]!=0};
}
static ptrdiff_t refuse_state_read(int fd,void *bytes,size_t size)
{ (void)fd;(void)bytes;(void)size;return -1; }
typedef struct action_capture {
    FILE *out,*err;
    int saved_out,saved_err;
} action_capture;
static bool action_capture_begin(action_capture *c)
{
    fflush(stdout);fflush(stderr);
    c->out=tmpfile();c->err=tmpfile();
    c->saved_out=dup(STDOUT_FILENO);c->saved_err=dup(STDERR_FILENO);
    return c->out&&c->err&&c->saved_out>=0&&c->saved_err>=0&&
        dup2(fileno(c->out),STDOUT_FILENO)>=0&&dup2(fileno(c->err),STDERR_FILENO)>=0;
}
static bool action_capture_end(action_capture *c,char *out,size_t out_cap,size_t *out_len,
                               char *err,size_t err_cap,size_t *err_len)
{
    fflush(stdout);fflush(stderr);
    bool ok=dup2(c->saved_out,STDOUT_FILENO)>=0&&dup2(c->saved_err,STDERR_FILENO)>=0;
    close(c->saved_out);close(c->saved_err);
    rewind(c->out);rewind(c->err);
    *out_len=fread(out,1,out_cap-1,c->out);out[*out_len]=0;
    *err_len=fread(err,1,err_cap-1,c->err);err[*err_len]=0;
    ok=ok&&!ferror(c->out)&&!ferror(c->err)&&feof(c->out)&&feof(c->err);
    fclose(c->out);fclose(c->err);
    return ok;
}
#define RESUME_REQUIRE(x,m) do { if(!(x)) { fprintf(stderr,"RESUME_MISMATCH: %s\n",m); return false; } } while(0)
static bool expect_resume_refusal(twx_host *h,twx_app *app,const char *title,
                                  const twx_state_file_ops *state_ops)
{
    uint8_t before[TWX_HOST_STATE_SIZE_CURRENT],after[TWX_HOST_STATE_SIZE_CURRENT];
    RESUME_REQUIRE(snapshot(h,before),"capture before refused F7");
    twx_input input=h->input;
    twx_presentation presentation=h->presentation;
    uint64_t cc=h->guest_cc,calls=h->calls,boundaries=h->native_boundaries;
    uint64_t debt=h->debt,remainder=h->remainder,now=h->now_ns,epoch=h->audio_epoch;
    bool paused=h->paused,focus=h->focus_lost,clock=h->clock_initialized,stopped=h->stopped;
    float stale_pcm[16]={0};
    RESUME_REQUIRE(SDL_PutAudioStreamData(app->audio,stale_pcm,sizeof stale_pcm),"queue before refused F7");
    int queued=SDL_GetAudioStreamQueued(app->audio);
    RESUME_REQUIRE(queued>0,"stale queue exists before refused F7");
    action_capture capture={0};char out[512],err[512];size_t out_len=0,err_len=0;
    RESUME_REQUIRE(action_capture_begin(&capture),"capture refused F7 stdout and stderr");
    h->state_ops=state_ops;
    bool handled=push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F7,false)&&twx_sdl_events(h,app,NULL);
    bool captured=action_capture_end(&capture,out,sizeof out,&out_len,err,sizeof err,&err_len);
    h->state_ops=NULL;
    RESUME_REQUIRE(captured&&handled,"refused F7 remains handled by event loop");
    RESUME_REQUIRE(!out_len&&!err_len&&!strstr(out,save_path)&&!strstr(err,save_path),
        "refusal emits no path-bearing stdout or stderr");
    RESUME_REQUIRE(!strcmp(SDL_GetWindowTitle(app->video.window),title),"exact fixed refusal title");
    RESUME_REQUIRE(snapshot(h,after)&&!memcmp(before,after,sizeof before),"refusal preserves native machine bytes");
    RESUME_REQUIRE(same_input(h->input,input)&&h->guest_cc==cc&&h->calls==calls&&
        h->native_boundaries==boundaries&&h->debt==debt&&h->remainder==remainder&&
        h->now_ns==now&&h->clock_initialized==clock&&h->paused==paused&&
        h->focus_lost==focus&&h->stopped==stopped&&h->audio_epoch==epoch,
        "refusal preserves host session state");
    RESUME_REQUIRE(!memcmp(&h->presentation,&presentation,sizeof presentation),
        "refusal preserves complete presentation and pending PCM");
    RESUME_REQUIRE(SDL_GetAudioStreamQueued(app->audio)==queued,"refusal preserves queued audio");
    return true;
}
static bool peer_from_current(twx_host *peer,const char *image,twx_host *source,
                              const uint8_t bytes[TWX_HOST_STATE_SIZE_CURRENT])
{
    if(!twx_host_open(peer,image,TWX_CART_UNBANKED_2K))return false;
    if(twx_machine_restore_snapshot(peer->machine,bytes,TWX_HOST_STATE_SIZE_CURRENT)!=TWX_OK) {
        twx_host_close(peer);return false;
    }
    peer->input=source->input;peer->presentation=source->presentation;
    peer->guest_cc=source->guest_cc;peer->calls=source->calls;
    peer->native_boundaries=source->native_boundaries;peer->paused=source->paused;
    peer->focus_lost=source->focus_lost;peer->debt=source->debt;
    peer->remainder=source->remainder;peer->now_ns=source->now_ns;
    peer->clock_initialized=source->clock_initialized;
    return true;
}
static bool peer_from_saved(twx_host *peer,const char *image,
                            const uint8_t bytes[TWX_HOST_STATE_SIZE_CURRENT])
{
    if(!twx_host_open(peer,image,TWX_CART_UNBANKED_2K))return false;
    if(twx_machine_restore_snapshot(peer->machine,bytes,TWX_HOST_STATE_SIZE_CURRENT)!=TWX_OK) {
        twx_host_close(peer);return false;
    }
    peer->input=snapshot_input(bytes);peer->guest_cc=little_u64(bytes+334);
    peer->calls=peer->native_boundaries=0;
    twx_presentation_reset(&peer->presentation);
    return true;
}
static bool same_machine(twx_host *a,twx_host *b)
{
    uint8_t left[TWX_HOST_STATE_SIZE_CURRENT],right[TWX_HOST_STATE_SIZE_CURRENT];
    return snapshot(a,left)&&snapshot(b,right)&&!memcmp(left,right,sizeof left);
}
static bool resume_route(twx_host *h,twx_app *app,const char *image,const char *other_image,
                         const uint8_t saved[TWX_HOST_STATE_SIZE_CURRENT])
{
    uint8_t current[TWX_HOST_STATE_SIZE_CURRENT],other[TWX_HOST_STATE_SIZE_CURRENT],variant[TWX_HOST_STATE_SIZE_CURRENT+1];
    twx_host continuation={0},resume_peer={0},other_host={0};
    RESUME_REQUIRE(access(save_path,F_OK)==0,"F6 file exists before F7 route");
    const char *before_title=SDL_GetWindowTitle(app->video.window);
    RESUME_REQUIRE(before_title&&push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F7,true)&&
        twx_sdl_events(h,app,NULL)&&!strcmp(SDL_GetWindowTitle(app->video.window),before_title),
        "F7 repeat does not perform an action");
    RESUME_REQUIRE(push(SDL_EVENT_KEY_UP,SDL_SCANCODE_F7,false)&&twx_sdl_events(h,app,NULL)&&
        !strcmp(SDL_GetWindowTitle(app->video.window),before_title),"F7 keyup does not perform an action");

    RESUME_REQUIRE(twx_host_advance(h,4096),"advance active session after saved point");
    RESUME_REQUIRE(snapshot(h,current)&&peer_from_current(&continuation,image,h,current),
        "create independent current-session peer");

    (void)unlink(save_path);
    RESUME_REQUIRE(expect_resume_refusal(h,app,
        "twentysixhundo — No saved state — press F6 to save",NULL),"absent state refusal");
    RESUME_REQUIRE(expect_resume_refusal(h,app,
        "twentysixhundo — No saved state — press F6 to save",NULL),"repeated absent state refusal");
    RESUME_REQUIRE(write_state(saved,TWX_HOST_STATE_SIZE_CURRENT-1)&&
        expect_resume_refusal(h,app,"twentysixhundo — Resume refused; game unchanged",NULL),
        "short file refusal");
    memcpy(variant,saved,TWX_HOST_STATE_SIZE_CURRENT);variant[TWX_HOST_STATE_SIZE_CURRENT]=0;
    RESUME_REQUIRE(write_state(variant,sizeof variant)&&
        expect_resume_refusal(h,app,"twentysixhundo — Resume refused; game unchanged",NULL),
        "oversized file refusal");
    RESUME_REQUIRE(write_state(saved,TWX_HOST_STATE_SIZE_CURRENT),"write unreadable state candidate");
    twx_state_file_ops blocked_read=twx_state_file_defaults();
    blocked_read.read=refuse_state_read;
    RESUME_REQUIRE(expect_resume_refusal(h,app,
        "twentysixhundo — Resume refused; game unchanged",&blocked_read),"injected read refusal");
    memcpy(variant,saved,TWX_HOST_STATE_SIZE_CURRENT);variant[0]^=0x7f;
    RESUME_REQUIRE(write_state(variant,TWX_HOST_STATE_SIZE_CURRENT)&&
        expect_resume_refusal(h,app,"twentysixhundo — Resume refused; game unchanged",NULL),
        "malformed snapshot refusal");
    memcpy(variant,saved,TWX_HOST_STATE_SIZE_CURRENT);variant[8]=99;variant[9]=0;
    RESUME_REQUIRE(write_state(variant,TWX_HOST_STATE_SIZE_CURRENT)&&
        expect_resume_refusal(h,app,"twentysixhundo — Resume refused; game unchanged",NULL),
        "unsupported snapshot version refusal");
    RESUME_REQUIRE(twx_host_open(&other_host,other_image,TWX_CART_UNBANKED_2K)&&
        snapshot(&other_host,other)&&write_state(other,TWX_HOST_STATE_SIZE_CURRENT),
        "write valid same-board different-content snapshot");
    RESUME_REQUIRE(expect_resume_refusal(h,app,
        "twentysixhundo — Resume refused; game unchanged",NULL),"wrong cartridge identity refusal");
    twx_host_close(&other_host);

    RESUME_REQUIRE(twx_host_advance(h,4096)&&twx_host_advance(&continuation,4096)&&
        same_machine(h,&continuation)&&h->guest_cc==continuation.guest_cc,
        "active game matches uninterrupted peer after repeated refusals");
    twx_host_close(&continuation);
    RESUME_REQUIRE(write_state(saved,TWX_HOST_STATE_SIZE_CURRENT),"restore valid matching file");

    if(!h->paused)
        RESUME_REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_P,false)&&twx_sdl_events(h,app,NULL)&&h->paused,
            "pause before paused F7");
    RESUME_REQUIRE(h->presentation.frames>0,"complete frame exists before restore");
    uint32_t front[TWX_HOST_WIDTH*TWX_HOST_HEIGHT];
    memcpy(front,h->presentation.pixels,sizeof front);
    uint64_t front_generation=h->presentation.frames;
    float stale_pcm[16]={0};
    RESUME_REQUIRE(SDL_PutAudioStreamData(app->audio,stale_pcm,sizeof stale_pcm),"queue stale audio before F7");
    int queue_before=SDL_GetAudioStreamQueued(app->audio);
    RESUME_REQUIRE(queue_before>0,"stale audio is queued before F7");
    h->presentation.pcm_count=1;h->presentation.pcm_phase=17;h->presentation.pcm_area=34;
    h->presentation.previous_x=0.25;h->presentation.previous_z=0.125;
    h->debt=123;h->remainder=17;h->clock_initialized=true;
    h->now_ns=SDL_GetTicksNS()+UINT64_C(1000000000);
    RESUME_REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_SPACE,false)&&twx_sdl_events(h,app,NULL)&&
        (h->physical_down&(1u<<4)),"press saved Fire key before restore to exercise held-key suppression");
    RESUME_REQUIRE(peer_from_saved(&resume_peer,image,saved),"create restored peer");
    RESUME_REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F7,false)&&twx_sdl_events(h,app,NULL),
        "paused F7 event is handled");
    RESUME_REQUIRE(h->paused&&!strcmp(SDL_GetWindowTitle(app->video.window),
        "twentysixhundo — State resumed"),"paused restore status and pause preserved");
    RESUME_REQUIRE(h->guest_cc==0&&!h->calls&&!h->native_boundaries&&h->debt==0&&h->remainder==0&&
        !h->clock_initialized,"restore starts fresh host clock and boundary epoch");
    RESUME_REQUIRE(same_input(h->input,snapshot_input(saved)),"validated saved logical inputs are seeded");
    RESUME_REQUIRE(!memcmp(front,h->presentation.pixels,sizeof front)&&
        h->presentation.frames==front_generation,"complete front frame retained across restore");
    RESUME_REQUIRE(!h->presentation.pcm_count&&!h->presentation.pcm_phase&&
        !h->presentation.pcm_area&&!h->presentation.previous_x&&!h->presentation.previous_z,
        "staged PCM and conversion history cleared");
    RESUME_REQUIRE(SDL_GetAudioStreamQueued(app->audio)==0&&app->audio_epoch==h->audio_epoch,
        "audio epoch drains stale SDL queue before future PCM");
    uint64_t baseline_sample=SDL_GetTicksNS();
    RESUME_REQUIRE(twx_host_clock(h,baseline_sample)&&h->clock_initialized&&!h->debt&&!h->remainder,
        "first post-I/O host clock sample establishes a clean baseline");
    uint64_t paused_cc=h->guest_cc,paused_calls=h->calls;
    RESUME_REQUIRE(twx_host_advance(h,100)&&h->guest_cc==paused_cc&&h->calls==paused_calls,
        "paused restored guest does not advance");
    RESUME_REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_P,false)&&twx_sdl_events(h,app,NULL)&&!h->paused&&
        same_input(h->input,snapshot_input(saved)),"unpause preserves restored input mirror");
    RESUME_REQUIRE(push(SDL_EVENT_KEY_UP,SDL_SCANCODE_SPACE,false)&&twx_sdl_events(h,app,NULL)&&
        h->input.joystick_fire==snapshot_input(saved).joystick_fire,
        "release of pre-held Fire key cannot replace saved level");
    twx_input expected_input=snapshot_input(saved);
    expected_input.joystick_right=true;
    RESUME_REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_RIGHT,false)&&twx_sdl_events(h,app,NULL)&&
        same_input(h->input,expected_input),"fresh Right edge changes only its matching logical input");
    RESUME_REQUIRE(twx_host_advance(h,100)&&twx_host_advance(&resume_peer,100)&&
        same_machine(h,&resume_peer),"first restored advance matches uninterrupted native peer");
    uint8_t after_first[TWX_HOST_STATE_SIZE_CURRENT];
    RESUME_REQUIRE(snapshot(h,after_first)&&h->guest_cc==little_u64(after_first+334),
        "guest clock baseline derives from first accepted advance result");
    RESUME_REQUIRE(!h->presentation.frames||h->presentation.frames==front_generation,
        "partial restored frame did not publish a generation");
    RESUME_REQUIRE(!memcmp(front,h->presentation.pixels,sizeof front),
        "last complete frame remains visible during partial restored assembly");
    resume_peer.input=expected_input;
    RESUME_REQUIRE(twx_host_advance(h,4096)&&twx_host_advance(&resume_peer,4096)&&
        same_machine(h,&resume_peer),"fresh input applies after the saved first advance");
    expected_input.joystick_right=false;
    RESUME_REQUIRE(push(SDL_EVENT_KEY_UP,SDL_SCANCODE_RIGHT,false)&&twx_sdl_events(h,app,NULL)&&
        same_input(h->input,expected_input),"Right release changes only its mapped level");
    unsigned frame_turns=0;
    while(h->presentation.frames==front_generation&&frame_turns++<64)
        RESUME_REQUIRE(twx_host_advance(h,4096),"advance until a complete restored frame publishes");
    RESUME_REQUIRE(h->presentation.frames==front_generation+1,
        "one complete restored frame publishes after partial assembly");
    twx_host_close(&resume_peer);

    memcpy(front,h->presentation.pixels,sizeof front);
    front_generation=h->presentation.frames;
    RESUME_REQUIRE(SDL_PutAudioStreamData(app->audio,stale_pcm,sizeof stale_pcm),
        "queue stale audio before running F7");
    h->debt=9;h->remainder=3;h->clock_initialized=true;h->now_ns=SDL_GetTicksNS()+UINT64_C(1000000000);
    RESUME_REQUIRE(peer_from_saved(&resume_peer,image,saved),"create second restored peer");
    RESUME_REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F7,false)&&twx_sdl_events(h,app,NULL)&&!h->paused&&
        !strcmp(SDL_GetWindowTitle(app->video.window),"twentysixhundo — State resumed"),
        "running F7 restores without changing running state");
    RESUME_REQUIRE(!memcmp(front,h->presentation.pixels,sizeof front)&&
        h->presentation.frames==front_generation&&SDL_GetAudioStreamQueued(app->audio)==0&&
        h->debt==0&&h->remainder==0&&!h->clock_initialized,
        "running restore starts a fresh output epoch and keeps the front frame");
    RESUME_REQUIRE(twx_host_advance(h,100)&&twx_host_advance(&resume_peer,100)&&
        same_machine(h,&resume_peer),"running restore first advance matches saved peer");
    RESUME_REQUIRE(snapshot(h,current),"capture after successful running restore");
    RESUME_REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F7,true)&&twx_sdl_events(h,app,NULL)&&
        push(SDL_EVENT_KEY_UP,SDL_SCANCODE_F7,false)&&twx_sdl_events(h,app,NULL)&&
        snapshot(h,other)&&!memcmp(current,other,sizeof current)&&
        !strcmp(SDL_GetWindowTitle(app->video.window),"twentysixhundo — State resumed"),
        "F7 repeat and keyup cannot restore a second time");
    twx_host_close(&resume_peer);
    return true;
}

static bool legacy_snapshot_resume_route(twx_host *h,twx_app *app,
                                         const uint8_t current[TWX_HOST_STATE_SIZE_CURRENT])
{
    static const uint8_t versions[]={1u,2u,3u};
    static const size_t extents[]={TWX_HOST_STATE_SIZE_V1,TWX_HOST_STATE_SIZE_V2,TWX_HOST_STATE_SIZE_V3};
    static const uint32_t payloads[]={308u,310u,322u};
    uint8_t bytes[TWX_HOST_STATE_SIZE_CURRENT];
    uint8_t after[TWX_HOST_STATE_SIZE_CURRENT];

    for(size_t i=0;i<sizeof versions/sizeof versions[0];i++) {
        memcpy(bytes,current,extents[i]);
        bytes[8]=versions[i];
        bytes[9]=0u;
        bytes[28]=(uint8_t)payloads[i];
        bytes[29]=(uint8_t)(payloads[i]>>8);
        bytes[30]=0u;
        bytes[31]=0u;
        if(!write_state(bytes,extents[i]) ||
           !push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F7,false) ||
           !twx_sdl_events(h,app,NULL) ||
           strcmp(SDL_GetWindowTitle(app->video.window),
                  "twentysixhundo — State resumed") ||
           !push(SDL_EVENT_KEY_UP,SDL_SCANCODE_F7,false) ||
           !twx_sdl_events(h,app,NULL) || !snapshot(h,after) ||
           after[8]!=4u || after[9]!=0u) {
            return false;
        }
    }
    return true;
}

int main(int argc,char **argv)
{
    REQUIRE(argc==3,"fixture arguments");
    twx_app_ops ops=twx_app_defaults();
    ops.init=init; ops.quit=quit; ops.open_audio=audio; ops.destroy_audio=destroy_audio;
    ops.video.create_window=window; ops.video.create_renderer=renderer;
    ops.video.destroy_window=destroy_window; ops.video.destroy_renderer=destroy_renderer;
    twx_app app;
    REQUIRE(!twx_app_open(&app,true,"unavailable","dummy",&ops)&&!initializations,"bad backend refuses before SDL without fallback");
    twx_app_close(&app);
    for(stage=1;stage<=4;++stage) {
        unsigned old_init=initializations,old_quit=quits;
        REQUIRE(!twx_app_open(&app,true,"dummy","dummy",&ops),"injected partial startup fails");
        if(stage==1) {
            char text[256]; size_t length;
            REQUIRE(!strcmp(app.failure,"init"),"startup failure retains init category through cleanup");
            REQUIRE(capture_begin(),"init stderr capture");
            twx_sdl_error(stderr,app.failure,SDL_GetError());
            REQUIRE(capture_end(text,sizeof text,&length),"init stderr restored");
            REQUIRE(!strcmp(text,"SDL init operation failed: injected initialization failure. Check the local SDL3 device/setup and restart the host.\n"),"exact init failure and recovery diagnostic");
        }
        twx_app_close(&app); twx_app_close(&app);
        REQUIRE(initializations==old_init+1&&quits==old_quit+1&&!SDL_WasInit(0),"init including partial failure quit once");
        REQUIRE(windows==window_frees&&renderers==renderer_frees&&audios==audio_frees,"partial teardown balanced");
    }
    stage=0;
    REQUIRE(!SDL_setenv_unsafe("SDL_VIDEO_DRIVER","unavailable",1)&&!SDL_setenv_unsafe("SDL_AUDIO_DRIVER","unavailable",1),"hostile inherited environment");
    REQUIRE(twx_app_open(&app,true,"dummy","dummy",&ops)&&policy_ok,"force dummy before init hidden/software");
    REQUIRE(!strcmp(SDL_GetCurrentVideoDriver(),"dummy")&&!strcmp(SDL_GetCurrentAudioDriver(),"dummy")&&
        !strcmp(SDL_GetRendererName(app.video.renderer),"software")&&(SDL_GetWindowFlags(app.video.window)&SDL_WINDOW_HIDDEN),"actual backend policy");
    twx_host h;
    REQUIRE(twx_host_open(&h,argv[1],TWX_CART_UNBANKED_2K),"source machine");
    REQUIRE(make_save_dir(),"state directory under the harness TMPDIR");
    h.state_directory=save_dir;
    REQUIRE(twx_sdl_events(&h,&app,NULL),"initial drain");
    REQUIRE(!strcmp(SDL_GetWindowTitle(app.video.window),"twentysixhundo — Running"),"running title");
    const int codes[]={SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,SDL_SCANCODE_SPACE,SDL_SCANCODE_R,SDL_SCANCODE_S};
    bool *held[]={&h.input.joystick_up,&h.input.joystick_down,&h.input.joystick_left,&h.input.joystick_right,&h.input.joystick_fire,&h.input.console_reset,&h.input.console_select};
    for(unsigned k=0;k<7;++k) {
        REQUIRE(push(SDL_EVENT_KEY_DOWN,codes[k],true)&&twx_sdl_events(&h,&app,NULL)&&!*held[k],"pushed repeat ignored");
        REQUIRE(push(SDL_EVENT_KEY_DOWN,codes[k],false)&&twx_sdl_events(&h,&app,NULL)&&*held[k],"real held event");
        REQUIRE(push(SDL_EVENT_KEY_UP,codes[k],false)&&twx_sdl_events(&h,&app,NULL)&&!*held[k],"real release");
    }
    REQUIRE(twx_host_advance(&h,4096),"first native chunk");
    uint64_t cc=h.guest_cc;
    REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_SPACE,false)&&twx_sdl_events(&h,&app,NULL)&&h.input.joystick_fire&&h.guest_cc==cc,"new input observed between native chunks");
    for(unsigned i=0;i<30;++i) REQUIRE(twx_host_advance(&h,4096),"source frames");
    twx_presentation before=h.presentation;
    float pcm[16]={0};
    REQUIRE(SDL_PutAudioStreamData(app.audio,pcm,sizeof pcm)&&SDL_GetAudioStreamQueued(app.audio)>0,"dummy audio queue setup");
    REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_P,false)&&twx_sdl_events(&h,&app,NULL)&&h.paused,"pause event");
    REQUIRE(SDL_GetAudioStreamQueued(app.audio)==0&&!h.presentation.pcm_count&&!h.input.joystick_fire,"pause clears stream and host PCM/held");
    REQUIRE(!strcmp(SDL_GetWindowTitle(app.video.window),"twentysixhundo — Paused — press P to resume"),"pause title");
    REQUIRE(SDL_PutAudioStreamData(app.audio,pcm,sizeof pcm),"focus queue setup");
    REQUIRE(push(SDL_EVENT_WINDOW_FOCUS_LOST,0,false)&&twx_sdl_events(&h,&app,NULL),"focus loss event");
    REQUIRE(SDL_GetAudioStreamQueued(app.audio)==0,"focus loss clears device PCM");
    REQUIRE(!strcmp(SDL_GetWindowTitle(app.video.window),"twentysixhundo — Paused after focus loss — press P to resume"),"focus title");
    REQUIRE(push(SDL_EVENT_WINDOW_FOCUS_GAINED,0,false)&&twx_sdl_events(&h,&app,NULL)&&h.paused,"focus gain remains paused");
    REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_P,false)&&twx_sdl_events(&h,&app,NULL)&&!h.paused,"fresh resume event");
    SDL_Event drop={0}; drop.type=SDL_EVENT_DROP_FILE;
    /* Stack storage intentionally detects a wrong SDL_free under sanitizers. */
    char borrowed[8192]; memset(borrowed,'z',sizeof borrowed-1); borrowed[sizeof borrowed-1]=0; drop.drop.data=borrowed;
    cc=h.guest_cc;
    REQUIRE(SDL_PutAudioStreamData(app.audio,pcm,sizeof pcm),"refusal queue setup");
    int retained_queue=SDL_GetAudioStreamQueued(app.audio);
    char refusal[256]; size_t refusal_length;
    REQUIRE(capture_begin(),"drop stderr capture");
    bool drop_ok=twx_sdl_push(&drop,SDL_PushEvent)&&twx_sdl_events(&h,&app,NULL);
    REQUIRE(capture_end(refusal,sizeof refusal,&refusal_length),"drop stderr bounded and restored");
    const char *expected_refusal="ROM replacement refused: ROM could not be read as a regular file. Choose a readable local ROM file.\n";
    REQUIRE(refusal_length==strlen(expected_refusal)&&!strcmp(refusal,expected_refusal)&&
        !strstr(refusal,borrowed),"8191-byte borrowed path absent; exact single bounded refusal/recovery line");
    REQUIRE(drop_ok&&h.refused&&h.guest_cc==cc,"refused borrowed drop preserves session");
    REQUIRE(SDL_GetAudioStreamQueued(app.audio)==retained_queue,"refusal preserves audio queue");
    REQUIRE(!strcmp(SDL_GetWindowTitle(app.video.window),"twentysixhundo — ROM replacement refused.")&&
        !memcmp(before.pixels,h.presentation.pixels,sizeof before.pixels),"refusal fixed title/front");
    REQUIRE(twx_host_advance(&h,4096),"old play continues after refused drop");
    before=h.presentation;
    drop.drop.data=argv[1];
    REQUIRE(twx_sdl_push(&drop,SDL_PushEvent)&&twx_sdl_events(&h,&app,NULL)&&!h.guest_cc&&!h.refused,"same-board borrowed drop fresh boot");
    REQUIRE(SDL_GetAudioStreamQueued(app.audio)==0,"accepted drop clears device PCM");
    REQUIRE(h.presentation.frames==before.frames&&!memcmp(before.pixels,h.presentation.pixels,sizeof before.pixels),"accepted drop retains completed image");
    REQUIRE(SDL_PutAudioStreamData(app.audio,pcm,sizeof pcm),"F5 queue setup");
    REQUIRE(twx_host_advance(&h,4096)&&push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F5,false)&&twx_sdl_events(&h,&app,NULL)&&!h.guest_cc&&!h.native_boundaries&&!h.presentation.boundaries&&SDL_GetAudioStreamQueued(app.audio)==0,"real F5 resets matching boundary epochs and PCM");
    uint8_t saved_for_resume[TWX_HOST_STATE_SIZE_CURRENT];
    {
        uint8_t expected[TWX_HOST_STATE_SIZE_CURRENT],actual[TWX_HOST_STATE_SIZE_CURRENT+1];
        size_t extent=0,written=0,actual_size=0;
        REQUIRE(twx_machine_snapshot_size(h.machine,&extent)==TWX_OK&&extent==sizeof expected,"native snapshot extent");
        h.input.joystick_fire=true; /* This edge has not reached the native machine yet. */
        REQUIRE(twx_machine_save_snapshot(h.machine,expected,sizeof expected,&written)==TWX_OK&&written==extent,"independent native capture");
        uint64_t saved_clock=h.guest_cc; twx_presentation saved_picture=h.presentation;
        REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F6,true)&&twx_sdl_events(&h,&app,NULL)&&access(save_path,F_OK)!=0,"repeat F6 does not create a save");
        REQUIRE(push(SDL_EVENT_KEY_UP,SDL_SCANCODE_F6,false)&&twx_sdl_events(&h,&app,NULL)&&access(save_path,F_OK)!=0,"F6 keyup does not create a save");
        REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_W,false)&&twx_sdl_events(&h,&app,NULL)&&access(save_path,F_OK)!=0,"unrelated key does not create a save");
        REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F6,false)&&twx_sdl_events(&h,&app,NULL),"real F6 save event");
        REQUIRE(!strcmp(SDL_GetWindowTitle(app.video.window),"twentysixhundo — State saved"),"exact successful save title");
        REQUIRE(h.guest_cc==saved_clock&&h.input.joystick_fire&&
            !memcmp(&h.presentation,&saved_picture,sizeof saved_picture),"save preserves guest time, pending input and presentation");
        REQUIRE(read_saved_state(actual,sizeof actual,&actual_size)&&actual_size==extent&&!memcmp(actual,expected,extent),"saved bytes equal direct native capture");
        REQUIRE(push(SDL_EVENT_USER,0,false)&&twx_sdl_events(&h,&app,NULL)&&
            !strcmp(SDL_GetWindowTitle(app.video.window),"twentysixhundo — State saved"),"save title persists through unrelated event");
        REQUIRE(twx_host_advance(&h,4096),"advance before replacement save");
        h.input=(twx_input){true,false,true,false,true,true,false};
        REQUIRE(twx_host_advance(&h,4096),"advance distinct saved logical inputs into guest");
        REQUIRE(twx_machine_save_snapshot(h.machine,expected,sizeof expected,&written)==TWX_OK&&written==extent,"second native capture");
        REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_F6,false)&&twx_sdl_events(&h,&app,NULL)&&
            read_saved_state(actual,sizeof actual,&actual_size)&&actual_size==extent&&!memcmp(actual,expected,extent),"later save replaces same slot");
        memcpy(saved_for_resume,actual,sizeof saved_for_resume);
        REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_P,false)&&twx_sdl_events(&h,&app,NULL)&&h.paused&&
            !strcmp(SDL_GetWindowTitle(app.video.window),"twentysixhundo — Paused — press P to resume"),"pause lifecycle clears state action title");
        REQUIRE(push(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_P,false)&&twx_sdl_events(&h,&app,NULL)&&!h.paused,"resume after save title check");
    }
    REQUIRE(resume_route(&h,&app,argv[1],argv[2],saved_for_resume),"production F7 route and output recovery");
    REQUIRE(legacy_snapshot_resume_route(&h,&app,saved_for_resume),
        "bounded F7 import of legacy format-1 and format-2 saves");
    for(unsigned i=0;i<65;++i) REQUIRE(push(SDL_EVENT_USER,0,false),"queue flood push");
    unsigned count=0;
    REQUIRE(twx_sdl_events(&h,&app,&count)&&count==64,"event turn bounded at 64");
    REQUIRE(twx_sdl_events(&h,&app,&count)&&count==1,"next event turn retains remainder");
    SDL_Event e={0};
    REQUIRE(!twx_sdl_push(&e,push_failure),"failed push is harness failure");
    const Uint32 exits[]={SDL_EVENT_QUIT,SDL_EVENT_WINDOW_CLOSE_REQUESTED,SDL_EVENT_KEY_DOWN};
    for(unsigned i=0;i<3;++i) {
        h.quit=false; cc=h.guest_cc;
        REQUIRE(twx_sdl_events(&h,&app,NULL),"drain prior quit turn sentinel");
        REQUIRE(push(exits[i],SDL_SCANCODE_ESCAPE,false),"exit push");
        REQUIRE(twx_sdl_events(&h,&app,&count),"exit drain");
        REQUIRE(h.quit&&twx_host_advance(&h,4096)&&h.guest_cc==cc,"quit close escape stop before next chunk");
    }
    FILE *diagnostic=tmpfile(); REQUIRE(diagnostic,"diagnostic capture");
    char long_error[6000]; memset(long_error,'x',sizeof long_error-1); long_error[400]='\n'; long_error[sizeof long_error-1]=0;
    twx_sdl_error(diagnostic,"renderer",long_error); rewind(diagnostic);
    char text[7000]={0}; size_t length=fread(text,1,sizeof text-1,diagnostic); fclose(diagnostic);
    REQUIRE(length<4300&&!strncmp(text,"SDL renderer operation failed: ",31)&&strstr(text,"Check the local SDL3 device/setup and restart the host."),"long terminal diagnostic bounded with recovery");
    unsigned lines=0; for(size_t i=0;i<length;++i) if(text[i]=='\n') ++lines;
    REQUIRE(lines==1,"terminal wraps a single normalized diagnostic");
    twx_host_close(&h); twx_app_close(&app); twx_app_close(&app);
    REQUIRE(!SDL_WasInit(0)&&windows==window_frees&&renderers==renderer_frees&&audios==audio_frees&&quits==initializations,"success and all failures freed exactly once");
    cleanup_save_dir();
    REQUIRE(access(save_dir,F_OK)!=0,"named save directory removed on success");
    save_dir[0]=save_path[0]=0;
    puts("SDL3_SAVE_ROUTE_PASS: F6 exact snapshot, replacement, status and lifecycle");
    puts("SDL3_RESUME_ROUTE_PASS: F7 refusal, restore, input and output recovery");
    puts("SDL3_LEGACY_SNAPSHOT_RESUME_PASS: format 1 and 2 imports");
    puts("SDL3_EVENTS_PASS: dummy hidden software real events fixed copy bounded drain partial cleanup");
    return 0;
}
