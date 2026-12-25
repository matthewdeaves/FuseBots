/*
 * screen_menu.c -- Main menu: Play, Volume, Blast marks or Quit, and the page
 * of help. Redrawn when it changes;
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
#define HIT_HELP MENU_ROWS      /* no row of the menu: the key hint */

static short gSelection = MENU_PLAY;
static int gDirty = TRUE;
static int gHelp;               /* the page of help is up */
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
    {40, 237}, {135, 225}, {410, 219}, {492, 213}, {484, 50}
};
static const short kFuseColour[FUSES][2] = {
    {51, 189}, {161, 226}, {517, 225}, {616, 177}, {598, 67}
};
static short gSparkTicks;
static short gSpark, gSparkShown;   /* 0 .. SPARK_CYCLE - 1 */

void Menu_Init(void)
{
    gSelection = MENU_PLAY;
    gHelp = FALSE;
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
    if (row == HIT_HELP) {
        gHelp = TRUE;
        gDirty = TRUE;
        return;
    }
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
    if (gHelp) {                /* any of the keys that act leaves it */
        short part;
        int leave = Screens_Clicked(&part) != HIT_NONE;

        leave |= Input_WasKeyPressed(KEY_H) | Input_WasKeyPressed(KEY_ESCAPE);
        leave |= Input_WasKeyPressed(KEY_RETURN) |
                 Input_WasKeyPressed(KEY_SPACE);
        if (leave) {
            gHelp = FALSE;
            gDirty = TRUE;
        }
        return;
    }
    if (Input_WasKeyPressed(KEY_H)) {
        gHelp = TRUE;
        gDirty = TRUE;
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
    /* the doubled window's lettering hangs lower than the Mac's */
    Ui_Words(kWords[row], 0,
             (short)(row == MENU_PLAY && gGame.winWidth >= 1280 ? -5 : 0),
             words, Ui_Ink(state));
}

static void Buttons(void)
{
    static const UiKey kKeys[3] = {
        { "Arrows", "choose", HIT_NONE }, { "Return", "go on", HIT_NONE },
        { "H", "help", HIT_HELP }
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
    Ui_Keys(UI_TITLE_HINT, kKeys, 3);
}

/* Everything a player is not told by what he sees, on one page. */
static void Help(void)
{
    static const char *const kLines[] = {
        "The last robot standing wins the round.",
        "Arrows walk, Space lays a bomb.",
        "Two at one computer: the second has W A S D and Tab.",
        "Period taunts (second player: E).  M: sound.  Esc: leave.",
        "Crates hide power-ups:",
        "   Flame: longer blasts.   Bomb: one more at a time.",
        "   Speed: walk faster.     Shield: takes one hit.",
        "   Pierce: blasts go through crates, up to a wall.",
        "   Kick: walk into a bomb and it slides away.",
        "A blast sets off any bomb it reaches.",
        "A marked tile: fire will reach that far within a second.",
        "Knocked out, you are a spark: push crates at the others.",
        "Late in a round walls close in. Their marks come first.",
        "New here? Choose Easy for the robots in the lobby."
    };
    LayPlace box, step;
    short i;

    Layout_At(Ui_Size(), UI_HELP_STEP, 0, 0, &step);
    Ui_Box(UI_HELP, 0, 0, UIS_STEEL, 0);
    Ui_Words(UI_HELP_HEAD, 0, 0, "HOW TO PLAY", UI_WHITE);
    for (i = 0; i < (short)(sizeof(kLines) / sizeof(kLines[0])); i++) {
        Ui_Words(UI_HELP_LINE, 0, (short)(i * step.y), kLines[i],
                 UI_WHITE | UI_PLAIN);
    }
    Ui_Place(UI_HELP, 0, 0, &box);
    Screens_AddHit(HIT_HELP, box.x, box.y, box.w, box.h);
}

void Menu_Draw(void)
{
    short iris = Screens_Iris();

    UiRect fuses[FUSES];
    short i, fx, fy, only, patch;

    only = !gDirty && gSoundShown == SoundShown() && iris == gIrisShown;
    if (gHelp && only) return;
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
    if (gHelp) {
        Screens_ClearHits();
        Help();
        Screens_DrawIris();
        Renderer_EndScreenDraw();
        return;
    }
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
