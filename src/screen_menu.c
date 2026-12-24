/*
 * screen_menu.c -- Main menu: Play, Volume, Blast marks or Quit. Redrawn when it changes;
 * the sparks on the title's fuses redraw only their own small squares.
 */
#include "screens.h"
#include "ui.h"
#include "core.h"
#include "input.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"
#include <stdio.h>
#include <string.h>

enum { MENU_PLAY, MENU_VOLUME, MENU_MARKS, MENU_QUIT, MENU_ROWS };

static short gSelection = MENU_PLAY;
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
    gSelection = MENU_PLAY;
    gDirty = TRUE;
}

void Menu_Redraw(void)
{
    gDirty = TRUE;
}

static void Select(short step)
{
    gSelection = (short)((gSelection + step) % MENU_ROWS);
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
    if (gSelection == MENU_PLAY) {
        Session_EnterLobby();
        Screens_TransitionTo(SCREEN_LOBBY);
    } else if (gSelection == MENU_MARKS) {
        Screens_ToggleBlastMarks();
        gDirty = TRUE;
    } else if (gSelection == MENU_QUIT) {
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
    if (row != MENU_VOLUME) Activate();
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
    if (Input_WasKeyPressed(KEY_UP_ARROW)) Select(MENU_ROWS - 1);
    if (Input_WasKeyPressed(KEY_DOWN_ARROW)) Select(1);
    if (gSelection == MENU_VOLUME) {
        if (Input_WasKeyPressed(KEY_LEFT_ARROW)) Screens_StepVolume(-1);
        if (Input_WasKeyPressed(KEY_RIGHT_ARROW)) Screens_StepVolume(1);
    }
    if (Input_WasKeyPressed(KEY_RETURN) || Input_WasKeyPressed(KEY_SPACE))
        Activate();
    Clicks();
}

/* Where the i-th row's button and words stand, and whether the keys are on
 * it. */
static void Button(short row, const char *words)
{
    static const short kBox[MENU_ROWS] = {
        UI_TITLE_PLAY, UI_TITLE_VOLUME, UI_TITLE_MARKS, UI_TITLE_QUIT
    };
    static const short kWords[MENU_ROWS] = {
        UI_TITLE_PLAY_T, UI_TITLE_VOLUME_T, UI_TITLE_MARKS_T, UI_TITLE_QUIT_T
    };
    short state = UI_BTN_REST;

    if (row == MENU_VOLUME && !Sound_IsEnabled()) state = UI_BTN_OFF;
    if (gSelection == row) state = UI_BTN_CHOSEN;
    Ui_Button(row, kBox[row], 0, 0, state);
    if (gSelection == row) {
        LayPlace at;

        Ui_Place(kBox[row], 0, 0, &at);
        Ui_Spark(&at);
    }
    Ui_Words(kWords[row], 0, 0, words, Ui_Ink(state));
}

static void Buttons(void)
{
    static const UiKey kKeys[2] = {
        { "Arrows", "choose", HIT_NONE }, { "Return", "go on", HIT_NONE }
    };
    LayPlace keys;
    char volume[32];

    if (Sound_IsEnabled())
        sprintf(volume, "Volume %d%%",
                (int)Sound_Volume() * 100 / SND_VOLUME_MAX);
    else
        strcpy(volume, "Sound off (M)");
    Button(MENU_PLAY, "Play");
    Button(MENU_VOLUME, volume);
    if (Sound_IsEnabled())
        Ui_Piece(UI_TITLE_SIGN, 0, 0, UIS_SIGN, 0, 2, UI_INK_BLACK);
    Button(MENU_MARKS,
           Screens_BlastMarks() ? "Blast marks: on" : "Blast marks: off");
    Button(MENU_QUIT, "Quit");
    Ui_Place(UI_TITLE_KEYS, 0, 0, &keys);
    if (keys.w)                 /* none on the SE: its picture is calm there */
        Ui_Box(UI_TITLE_KEYS, 0, 0, UIS_STEEL, 0);
    Ui_Keys(UI_TITLE_HINT, kKeys, 2);
}

void Menu_Draw(void)
{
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

    patch = only && Renderer_BeginScreenPatch(fuses, FUSES);
    if (!patch) Renderer_BeginScreenDraw();
    /* the title and the characters are in the picture */
    Renderer_DrawPicture(ART_PIC_TITLE);
    DrawSparks();
    if (patch) {                /* no fuse reaches the buttons */
        Screens_DrawIris();
        Renderer_EndScreenDraw();
        return;
    }
    Screens_ClearHits();
    Buttons();
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
