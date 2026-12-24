#include "video.h"
#include "host.h"
#include <stdio.h>
#include <limits.h>
#include <string.h>

#define CHECK(x) do { if(!(x)) { fprintf(stderr,"VIDEO_MISMATCH: %s: %s\n",#x,SDL_GetError()); bad=1; goto done; } } while(0)
static unsigned textures,renderers,windows,updates,renders,presents;
static int last_texture_w,last_texture_h;
static int failure;
static bool output_size(SDL_Renderer *r,int *w,int *h)
{ if(failure==5) { *w=*h=0; return true; } return SDL_GetRenderOutputSize(r,w,h); }
static SDL_Texture *create(SDL_Renderer *r,SDL_PixelFormat f,SDL_TextureAccess a,int w,int h)
{ last_texture_w=w; last_texture_h=h; return failure==1?NULL:SDL_CreateTexture(r,f,a,w,h); }
static bool update(SDL_Texture *t,const SDL_Rect *r,const void *p,int pitch)
{ ++updates; return failure!=2 && SDL_UpdateTexture(t,r,p,pitch); }
static bool render(SDL_Renderer *r,SDL_Texture *t,const SDL_FRect *a,const SDL_FRect *b)
{ ++renders; return failure!=3 && SDL_RenderTexture(r,t,a,b); }
static bool present(SDL_Renderer *r)
{ ++presents; return failure!=4 && SDL_RenderPresent(r); }
static void destroy_texture(SDL_Texture *t) { ++textures; SDL_DestroyTexture(t); }
static void destroy_renderer(SDL_Renderer *r) { ++renderers; SDL_DestroyRenderer(r); }
static void destroy_window(SDL_Window *w) { ++windows; SDL_DestroyWindow(w); }
static bool pixel(SDL_Surface *s,int x,int y,uint32_t want)
{
    Uint8 r,g,b,a;
    if(!SDL_ReadSurfacePixel(s,x,y,&r,&g,&b,&a)) return false;
    uint32_t got=((uint32_t)a<<24)|((uint32_t)r<<16)|((uint32_t)g<<8)|b;
    if(got!=want) fprintf(stderr,"READBACK_PIXEL: %dx%d x%d y%d got%08x want%08x\n",s->w,s->h,x,y,got,want);
    return got==want;
}
static int readback(twx_video *v,unsigned populated)
{
    SDL_FRect area;
    int logical_w=0,logical_h=0;
    SDL_RendererLogicalPresentation logical_mode=SDL_LOGICAL_PRESENTATION_DISABLED;
    if(!SDL_GetRenderLogicalPresentation(v->renderer,&logical_w,&logical_h,&logical_mode) ||
        !SDL_GetRenderLogicalPresentationRect(v->renderer,&area) ||
        !SDL_SetRenderLogicalPresentation(v->renderer,640,480,SDL_LOGICAL_PRESENTATION_DISABLED)) return 1;
    /* SDL readback clips to the current viewport. Temporarily disable the
     * logical transform after drawing to inspect physical bars as well. */
    SDL_Surface *s=SDL_RenderReadPixels(v->renderer,NULL);
    if(!s) { fputs("MISSING_OUTPUT: mandatory SDL readback unavailable\n",stderr); return 1; }
    int bad=!SDL_SetRenderLogicalPresentation(v->renderer,logical_w,logical_h,logical_mode);
    if(!bad) {
        float w=(float)s->w,h=(float)s->h;
        /* Small surfaces may round by one output pixel. */
        bad=area.x<0 || area.y<0 || area.x+area.w>w+1 || area.y+area.h>h+1 ||
            SDL_fabsf(area.w*3-area.h*4)>4;
        for(int y=0;y<s->h&&!bad;++y) for(int x=0;x<s->w;++x) {
            bool outside=x+0.5f<area.x || x+0.5f>=area.x+area.w || y+0.5f<area.y || y+0.5f>=area.y+area.h;
            if(outside && !pixel(s,x,y,0xff000000)) { bad=1; break; }
            if(populated==1 && s->w>=8 && s->h>=8 && x>area.x+1 && x<area.x+area.w-2 && y>area.y+1 && y<area.y+area.h-2) {
                Uint8 r,g,b,a;
                if(!SDL_ReadSurfacePixel(s,x,y,&r,&g,&b,&a) || a!=255 ||
                    !((r==176&&g==144&&b==64)||(r==240&&g==255&&b==160))) { bad=1; break; }
            }
        }
        if(populated==1 && s->w>=8 && s->h>=8) {
            int x=(int)(area.x+area.w*0.25f),y=(int)(area.y+area.h*0.5f);
            bad=bad || !pixel(s,x,y,0xffb09040) || !pixel(s,(int)(area.x+area.w*0.75f),y,0xfff0ffa0);
        }
        if(populated==2) {
            const unsigned points[][2]={{65,62},{44,62},{0,0}};
            const uint32_t values[]={0xffb09040,0xff404040,0xff000000};
            for(unsigned i=0;i<3;++i) {
                int x=(int)(area.x+area.w*(points[i][0]+0.5f)/160);
                int y=(int)(area.y+area.h*(points[i][1]+0.5f)/192);
                if(!pixel(s,x,y,values[i])) bad=1;
            }
        }
        if(!populated) for(int y=0;y<s->h&&!bad;++y) for(int x=0;x<s->w;++x)
            if(!pixel(s,x,y,0xff000000)) { bad=1; break; }
    }
    if(bad) fprintf(stderr,"READBACK_LAYOUT: surface%dx%d area %.2f %.2f %.2f %.2f\n",s->w,s->h,area.x,area.y,area.w,area.h);
    SDL_DestroySurface(s);
    return bad;
}
int main(int argc,char **argv)
{
    int bad=0;
    twx_video v={0};
    twx_presentation p={0};
    twx_host host={0};
    CHECK(SDL_setenv_unsafe("SDL_VIDEO_DRIVER","dummy",1)==0);
    CHECK(SDL_setenv_unsafe("SDL_AUDIO_DRIVER","dummy",1)==0);
    CHECK(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO));
    CHECK(SDL_GetCurrentVideoDriver() && SDL_GetCurrentAudioDriver() &&
        !strcmp(SDL_GetCurrentVideoDriver(),"dummy") && !strcmp(SDL_GetCurrentAudioDriver(),"dummy"));
    twx_video_ops ops={create,update,render,present,destroy_texture,destroy_renderer,destroy_window,output_size,SDL_CreateWindow,SDL_CreateRenderer};
    CHECK(twx_video_open(&v,true,&ops));
    CHECK(!strcmp(SDL_GetRendererName(v.renderer),"software"));
    CHECK((SDL_GetWindowFlags(v.window)&(SDL_WINDOW_HIDDEN|SDL_WINDOW_RESIZABLE))==(SDL_WINDOW_HIDDEN|SDL_WINDOW_RESIZABLE));
    /* Profile-sized texture: a 160x228 PAL crop is created at 228 rows, an NTSC
     * presentation drawn into it fails closed instead of over-reading the
     * plane, and the 160x192 NTSC path still draws. */
    {
        twx_video g={0};
        twx_presentation gp={0};
        gp.region=TWX_PRESENTATION_NTSC;
        gp.frames=1;
        CHECK(twx_video_open_geometry(&g,true,&ops,TWX_HOST_WIDTH,TWX_PAL_CROP_HEIGHT));
        CHECK(g.texture_width==TWX_HOST_WIDTH && g.texture_height==TWX_PAL_CROP_HEIGHT &&
            last_texture_w==(int)TWX_HOST_WIDTH && last_texture_h==(int)TWX_PAL_CROP_HEIGHT);
        CHECK(!twx_video_draw(&g,&gp));
        CHECK(!g.window && !g.renderer && !g.texture);
        CHECK(twx_video_open_geometry(&g,true,&ops,TWX_HOST_WIDTH,TWX_HOST_HEIGHT));
        CHECK(twx_video_draw(&g,&gp));
        twx_video_close(&g);
        textures=renderers=windows=updates=renders=presents=0;
    }
    CHECK(!twx_video_drawable(0,480,false) && !twx_video_drawable(640,0,false) &&
        !twx_video_drawable(640,480,true) && !twx_video_drawable(-1,480,false));
    CHECK(twx_video_drawable(1,1,false) && twx_video_drawable(INT_MAX,INT_MAX,false));
    p.pixels[0]=0xffffffff; /* Incomplete/stale storage must stay invisible. */
    CHECK(twx_video_draw(&v,&p) && !readback(&v,false) && twx_video_present(&v));
    CHECK(argc==2 && twx_host_open(&host,argv[1],TWX_CART_UNBANKED_2K));
    const uint64_t edges[]={6200,6400,76152};
    for(unsigned i=0;i<3;++i) while(host.guest_cc<edges[i]) {
        host.input.joystick_fire=i==1;
        uint64_t n=edges[i]-host.guest_cc;
        CHECK(twx_host_advance(&host,n>4096?4096:n));
    }
    CHECK(host.presentation.frames && twx_video_draw(&v,&host.presentation) && !readback(&v,2) && twx_video_present(&v));
    twx_host_close(&host);
    for(unsigned y=0;y<192;++y) for(unsigned x=0;x<160;++x)
        p.pixels[y*160+x]=x<80?0xffb09040:0xfff0ffa0;
    p.frames=1;
    const int sizes[][2]={{640,480},{960,480},{480,800},{3,2},{1,1}};
    for(unsigned i=0;i<5;++i) {
        CHECK(SDL_SetWindowSize(v.window,sizes[i][0],sizes[i][1]));
        CHECK(twx_video_draw(&v,&p));
        SDL_ScaleMode mode;
        CHECK(SDL_GetTextureScaleMode(v.texture,&mode) && mode==SDL_SCALEMODE_NEAREST);
        int w,h,ow,oh; SDL_RendererLogicalPresentation logical;
        CHECK(SDL_GetRenderLogicalPresentation(v.renderer,&w,&h,&logical) && w==640 && h==480);
        CHECK(SDL_GetRenderOutputSize(v.renderer,&ow,&oh));
        CHECK(logical==((ow>=640 && oh>=480)?SDL_LOGICAL_PRESENTATION_INTEGER_SCALE:SDL_LOGICAL_PRESENTATION_LETTERBOX));
        CHECK(!readback(&v,true) && twx_video_present(&v));
    }
    twx_presentation_reset(&p);
    CHECK(twx_video_draw(&v,&p) && !readback(&v,true));
    twx_video_close(&v); twx_video_close(&v);
    CHECK(textures==1 && renderers==1 && windows==1);
    CHECK(twx_video_open(&v,true,&ops));
    failure=5; updates=renders=presents=0;
    CHECK(twx_video_draw(&v,&p) && twx_video_present(&v) && !updates && !renders && !presents);
    twx_video_close(&v);
    for(failure=1;failure<=4;++failure) {
        textures=renderers=windows=updates=renders=presents=0;
        bool opened=twx_video_open(&v,true,&ops);
        if(failure==1) CHECK(!opened);
        else {
            CHECK(opened);
            bool drawn=twx_video_draw(&v,&p);
            CHECK(failure==4?(drawn && !twx_video_present(&v)):!drawn);
        }
        twx_video_close(&v); twx_video_close(&v);
        CHECK(!v.window && !v.renderer && !v.texture && windows==1 && renderers==1 && textures==(failure==1?0:1));
        CHECK(failure!=2 || (!renders && !presents));
        CHECK(failure!=3 || !presents);
    }
done:
    twx_host_close(&host); twx_video_close(&v); SDL_Quit();
    if(!bad && !SDL_WasInit(0)) puts("SDL3_VIDEO_PASS: real dummy software texture readback nearest aspect black bars resize lifecycle failure cleanup");
    return bad?1:0;
}
