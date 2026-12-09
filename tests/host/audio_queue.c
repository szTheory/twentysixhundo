#include "app.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <math.h>
#define CHECK(x,m) do { if(!(x)) { fprintf(stderr,"AUDIO_QUEUE_MISMATCH: %s\n",m); return 1; } } while(0)
static twx_status reset_failure(twx_machine *m) { (void)m;return TWX_INVALID_ARGUMENT; }
static twx_status reset_ok(twx_machine *m) { (void)m;return TWX_OK; }
typedef struct sink {
    int queued;
    unsigned failure,queries,puts,pauses,clears,resumes,destroys;
    bool bad;
} sink;
static int queued(SDL_AudioStream *s) { sink *f=(sink *)s;++f->queries;return f->failure==1?-1:f->queued; }
static bool put(SDL_AudioStream *s,const void *pcm,int bytes)
{
    sink *f=(sink *)s;++f->puts;
    if(!pcm || bytes<=0 || bytes>256 || bytes%4 || f->queued>19200-bytes)f->bad=true;
    if(f->failure==2)return false;
    f->queued+=bytes;return true;
}
static bool pause_audio(SDL_AudioStream *s) { sink *f=(sink *)s;++f->pauses;return f->failure!=4; }
static bool clear(SDL_AudioStream *s) { sink *f=(sink *)s;++f->clears;if(f->failure==3)return false;f->queued=0;return true; }
static bool resume(SDL_AudioStream *s) { sink *f=(sink *)s;++f->resumes;if(!f->puts)f->bad=true;return f->failure!=5; }
static void destroy(SDL_AudioStream *s) { ++((sink *)s)->destroys; }
static void setup(twx_app *a,twx_host *h,sink *s)
{
    *a=(twx_app){0};*h=(twx_host){0};*s=(sink){0};
    a->ops=twx_app_defaults();a->audio=(SDL_AudioStream *)s;
    a->ops.queued_audio=queued;a->ops.put_audio=put;a->ops.pause_audio=pause_audio;
    a->ops.clear_audio=clear;a->ops.resume_audio=resume;a->ops.destroy_audio=destroy;
    h->presentation.pcm_count=1;h->presentation.pcm[0]=0.25f;
    h->presentation.frames=7;h->presentation.pixels[0]=0xff123456;
}
static unsigned real_puts,real_pauses,real_clears,real_resumes,real_destroys;
static uint64_t real_frames;
static bool real_put(SDL_AudioStream *s,const void *p,int n)
{
    if(!SDL_PutAudioStreamData(s,p,n))return false;
    ++real_puts;real_frames+=(unsigned)n/sizeof(float);return true;
}
static bool real_pause(SDL_AudioStream *s) { ++real_pauses;return SDL_PauseAudioStreamDevice(s); }
static bool real_clear(SDL_AudioStream *s) { ++real_clears;return SDL_ClearAudioStream(s); }
static bool real_resume(SDL_AudioStream *s) { ++real_resumes;return SDL_ResumeAudioStreamDevice(s); }
static void real_destroy(SDL_AudioStream *s) { ++real_destroys;SDL_DestroyAudioStream(s); }
static SDL_AudioStream *real_open(SDL_AudioDeviceID id,const SDL_AudioSpec *spec,SDL_AudioStreamCallback callback,void *data)
{
    if(spec->format!=SDL_AUDIO_F32 || spec->freq!=48000 || spec->channels!=1 || callback || data)return NULL;
    return SDL_OpenAudioDeviceStream(id,spec,callback,data);
}
int main(void)
{
    twx_host host;twx_app app;sink f;
    for(unsigned i=0;i<3;++i) {
        setup(&app,&host,&f);f.queued=19195+(int)i;
        CHECK(twx_app_audio(&app,&host,true)&&!f.bad,"cap threshold submit");
        CHECK(f.queued==(i==2?4:19199+(int)i)&&app.queue_overflows==(i==2?1:0),"19200 input byte cap minus/exact/plus one");
        CHECK(app.queue_highwater==(uint64_t)f.queued&&app.submitted==1&&f.puts==1&&f.resumes==1&&!host.presentation.pcm_count,"highwater copied submission prefill resume");
        CHECK(twx_app_close(&app)&&f.destroys==1&&twx_app_close(&app)&&f.destroys==1,"owning stream destroyed exactly once");
    }
    setup(&app,&host,&f);f.queued=INT_MAX;host.presentation.pcm_count=64;
    CHECK(twx_app_audio(&app,&host,true)&&f.queued==256&&app.queue_overflows==1&&!f.bad,"query extreme clears stale before bounded block");
    CHECK(twx_app_close(&app),"extreme cleanup");
    for(unsigned failure=1;failure<=5;++failure) {
        setup(&app,&host,&f);f.failure=failure;
        host.presentation.pcm_phase=1;host.presentation.pcm_area=1;host.presentation.previous_x=host.presentation.previous_z=1;
        if(failure==3)f.queued=19200;
        if(failure==4)++host.audio_epoch;
        CHECK(!twx_app_audio(&app,&host,true)&&!app.audio&&f.destroys==1,"query Put Clear Pause Resume errors stop and destroy");
        CHECK(!host.presentation.pcm_count&&!host.presentation.pcm_phase&&!host.presentation.pcm_area&&!host.presentation.previous_x&&!host.presentation.previous_z,"SDL errors clear pending partial and filter");
        CHECK(host.presentation.frames==7&&host.presentation.pixels[0]==0xff123456&&!f.bad,"SDL failure retains completed front");
        CHECK(twx_app_close(&app)&&f.destroys==1,"failed stream cannot double destroy");
        if(failure==1)CHECK(!f.puts&&!app.submitted,"negative query never submits");
        if(failure==2 || failure==3 || failure==4)CHECK(!app.submitted,"no falsely counted submission");
        if(failure==5)CHECK(app.submitted==1,"copied block counted even when resume fails");
    }
    for(unsigned invalid=0;invalid<5;++invalid) {
        setup(&app,&host,&f);
        if(invalid<2)host.presentation.pcm_count=invalid==0?65:SIZE_MAX;
        if(invalid==2)host.presentation.pcm[0]=NAN;
        if(invalid==3)host.presentation.pcm[0]=0.5001f;
        if(invalid==4)app.submitted=UINT64_MAX;
        CHECK(!twx_app_audio(&app,&host,true)&&!f.queries&&!f.puts&&f.destroys==1,"invalid pending PCM refused before reads or bytes");
    }
    setup(&app,&host,&f);f.queued=19200;app.queue_overflows=UINT64_MAX;
    CHECK(!twx_app_audio(&app,&host,true)&&!f.puts&&f.destroys==1,"queue counter overflow refuses");
    setup(&app,&host,&f);host.presentation.pcm_count=0;
    CHECK(twx_app_audio(&app,&host,true)&&!f.queries&&!f.resumes,"empty PCM never resumes before prefill");
    for(unsigned lifecycle=0;lifecycle<4;++lifecycle) {
        f.queued=128;host.presentation.pcm_phase=10;host.presentation.pcm_area=20;
        host.presentation.previous_x=host.presentation.previous_z=1;host.presentation.pcm_count=1;
        if(lifecycle==0)twx_host_key(&host,SDL_SCANCODE_P,true,false,1);
        if(lifecycle==1)twx_host_focus(&host,false,2);
        if(lifecycle==2) { host.reset=reset_ok;CHECK(twx_host_key(&host,SDL_SCANCODE_F5,true,false,3),"native reset"); }
        if(lifecycle==3)CHECK(twx_app_audio_stop(&app,&host),"fatal common stop");
        CHECK(twx_app_audio(&app,&host,false)&&!f.queued&&!host.presentation.pcm_count&&!host.presentation.pcm_phase&&!host.presentation.previous_z,"lifecycle clears fake input bytes and filter");
        CHECK(host.presentation.frames==7&&host.presentation.pixels[0]==0xff123456,"lifecycle retains front");
    }
    CHECK(twx_app_close(&app)&&f.destroys==1,"lifecycle cleanup");
    twx_app a;
    twx_app_ops ops=twx_app_defaults();ops.open_audio=real_open;ops.put_audio=real_put;ops.pause_audio=real_pause;
    ops.clear_audio=real_clear;ops.resume_audio=real_resume;ops.destroy_audio=real_destroy;
    CHECK(twx_app_open(&a,true,"dummy","dummy",&ops),"forced verified dummy hidden software init and exact F32 spec");
    twx_host h={0};twx_av_sample raw[4096];
    memset(raw,0,sizeof raw);
    for(unsigned i=0;i<4096;++i)raw[i].audio_channel_0=raw[i].audio_channel_1=15;
    CHECK(twx_pcm_convert(&h.presentation,raw,4096,h.presentation.pcm,64,&h.presentation.pcm_count)&&h.presentation.pcm_count==54,"actual pending count");
    CHECK(twx_app_audio(&a,&h,true)&&a.submitted==54&&real_puts==1&&real_frames==54&&real_resumes==1,"actual dummy copied submission independently counted");
    CHECK(twx_app_audio_stop(&a,&h)&&SDL_GetAudioStreamQueued(a.audio)==0&&real_pauses&&real_clears,"actual dummy pause clear without drain-dependent assertion");
    float pcm[32]={0};
    CHECK(SDL_PutAudioStreamData(a.audio,pcm,sizeof pcm)&&SDL_GetAudioStreamQueued(a.audio)==sizeof pcm,"paused dummy queue setup");
    h.reset=reset_failure;
    SDL_Event e={0};e.type=SDL_EVENT_KEY_DOWN;e.key.scancode=SDL_SCANCODE_F5;
    CHECK(twx_sdl_push(&e,SDL_PushEvent),"push F5");
    bool stopped=!twx_sdl_events(&h,&a,NULL)&&h.stopped;
    bool cleared=SDL_GetAudioStreamQueued(a.audio)==0;
    CHECK(twx_app_close(&a)&&real_destroys==1&&twx_app_close(&a)&&real_destroys==1,"real owning teardown exactly once");
    CHECK(stopped&&cleared,"fatal event must clear queued audio before return");
    CHECK(!SDL_WasInit(0),"dummy teardown");
    puts("SDL3_AUDIO_QUEUE_PASS: bounded input bytes cap faults lifecycle real dummy submission clear cleanup");
    return 0;
}
