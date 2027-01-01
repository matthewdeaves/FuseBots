/*
 * shot_sdl.c -- Headless screenshots of the SDL build.
 *
 *   SDL_VIDEODRIVER=dummy BT_SCREENSHOT=out.bmp ./FuseBots
 *
 *   BT_SCREEN       menu (default), help, keys, loading, lobby: the real screens
 *                   (lobby alone has three bots);
 *                   starting: the lobby with everyone ready;
 *                   ready: a match waiting for the other machine;
 *                   count: a match from its 3, 2, 1 on;
 *                   game: an unattended match against bots; sudden: the same
 *                   with sudden death well under way;
 *                   score, draw, match: the card after a round won, a round
 *                   drawn and the match won; loss: a round another won;
 *                   lost: the lobby after contact with a match was lost;
 *                   busy: as game, shields for all and blasts everywhere;
 *                   end: as game, but player 1 wins after BT_SHOT_FRAMES,
 *                   so that the dance, iris and card can be followed;
 *                   shields: as game, all four shielded, pierce
 *                   held; player 4's shield breaks at frame 4 (it is blinking
 *                   after) and player 1's at frame 20 (breaking);
 *                   rim: as game, two of them out and on the rim;
 *                   burn: as game, pickups opened at frame 2 and burnt at
 *                   frame 10;
 *                   stage: a set gameplay frame using every sprite and the
 *                   panel; ui: text, icons and pictures
 *   BT_PEERS        0..3 pretend machines in the lobby and the match
 *   BT_LOCAL        2 for two players at this machine
 *   BT_TEAMS        1 for two against two
 *   BT_THEME        0..2, for stage
 *   BT_MAP          0..2 or 3, all in turn, for the lobby and the match
 *   BT_TILE         32 or 24: the window and layout of the classic builds;
 *                   only the field is right, the menus' pieces do not shrink
 *   BT_SHOT_FRAMES  frames to run before the capture (default 60)
 *   BT_SHOT_SERIES  capture this many numbered frames, out-0001.bmp and on
 *   BT_SHOT_EVERY   frames between two of them (default 3)
 *   BT_WINDOW       WxH to resize the window to before the capture, or full
 *   BT_MAXTEX       pretend the GPU's largest texture is this many pixels
 *
 * Inactive unless BT_SCREENSHOT is set.
 */
#include "shot.h"
#include "screens.h"
#include "renderer.h"
#include "tilemap.h"
#include "artdefs.h"
#include "app.h"
#include "core.h"
#include "evening.h"
#include "spark.h"
#include "sdl_backend.h"
#include <stdlib.h>
#include <string.h>

static void StageHud(void)
{
    HudState h;
    short i;

    SDL_zero(h);
    SDL_strlcpy(h.title, "Round 2, first to 2", sizeof(h.title));
    SDL_strlcpy(h.note, "Esc: leave", sizeof(h.note));
    h.secondsLeft = 83;
    for (i = 0; i < MAX_PLAYERS; i++) {
        h.slot[i].active = TRUE;
        h.slot[i].alive = i != 3;
        h.slot[i].colour = i;
        h.slot[i].score = (short)(i == 1);
        h.slot[i].bombs = (short)(1 + i);
        h.slot[i].range = (short)(2 + i);
        h.slot[i].speed = (short)(i & 3);
        h.slot[i].marks = (short)(i == 3 ? 7 : (1 << i) & 7);
        SDL_strlcpy(h.slot[i].name,
                    Screens_RobotName(i),
                    sizeof(h.slot[i].name));
    }
    Renderer_DrawHud(&h);
}

/* One frame with every kind of sprite, on the loaded map. */
static void DrawStage(void)
{
    const char *theme = getenv("BT_THEME");
    short ts = gGame.tileSize;
    short i;

    Renderer_SetTheme((short)(theme != NULL ? (int)strtol(theme, NULL, 10) : 0));
    Renderer_BeginFrame();
    Renderer_BeginSpriteDraw();

    for (i = 0; i < ART_POWER_TYPES; i++) {
        /* either side of the blast */
        Renderer_DrawPowerup((short)(1 + 2 * i + (i < 3 ? 0 : 2)), 7, i, 0);
    }
    for (i = 0; i < ART_BOMB_FRAMES; i++) {
        /* with the marks: each reach, without spikes and with */
        Renderer_DrawBombFrame((short)((1 + i) * gGame.tileSize),
                               (short)(3 * gGame.tileSize), i,
                               (short)(i % ART_MARK_SCORCH), (short)(i & 3));
    }
    Renderer_DrawMarks((short)(10 * ts), (short)(5 * ts), ART_MARK_SCORCH, 0);
    Renderer_DrawMarks((short)(11 * ts), (short)(5 * ts), ART_MARK_PUFF, 0);
    Renderer_DrawCrumble(10, 3, 1);
    Renderer_DrawCrumble(12, 3, 4);
    Renderer_DrawFalling(7, 3);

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
    /* a shield held, one cracking and one gone to pieces */
    Renderer_DrawActor(0, (short)(3 * ts), (short)(5 * ts), ART_POSE_IDLE);
    Renderer_DrawShield((short)(3 * ts), (short)(5 * ts), ART_SHIELD_LOOP);
    Renderer_DrawActor(1, (short)(11 * ts), (short)(5 * ts), ART_POSE_IDLE);
    Renderer_DrawShield((short)(11 * ts), (short)(5 * ts), ART_SHIELD_BREAK);
    Renderer_DrawShield((short)(13 * ts), (short)(5 * ts),
                        ART_SHIELD_BREAK + 2);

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
    Renderer_DrawBox(UI_BOX_FRAME, (short)(mid - 400), 200, 800, 520,
                     UI_BTN_REST);
    Renderer_DrawText(mid, 230, "FuseBots 0123", UI_BIG, UI_CENTRE,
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

const char *Shot_Word(const char *name)
{
    char word[32];

    SDL_snprintf(word, sizeof(word), "BT_%s", name);
    return getenv(word);
}

/* The next of the numbered captures, if one is due. */
static int Series(const char *path, int frame)
{
    static char name[512];
    static int shot = 0;
    const char *count = getenv("BT_SHOT_SERIES");
    const char *every = getenv("BT_SHOT_EVERY");
    int n = count != NULL ? (int)strtol(count, NULL, 10) : 0;
    int step = every != NULL ? (int)strtol(every, NULL, 10) : 3;
    size_t len = strlen(path);

    if (n <= 0 || step <= 0) return -1;
    if (frame % step != 0) return 0;
    if (len > 4 && strcmp(path + len - 4, ".bmp") == 0) len -= 4;
    SDL_snprintf(name, sizeof(name), "%.*s-%04d.bmp", (int)len, path, ++shot);
    Screens_Redraw();
    Renderer_SaveScreenshot(name);
    return shot >= n;
}

/* The set pieces, drawn straight: no session behind them. */
static int Still(const char *path, const char *screen, int frames, int *done)
{
    static int frame = 0;
    int last = ++frame >= frames;

    if (last) Renderer_SaveScreenshot(path);
    if (strcmp(screen, "stage") == 0) DrawStage();
    else DrawUi();
    *done = last;
    return TRUE;
}

/* Ask for this frame's capture if one is due; TRUE after the last one. */
static int Due(const char *path, const char *screen, int frame, int frames)
{
    /* "end" follows the round's end, the others start at once */
    int follows = strcmp(screen, "end") == 0;

    if (getenv("BT_SHOT_SERIES") != NULL)
        return (!follows || frame >= frames) && Series(path, frame) != 0;
    if (follows || frame < frames) return 0;
    /* screens redraw only on change, so ask for a fresh one */
    Screens_Redraw();
    Renderer_SaveScreenshot(path);
    return 1;
}

/* One frame of a screen as the game runs it. */
static int Live(const char *path, const char *screen, int frames, int *done)
{
    int frame = Shot_Step(screen, frames);

    *done = frame > 0 && Due(path, screen, frame, frames);
    Screens_Draw();
    return TRUE;
}

void Shot_Sizes(void)
{
    int tile = getenv("BT_SCREENSHOT") != NULL ? Shot_Number("TILE", 64) : 64;

    gGame.tileSize = (short)(tile == 24 || tile == 32 ? tile : 64);
    gGame.playWidth = TileMap_GetCols() * gGame.tileSize;
    gGame.playHeight = TileMap_GetRows() * gGame.tileSize;
    gGame.winWidth = gGame.playWidth + ART_PANEL_TILES * gGame.tileSize;
    gGame.winHeight = gGame.playHeight;
    if (tile == 24) gGame.winWidth = ART_SE_WIN_W;
}

static void Resize(void)
{
    const char *size = getenv("BT_WINDOW");
    char *end;
    long w, h = 0;

    if (size == NULL) return;
    w = strtol(size, &end, 10);
    if (*end == 'x') h = strtol(end + 1, NULL, 10);
    if (strcmp(size, "full") == 0 || (w > 0 && h > 0))
        Renderer_SetWindowSize((int)w, (int)h);
}

int Shot_Frame(int *done)
{
    static int resized = FALSE;
    const char *path = getenv("BT_SCREENSHOT");
    const char *screen = getenv("BT_SCREEN");
    int frames = Shot_Number("SHOT_FRAMES", 60);

    if (path == NULL) return FALSE;
    if (screen == NULL) screen = "menu";
    if (!resized) {
        resized = TRUE;
        Resize();
    }
    if (strcmp(screen, "stage") == 0 || strcmp(screen, "ui") == 0) return Still(path, screen, frames, done);
    if (strcmp(screen, "loading") == 0) {
        Renderer_SaveScreenshot(path);
        Screens_Draw();
        *done = TRUE;
        return TRUE;
    }
    return Live(path, screen, frames, done);
}
