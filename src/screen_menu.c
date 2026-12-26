/*
 * screen_menu.c -- Main menu: Play, Volume, Blast crosses or Quit, and the pages
 * over it (pages.h). Redrawn when it changes; the sparks on the title's fuses
 * and the robots' eyes redraw only their own small pieces.
 */
#include "screens.h"
#include "ui.h"
#include "pages.h"
#include "core.h"
#include "input.h"
#include "keys.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"
#include <gk_text.h>

enum { MENU_PLAY, MENU_VOLUME, MENU_MARKS, MENU_QUIT, MENU_ROWS };

static short gSelection = MENU_PLAY;
static int gDirty = TRUE;
enum { PAGE_NONE, PAGE_HELP, PAGE_KEYS };
static short gPage;             /* what is up over the title */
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
    {42, 181}, {135, 204}, {407, 196}, {491, 145}, {484, 50}
};
static const short kFuseColour[FUSES][2] = {
    {51, 189}, {161, 226}, {517, 225}, {616, 177}, {598, 67}
};
static short gSparkTicks;
static unsigned short gBeat;
static short gLife, gShut;      /* beats of the robots; whose eyes are shut */
static short gSpark, gSparkShown;   /* 0 .. SPARK_CYCLE - 1 */

void Menu_Init(void)
{
    gSelection = MENU_PLAY;
    gPage = PAGE_NONE;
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

/* Each shuts his eyes for a beat of the sparks, now and then, not together. */
#define LIFE_CYCLE 64
static int EyesShut(short beat)
{
    static const unsigned char kAt[] = { 6, 25, 29, 41, 52, 54 };
    static const unsigned char kWho[] = { 2, 1, 1, 4, 8, 1 };
    short i;

    for (i = 0; i < (short)sizeof(kAt); i++)
        if (kAt[i] == beat) return kWho[i];
    return 0;
}

/* Where there is art for it they breathe: held a while, then out and in again,
 * each at his own time. Then the eyes are shut while the breath is held, or
 * they would be drawn where the head is not. */
#define BREATH_HELD 7
#define BREATH_OUT  7
static void Robots(int shut)
{
    static const unsigned char kLonger[ART_COLOURS] = { 0, 2, 1, 3 };
    short i, t, length;

    for (i = 0; i < ART_COLOURS; i++) {
        if (!Renderer_TitleBreathes()) {
            if (shut & (1 << i)) Renderer_DrawTitleLids(i);
            continue;
        }
        length = (short)(BREATH_HELD + BREATH_OUT + kLonger[i]);
        t = (short)((gBeat + i * 5) % (length * 3));
        if (t == 3) Renderer_DrawTitleLids(i);      /* every third breath */
        t = (short)(t % length - (length - BREATH_OUT));
        if (t < 0) continue;
        Renderer_DrawTitleBreath(i, (short)(t > 0 && t < BREATH_OUT - 1));
    }
}

static const short kBox[MENU_ROWS] = {
    UI_TITLE_PLAY, UI_TITLE_VOLUME, UI_TITLE_MARKS, UI_TITLE_QUIT
};
static short gBeatShown;        /* of the spark at the button */

/* The small pieces that this beat changes; returns how many. */
static short Pieces(UiRect *out, int lids)
{
    LayPlace at;
    short i, n;

    for (n = 0; n < FUSES; n++) {
        FuseCell(n, &out[n].left, &out[n].top);
        out[n].right = (short)(out[n].left + gGame.tileSize);
        out[n].bottom = (short)(out[n].top + gGame.tileSize);
    }
    for (i = 0; i < ART_COLOURS; i++)
        if (lids & (1 << i)) Renderer_TitleLids(i, &out[n++]);
    if (Ui_SparkBeat() != gBeatShown) {
        Ui_Place(kBox[gSelection], 0, 0, &at);
        Ui_SparkRect(&at, &out[n++]);
    }
    return n;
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

void Menu_OpenPage(int keys)
{
    gPage = (short)(keys ? PAGE_KEYS : PAGE_HELP);
    if (keys) KeysPage_Open();
    gDirty = TRUE;
}

/* A click chooses a row and does it; on the volume, its left third is
 * quieter, its right third louder and its middle sound on or off. */
static void Clicks(void)
{
    short part, row = Screens_Clicked(&part);

    if (row == HIT_NONE) return;
    if (row == HIT_HELP || row == HIT_KEYS) {
        Menu_OpenPage(row == HIT_KEYS);
        return;
    }
    gSelection = row;
    gDirty = TRUE;
    if (row != MENU_VOLUME) Activate();
    else if (part == 1) Sound_SetEnabled(!Sound_IsEnabled());
    else Screens_StepVolume((short)(part - 1));
}

static void UpdatePage(void)
{
    int what = gPage == PAGE_HELP ? HelpPage_Update() : KeysPage_Update();

    if (what == PAGE_STAYS) return;
    if (what == PAGE_OTHER) Menu_OpenPage(gPage == PAGE_HELP);
    if (what == PAGE_LEAVE) gPage = PAGE_NONE;
    gDirty = TRUE;
}

void Menu_Update(void)
{
    short step = gGame.isMacSE ? SPARK_TICKS_SE : SPARK_TICKS;

    gSparkTicks = (short)(gSparkTicks + gGame.deltaTicks);
    while (gSparkTicks >= step) {
        gSparkTicks = (short)(gSparkTicks - step);
        gSpark = (short)((gSpark + 1) % SPARK_CYCLE);
        gLife = (short)((gLife + 1) % LIFE_CYCLE);
        gBeat++;
    }
    if (gPage != PAGE_NONE) {
        UpdatePage();
        return;
    }
    if (Input_WasKeyPressed(KEY_H)) Menu_OpenPage(FALSE);
    if (Input_WasKeyPressed(KEY_K)) Menu_OpenPage(TRUE);
    if (gPage != PAGE_NONE) return;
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
    if (!words) return;         /* the spark's other picture only */
    /* the doubled window's lettering hangs lower than the Mac's */
    Ui_Words(kWords[row], 0,
             (short)(row == MENU_PLAY && gGame.winWidth >= 1280 ? -5 : 0),
             words, Ui_Ink(state));
}

static void Buttons(void)
{
    UiKey row[4] = {
        { "Arrows", "choose", HIT_NONE }, { "Return", "go on", HIT_NONE },
        { "", "help", HIT_HELP }, { "", "keys", HIT_KEYS }
    };
    LayPlace keys;
    char volume[32];

    if (Sound_IsEnabled())
        GkText_Form(GK_FIELD(volume), "Volume %d%%",
                  (int)Sound_Volume() * 100 / SND_VOLUME_MAX);
    else
        GkText_Form(GK_FIELD(volume), "Sound off (%s)", Keys_Name(KEY_M));
    Button(MENU_PLAY, "Play");
    Button(MENU_VOLUME, volume);
    if (Sound_IsEnabled())
        Ui_Piece(UI_TITLE_SIGN, 0, 0, UIS_SIGN, 0, 2, UI_INK_BLACK);
    Ui_Arrows(UI_TITLE_ARROWS, 0, 0,
              Ui_Ink((short)(Sound_IsEnabled() || gSelection == MENU_VOLUME
                                 ? UI_BTN_REST : UI_BTN_OFF)));
    Button(MENU_MARKS,
           Screens_BlastMarks() ? "Blast crosses: on" : "Blast crosses: off");
    Button(MENU_QUIT, "Quit");
    Ui_Place(UI_TITLE_KEYS, 0, 0, &keys);
    if (keys.w)                 /* none on the SE: its picture is calm there */
        Ui_Box(UI_TITLE_KEYS, 0, 0, UIS_STEEL, 0);
    /* on the SE a robot stands where a fourth would be */
    row[2].cap = Keys_Name(KEY_H);
    row[3].cap = Keys_Name(KEY_K);
    if (gGame.isMacSE) Ui_Keys(UI_TITLE_HINT, row + 1, 3);
    else Ui_Keys(UI_TITLE_HINT, row, 4);
}

/* What lies over the title: nothing, the page of help or that of keys. */
static void Page(int patch)
{
    LayPlace box;

    if (gPage == PAGE_HELP) HelpPage_Draw(patch, gBeat);
    else KeysPage_Draw(patch, gBeat);
    Ui_Place(UI_HELP, 0, 0, &box);
    Screens_AddHit(HIT_HELP, box.x, box.y, box.w, box.h);
}

void Menu_Draw(void)
{
    UiRect pieces[PAGE_PIECES];     /* the title has fewer */
    short iris = Screens_Iris(), n, shut, only, patch;

    only = !gDirty && gSoundShown == SoundShown() && iris == gIrisShown;
    if (only && gSpark == gSparkShown) return;
    gSparkShown = gSpark;
    gDirty = FALSE;
    gSoundShown = SoundShown();
    gIrisShown = iris;

    shut = (short)EyesShut(gLife);
    n = (short)(gPage == PAGE_HELP ? HelpPage_Life(pieces)
                : gPage == PAGE_KEYS ? KeysPage_Life(pieces)
                : Pieces(pieces, shut | gShut));
    patch = only && Renderer_BeginScreenPatch(pieces, n);
    gShut = shut;
    if (!patch) Renderer_BeginScreenDraw();
    /* the title and the characters are in the picture */
    Renderer_DrawPicture(ART_PIC_TITLE);
    Renderer_DrawTitleWind(gBeat);
    if (gPage != PAGE_NONE) {
        if (!patch) Screens_ClearHits();
        Page(patch);
    } else {
        Robots(shut);
        DrawSparks();
        if (patch) {
            Button(gSelection, NULL);
        } else {
            Screens_ClearHits();
            Buttons();
        }
        gBeatShown = Ui_SparkBeat();
    }
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
