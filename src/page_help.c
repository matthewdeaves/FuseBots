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
#include "artdefs.h"
#include "text.h"
#include <string.h>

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

/* A robot in the corner who has read it all, and a light that goes down the
 * list of gifts. */
#define TWINKLE 10                  /* beats on each, the last few dark */

static void TileRect(short x, short y, UiRect *out)
{
    out->left = x;
    out->top = y;
    out->right = (short)(x + gGame.tileSize);
    out->bottom = (short)(y + gGame.tileSize);
}

/* The square of the i-th gift's light: a tile about its picture's middle. */
static void Light(short i, UiRect *out)
{
    LayPlace gift, step;

    Layout_Get(Ui_Size(), UI_GIFT_STEP, &step);
    Ui_Place(UI_GIFT, 0, (short)(i * step.y), &gift);
    TileRect((short)(gift.x + (gift.w - gGame.tileSize) / 2),
             (short)(gift.y + (gift.h - gGame.tileSize) / 2), out);
}

short HelpPage_Life(UiRect *out)
{
    LayPlace robot;
    short i;

    Ui_Place(UI_HELP_ROBOT, 0, 0, &robot);
    TileRect(robot.x, robot.y, &out[0]);
    out[0].top = (short)(out[0].top - gGame.tileSize / 2);
    for (i = 0; i < POWERS; i++) Light(i, &out[i + 1]);
    return POWERS + 1;
}

static short RobotPose(unsigned short beat)
{
    short t = (short)(beat % 40);

    if (t < 12) return (short)ART_POSE_WALK(DIR_DOWN, t % ART_WALK_FRAMES);
    if (t < 20) return (short)(ART_POSE_IDLE + (t - 12) / 2);
    if (t < 32) return (short)(ART_POSE_WIN + (t - 20) % ART_WIN_FRAMES);
    return (short)ART_POSE_STAND(DIR_DOWN);
}

static void Alive(unsigned short beat)
{
    LayPlace robot;
    UiRect light;
    short frame = (short)(beat % TWINKLE);

    Ui_Place(UI_HELP_ROBOT, 0, 0, &robot);
    Renderer_DrawActor(gC->colour, robot.x, robot.y, RobotPose(beat));
    if (frame >= ART_FX_FRAMES) return;
    Light((short)(beat / TWINKLE % POWERS), &light);
    Renderer_DrawEffect(light.left, light.top, ART_FX_PICKUP, frame);
}

static void Gifts(void)
{
    static const char *const kGift[POWERS][2] = {
        { "Flame", "Your blasts reach farther." },
        { "Bomb", "Lay one more bomb." },
        { "Speed", "You walk faster." },
        { "Shield", "It saves you from one hit." },
        { "Pierce", "Blasts go through crates." },
        { "Kick", "Walk at a bomb to kick it." }
    };
    short i;

    for (i = 0; i < POWERS; i++) Gift(i, kGift[i][0], kGift[i][1]);
}

/* A player's own keys, in a sentence. */
static void OwnKeys(short i, short player)
{
    char walk[KEYS_WALK_MAX], line[UI_WORDS_MAX];

    /* longer names than a letter each do not fit: they are on their page */
    Keys_Walk(player, ROOM(walk));
    Text_Form(ROOM(line), "%s: walk with %s, bomb with %s.", player
              ? "Player 2" : "You", strcmp(walk, "Arrows") == 0
              ? "the arrow keys" : strlen(walk) > 7 ? "your own keys" : walk,
              Keys_Name(gKeys[player * ACTS + ACT_BOMB]));
    Line(i, line);
}

/* What the game is about, an empty line, and the keys. */
static void Rules(void)
{
    static const char *const kRules[] = {
        "Be the last robot standing to win the round.",
        "Blow up crates to find the power-ups on the right.",
        "A blast sets off every bomb it reaches.",
        "Marks on the floor show how far a blast will go.",
        "If you are knocked out, you become a spark.",
        "Then push crates at the others with your bomb key.",
        "Late in a round the walls close in. Watch the marks."
    };
    static const char *const kKeys[] = {
        "Period teases the others (second player: E).",
        "M turns the sound on and off.",
        "After a round, 1 to 5 say a word to the others."
    };
    short i, n = 0;

    Ui_Words(UI_HELP_HEAD, 0, 0, "HOW TO PLAY", UI_WHITE);
    for (i = 0; i < (short)(sizeof(kRules) / sizeof(kRules[0])); i++)
        Line(n++, kRules[i]);
    n++;
    OwnKeys(n++, 0);
    OwnKeys(n++, 1);
    for (i = 0; i < (short)(sizeof(kKeys) / sizeof(kKeys[0])); i++)
        Line(n++, kKeys[i]);
    Ui_Words(UI_HELP_BACK, 0, 0, "Esc: back", UI_WHITE | UI_PLAIN);
}

void HelpPage_Draw(int patch, unsigned short beat)
{
    Ui_Box(UI_HELP, 0, 0, UIS_STEEL, 0);
    if (!patch) Rules();
    Gifts();
    Alive(beat);
}
