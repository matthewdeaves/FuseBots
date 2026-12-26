/*
 * page_help.c -- How to play, over the title: four small scenes on the left,
 * the power-ups with their pictures on the right.
 */
#include "pages.h"
#include "screens.h"
#include "ui.h"
#include "input.h"
#include "keys.h"
#include "core.h"
#include "tally.h"
#include "renderer.h"
#include "artdefs.h"
#include <gk_text.h>
#include <string.h>

/* Any of the keys that act leaves it, and a click. */
int HelpPage_Update(void)
{
    short part, hit = Screens_Clicked(&part);
    int leave = hit != HIT_NONE;

    if (hit == HIT_KEYS || Input_WasKeyPressed(KEY_K)) return PAGE_OTHER;
    leave |= Input_WasKeyPressed(KEY_H) | Input_WasKeyPressed(KEY_ESCAPE);
    leave |= Input_WasKeyPressed(KEY_RETURN) | Input_WasKeyPressed(KEY_SPACE);
    return leave ? PAGE_LEAVE : PAGE_STAYS;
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

#define SCENES  4
#define ACROSS  4                   /* tiles */
#define STEPS   12                  /* beats of a scene's own play */

static LayPlace gScene;             /* the one being drawn */

static void PlaceScene(short i)
{
    LayPlace step;

    Layout_Get(Ui_Size(), UI_HELP_STEP, &step);
    Ui_Place(UI_HELP_SCENE, 0, (short)(i * step.y), &gScene);
}

short HelpPage_Life(UiRect *out)
{
    LayPlace robot;
    short i;

    Ui_Place(UI_HELP_ROBOT, 0, 0, &robot);
    TileRect(robot.x, robot.y, &out[0]);
    out[0].top = (short)(out[0].top - gGame.tileSize / 2);
    for (i = 0; i < POWERS; i++) Light(i, &out[i + 1]);
    for (i = 0; i < SCENES; i++) {
        PlaceScene(i);
        out[POWERS + 1 + i].left = gScene.x;
        out[POWERS + 1 + i].top = gScene.y;
        out[POWERS + 1 + i].right = (short)(gScene.x + gScene.w);
        out[POWERS + 1 + i].bottom = (short)(gScene.y + gScene.h);
    }
    return POWERS + 1 + SCENES;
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
        { "Bomb", "You can lay one more bomb." },
        { "Speed", "You walk faster." },
        { "Shield", "It saves you from one hit." },
        { "Pierce", "Blasts go through crates." },
        { "Kick", "Walk into a bomb to kick it." }
    };
    short i;

    for (i = 0; i < POWERS; i++) Gift(i, kGift[i][0], kGift[i][1]);
}

/* ==== Four scenes of the game ==== */

static short X(short c) { return (short)(gScene.x + c * gGame.tileSize); }
static short Y(short r) { return (short)(gScene.y + r * gGame.tileSize); }

/* A letter a tile: . floor, H hedge, o stone, # crate, v a stone to come. */
static void Ground(const char *tiles)
{
    static const char kLetter[] = ".Ho#v";
    static const unsigned char kLook[] = {
        ART_TILE_FLOOR_A, ART_TILE_BORDER, ART_TILE_PILLAR, ART_TILE_BLOCK,
        ART_TILE_FALLING
    };
    short i;

    for (i = 0; tiles[i] != '\0'; i++) {
        const char *at = strchr(kLetter, tiles[i]);

        if (*at == 'v')             /* it has holes */
            Renderer_DrawTile(X((short)(i % ACROSS)), Y((short)(i / ACROSS)),
                              ART_TILE_FLOOR_A);
        Renderer_DrawTile(X((short)(i % ACROSS)), Y((short)(i / ACROSS)),
                          kLook[at - kLetter]);
    }
}

static void Bomb(short c, short t)
{
    Renderer_DrawBombFrame(X(c), Y(1), (short)(t % ART_BOMB_HOT), 0, 0);
}

static void Fire(short c, short r, short piece, short t)
{
    Renderer_DrawFire(X(c), Y(r), piece,
                      (short)(ART_FLAME_BURN + t % ART_FLAME_BURN_FRAMES));
}

static void Stands(short colour, short c, short t)
{
    Renderer_DrawActor(colour, X(c), Y(1),
                       (short)(ART_POSE_IDLE + t / 2 % ART_IDLE_FRAMES));
}

/* A bomb, crosses where its blast ends, and the blast. */
static void Crosses(short t)
{
    Ground("o.o.....");
    if (t < 8) {
        Renderer_DrawMarks(X(1), Y(0), ART_MARK_SCORCH, 0);
        Renderer_DrawMarks(X(0), Y(1), ART_MARK_SCORCH, 0);
        Renderer_DrawMarks(X(2), Y(1), ART_MARK_SCORCH, 0);
        Bomb(1, t);
    } else {
        Fire(1, 0, ART_FLAME_END_U, t);
        Fire(0, 1, ART_FLAME_END_L, t);
        Fire(1, 1, ART_FLAME_CENTRE, t);
        Fire(2, 1, ART_FLAME_END_R, t);
    }
    Stands(gC->colour, 3, t);
}

/* One bomb's blast reaches the next, and that one a crate. */
static void Chained(short t)
{
    short c;

    Ground(t < 8 ? "o.o....#" : "o.o.....");
    if (t < 4) Bomb(0, t);
    if (t < 8) Bomb(2, t);
    if (t >= 4) {
        Fire(0, 1, ART_FLAME_CENTRE, t);
        Fire(1, 1, ART_FLAME_H, t);
    }
    if (t < 8) return;
    Fire(2, 1, ART_FLAME_CENTRE, t);
    c = (short)(ART_TILE_CRUMBLE + t - 8);
    Renderer_DrawTile(X(3), Y(1), c);
}

/* A spark pushes a crate from the hedge in front of a robot. */
static void Pushes(short t)
{
    short other = (short)((gC->colour + 1) & 3);

    Ground(t < 6 ? "HHHH...." : "HHHH.#..");
    if (t >= 2 && t < 6) Renderer_DrawMarks(X(1), Y(1), ART_MARK_COMING, other);
    Renderer_DrawMarks(X((short)(t > 0)), Y(0), ART_MARK_SPARK, other);
    Stands(gC->colour, 2, t);
}

/* Stone after stone comes down, and a robot walks away from them. */
static void Closes(short t)
{
    short step = (short)(t < 6 ? 0 : 1), x = X((short)(2 + step));

    Ground(step ? "oooooov." : "ooooov..");
    if (t >= 4 && t < 6)
        x = (short)(x + (t - 3) * gGame.tileSize / 3);
    Renderer_DrawActor(gC->colour, x, Y(1),
                       t >= 4 && t < 6
                           ? (short)ART_POSE_WALK(DIR_RIGHT, t % ART_WALK_FRAMES)
                           : (short)(ART_POSE_IDLE + t / 2 % ART_IDLE_FRAMES));
}

/* They play one after the other; the rest show what tells the most. */
static void Scenes(unsigned short beat)
{
    static void (*const kScene[SCENES])(short t) = {
        Crosses, Chained, Pushes, Closes
    };
    static const unsigned char kStill[SCENES] = { 5, 5, 8, 2 };
    short i, on = (short)(beat / STEPS % SCENES);

    for (i = 0; i < SCENES; i++) {
        PlaceScene(i);
        kScene[i](i == on ? (short)(beat % STEPS) : kStill[i]);
    }
}

static void Words(void)
{
    static const char *const kSay[SCENES][2] = {
        { "Lay a bomb and get away.", "Crosses show where it blasts." },
        { "A blast sets off every", "bomb that it reaches." },
        { "When you are out, you can", "push crates at the others." },
        { "Late in a round, stones", "fall where the arrows are." }
    };
    UiKey keys[2] = {
        { "", "keys", HIT_KEYS }, { "Esc", "back", HIT_NONE }
    };
    LayPlace step;
    short i;

    Layout_Get(Ui_Size(), UI_HELP_STEP, &step);
    Ui_Words(UI_HELP_HEAD, 0, 0, "HOW TO PLAY", UI_WHITE);
    Ui_Words(UI_HELP_GOAL, 0, 0, "Be the last robot standing.",
             UI_WHITE | UI_PLAIN);
    Ui_Words(UI_HELP_FIND, 0, 0, "Blow up crates to find:",
             UI_WHITE | UI_PLAIN);
    for (i = 0; i < 2 * SCENES; i++)
        Ui_Words(UI_HELP_SAY, 0, (short)(i / 2 * step.y + i % 2 * step.w),
                 kSay[i / 2][i % 2], UI_WHITE | UI_PLAIN);
    keys[0].cap = Keys_Name(KEY_K);
    Ui_Keys(UI_HELP_KEYS, keys, 2);
}

void HelpPage_Draw(int patch, unsigned short beat)
{
    Ui_Box(UI_HELP, 0, 0, UIS_STEEL, 0);
    if (!patch) Words();
    Scenes(beat);
    Gifts();
    Alive(beat);
}
