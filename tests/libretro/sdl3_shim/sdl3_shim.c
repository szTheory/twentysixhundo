/* Test-only SDL3 filesystem seams for the Linux libretro parity lane.
 *
 * See SDL_filesystem.h. SDL_GetPrefPath returns NULL so a state-directory
 * lookup refuses rather than writing anywhere; SDL_RenamePath maps to rename;
 * SDL_free maps to free because SDL_GetPrefPath owns its result. None of these
 * is on the audio path the parity lane compares. */
#include <SDL3/SDL_filesystem.h>

#include <stdio.h>
#include <stdlib.h>

char *SDL_GetPrefPath(const char *org, const char *app)
{
    (void)org;
    (void)app;
    return NULL;
}

void SDL_free(void *mem)
{
    free(mem);
}

bool SDL_RenamePath(const char *oldpath, const char *newpath)
{
    return rename(oldpath, newpath) == 0;
}
