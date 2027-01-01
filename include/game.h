/*
 * game.h -- The Toolbox, for the classic backends and main.c.
 *
 * The SDL build has no Toolbox: its files use app.h.
 */

#ifndef GAME_H
#define GAME_H

/* Apple's Universal Interfaces */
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

/* Portable gameplay constants and the application state (no Toolbox). */
#include "coredefs.h"
#include "app.h"

long Mac_Version(OSType what);      /* asks Gestalt; 0: no answer (main.c) */

/* ---- Low memory (main.c) ---- */
#define LOW_HEAP_WARNING_BYTES   262144L /* 256KB threshold for heap warning */
#define HEAP_CHECK_INTERVAL_TICKS  1800 /* ~30s between periodic heap checks */

/* ---- Resource IDs ---- */
#define rMenuApple      128
#define rMenuFile       129

#endif /* GAME_H */
