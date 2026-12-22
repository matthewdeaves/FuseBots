/*
 * game.h -- Master header for BomberTalk
 *
 * Constants, types, resource IDs, timing, key codes.
 * Source: Black Art of Macintosh Game Programming (1996),
 *         BOMBERMAN_CLONE_PLAN.md Phase 1.
 */

#ifndef GAME_H
#define GAME_H

/* Mac Toolbox headers.
 *
 * On the Classic Mac builds (Retro68/RetroPPC) these are the Universal
 * Interfaces, included individually. On the OS X Carbon build (BT_CARBON,
 * see tools/build-macosx.sh) the same managers live under the single
 * <Carbon/Carbon.h> umbrella — the individual headers are not on the
 * include path there. Color QuickDraw, GWorld, Windows, Events, Menus,
 * Resources, etc. are all present via Carbon (011-macosx-sdl2). */
#ifdef BT_CARBON
#include <Carbon/Carbon.h>
#elif defined(BT_POSIX)
/* Modern/POSIX SDL2 build (011-macosx-sdl2). There is no Mac Toolbox here.
 * mac_shim.h supplies the handful of Toolbox value types (Rect/Point/RGBColor/
 * Str255) and the tiny QuickDraw text/rect subset the shared screens still
 * call between Renderer_BeginScreenDraw/EndScreenDraw. The renderer, input,
 * and main loop are provided by the SDL backends (renderer_sdl.c, input_sdl.c,
 * main_posix.c). See notes/deepening-and-testability.md and
 * specs/011-macosx-sdl2/plan.md. */
#include "mac_shim.h"
#else
#include <Quickdraw.h>
#include <Windows.h>
#include <Events.h>
#include <Fonts.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Memory.h>
#include <Resources.h>
#include <ToolUtils.h>
#include <OSUtils.h>
#include <Sound.h>
#endif


/* Carbon compatibility shims (011-macosx-sdl2).
 *
 * On Classic Mac a WindowPtr IS a GrafPtr and a GrafPort's fields are
 * directly accessible. Under Carbon both WindowRef and GrafPort are opaque,
 * so port access must go through accessor functions. These macros keep the
 * shared renderer/main code identical on both — the classic path expands to
 * the old struct punning, the Carbon path to the accessors. */
#ifdef BT_CARBON
#define BT_SetWindowPort(w)       SetPortWindowPort(w)
#define BT_WindowCopyBitsBits(w)  GetPortBitMapForCopyBits(GetWindowPort(w))
#define BT_WindowCGrafPort(w)     GetWindowPort(w)
#elif defined(BT_POSIX)
/* No QuickDraw port on SDL2 — the SDL renderer owns the window/surfaces and
 * ignores the WindowPtr handed through the backend-agnostic renderer.h API. */
#define BT_SetWindowPort(w)       ((void)(w))
#define BT_WindowCopyBitsBits(w)  ((void)(w), (void *)0)
#define BT_WindowCGrafPort(w)     ((void)(w), (void *)0)
#else
#define BT_SetWindowPort(w)       SetPort(w)
#define BT_WindowCopyBitsBits(w)  (&(w)->portBits)
#define BT_WindowCGrafPort(w)     ((CGrafPtr)(w))
#endif

/* Portable gameplay constants and the application state (no Toolbox). */
#include "coredefs.h"
#include "app.h"

/* ---- Low memory (main.c) ---- */
#define LOW_HEAP_WARNING_BYTES   262144L /* 256KB threshold for heap warning */
#define HEAP_CHECK_INTERVAL_TICKS  1800 /* ~30s between periodic heap checks */

/* ---- Resource IDs ---- */
#define rMenuApple      128
#define rMenuFile       129

/* Color Macs (32x32, 8-bit) -- IDs 128-199 */
#define rPictTiles          128
#define rPictPlayerP0       129
#define rPictBomb           130  /* Legacy single-frame; use rPictBombFrame0..2 for animation */
#define rPictExplosion      131
#define rPictTitle          132
#define rPictPlayerP1       133
#define rPictPlayerP2       134
#define rPictPlayerP3       135

/* Bomb fuse animation frames (3 frames, pulse loop 0→1→2→1). */
#define BOMB_ANIM_FRAMES         3
#define BOMB_ANIM_FRAME_TICKS    18  /* ~0.3s per frame at 60 ticks/sec */
#define rPictBombFrame0          140  /* colour Macs, 32x32, indexed */
#define rPictBombFrame1          141
#define rPictBombFrame2          142
#define rPictBombSEFrame0        145  /* Mac SE, 16x16, 1-bit (white = transparent) */
#define rPictBombSEFrame1        146
#define rPictBombSEFrame2        147

/* Splash / loading-screen backgrounds (full-window PICTs). */
#define rPictSplashColor         150  /* 480x416, 256 colours */
#define rPictSplashSE            250  /* 240x208, 1-bit */

/* Mac SE (16x16, 1-bit) -- IDs 200-255 */
#define rPictTilesSE        200
#define rPictPlayerSE       201
#define rPictBombSE         202
#define rPictExplosionSE    203
#define rPictTitleSE        204

#endif /* GAME_H */
