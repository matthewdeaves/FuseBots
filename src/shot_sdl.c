/*
 * shot_sdl.c -- Headless screenshots of the SDL build.
 *
 *   SDL_VIDEODRIVER=dummy BT_SCREENSHOT=out.bmp ./BomberTalk
 *
 *   BT_SCREEN       menu (default), loading, lobby: the real screens;
 *                   game, score, match: an unattended match against three
 *                   bots (score and match end the round at once);
 *                   stage: a set gameplay frame using every sprite and the
 *                   panel; ui: text, icons and pictures
 *   BT_THEME        0..2, for stage
 *   BT_SHOT_FRAMES  frames to run before the capture (default 10)
 *
 * Inactive unless BT_SCREENSHOT is set.
 */
#include "screens.h"
#include "renderer.h"
#include "tilemap.h"
#include "artdefs.h"
#include "core.h"
#include "sdl_backend.h"
#include <stdlib.h>
#include <string.h>

static void StageHud(void)
{
    static const char *const kName[MAX_PLAYERS] = {
        "Player", "Guest", "Bot 1", "Bot 2"
    };
    HudState h;
    short i;

    SDL_zero(h);
    h.round = 2;
    h.bestOf = 3;
    h.secondsLeft = 83;
    for (i = 0; i < MAX_PLAYERS; i++) {
        h.slot[i].active = TRUE;
        h.slot[i].alive = i != 3;
        h.slot[i].colour = i;
        h.slot[i].isBot = i >= 2;
        h.slot[i].score = (short)(i == 1);
        h.slot[i].bombs = (short)(1 + i);
        h.slot[i].range = (short)(2 + i);
        h.slot[i].speed = (short)(i & 3);
        SDL_strlcpy(h.slot[i].name, kName[i], sizeof(h.slot[i].name));
    }
    Renderer_DrawHud(&h);
}

/* One frame with every kind of sprite, on the loaded map. */
static void DrawStage(void)
{
    const char *theme = getenv("BT_THEME");
    short ts = gGame.tileSize;
    short i;

    Renderer_SetTheme((short)(theme != NULL ? atoi(theme) : 0));
    Renderer_BeginFrame();
    Renderer_BeginSpriteDraw();

    for (i = 0; i < ART_POWER_TYPES; i++) {
        Renderer_DrawPowerup((short)(5 + 2 * i), 7, i, 0);
    }
    for (i = 0; i < ART_BOMB_FRAMES; i++) {
        Renderer_DrawBombFrame((short)(1 + i), 3, i);
    }
    Renderer_DrawCrumble(10, 3, 1);
    Renderer_DrawCrumble(12, 3, 4);

    /* a blast of range 2 */
    Renderer_DrawFlame(7, 5, ART_FLAME_CENTRE, 1);
    Renderer_DrawFlame(6, 5, ART_FLAME_H, 1);
    Renderer_DrawFlame(5, 5, ART_FLAME_END_L, 1);
    Renderer_DrawFlame(8, 5, ART_FLAME_H, 1);
    Renderer_DrawFlame(9, 5, ART_FLAME_END_R, 1);
    Renderer_DrawFlame(7, 4, ART_FLAME_V, 1);
    Renderer_DrawFlame(7, 3, ART_FLAME_END_U, 1);
    Renderer_DrawFlame(7, 6, ART_FLAME_V, 1);
    Renderer_DrawFlame(7, 7, ART_FLAME_END_D, 1);

    Renderer_DrawActor(0, ts, ts, ART_POSE_WALK(DIR_DOWN, 0));
    Renderer_DrawActor(1, (short)(13 * ts), ts, ART_POSE_WALK(DIR_LEFT, 2));
    Renderer_DrawActor(2, (short)(3 * ts + ts / 2), (short)(9 * ts),
                       ART_POSE_WALK(DIR_RIGHT, 4));
    Renderer_DrawActor(3, (short)(11 * ts), (short)(11 * ts),
                       ART_POSE_DEATH + 3);
    Renderer_DrawActor(0, (short)(9 * ts), (short)(9 * ts), ART_POSE_WIN + 2);
    Renderer_DrawActor(1, (short)(5 * ts), ts, ART_POSE_WALK(DIR_UP, 1));
    Renderer_DrawActor(2, (short)(7 * ts), ts, ART_POSE_IDLE + 2);
    Renderer_DrawActor(3, (short)(9 * ts), ts, ART_POSE_SPAWN + 1);

    /* every effect, early and late */
    for (i = 0; i < ART_FX_KINDS; i++) {
        Renderer_DrawEffect((short)((2 + 2 * i) * ts), (short)(11 * ts), i, 1);
        Renderer_DrawEffect((short)((2 + 2 * i) * ts + ts), (short)(11 * ts),
                            i, 4);
    }

    Renderer_EndSpriteDraw();
    StageHud();
    Renderer_EndFrame();
}

static void DrawUi(void)
{
    short mid = (short)(gGame.winWidth / 2);
    short i;

    Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_TITLE);
    Renderer_DrawPanelBox((short)(mid - 400), 200, 800, 520);
    Renderer_DrawText(mid, 230, "BomberTalk 0123", UI_BIG, UI_CENTRE,
                      UI_ACCENT);
    Renderer_DrawText(mid, 330, "The quick brown fox jumps over the lazy dog",
                      UI_NORMAL, UI_CENTRE, UI_WHITE);
    Renderer_DrawText(mid, 390, "Arrows move, Space drops a bomb (50%) {|}~",
                      UI_SMALL, UI_CENTRE, UI_DIM);
    Renderer_DrawText(mid, 440, "Warning text", UI_NORMAL, UI_CENTRE, UI_WARN);
    for (i = 0; i < MAX_PLAYERS; i++) {
        short x = (short)(mid - 360 + i * 200);
        Renderer_DrawIcon((short)(x + 28), 500, i);
        Renderer_DrawText((short)(x + 60), 570, "Player", UI_NORMAL,
                          UI_CENTRE, (short)(UI_P0 + i));
    }
    for (i = ART_ICON_TROPHY; i < ART_ICONS; i++) {
        Renderer_DrawIcon((short)(mid - 200 + (i - ART_ICON_TROPHY) * 110),
                          630, i);
    }
    Renderer_EndScreenDraw();
}

int Shot_Frame(int *done)
{
    static int frame = 0;
    static int entered = 0;
    const char *path = getenv("BT_SCREENSHOT");
    const char *screen = getenv("BT_SCREEN");
    const char *count = getenv("BT_SHOT_FRAMES");
    int frames = count != NULL ? atoi(count) : 10;
    int last;

    if (path == NULL) return FALSE;
    if (screen == NULL) screen = "menu";

    if (strcmp(screen, "stage") == 0 || strcmp(screen, "ui") == 0) {
        last = ++frame >= frames;
        if (last) Renderer_SaveScreenshot(path);
        if (screen[0] == 's') DrawStage();
        else DrawUi();
        *done = last;
        return TRUE;
    }

    if (strcmp(screen, "loading") == 0) {
        Renderer_SaveScreenshot(path);
        Screens_Draw();
        *done = TRUE;
        return TRUE;
    }

    Screens_Update();
    if (!entered && gGame.currentScreen == SCREEN_MENU) {
        entered = 1;
        if (strcmp(screen, "menu") != 0) {
            Session_EnterLobby();
            Screens_TransitionTo(SCREEN_LOBBY);
        }
        if (strcmp(screen, "game") == 0 || strcmp(screen, "score") == 0 ||
            strcmp(screen, "match") == 0) {
            gC->bots = 3;
            gC->bestOf = (unsigned char)(screen[0] == 'm' ? 1 : 3);
            gC->ready = 1;
            gC->autopilot = 1;
            Session_Changed();
        }
    }
    /* wait for the round to start before counting frames */
    if (gC->ready && gC->phase < PHASE_PLAY) {
        Screens_Draw();
        return TRUE;
    }
    if (gC->phase == PHASE_PLAY && strcmp(screen, "game") != 0) {
        Session_EndRound(0);
        gC->phaseStart = gC->now - ROUND_SETTLE_TICKS;
    }
    last = entered && ++frame >= frames;
    if (last) {
        /* screens redraw only on change, so ask for a fresh one */
        Screens_TransitionTo(gGame.currentScreen);
        Renderer_SaveScreenshot(path);
    }
    Screens_Draw();
    *done = last;
    return TRUE;
}
