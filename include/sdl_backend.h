/*
 * sdl_backend.h -- SDL-typed glue internal to the POSIX/SDL2 backend.
 *
 * Shared by renderer_sdl.c, mac_shim.c, sound_sdl.c, assets_sdl.c,
 * main_posix.c and shot_sdl.c. Never included by shared-core code.
 */
#ifndef SDL_BACKEND_H
#define SDL_BACKEND_H

#include <SDL2/SDL.h>

/* Point the QuickDraw text/rect shim at the surface subsequent MoveTo/
 * DrawString/PaintRect/... calls should render into. Passing NULL disables
 * drawing (measurement calls like StringWidth still work). */
void MacShim_SetTarget(SDL_Surface *surface);
/* TRUE if the shim has drawn anything since the last call. */
int MacShim_TakeDirty(void);

/* Save the next presented frame to a BMP (headless validation). Returns 0. */
int  Renderer_SaveScreenshot(const char *path);
void Renderer_ToggleFullscreen(void);
/* Resize the window, or go fullscreen for 0x0 (BT_WINDOW captures). */
void Renderer_SetWindowSize(int w, int h);

/* Full path of a resource such as "gfx/sdl/tiles.bmp", looked for in
 * $BT_RESOURCES (only there when set), the app bundle or the directory of the
 * binary, and the source tree. Returns 0 when found. */
int Assets_Find(const char *name, char *out, size_t size);

/* Window focus and game controller events (input_sdl.c). */
void Input_HandleEvent(const SDL_Event *e);
void Input_Shutdown(void);

/* Headless screenshot harness (shot_sdl.c). When BT_SCREENSHOT is set it runs
 * the frame in place of Screens_Update/Draw and returns TRUE; *done is set
 * once the image has been written. */
int Shot_Frame(int *done);
/* The tile size and window the game runs at: 64 px, or for a capture the
 * classic builds' layout (BT_TILE 32 or 24). Sets gGame's sizes. */
void Shot_Sizes(void);

#endif /* SDL_BACKEND_H */
