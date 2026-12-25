#include "video.h"
#include <string.h>
#ifdef TWX_HOST_TEST
unsigned twx_test_window_attempts;
static SDL_Window *observed_window(const char *title,int width,int height,SDL_WindowFlags flags)
{ ++twx_test_window_attempts; return SDL_CreateWindow(title,width,height,flags); }
#else
#define observed_window SDL_CreateWindow
#endif

twx_video_ops twx_video_defaults(void)
{
    twx_video_ops ops={SDL_CreateTexture,SDL_UpdateTexture,SDL_RenderTexture,
        SDL_RenderPresent,SDL_DestroyTexture,SDL_DestroyRenderer,SDL_DestroyWindow,
        SDL_GetRenderOutputSize,observed_window,SDL_CreateRenderer};
    return ops;
}
void twx_video_close(twx_video *v)
{
    if(v->texture) { v->ops.destroy_texture(v->texture); v->texture=NULL; }
    if(v->renderer) { v->ops.destroy_renderer(v->renderer); v->renderer=NULL; }
    if(v->window) { v->ops.destroy_window(v->window); v->window=NULL; }
    v->drawable=false;
}
static bool failed(twx_video *v) { twx_video_close(v); return false; }
bool twx_video_open(twx_video *v,bool hidden,const twx_video_ops *ops)
{
    return twx_video_open_geometry(v,hidden,ops,TWX_HOST_WIDTH,TWX_HOST_HEIGHT);
}
bool twx_video_open_geometry(twx_video *v,bool hidden,const twx_video_ops *ops,
                             unsigned width,unsigned height)
{
    memset(v,0,sizeof *v);
    v->failure="window";
    v->ops=ops?*ops:twx_video_defaults();
    /* Refuse a zero or oversized crop before creating any surface. NTSC uses
     * 160x192 and PAL uses 160x228; the plane is sized for the largest row
     * (TWX_PRESENTATION_MAX_HEIGHT), so a taller
     * texture would let a later update read past it. */
    if(!width || !height || width>TWX_HOST_WIDTH || height>TWX_PRESENTATION_MAX_HEIGHT) return false;
    if(!v->ops.create || !v->ops.update || !v->ops.render || !v->ops.present ||
        !v->ops.destroy_texture || !v->ops.destroy_renderer || !v->ops.destroy_window || !v->ops.output_size ||
        !v->ops.create_window || !v->ops.create_renderer) return false;
    /* Automated callers must already have forced dummy before SDL_Init.
     * Refuse before creating any surface if the actual backend differs. */
    if(hidden && (!SDL_GetCurrentVideoDriver() || !SDL_GetCurrentAudioDriver() ||
        strcmp(SDL_GetCurrentVideoDriver(),"dummy") || strcmp(SDL_GetCurrentAudioDriver(),"dummy"))) return false;
    v->window=v->ops.create_window("twentysixhundo — Running",640,480,SDL_WINDOW_RESIZABLE|(hidden?SDL_WINDOW_HIDDEN:0));
    if(v->window) { v->failure="renderer"; v->renderer=v->ops.create_renderer(v->window,hidden?"software":NULL); }
    if(!v->renderer) return failed(v);
    if(!SDL_SetRenderVSync(v->renderer,0))return failed(v);
    v->texture=v->ops.create(v->renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,
        (int)width,(int)height);
    if(!v->texture || !SDL_SetTextureScaleMode(v->texture,SDL_SCALEMODE_NEAREST) ||
        !SDL_SetRenderLogicalPresentation(v->renderer,640,480,SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)) return failed(v);
    v->texture_width=width; v->texture_height=height;
    return true;
}
bool twx_video_drawable(int width,int height,bool minimized)
{ return width>0 && height>0 && !minimized; }
bool twx_video_draw(twx_video *v,const twx_presentation *p)
{
    int w,h;
    v->drawable=false;
    if(!v->renderer || !v->texture || !p || !v->ops.output_size(v->renderer,&w,&h)) return failed(v);
    /* The presentation row and the created texture must agree. A region whose
     * crop height differs from the texture would let the update read past the
     * plane, so fail closed instead of updating. */
    {
        const twx_presentation_row *row =
            twx_presentation_row_for_region((twx_presentation_region)p->region);
        if(!row || row->crop_width!=v->texture_width || row->crop_height!=v->texture_height)
            return failed(v);
    }
    if(!twx_video_drawable(w,h,(SDL_GetWindowFlags(v->window)&SDL_WINDOW_MINIMIZED)!=0)) return true;
    /* Integer scaling keeps the 1-pixel guest strokes crisp at any window size
     * that can hold the 640x480 logical area. A smaller window falls back to
     * letterbox so the content still fits instead of overflowing the target. */
    if(!SDL_SetRenderLogicalPresentation(v->renderer,640,480,
        (w>=640 && h>=480)?SDL_LOGICAL_PRESENTATION_INTEGER_SCALE:SDL_LOGICAL_PRESENTATION_LETTERBOX)) return failed(v);
    /* Clear the physical target as well as logical content, including bars.
     * SDL's letterbox transform owns coordinates; source pitch is fixed640. */
    if(!SDL_SetRenderDrawColor(v->renderer,0,0,0,255) || !SDL_RenderClear(v->renderer)) return failed(v);
    if(p->frames) {
        const SDL_FRect destination={0,0,640,480};
        if(!v->ops.update(v->texture,NULL,p->pixels,(int)(TWX_HOST_WIDTH*sizeof(uint32_t))) ||
            !v->ops.render(v->renderer,v->texture,NULL,&destination)) return failed(v);
    }
    v->drawable=true;
    return true;
}
bool twx_video_present(twx_video *v)
{
    if(!v->renderer) return false;
    if(!v->drawable) return true;
    return v->ops.present(v->renderer) || failed(v);
}
