/*
 * main_posix.c -- BomberTalk entry point for the SDL2 / POSIX build.
 *
 * The classic/Carbon entry point (main.c) drives a WaitNextEvent loop over the
 * Mac Toolbox. This is its SDL2 counterpart (011-macosx-sdl2): SDL owns the
 * window and event queue, the renderer/input/time backends are the SDL ones,
 * and networking is PeerTalk's POSIX/BSD backend (net.c unchanged). The loop
 * keeps the same shape the constitution requires -- poll everything every
 * iteration, gate the simulation on a fixed tick (Principle VII) -- so gameplay
 * timing is identical to the classic builds.
 */
#include "game.h"
#include "screens.h"
#include "renderer.h"
#include "tilemap.h"
#include "input.h"
#include "net.h"
#include "sound.h"
#include "artdefs.h"
#include "sdl_backend.h"
#include <clog.h>
#include <stdlib.h>
#include <SDL2/SDL.h>

/* The single global game state (defined here for the SDL build; main.c defines
 * it for the classic/Carbon builds). */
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
    short i;

    gGame.currentScreen = SCREEN_LOADING;
    gGame.numPlayers = 0;
    gGame.localPlayerID = -1;
    gGame.numActiveBombs = 0;
    gGame.gameRunning = FALSE;
    gGame.roundStartTick = 0;
    gGame.gameStartReceived = FALSE;
    gGame.deltaTicks = FRAME_TICKS;
    gGame.showFPS = FALSE;
    gGame.fpsValue = 0;
    Win_RoundEndClear(&gGame.roundEnd);
    gGame.disconnectGraceStart = 0;
    gGame.heapCheckTimer = 0;
    gGame.window = NULL; /* SDL renderer owns the real window */

    for (i = 0; i < MAX_PLAYERS; i++) {
        gGame.players[i].active = FALSE;
        gGame.players[i].alive = FALSE;
        gGame.players[i].playerID = (unsigned char)i;
        gGame.players[i].bombsAvailable = 1;
        gGame.players[i].stats.bombsMax = 1;
        gGame.players[i].stats.bombRange = 1;
        gGame.players[i].stats.speedTicks = 12;
        gGame.players[i].peer = NULL;
        gGame.players[i].passThroughBombIdx = -1;
    }

    for (i = 0; i < MAX_BOMBS; i++) {
        gGame.bombs[i].active = FALSE;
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
        case SDL_KEYDOWN:
            if (e.key.repeat) break;
            if (e.key.keysym.sym == SDLK_q &&
                (e.key.keysym.mod & (KMOD_GUI | KMOD_CTRL))) {
                gQuitting = TRUE;
            } else if (e.key.keysym.sym == SDLK_f ||
                       (e.key.keysym.sym == SDLK_RETURN &&
                        (e.key.keysym.mod & (KMOD_GUI | KMOD_ALT)))) {
                Renderer_ToggleFullscreen();
            } else if (e.key.keysym.sym == SDLK_F3) {
                gGame.showFPS = !gGame.showFPS;
            }
            break;
        default:
            break;
        }
    }
}

static void MainLoop(void)
{
    long currentTick, elapsed;
    int shotDone = FALSE;

    gLastFrameTick = TickCount();

    while (!gQuitting) {
        PumpEvents();
        Net_Poll();
        Input_Poll();
        Sound_Idle();

        currentTick = TickCount();
        if (currentTick - gLastFrameTick >= FRAME_TICKS) {
            elapsed = currentTick - gLastFrameTick;
            if (elapsed > 10) elapsed = 10;
            gGame.deltaTicks = (short)elapsed;
            gLastFrameTick = currentTick;

            /* BT_SCREENSHOT: headless capture, see shot_sdl.c */
            if (!Shot_Frame(&shotDone)) {
                Screens_Update();
                Screens_Draw(gGame.window);
            }
            if (shotDone) gQuitting = TRUE;

            gFPSFrameCount++;
            if (currentTick - gFPSLastTick >= 60) {
                gGame.fpsValue = gFPSFrameCount;
                gFPSFrameCount = 0;
                gFPSLastTick = currentTick;
            }

            if (Input_WasKeyPressed(KEY_M)) {
                Sound_SetEnabled(!Sound_IsEnabled());
            }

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
    const char *file = "BomberTalk Log";
#ifdef __APPLE__
    /* Started from the Finder the working directory is "/". */
    static char path[1024];
    const char *home = getenv("HOME");
    if (home != NULL) {
        SDL_snprintf(path, sizeof(path), "%s/Library/Logs/%s", home, file);
        file = path;
    }
#endif
    clog_set_file(file);
    clog_set_flush(CLOG_FLUSH_ERRORS);
    clog_init("BomberTalk", CLOG_LVL_DBG);
}
#endif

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

    CLOG_INFO("BomberTalk starting (SDL2)");

    /* SDL is always a colour target using the 64 px art. */
    gGame.isMacSE = FALSE;
    gGame.tileSize = 64;

    TileMap_Init();
    gGame.playWidth = TileMap_GetCols() * gGame.tileSize;
    gGame.playHeight = TileMap_GetRows() * gGame.tileSize;
    gGame.winWidth = gGame.playWidth + ART_PANEL_TILES * gGame.tileSize;
    gGame.winHeight = gGame.playHeight;

    InitGameState();

    Input_Init();
    Renderer_Init(gGame.window);
    Sound_Init();
    Net_Init("BomberTalk");
    Screens_Init();

    CLOG_INFO("Entering main loop");
    MainLoop();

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
