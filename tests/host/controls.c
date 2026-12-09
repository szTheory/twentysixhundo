#include "host.h"
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_scancode.h>
static twx_host *observed;
static twx_status copied_advance(twx_machine *m,const twx_input *input,uint64_t n,twx_output_buffers *o,twx_advance_result *r)
{
    if(input==&observed->input) return TWX_INVALID_ARGUMENT;
    observed->input.joystick_left=false;
    if(!input->joystick_left) return TWX_INVALID_ARGUMENT;
    return twx_machine_advance(m,input,n,o,r);
}
static twx_status injected(twx_machine *m,const twx_input *i,uint64_t n,twx_output_buffers *o,twx_advance_result *r)
{
    (void)m;(void)i;(void)o;
    r->requested_color_clocks=n;
    r->guest_color_clock_after=observed->guest_cc;
    r->valid_channels=TWX_CAPTURE_VIDEO|TWX_CAPTURE_AUDIO;
    switch(observed->calls) {
    case 0: r->stop_reason=TWX_STOP_UNSUPPORTED_EXECUTION; break;
    case 1: r->stop_reason=TWX_STOP_GUEST_FAULT; break;
    case 2: break; /* deliberate zero progress */
    case 3: return TWX_INVALID_ARGUMENT;
    default: r->consumed_color_clocks=n; r->samples_written=n+1; break;
    }
    return TWX_OK;
}
static bool same_ram(twx_host *a,twx_host *b)
{
    uint8_t x[128],y[128];
    return twx_machine_read_riot_ram(a->machine,0,x,128)==TWX_OK &&
        twx_machine_read_riot_ram(b->machine,0,y,128)==TWX_OK && !memcmp(x,y,128);
}
#define REQUIRE(x,m) do { if(!(x)) { fprintf(stderr,"CONTROL_MISMATCH: %s\n",m); return 1; } } while(0)
int main(int argc,char **argv)
{
    REQUIRE(argc==2,"fixture argument");
    twx_host h;
    REQUIRE(twx_host_open(&h,argv[1],TWX_CART_UNBANKED_2K),"open source");
    h.paused=true;
    REQUIRE(twx_host_advance(&h,4096)&&h.guest_cc==0,"pause must freeze native guest time");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_P,true,false,10)&&!h.paused,"resume");
    const int codes[]={SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_SPACE,SDL_SCANCODE_R,SDL_SCANCODE_S};
    bool *held[]={&h.input.joystick_up,&h.input.joystick_down,&h.input.joystick_left,
        &h.input.joystick_right,&h.input.joystick_fire,&h.input.console_reset,&h.input.console_select};
    twx_input empty={0};
    for(unsigned k=0;k<7;++k) {
        REQUIRE(twx_host_key(&h,codes[k],true,true,11)&&!*held[k],"repeated down ignored for every held mapping");
        REQUIRE(twx_host_key(&h,codes[k],true,false,11)&&*held[k],"fresh held mapping");
        REQUIRE(twx_host_key(&h,codes[k],false,false,11)&&!*held[k],"release mapping");
    }
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_W,true,false,12)&&!memcmp(&h.input,&empty,sizeof empty),"no WASD alias");
    for(unsigned i=0;i<30;++i) REQUIRE(twx_host_advance(&h,4096),"warm source");
    uint64_t cc=h.guest_cc,frames=h.presentation.frames;
    twx_presentation before=h.presentation;
    uint8_t ram[128],paused_ram[128];
    REQUIRE(twx_machine_read_riot_ram(h.machine,0,ram,128)==TWX_OK,"read active RAM");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_R,true,false,15)&&twx_host_key(&h,SDL_SCANCODE_S,true,false,15)&&h.guest_cc==cc,"R/S are levels without native reset");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_P,true,false,20)&&h.paused,"pause edge");
    REQUIRE(!memcmp(&h.input,&empty,sizeof empty)&&!h.presentation.pcm_count&&!h.debt&&!h.remainder,"pause clears held PCM debt");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_P,true,true,20)&&h.paused,"pause repeat ignored");
    for(unsigned k=0;k<7;++k) REQUIRE(twx_host_key(&h,codes[k],true,false,21)&&!*held[k],"paused presses ignored");
    REQUIRE(twx_host_clock(&h,1000000)&&twx_host_advance(&h,4096)&&h.guest_cc==cc,"paused time frozen");
    REQUIRE(twx_machine_read_riot_ram(h.machine,0,paused_ram,128)==TWX_OK&&!memcmp(ram,paused_ram,128),"paused RAM frozen");
    REQUIRE(h.presentation.frames==frames&&!memcmp(before.pixels,h.presentation.pixels,sizeof before.pixels),"pause retains image");
    twx_host_focus(&h,false,1000001); twx_host_focus(&h,true,1000002);
    REQUIRE(h.paused&&h.focus_lost,"focus gain stays paused");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_P,true,false,1000003)&&!h.paused,"explicit focus resume");
    for(unsigned k=0;k<7;++k) REQUIRE(twx_host_key(&h,codes[k],true,true,1000004)&&!*held[k],"repeat cannot reactivate after resume");
    h.input.joystick_fire=true; h.debt=100; h.presentation.written=10;
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_F5,true,true,1000005)&&h.guest_cc==cc,"F5 repeat ignored");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_F5,true,false,1000006)&&!h.guest_cc&&!h.native_boundaries&&
        !h.presentation.boundaries&&!h.presentation.written&&!h.presentation.pcm_count&&!h.debt&&
        h.presentation.frames==frames&&!memcmp(before.pixels,h.presentation.pixels,sizeof before.pixels),"native reboot clears epoch retains front");
    twx_host peer;
    REQUIRE(twx_host_open(&peer,argv[1],TWX_CART_UNBANKED_2K),"independent peer");
    /* Compare production-held replay to direct public snapshots on a second
     * installed machine. Normal boot, Fire, Right, release, Up, Reset, Select. */
    for(unsigned stage=0;stage<7;++stage) {
        h.input=(twx_input){0}; peer.input=(twx_input){0};
        int code=stage==1?SDL_SCANCODE_SPACE:stage==2?SDL_SCANCODE_RIGHT:
            stage==4?SDL_SCANCODE_UP:stage==5?SDL_SCANCODE_R:stage==6?SDL_SCANCODE_S:SDL_SCANCODE_UNKNOWN;
        if(code!=SDL_SCANCODE_UNKNOWN) REQUIRE(twx_host_key(&h,code,true,false,stage),"replay press");
        peer.input=(twx_input){stage==4,false,false,stage==2,stage==1,stage==5,stage==6};
        for(unsigned j=0;j<30;++j) {
            REQUIRE(twx_host_advance(&h,4096)&&twx_host_advance(&peer,4096)&&same_ram(&h,&peer),"held source replay matches independent snapshots");
        }
        REQUIRE(twx_host_key(&h,code,false,false,stage),"replay release");
        REQUIRE(!peer.paused&&!peer.quit&&peer.guest_cc==h.guest_cc,"interleaved host isolation");
    }
    observed=&h; h.advance=copied_advance; h.input.joystick_left=true;
    REQUIRE(twx_host_advance(&h,100)&&!h.input.joystick_left,"advance receives a copied snapshot");
    h.advance=injected;
    const twx_host_error errors[]={TWX_HOST_UNSUPPORTED,TWX_HOST_FAULT,TWX_HOST_NO_PROGRESS,TWX_HOST_HARNESS_FAILURE,TWX_HOST_ORACLE_MISMATCH};
    const char *prefix[]={"GUEST_STOP","GUEST_STOP","NO_PROGRESS","HARNESS_FAILURE","ORACLE_MISMATCH"};
    const char *recovery[]={
        "Guest stopped: unsupported execution. Use a supported ROM for the selected board.",
        "Guest stopped: guest fault. Restart with the admitted NTSC ROM; retain this error if it repeats.",
        "Guest stopped: no progress. Restart the host; retain this error if it repeats."};
    for(unsigned k=0;k<5;++k) {
        h.stopped=false; h.calls=k;
        REQUIRE(!twx_host_advance(&h,100)&&h.stopped&&h.error==errors[k],"native failure category");
        if(k<3) REQUIRE(!strcmp(twx_host_error_message(h.error),recovery[k]),"exact approved guest recovery copy");
        uint64_t stopped=h.guest_cc;
        REQUIRE(!twx_host_advance(&h,100)&&h.guest_cc==stopped,"stopped host never advances");
        printf("%s: injected %s\n",prefix[k],twx_host_error_message(h.error));
    }
    h.stopped=false;
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_ESCAPE,true,true,0)&&!h.quit,"escape repeat ignored");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_ESCAPE,true,false,0)&&h.quit,"escape edge");
    twx_host_close(&peer);
    twx_host_close(&h);
    puts("SDL3_CONTROLS_PASS: held edges pause focus lifecycle isolation");
    return 0;
}
