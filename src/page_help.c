/*
 * page_help.c -- How to play, over the title: the rules on the left, the
 * power-ups with their pictures on the right.
 */
#include "pages.h"
#include "screens.h"
#include "ui.h"
#include "keys.h"
#include "input.h"
#include "core.h"
#include "tally.h"
#include "renderer.h"
#include <stdio.h>

/* Any of the keys that act leaves it, and a click. */
int HelpPage_Update(void)
{
    short part;
    int leave = Screens_Clicked(&part) != HIT_NONE;

    leave |= Input_WasKeyPressed(KEY_H) | Input_WasKeyPressed(KEY_ESCAPE);
    leave |= Input_WasKeyPressed(KEY_RETURN) | Input_WasKeyPressed(KEY_SPACE);
    return leave ? PAGE_LEAVE : PAGE_STAYS;
}

static void Line(short i, const char *text)
{
    LayPlace step;

    Layout_Get(Ui_Size(), UI_HELP_STEP, &step);
    Ui_Words(UI_HELP_LINE, 0, (short)(i * step.y), text, UI_WHITE | UI_PLAIN);
}

static void Gift(short i, const char *name, const char *does)
{
    LayPlace step;
    short dy;

    Layout_Get(Ui_Size(), UI_GIFT_STEP, &step);
    dy = (short)(i * step.y);
    Ui_Piece(UI_GIFT, 0, dy, UIS_GIFT, i, 0, UI_INK_BLACK);
    Ui_Words(UI_GIFT_NAME, 0, dy, name, UI_WHITE | UI_PLAIN);
    Ui_Words(UI_GIFT_DOES, 0, dy, does, UI_WHITE | UI_PLAIN);
}

void HelpPage_Draw(void)
{
    static const char *const kRules[] = {
        "Period taunts, or E for the second player.",
        "M: sound.  1 to 5: a word to the others.",
        "",
        "Crates hide the power-ups on the right.",
        "A blast sets off any bomb it reaches.",
        "A marked tile: fire will reach that far.",
        "Knocked out, you are a spark on the rim:",
        "push crates at the others, with your bomb key.",
        "Late in a round the walls close in.",
        "Their marks come first.",
        "New here? Choose Easy bots in the lobby."
    };
    static const char *const kGift[POWERS][2] = {
        { "Flame", "longer blasts" }, { "Bomb", "one more at a time" },
        { "Speed", "walk faster" }, { "Shield", "takes one hit" },
        { "Pierce", "blasts go through crates" },
        { "Kick", "walk into a bomb: it slides" }
    };
    char walk[KEYS_WALK_MAX], line[UI_WORDS_MAX];
    short i, n = 0, player;

    Ui_Box(UI_HELP, 0, 0, UIS_STEEL, 0);
    Ui_Words(UI_HELP_HEAD, 0, 0, "HOW TO PLAY", UI_WHITE);
    Line(n++, "The last robot standing wins the round.");
    for (player = 0; player < 2; player++) {
        Keys_Walk(player, walk);
        sprintf(line, "%s: %s walk, %s lays a bomb.",
                player ? "Second player" : "You", walk,
                Keys_Name(gKeys[player * ACTS + ACT_BOMB]));
        Line(n++, line);
    }
    for (i = 0; i < (short)(sizeof(kRules) / sizeof(kRules[0])); i++)
        Line(n++, kRules[i]);
    for (i = 0; i < POWERS; i++) Gift(i, kGift[i][0], kGift[i][1]);
}
