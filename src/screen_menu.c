/*
 * screen_menu.c -- Main menu: Play, Volume or Quit. Redrawn when it changes;
 * the sparks on the title's fuses redraw only their own small squares.
 */
#include "screens.h"
#include "core.h"
#include "input.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"
#include <stdio.h>
#include <string.h>

enum { ROW_PLAY, ROW_VOLUME, ROW_QUIT, ROWS };

static short gSelection = ROW_PLAY;
static int gDirty = TRUE;
static short gSoundShown = -1;
static short gIrisShown;

/* Where the title picture's five fuses burn (tools/art/reduce.py and
 * se_pics.py bake a still spark there), in the Mac SE and the 640 wide
 * picture; the 1280 wide one is the latter doubled. */
#define FUSES       5
#define SPARK_TICKS 8               /* one frame of a twinkle */
#define SPARK_TICKS_SE 16           /* some 57 ms of work each there */
#define SPARK_CYCLE 10              /* the frames, then a rest */
static const short kFuseSE[FUSES][2] = {
    {43, 204}, {135, 204}, {419, 203}, {497, 207}, {484, 50}
};
static const short kFuseColour[FUSES][2] = {
    {51, 189}, {161, 226}, {517, 225}, {616, 177}, {598, 67}
};
static short gSparkTicks;
static short gSpark, gSparkShown;   /* 0 .. SPARK_CYCLE - 1 */

void Menu_Init(void)
{
    gSelection = ROW_PLAY;
    gDirty = TRUE;
}

void Menu_Redraw(void)
{
    gDirty = TRUE;
}

static void Select(short step)
{
    gSelection = (short)((gSelection + step) % ROWS);
    gDirty = TRUE;
    Sound_Post(SND_MENU_MOVE);
}

/* What the volume row shows: 0 to SND_VOLUME_MAX, or one more when muted. */
static short SoundShown(void)
{
    return Sound_IsEnabled() ? Sound_Volume() : (short)(SND_VOLUME_MAX + 1);
}

/* The square fuse i's twinkle is drawn in: its top left. */
static void FuseCell(short i, short *x, short *y)
{
    short ts = gGame.tileSize;
    short times = (short)(gGame.winWidth >= 1280 ? 2 : 1);
    const short *at = gGame.winWidth >= 640 ? kFuseColour[i] : kFuseSE[i];

    *x = (short)(at[0] * times - ts / 2);
    *y = (short)(at[1] * times - ts / 2);
}

static void DrawSparks(void)
{
    short i, x, y, frame;

    for (i = 0; i < FUSES; i++) {
        /* each fuse at its own point of the cycle */
        frame = (short)((gSpark + i * 3) % SPARK_CYCLE);
        if (frame >= ART_FX_FRAMES) continue;
        FuseCell(i, &x, &y);
        Renderer_DrawEffect(x, y, ART_FX_PICKUP, frame);
    }
}

static void Activate(void)
{
    Sound_Post(SND_MENU_OK);
    if (gSelection == ROW_PLAY) {
        Session_EnterLobby();
        Screens_TransitionTo(SCREEN_LOBBY);
    } else if (gSelection == ROW_QUIT) {
        Game_RequestQuit();
    }
}

/* A click chooses a row and does it; on the volume, its left third is
 * quieter, its right third louder and its middle sound on or off. */
static void Clicks(void)
{
    short part, row = Screens_Clicked(&part);

    if (row == HIT_NONE) return;
    gSelection = row;
    gDirty = TRUE;
    if (row != ROW_VOLUME) Activate();
    else if (part == 1) Sound_SetEnabled(!Sound_IsEnabled());
    else Screens_StepVolume((short)(part - 1));
}

void Menu_Update(void)
{
    short step = gGame.isMacSE ? SPARK_TICKS_SE : SPARK_TICKS;

    gSparkTicks = (short)(gSparkTicks + gGame.deltaTicks);
    while (gSparkTicks >= step) {
        gSparkTicks = (short)(gSparkTicks - step);
        gSpark = (short)((gSpark + 1) % SPARK_CYCLE);
    }
    if (Input_WasKeyPressed(KEY_UP_ARROW)) Select(ROWS - 1);
    if (Input_WasKeyPressed(KEY_DOWN_ARROW)) Select(1);
    if (gSelection == ROW_VOLUME) {
        if (Input_WasKeyPressed(KEY_LEFT_ARROW)) Screens_StepVolume(-1);
        if (Input_WasKeyPressed(KEY_RIGHT_ARROW)) Screens_StepVolume(1);
    }
    if (Input_WasKeyPressed(KEY_RETURN) || Input_WasKeyPressed(KEY_SPACE))
        Activate();
    Clicks();
}

/* The part of the title picture left clear for the menu, at this size. */
static void FreeArea(short *x, short *y, short *w, short *h)
{
    if (gGame.winWidth >= 1280) {
        *x = ART_TITLE_FREE_SDL_X;    *y = ART_TITLE_FREE_SDL_Y;
        *w = ART_TITLE_FREE_SDL_W;    *h = ART_TITLE_FREE_SDL_H;
    } else if (gGame.winWidth >= 640) {
        *x = ART_TITLE_FREE_COLOUR_X; *y = ART_TITLE_FREE_COLOUR_Y;
        *w = ART_TITLE_FREE_COLOUR_W; *h = ART_TITLE_FREE_COLOUR_H;
    } else {
        *x = ART_TITLE_FREE_SE_X;     *y = ART_TITLE_FREE_SE_Y;
        *w = ART_TITLE_FREE_SE_W;     *h = ART_TITLE_FREE_SE_H;
    }
}

/* A row's button, which a click finds. */
static void Button(short row, short cx, short top, short w, short h,
                   short state)
{
    Screens_AddHit(row, (short)(cx - w / 2), top, w, h);
    Renderer_DrawButton((short)(cx - w / 2), top, w, h, state);
}

/* Play and Quit, with the volume between them. */
static void Choice(short cx, short y, short w, short row, const char *text)
{
    short h = Renderer_LineHeight(UI_BIG);
    int chosen = gSelection == row;

    Button(row, cx, (short)(y - h / 8), w, (short)(h + h / 4),
           (short)(chosen ? UI_BTN_CHOSEN : UI_BTN_REST));
    Renderer_DrawText(cx, y, text, UI_BIG, UI_CENTRE,
                      chosen ? UI_ACCENT : UI_WHITE);
}

static void VolumeRow(short cx, short y, short w)
{
    char text[32];
    short h = Renderer_LineHeight(UI_NORMAL);
    int chosen = gSelection == ROW_VOLUME;
    short state = (short)(Sound_IsEnabled() ? UI_BTN_REST : UI_BTN_OFF);

    if (Sound_IsEnabled())
        sprintf(text, "< Volume %d%% >",
                (int)Sound_Volume() * 100 / SND_VOLUME_MAX);
    else
        strcpy(text, "Sound off (M)");
    Button(ROW_VOLUME, cx, (short)(y - 4), w, (short)(h + 8),
           (short)(chosen ? UI_BTN_CHOSEN : state));
    Renderer_DrawText(cx, y, text, UI_NORMAL, UI_CENTRE,
                      chosen ? UI_ACCENT :
                      Sound_IsEnabled() ? UI_WHITE : UI_DIM);
}

void Menu_Draw(void)
{
    short x, y, w, h, cx, boxW;
    short big = Renderer_LineHeight(UI_BIG);
    short normal = Renderer_LineHeight(UI_NORMAL);
    short iris = Screens_Iris();

    UiRect fuses[FUSES];
    short i, fx, fy, only, patch;

    only = !gDirty && gSoundShown == SoundShown() && iris == gIrisShown;
    if (only && gSpark == gSparkShown) return;
    gSparkShown = gSpark;
    for (i = 0; i < FUSES; i++) {
        FuseCell(i, &fx, &fy);
        fuses[i].left = fx;
        fuses[i].top = fy;
        fuses[i].right = (short)(fx + gGame.tileSize);
        fuses[i].bottom = (short)(fy + gGame.tileSize);
    }
    gDirty = FALSE;
    gSoundShown = SoundShown();
    gIrisShown = iris;

    FreeArea(&x, &y, &w, &h);
    cx = (short)(x + w / 2);
    boxW = (short)(w * 5 / 8);

    patch = only && Renderer_BeginScreenPatch(fuses, FUSES);
    if (!patch) Renderer_BeginScreenDraw();
    /* the title and the characters are in the picture */
    Renderer_DrawPicture(ART_PIC_TITLE);
    DrawSparks();
    if (patch) {                /* no fuse reaches the rows below */
        Screens_DrawIris();
        Renderer_EndScreenDraw();
        return;
    }
    Screens_ClearHits();
    y = (short)(y + h - big * 3 - normal * 2);
    Choice(cx, y, boxW, ROW_PLAY, "Play");
    y = (short)(y + big * 3 / 2);
    VolumeRow(cx, y, boxW);
    y = (short)(y + normal + big / 2);
    Choice(cx, y, boxW, ROW_QUIT, "Quit");
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
