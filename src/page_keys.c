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
        gWhy = "One of them is the other player's: go on";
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
        gWhy = "That one is taken: another";
        return;
    }
    if (!Keys_Free(key)) {
        gWhy = "The game needs that one: another";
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
    "Up", "Down", "Left", "Right", "Bomb"
};

/* What to do now, on two lines. */
static void Say(void)
{
    char line[UI_WORDS_MAX];

    if (gAt < 0) {
        Ui_Words(UI_KEYS_SAY, 0, 0, "Return: choose them one by one",
                 UI_WHITE | UI_PLAIN);
        Ui_Words(UI_KEYS_SAY2, 0, 0, "Delete: as at first     Esc: back",
                 UI_WHITE | UI_PLAIN);
        return;
    }
    sprintf(line, "%s player, press the key for: %s",
            gAt < ACTS ? "First" : "Second", kAct[gAt % ACTS]);
    Ui_Words(UI_KEYS_SAY, 0, 0, line, UI_ACCENT | UI_PLAIN);
    Ui_Words(UI_KEYS_SAY2, 0, 0,
             gWhy ? gWhy : gAt == ACTS ? "Return: that is all"
                                       : "Esc: leave them as they were",
             UI_WHITE | UI_PLAIN);
}

void KeysPage_Draw(void)
{
    LayPlace step;
    short player, i, x, y;

    Ui_Box(UI_HELP, 0, 0, UIS_STEEL, 0);
    Ui_Words(UI_HELP_HEAD, 0, 0, "YOUR KEYS", UI_WHITE);
    Layout_Get(Ui_Size(), UI_KEYS_STEP, &step);
    Ui_Words(UI_KEYS_ACT, step.x, (short)-step.y, "First player",
             UI_WHITE | UI_PLAIN);
    Ui_Words(UI_KEYS_ACT, (short)(2 * step.x), (short)-step.y,
             "Second player", UI_WHITE | UI_PLAIN);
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
    Say();
}
