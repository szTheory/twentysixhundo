/* Minimal SDL3 scancode names for the Linux libretro parity lane.
 *
 * The parity lane never calls twx_host_key, so only the names host.c compiles
 * must exist. The numeric values are arbitrary distinct constants; they are
 * not SDL's published values and are never observed by the lane. */
#ifndef TWX_TEST_SDL3_SCANCODE_H
#define TWX_TEST_SDL3_SCANCODE_H

enum {
    SDL_SCANCODE_UP = 82,
    SDL_SCANCODE_DOWN = 81,
    SDL_SCANCODE_LEFT = 80,
    SDL_SCANCODE_RIGHT = 79,
    SDL_SCANCODE_SPACE = 44,
    SDL_SCANCODE_R = 21,
    SDL_SCANCODE_S = 22,
    SDL_SCANCODE_ESCAPE = 41,
    SDL_SCANCODE_P = 19,
    SDL_SCANCODE_F5 = 62,
    SDL_SCANCODE_F6 = 63,
    SDL_SCANCODE_F7 = 64
};

#endif
