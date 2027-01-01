/*
 * main_posix.c -- FuseBots entry point for the SDL2 / POSIX build.
 *
 * The classic entry point (main.c) drives a WaitNextEvent loop over the
 * Mac Toolbox. This is its SDL2 counterpart (011-macosx-sdl2): SDL owns the
 * window and event queue, the renderer/input/time backends are the SDL ones,
 * and networking is PeerTalk's POSIX/BSD backend (net.c unchanged). The loop
 * keeps the same shape the constitution requires -- poll everything every
 * iteration, gate the simulation on a fixed tick (Principle VII) -- so gameplay
 * timing is identical to the classic builds.
 */
#ifdef __APPLE__
#include <sys/stat.h>
#endif
#include "app.h"
#include "core.h"
#include "screens.h"
#include "renderer.h"
#include "tilemap.h"
#include "input.h"
#include "net.h"
#include "sound.h"
#include "sdl_backend.h"
#include "shot.h"
#include "bt_profile.h"
#include <gk_time.h>
#include <clog.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL2/SDL.h>

/* The single global game state (defined here for the SDL build; main.c defines
 * it for the classic builds). */
GameState gGame;

static int   gQuitting = FALSE;
static long  gLastFrameTick = 0;
static short gFPSFrameCount = 0;
static long  gFPSLastTick = 0;

void Game_RequestQuit(void)
{
    gQuitting = TRUE;
}

/*
 * InitGameState -- Zero out the global game state (mirrors main.c).
 */
static void InitGameState(void)
{
    gGame.currentScreen = SCREEN_LOADING;
    gGame.deltaTicks = FRAME_TICKS;
    gGame.showFPS = FALSE;
    gGame.fpsValue = 0;
    gGame.heapCheckTimer = 0;
    gGame.window = NULL; /* SDL renderer owns the real window */
}

static void Click(const SDL_MouseButtonEvent *b)
{
    int x = b->x, y = b->y;

    if (b->button != SDL_BUTTON_LEFT) return;
    Renderer_ToGame(&x, &y);
    Screens_Click((short)x, (short)y);
}

static void Key(const SDL_Keysym *k)
{
    if (k->sym == SDLK_q && (k->mod & (KMOD_GUI | KMOD_CTRL))) {
        gQuitting = TRUE;
    } else if (k->sym == SDLK_f ||          /* KEY_F, ownkeys.def */
               (k->sym == SDLK_RETURN && (k->mod & (KMOD_GUI | KMOD_ALT)))) {
        Renderer_ToggleFullscreen();
    } else if (k->sym == SDLK_F3) {
        gGame.showFPS = !gGame.showFPS;
    }
}

/*
 * PumpEvents -- Drain the SDL event queue: quit, the window shortcuts
 * (F or Alt/Cmd-Return fullscreen, F3 frame counter), focus and controllers.
 * Keys for the game are read by input_sdl.c.
 */
static void PumpEvents(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        Input_HandleEvent(&e);
        switch (e.type) {
        case SDL_QUIT:
            gQuitting = TRUE;
            break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) Game_Away();
            /* most screens draw only on change */
            if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                e.window.event == SDL_WINDOWEVENT_EXPOSED ||
                e.window.event == SDL_WINDOWEVENT_RESTORED)
                Screens_Redraw();
            break;
        case SDL_MOUSEBUTTONDOWN:
            Click(&e.button);
            break;
        case SDL_KEYDOWN:
            if (!e.key.repeat) Key(&e.key.keysym);
            break;
        default:
            break;
        }
    }
}

/* The arrow goes where it can click something, full screen too. */
static void UpdatePointer(void)
{
    static int shown = -1;
    static ScreenState where;
    int want = Screens_WantsPointer();

    /* the renderer hides it when it goes full screen: say again then */
    if (want == shown && gGame.currentScreen == where &&
        SDL_ShowCursor(SDL_QUERY) == want)
        return;
    shown = want;
    where = gGame.currentScreen;
    SDL_ShowCursor(want ? SDL_ENABLE : SDL_DISABLE);
}

static void MainLoop(void)
{
    long currentTick, elapsed;
    int shotDone = FALSE;

    gLastFrameTick = TickCount();

    while (!gQuitting) {
        PumpEvents();
        PROF_BEGIN(PROF_NET);
        Net_Poll();
        PROF_END(PROF_NET);
        PROF_BEGIN(PROF_INPUT);
        Input_Poll();
        PROF_END(PROF_INPUT);

        currentTick = TickCount();
        if (currentTick - gLastFrameTick >= FRAME_TICKS) {
            elapsed = currentTick - gLastFrameTick;
            if (elapsed > 30) elapsed = 30;     /* as main.c */
            gGame.deltaTicks = (short)elapsed;
            gLastFrameTick = currentTick;

            /* BT_SCREENSHOT: headless capture, see shot_sdl.c */
            if (!Shot_Frame(&shotDone)) {
                PROF_BEGIN(PROF_UPDATE);
                Screens_Update();
                PROF_END(PROF_UPDATE);
                PROF_BEGIN(PROF_DRAW);
                Screens_Draw();
                PROF_END(PROF_DRAW);
                PROF_FRAME();
            }
            if (shotDone) gQuitting = TRUE;
            UpdatePointer();

            gFPSFrameCount++;
            if (currentTick - gFPSLastTick >= 60) {
                gGame.fpsValue = gFPSFrameCount;
                gFPSFrameCount = 0;
                gFPSLastTick = currentTick;
            }

            Screens_SoundKeys();

            if (gGame.showFPS) {
                Renderer_DrawFPS(gGame.fpsValue);
            }

            Input_ConsumeFrame();
        }

        /* Yield a slice so the loop doesn't pin a core (Principle VII allows
         * yielding here: modern preemptive kernel, not an 8 MHz 68000). */
        SDL_Delay(1);
    }
}

#ifndef CLOG_STRIP
static void OpenLog(void)
{
    const char *file = "FuseBots Log";
    /* BT_LOG=debug for everything (docs/building.md) */
    const char *level = getenv("BT_LOG");
#ifdef __APPLE__
    /* Started from the Finder the working directory is "/". */
    static char path[1024];
    const char *home = getenv("HOME");
    if (home != NULL) {
        /* a new account has no Logs folder until something makes it */
        SDL_snprintf(path, sizeof(path), "%s/Library/Logs", home);
        mkdir(path, 0755);
        SDL_snprintf(path, sizeof(path), "%s/Library/Logs/%s", home, file);
        file = path;
    }
#endif
    clog_set_file(file);
    clog_set_flush(CLOG_FLUSH_ERRORS);
    clog_init("FuseBots", level != NULL && strcmp(level, "debug") == 0
                              ? CLOG_LVL_DBG : CLOG_LVL_INFO);
}
#endif

#ifdef BT_PROFILE
unsigned long Prof_Clock(void) { return GkTime_Micros(); }
#endif

unsigned long App_Hour(void)
{
    const time_t now = time(NULL);
    const unsigned long hours = (unsigned long)now / 3600;
    const struct tm *here = localtime(&now);

    if (here == NULL) return hours;
    return hours + (unsigned long)(here->tm_hour + 24 - (int)(hours % 24)) % 24;
}

long App_Ticks(void)
{
    return TickCount();
}

const char *App_Autoplay(void)
{
    return getenv("BT_AUTOPLAY");
}

void App_LogRoom(const char *after)
{
    (void)after;
}

static int OldChoicesPath(char *path, size_t room)
{
    char *dir = SDL_GetPrefPath("FuseBots", "FuseBots");

    if (dir == NULL) return 0;
    SDL_snprintf(path, room, "%schoices", dir);
    SDL_free(dir);
    return 1;
}

int App_ReadOldChoices(unsigned char *bytes, int len)
{
    char path[1024];
    SDL_RWops *f = NULL;
    int got;

    if (OldChoicesPath(path, sizeof(path))) f = SDL_RWFromFile(path, "rb");
    if (f == NULL) return 0;
    got = (int)SDL_RWread(f, bytes, 1, (size_t)len);
    SDL_RWclose(f);
    return got;
}

void App_DropOldChoices(void)
{
    char path[1024];

    if (OldChoicesPath(path, sizeof(path))) (void)remove(path);
}

int main(int argc, char *argv[])
{
    (void)argc; (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

#ifndef CLOG_STRIP
    OpenLog();
#endif

    CLOG_INFO("FuseBots starting (SDL2)");

    /* SDL is always a colour target using the 64 px art. */
    gGame.isMacSE = FALSE;
    TileMap_Init();
    Shot_Sizes();

    InitGameState();

    Input_Init();
    Renderer_Init(gGame.window);
    if (gQuitting) {            /* no window: it has said so */
        SDL_Quit();
        return 1;
    }
    Sound_Init();
    Net_Init(GAME_NAME);
    Screens_Init();

    CLOG_INFO("Entering main loop");
    MainLoop();

    Screens_KeepChoices();
    CLOG_INFO("Shutting down");
    Net_Shutdown();
    Sound_Shutdown();
    Input_Shutdown();
    Renderer_Shutdown();

#ifndef CLOG_STRIP
    clog_shutdown();
#endif

    SDL_Quit();
    return 0;
}
