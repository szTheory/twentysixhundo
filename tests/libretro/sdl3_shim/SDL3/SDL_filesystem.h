/* Minimal SDL3 filesystem declarations for the Linux libretro parity lane.
 *
 * The lane compiles the real SDL3 host sources (host.c, rom.c, state_file.c,
 * presentation.c) so the parity proof drives the actual host adapter rather
 * than a reimplementation. The Linux libretro build image intentionally has no
 * SDL3 development package, and the audio path never calls these functions;
 * only the file-lifecycle seams do. This shim supplies the three declarations
 * the host sources reference, and sdl3_shim.c supplies bounded definitions.
 * It is never installed and never linked into the SDL3 application. */
#ifndef TWX_TEST_SDL3_FILESYSTEM_H
#define TWX_TEST_SDL3_FILESYSTEM_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

char *SDL_GetPrefPath(const char *org, const char *app);
void SDL_free(void *mem);
bool SDL_RenamePath(const char *oldpath, const char *newpath);

#ifdef __cplusplus
}
#endif

#endif
