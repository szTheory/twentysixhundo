#include <SDL3/SDL.h>
#include <stdio.h>

/* Report the SDL video and audio drivers actually selected after init.
 * This tooling probe never creates a window or opens an audio stream. */
int main(void)
{
    if(!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fprintf(stderr, "TWX_DRIVER_PROBE_FAILED: %s\n", SDL_GetError());
        return 1;
    }
    const char *video = SDL_GetCurrentVideoDriver();
    const char *audio = SDL_GetCurrentAudioDriver();
    printf("TWX_DRIVER_PROBE: video=%s audio=%s\n",
        video ? video : "-", audio ? audio : "-");
    SDL_Quit();
    return 0;
}
