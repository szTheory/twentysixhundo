#include "host.h"
#include "app.h"
#include "../../fixtures/f8game_oracle.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

/* Host lane for the admitted F8 game under the SDL dummy drivers. Expectations
 * come from the frozen contract header and the reference model only: RAM cells
 * from the model, picture pixels as literal ARGB values mapped from the
 * model's expected color codes, PCM as silent before the first score and
 * nonzero after it. No host output is used to derive an expectation. */

typedef enum control { C_NONE, C_POS, C_SCORE, C_SHIFT, C_COLOR, C_BAND } control;
typedef struct stats {
    unsigned frames, pcm_advances, silent_advances, sound_advances;
    uint64_t pixels;
} stats;
static const char *const cell_names[TWX_F8GAME_CELL_COUNT] = {
    "MODE","POS","TARGET","SCORE","RNG","FRAME","DELAY","SOUND","LASTB","SPEED","LOGICBANK","PICKBANK","DRAWBANK"};
static twx_f8game_state states[TWX_F8GAME_SCRIPT_CALLS];

static uint32_t literal(uint8_t code,bool wrong)
{
    switch(code) {
    case TWX_F8GAME_CODE_TITLE_BG: return TWX_F8GAME_ARGB_TITLE_BG;
    case TWX_F8GAME_CODE_SCORE: return TWX_F8GAME_ARGB_SCORE;
    case TWX_F8GAME_CODE_PLAYER: return wrong?TWX_F8GAME_ARGB_TARGET:TWX_F8GAME_ARGB_PLAYER;
    case TWX_F8GAME_CODE_TARGET: return TWX_F8GAME_ARGB_TARGET;
    default: return TWX_F8GAME_ARGB_BLACK;
    }
}
/* 0 equal, 1 mismatch, 2 missing output. */
static int image(const twx_presentation *p,const twx_f8game_state *model,control c,bool report,uint64_t *counted)
{
    if(!p->frames) { if(report) fputs("MISSING_OUTPUT: complete front required\n",stderr); return 2; }
    twx_f8game_state s=*model;
    if(c==C_POS) s.pos=(uint8_t)((s.pos+1)&15);
    if(c==C_SCORE) s.score^=1;
    for(unsigned y=0;y<192;++y) for(unsigned x=0;x<160;++x) {
        unsigned line=y+1+(c==C_SHIFT?1:0);
        if(c==C_BAND) { if(line>=48 && line<96) line+=64; else if(line>=112 && line<160) line-=64; }
        /* Kernel line 192 is overscan: the host paints it black. */
        const uint32_t want=line>=192?TWX_F8GAME_ARGB_BLACK:
            literal(twx_f8game_expected_color(&s,line,x),c==C_COLOR);
        const uint32_t got=p->pixels[y*160+x];
        if(got!=want) {
            if(report) fprintf(stderr,"SEMANTIC_MISMATCH: pixel x%u y%u actual=%08x expected=%08x\n",x,y,got,want);
            return 1;
        }
        if(counted) ++*counted;
    }
    return 0;
}
static int cells(const uint8_t *ram,const twx_f8game_state *model,const char *what,unsigned call,bool report)
{
    uint8_t want[TWX_F8GAME_CELL_COUNT];
    twx_f8game_cell_image(model,want);
    for(unsigned i=0;i<TWX_F8GAME_CELL_COUNT;++i) if(ram[i]!=want[i]) {
        if(report) fprintf(stderr,"SEMANTIC_MISMATCH: RAM cell %s %s %u actual=0x%02x expected=0x%02x\n",cell_names[i],what,call,ram[i],want[i]);
        return 1;
    }
    return 0;
}
/* A synthetic key event pushed into SDL's queue under the dummy drivers and
 * handled by the production event handler. */
static bool send_key(twx_host *h,int scancode,bool down)
{
    SDL_Event event={0}, got={0};
    event.type=down?SDL_EVENT_KEY_DOWN:SDL_EVENT_KEY_UP;
    event.key.scancode=(SDL_Scancode)scancode; event.key.down=down;
    if(!twx_sdl_push(&event,SDL_PushEvent)) return false;
    /* SDL may deliver a just-pushed event on the next millisecond tick. */
    for(unsigned tries=0;tries<200;++tries) {
        if(SDL_PollEvent(&got)) {
            if(got.type==event.type && got.key.scancode==(SDL_Scancode)scancode) return twx_sdl_handle(h,&got,0);
            continue;
        }
        SDL_Delay(1);
    }
    fputs("HARNESS_FAILURE: pushed key event not delivered\n",stderr);
    return false;
}
static bool apply_input(twx_host *h,uint8_t *held,uint8_t next)
{
    static const struct { uint8_t bit; int key; } keys[]={
        {TWX_F8GAME_IN_RIGHT,SDL_SCANCODE_RIGHT},{TWX_F8GAME_IN_LEFT,SDL_SCANCODE_LEFT},
        {TWX_F8GAME_IN_FIRE,SDL_SCANCODE_SPACE},{TWX_F8GAME_IN_SELECT,SDL_SCANCODE_S},
        {TWX_F8GAME_IN_RESET,SDL_SCANCODE_R}};
    for(unsigned i=0;i<5;++i) if((*held&keys[i].bit)!=(next&keys[i].bit))
        if(!send_key(h,keys[i].key,(next&keys[i].bit)!=0)) return false;
    *held=next;
    twx_f8game_input want; twx_f8game_script_input(0,&want);
    want.right=(next&TWX_F8GAME_IN_RIGHT)!=0; want.left=(next&TWX_F8GAME_IN_LEFT)!=0;
    want.fire=(next&TWX_F8GAME_IN_FIRE)!=0; want.select=(next&TWX_F8GAME_IN_SELECT)!=0;
    want.reset=(next&TWX_F8GAME_IN_RESET)!=0;
    if(h->input.joystick_right!=want.right || h->input.joystick_left!=want.left || h->input.joystick_fire!=want.fire ||
        h->input.console_select!=want.select || h->input.console_reset!=want.reset || h->input.joystick_up || h->input.joystick_down) {
        fputs("SEMANTIC_MISMATCH: key mapping does not equal the scripted logical input\n",stderr);
        return false;
    }
    return true;
}
static bool pcm_of(const twx_host *h,float *peak)
{
    *peak=0;
    for(size_t i=0;i<h->presentation.pcm_count;++i) {
        const float v=h->presentation.pcm[i];
        if(!isfinite(v) || v<-0.5f || v>0.5f) return false;
        if(fabsf(v)>*peak) *peak=fabsf(v);
    }
    return true;
}
/* Play calls 0..calls-1 from a host whose guest clock is zero. */
static bool play(twx_host *h,unsigned calls,bool controls,stats *st)
{
    uint8_t held=0;
    unsigned nonzero_window=0;
    if(h->guest_cc) { fputs("HARNESS_FAILURE: play must start at guest time zero\n",stderr); return false; }
    if(!apply_input(h,&held,twx_f8game_script[0])) return false;
    for(unsigned k=0;k<calls;++k) {
        const uint64_t target=TWX_F8GAME_T_CC(k);
        while(h->guest_cc<target) {
            uint64_t step=target-h->guest_cc;
            float peak;
            if(step>4096) step=4096;
            if(!twx_host_advance(h,step)) { fputs("GUEST_STOP: native output/time/presentation contract\n",stderr); return false; }
            if(!pcm_of(h,&peak)) { fputs("SEMANTIC_MISMATCH: PCM sample not finite or outside the host bound\n",stderr); return false; }
            ++st->pcm_advances;
            if(h->guest_cc<=TWX_F8GAME_T_CC(13)) {
                if(peak!=0) { fprintf(stderr,"SEMANTIC_MISMATCH: PCM before the first score is not silent call %u\n",k); return false; }
                ++st->silent_advances;
            } else if(h->guest_cc<=TWX_F8GAME_T_CC(22) && peak>0) {
                nonzero_window=1; ++st->sound_advances;
            }
        }
        uint8_t ram[128];
        if(twx_machine_read_riot_ram(h->machine,0,ram,sizeof ram)!=TWX_OK) { fputs("HARNESS_FAILURE: RAM read\n",stderr); return false; }
        if(cells(ram,&states[k],"call",k,true)) return false;
        for(unsigned a=0;a<TWX_F8GAME_ANCHOR_COUNT;++a) if(twx_f8game_anchors[a].call==k &&
            memcmp(ram,twx_f8game_anchors[a].cells,TWX_F8GAME_CELL_COUNT)) {
            fprintf(stderr,"SEMANTIC_MISMATCH: RAM anchor call %u\n",k); return false;
        }
        if(k>=1) {
            /* At T(k) the falls of frames 0..k have passed: frame k-1 is the
             * published front and shows the state after call k-1. */
            if(image(&h->presentation,&states[k-1],C_NONE,true,&st->pixels)) return false;
            ++st->frames;
            for(unsigned a=0;a<TWX_F8GAME_PIXEL_ANCHOR_COUNT;++a) {
                const twx_f8game_pixel_anchor *p=&twx_f8game_pixels[a];
                if(p->call!=k-1 || !p->line) continue;
                if(h->presentation.pixels[(p->line-1u)*160u+p->x]!=literal(p->code,false)) {
                    fprintf(stderr,"SEMANTIC_MISMATCH: pixel anchor call %u line %u x %u\n",p->call,p->line,p->x); return false;
                }
            }
        }
        if(controls && k==22) {
            /* The same checks must demonstrably fail under perturbation. */
            static const control all[]={C_POS,C_SCORE,C_SHIFT,C_COLOR,C_BAND};
            static const char *const names[]={"cell","score","shift","literal-color","board-band"};
            for(unsigned c=0;c<5;++c)
                if(image(&h->presentation,&states[k-1],all[c],false,NULL)!=1) {
                    fprintf(stderr,"CONTROL_FAILURE: pixel control %s did not fail\n",names[c]); return false;
                }
            twx_presentation absent={0};
            if(image(&absent,&states[k-1],C_NONE,false,NULL)!=2) { fputs("CONTROL_FAILURE: empty presentation not reported missing\n",stderr); return false; }
            twx_f8game_state wrong=states[k]; wrong.score=(uint8_t)(wrong.score+1);
            if(cells(ram,&wrong,"control",k,false)!=1) { fputs("CONTROL_FAILURE: wrong SCORE passed the RAM comparison\n",stderr); return false; }
        }
        if(k+1<calls && !apply_input(h,&held,twx_f8game_script[k+1])) return false;
    }
    if(!apply_input(h,&held,0)) return false;
    if(calls>14 && !nonzero_window) { fputs("SEMANTIC_MISMATCH: PCM stays silent after the first score\n",stderr); return false; }
    return true;
}
int main(int argc,char **argv)
{
    twx_host h; stats st={0}, again={0};
    SDL_setenv_unsafe("SDL_VIDEO_DRIVER","dummy",1);
    SDL_setenv_unsafe("SDL_AUDIO_DRIVER","dummy",1);
    if(argc!=2 || !SDL_Init(SDL_INIT_VIDEO) || !twx_host_open(&h,argv[1],TWX_CART_BANKED_F8_8K)) { fputs("HARNESS_FAILURE: setup\n",stderr); return 1; }
    twx_f8game_state s=twx_f8game_boot();
    for(unsigned k=0;k<TWX_F8GAME_SCRIPT_CALLS;++k) {
        twx_f8game_input in; twx_f8game_script_input(k,&in);
        twx_f8game_step(&s,&in); states[k]=s;
    }
    bool ok=play(&h,TWX_F8GAME_SCRIPT_CALLS,true,&st);
    if(ok && (st.frames!=TWX_F8GAME_FRAMES_CHECKED || st.pixels!=TWX_F8GAME_COVERAGE_VISIBLE_SAMPLES ||
        !st.silent_advances || !st.sound_advances)) {
        fprintf(stderr,"HARNESS_FAILURE: declared coverage incomplete frames=%u pixels=%llu\n",st.frames,(unsigned long long)st.pixels);
        ok=false;
    }
    /* F5 restarts the same cartridge from guest time zero. */
    if(ok) ok=send_key(&h,SDL_SCANCODE_F5,true) && send_key(&h,SDL_SCANCODE_F5,false) && !h.guest_cc && !h.input.joystick_fire;
    if(ok) ok=play(&h,16,false,&again);
    /* Same-board replacement is a fresh boot as well. */
    if(ok) ok=twx_host_replace(&h,argv[1]) && !h.guest_cc;
    if(ok) ok=play(&h,16,false,&again);
    twx_host_close(&h);
    SDL_Quit();
    if(!ok) return 1;
    printf("SDL3_F8GAME_PASS: calls=%u frames=%u pixels=%llu pcm_advances=%u silent=%u sound=%u lifecycle=f5,replace controls=7\n",
        TWX_F8GAME_SCRIPT_CALLS,st.frames,(unsigned long long)st.pixels,st.pcm_advances,st.silent_advances,st.sound_advances);
    return 0;
}
