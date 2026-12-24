#ifndef TWX_HOST_VIDEO_H
#define TWX_HOST_VIDEO_H
#include <SDL3/SDL.h>
#include "presentation.h"

/* Narrow SDL operation seam: defaults are real SDL functions. Tests can fail
 * one operation while preserving the same adapter and ownership path. */
typedef struct twx_video_ops {
    SDL_Texture *(*create)(SDL_Renderer *,SDL_PixelFormat,SDL_TextureAccess,int,int);
    bool (*update)(SDL_Texture *,const SDL_Rect *,const void *,int);
    bool (*render)(SDL_Renderer *,SDL_Texture *,const SDL_FRect *,const SDL_FRect *);
    bool (*present)(SDL_Renderer *);
    void (*destroy_texture)(SDL_Texture *);
    void (*destroy_renderer)(SDL_Renderer *);
    void (*destroy_window)(SDL_Window *);
    bool (*output_size)(SDL_Renderer *,int *,int *);
    SDL_Window *(*create_window)(const char *,int,int,SDL_WindowFlags);
    SDL_Renderer *(*create_renderer)(SDL_Window *,const char *);
} twx_video_ops;
typedef struct twx_video {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    /* The created texture's dimensions. Draw compares them with the selected
     * presentation row so a mismatched region cannot over-read the plane. */
    unsigned texture_width, texture_height;
    twx_video_ops ops;
    bool drawable;
    const char *failure;
} twx_video;
twx_video_ops twx_video_defaults(void);
bool twx_video_open(twx_video *v,bool hidden,const twx_video_ops *ops);
/* Opens at the selected profile's crop size. twx_video_open stays the 160x192
 * NTSC wrapper so every existing call site is unchanged. */
bool twx_video_open_geometry(twx_video *v,bool hidden,const twx_video_ops *ops,
                             unsigned width,unsigned height);
void twx_video_close(twx_video *v);
/* draw is separated from present so readback observes the actual backbuffer,
 * before SDL_RenderPresent invalidates it. */
bool twx_video_draw(twx_video *v,const twx_presentation *p);
bool twx_video_present(twx_video *v);
bool twx_video_drawable(int width,int height,bool minimized);
#endif
