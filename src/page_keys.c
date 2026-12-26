/*
 * page_keys.c -- The title's page where the keys are chosen: each player's
 * five, asked for one after the other.  Nothing changes until they are all in.
 */
#include "pages.h"
#include "screens.h"
#include "ui.h"
#include "keys.h"
#include "input.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"
#include "core.h"
#include <gk_text.h>
#include <stdio.h>
#include <string.h>

static unsigned char gNew[KEYS_LEN];
static short gAt;                   /* the one asked for; -1: none yet */
static const char *gWhy;            /* what was wrong with the last */

void KeysPage_Open(void)
{
    memcpy(gNew, gKeys, KEYS_LEN);
    gAt = -1;
    gWhy = NULL;
}

static short Pressed(void)
{
    short k;

    for (k = 0; k < 128; k++)
        if (Input_WasKeyPressed((unsigned char)k)) return k;
    return -1;
}

/* The keys so far, and those not asked for as they were. */
static int Keep(void)
{
    if (!Keys_Take(gNew)) {
        gWhy = "Player 2 has one of these. Choose the keys of player 2 too.";
        return FALSE;
    }
    Sound_Post(SND_MENU_OK);
    return TRUE;
}

static void Ask(short key)
{
    int i;

    for (i = 0; i < gAt; i++) {
        if (gNew[i] != key) continue;
        gWhy = "You have used that key. Press another.";
        return;
    }
    if (!Keys_Free(key)) {
        gWhy = "The game needs that key. Press another.";
        return;
    }
    gNew[gAt++] = (unsigned char)key;
    gWhy = NULL;
    Sound_Post(SND_MENU_MOVE);
}

/* Returns PAGE_*. */
int KeysPage_Update(void)
{
    short part, key = Pressed();
    int clicked = Screens_Clicked(&part) != HIT_NONE;

    if (key == KEY_ESCAPE || (clicked && gAt < 0)) return PAGE_LEAVE;
    if (clicked) key = KEY_RETURN;
    if (key < 0) return PAGE_STAYS;
    if (gAt < 0) {
        if (key == KEY_DELETE) {
            Keys_Usual();
            KeysPage_Open();
        } else if (key == KEY_RETURN) {
            gAt = 0;
        }
        return PAGE_CHANGED;
    }
    /* after the first player's, Return is enough */
    if (gAt == ACTS && key == KEY_RETURN) {
        if (Keep()) return PAGE_LEAVE;
        return PAGE_CHANGED;
    }
    Ask(key);
    if (gAt == KEYS_LEN && Keep()) return PAGE_LEAVE;
    return PAGE_CHANGED;
}

static const char *const kAct[ACTS] = {
    "Up", "Down", "Left", "Right", "Bombs"
};

/* What to do now, on two lines. */
static void Say(void)
{
    char line[UI_WORDS_MAX], act[8];

    if (gAt < 0) {
        Ui_Words(UI_KEYS_SAY, 0, 0, "Press Return to choose your own keys.",
                 UI_WHITE | UI_PLAIN);
        Ui_Words(UI_KEYS_SAY2, 0, 0, "Delete brings back the usual keys.",
                 UI_WHITE | UI_PLAIN);
        return;
    }
    GkText_Copy(GK_FIELD(act), kAct[gAt % ACTS]);
    act[0] |= 0x20;                 /* small within a sentence */
    GkText_Form(GK_FIELD(line), "Player %d: press a key for %s.",
              gAt / ACTS + 1, act);
    Ui_Words(UI_KEYS_SAY, 0, 0, line, UI_ACCENT | UI_PLAIN);
    Ui_Words(UI_KEYS_SAY2, 0, 0,
             gWhy ? gWhy : gAt == ACTS ? "Press Return if player 2 keeps the old keys."
                                       : "Esc: keep the old keys",
             UI_WHITE | UI_PLAIN);
}

/* A robot for each player does what his keys do: the one asked for, or all of
 * them in turn. */
#define SHOWN 8                     /* beats for each */

static void RobotAt(short player, LayPlace *at)
{
    LayPlace step;

    Layout_Get(Ui_Size(), UI_KEYS_STEP, &step);
    Ui_Place(UI_KEYS_ROBOT, (short)(player * step.x), 0, at);
}

short KeysPage_Life(UiRect *out)
{
    short player, ts = gGame.tileSize;
    LayPlace at;

    for (player = 0; player < 2; player++) {
        RobotAt(player, &at);
        out[player].left = at.x;
        out[player].top = (short)(at.y - ts / 2);
        out[player].right = (short)(at.x + 2 * ts);
        out[player].bottom = (short)(at.y + ts);
    }
    Ui_Place(UI_KEYS_BOMB, 0, 0, &at);
    out[2].left = at.x;
    out[2].top = at.y;
    out[2].right = (short)(at.x + ts);
    out[2].bottom = (short)(at.y + ts);
    return 3;
}

static void Robot(short player, unsigned short beat)
{
    static const unsigned char kDir[ACTS] = {   /* as kAct */
        DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_DOWN
    };
    short colour = (short)((gC->colour + player) & 3);
    short act = (short)(beat / SHOWN % ACTS), pose;
    LayPlace at;

    RobotAt(player, &at);
    if (gAt >= 0) act = (short)(gAt / ACTS == player ? gAt % ACTS : ACTS);
    if (act == ACTS) {              /* the other waits */
        pose = (short)(ART_POSE_IDLE + beat / 3 % ART_IDLE_FRAMES);
    } else if (act == ACT_BOMB) {
        pose = (short)ART_POSE_STAND(DIR_DOWN);
        Renderer_DrawBombFrame((short)(at.x + gGame.tileSize), at.y,
                               (short)(beat % ART_BOMB_HOT), 0, colour);
    } else {
        pose = (short)ART_POSE_WALK(kDir[act], beat % ART_WALK_FRAMES);
    }
    Renderer_DrawActor(colour, at.x, at.y, pose);
}

/* The keys of the game itself. */
static void Others(void)
{
    UiKey row[4] = {
        { "", "sound on or off", HIT_NONE },
        { "1-5", "say something", HIT_NONE },
        { "0", "hide what others say", HIT_NONE },
        { "Esc", "back", HIT_NONE }
    };

    row[0].cap = Keys_Name(KEY_M);
    Ui_Keys(UI_KEYS_ROW, row, 4);
}

static void Table(void)
{
    LayPlace step;
    short player, i, x, y;

    Ui_Words(UI_HELP_HEAD, 0, 0, "YOUR KEYS", UI_WHITE);
    Layout_Get(Ui_Size(), UI_KEYS_STEP, &step);
    Ui_Words(UI_KEYS_ACT, step.x, (short)-step.y, "Player 1",
             UI_WHITE | UI_PLAIN);
    Ui_Words(UI_KEYS_ACT, (short)(2 * step.x), (short)-step.y,
             "Player 2", UI_WHITE | UI_PLAIN);
    for (i = 0; i < ACTS; i++) {
        y = (short)(i * step.y);
        Ui_Words(UI_KEYS_ACT, 0, y, kAct[i], UI_WHITE | UI_PLAIN);
        for (player = 0; player < 2; player++) {
            short at = (short)(player * ACTS + i);

            x = (short)((player + 1) * step.x);
            Ui_Box(UI_KEYS_KEY, x, y, UIS_KEY, 0);
            Ui_Words(UI_KEYS_KEY_T, x, y,
                     gAt == at ? "..." : Keys_Name(gNew[at]), UI_INK);
        }
    }
    /* those that nobody chooses */
    Ui_Words(UI_KEYS_ACT, 0, (short)(ACTS * step.y), "Dance",
             UI_WHITE | UI_PLAIN);
    for (player = 0; player < 2; player++) {
        x = (short)((player + 1) * step.x);
        y = (short)(ACTS * step.y);
        Ui_Box(UI_KEYS_FIXED, x, y, UIS_KEY, 0);
        Ui_Words(UI_KEYS_KEY_T, x, y, Keys_Name(player ? KEY_E : KEY_PERIOD),
                 UI_INK);
    }
    Others();
    Say();
}

void KeysPage_Draw(int patch, unsigned short beat)
{
    LayPlace bomb;

    Ui_Box(UI_HELP, 0, 0, UIS_STEEL, 0);
    if (!patch) Table();            /* it stands beside the robots */
    Ui_Place(UI_KEYS_BOMB, 0, 0, &bomb);
    Renderer_DrawBombFrame(bomb.x, bomb.y, (short)(beat / 2 % ART_BOMB_HOT), 0,
                           gC->colour);
    Robot(0, beat);
    Robot(1, beat);
}
