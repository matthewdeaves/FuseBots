/*
 * test_panel.c -- What the side panel says (panel.c), as the list every
 * renderer is given: when the clock warns, who is out and who has gone, which
 * marks are held, and that all of it stays in its place.
 */
#include "panel.h"
#include "artdefs.h"
#include "test_util.h"
#include <string.h>

static PanelItem list[80];
static char text[80][40];
static int count;

static void Keep(const PanelItem *item)
{
    if (count == 80) return;
    list[count] = *item;
    text[count][0] = '\0';
    if (item->text) strncpy(text[count], item->text, sizeof(text[0]) - 1);
    count++;
}

static const PanelItem *Says(const char *words)
{
    int i;

    for (i = 0; i < count; i++)
        if (list[i].kind == PANEL_WORDS && strcmp(text[i], words) == 0)
            return &list[i];
    return 0;
}

static int Number(PanelKind kind, short sheet)
{
    int i, n = 0;

    for (i = 0; i < count; i++)
        n += list[i].kind == kind && list[i].sheet == sheet;
    return n;
}

static HudState hud;

static void Header(short size, short seconds, int parts)
{
    count = 0;
    hud.secondsLeft = seconds;
    Panel_Header(size, &hud, parts, Keep);
}

/* Words stand to the left, right or both sides of x: that is looked at. */
static int Inside(const PanelItem *item, const LayPlace *b)
{
    const LayPlace *a = &item->at;
    int right = a->x + (item->kind == PANEL_WORDS ? 0 : a->w);

    return a->x >= b->x && a->y >= b->y && right <= b->x + b->w &&
           a->y + a->h <= b->y + b->h;
}

static void TestHeader(short size)
{
    LayPlace due;

    memset(&hud, 0, sizeof(hud));
    strcpy(hud.title, "Round 1, first to 2");
    strcpy(hud.note, "Esc: leave");
    Header(size, 125, PANEL_ALL);
    CHECK(list[0].kind == PANEL_FRAME && list[0].look == 0, "its frame first");
    CHECK(Says("2:05") && Says("2:05")->ink == UI_WHITE, "the clock");
    CHECK(Says("Round 1, first to 2") && Says("Esc: leave"), "both lines");
    CHECK_EQ(Number(PANEL_CELL, UIS_MARK), 0, "no sign: the sound is on");
    Header(size, 31, PANEL_CLOCK);
    CHECK(list[0].kind == PANEL_CLEAR && count == 2, "the clock alone");
    CHECK_EQ(Panel_Due(size, PANEL_HEAD, PANEL_CLOCK, &due), 1, "one place");
    CHECK(Inside(&list[0], &due), "the clock's");
    CHECK(Says("0:31") && Says("0:31")->ink == UI_WHITE, "still calm");
    Header(size, 30, PANEL_CLOCK);
    CHECK(Says("0:30") && Says("0:30")->ink == UI_WARN, "it warns");
    Header(size, -1, PANEL_CLOCK);
    CHECK(Says("SUDDEN DEATH") != 0, "it has run out");
    Header(size, -13, PANEL_CLOCK);
    CHECK(Says("MIDDLE IN 12") != 0, "the middle is next");
    hud.muted = 1;
    Header(size, 9, PANEL_ALL);
    CHECK_EQ(Number(PANEL_CELL, UIS_MARK), 1, "the sound is off");
    hud.ask = 1;
    Header(size, 9, PANEL_ALL);
    CHECK_EQ(Number(PANEL_CELL, UIS_MARK), 0, "not while it asks");
    CHECK_EQ(list[0].look, 1, "a question's frame");
}

static void Slot(short size, short i, int parts)
{
    count = 0;
    Panel_Slot(size, &hud, i, parts, Keep);
}

static void TestSlot(short size)
{
    HudSlot *s = &hud.slot[2];
    LayPlace due[PANEL_PLACES], share;
    int i;

    memset(&hud, 0, sizeof(hud));
    Slot(size, 2, PANEL_ALL);
    CHECK(count == 1 && list[0].kind == PANEL_FRAME, "a free seat: its card");
    s->active = s->alive = 1;
    s->colour = 3;
    s->score = 2;
    s->bombs = 4;
    s->range = 5;
    s->speed = 1;
    s->lift[0] = 6;                             /* bombs */
    s->marks = HUD_MARK_SHIELD << 1;
    strcpy(s->name, "Zig (bot)");
    Slot(size, 2, PANEL_ALL);
    CHECK(Says("Zig (bot)") && Says("2"), "name and rounds won");
    CHECK(Says("4") && Says("5") && Says("1"), "what he has");
    CHECK(Says("4") && Says("4")->up == 6 && Says("5") && !Says("5")->up,
          "his new bomb's number jumps");
    CHECK_EQ(Number(PANEL_DOT, 0), HUD_MARKS - 1, "a dot for each not held");
    CHECK_EQ(Number(PANEL_CELL, UIS_MARK), 1, "and the one that is");
    CHECK(!Says("Out") && !Says("Left"), "he plays");
    CHECK_EQ(Panel_Due(size, 2, PANEL_ALL, &share), 1, "all: his share");
    for (i = 0; i < count; i++) CHECK(Inside(&list[i], &share), "in it");
    Slot(size, 2, PANEL_MARK(0) | PANEL_COUNT(ART_POWER_BOMB));
    CHECK_EQ(Number(PANEL_CLEAR, 0), 2, "only what changed");
    CHECK(count == 4 && Says("4"), "a dot and a number");
    CHECK_EQ(Panel_Due(size, 2, PANEL_MARK(0) | PANEL_COUNT(ART_POWER_BOMB),
                       due), 2, "two places to show");
    for (i = 0; i < count; i++)
        CHECK(Inside(&list[i], &due[0]) || Inside(&list[i], &due[1]),
              "and nothing drawn beside them");
    CHECK_EQ(Panel_Due(size, 2, 0, due), 0, "nothing due, nothing to show");
    s->pop = 1;
    Slot(size, 2, PANEL_MARK(0));
    CHECK_EQ(Number(PANEL_GLOW, 0), 1, "lit while it is won or lost");
    s->alive = 0;
    Slot(size, 2, PANEL_TOP);
    CHECK(Says("Out") && Number(PANEL_CELL, UIS_CROSS) == 1, "he is out");
    CHECK_EQ(Number(PANEL_DOT, 0), 0, "and holds nothing");
    s->left = 1;
    Slot(size, 2, PANEL_TOP);
    CHECK(Says("Left") && !Number(PANEL_CELL, UIS_CROSS), "gone is not dead");
}

int main(void)
{
    TestHeader(LAY_SE);
    TestHeader(LAY_COLOUR);
    TestSlot(LAY_SE);
    TestSlot(LAY_COLOUR);
    return TEST_RESULT();
}
