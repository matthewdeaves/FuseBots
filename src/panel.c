/*
 * panel.c -- What the side panel shows.  See panel.h.
 */
#include "panel.h"
#include "artdefs.h"
#include "text.h"
#include <string.h>

#define MARK_MUTE 9             /* rows of the sheet of marks */
#define SIGN_CUP  5             /* the rounds-won sign among the signs */
#define HURRY     30            /* seconds left from which the clock warns */

/* The list being made: for whom, and how far down the slot is. */
static PanelDraw gDraw;
static short gSize, gTop;

#define ON_SE (gSize == LAY_SE)

/* The next item, to be handed over with gDraw. */
static PanelItem *Next(PanelKind kind, short id, short dx, short look,
                       short ink)
{
    static PanelItem item;

    item.kind = kind;
    item.look = look;
    item.ink = ink;
    item.sheet = item.up = 0;
    item.text = 0;
    Layout_At(gSize, id, dx, gTop, &item.at);
    return &item;
}

static void Item(PanelKind kind, short id, short dx, short look, short ink)
{
    gDraw(Next(kind, id, dx, look, ink));
}

static void Cell(short id, short dx, short sheet, short look, short ink)
{
    PanelItem *item = Next(PANEL_CELL, id, dx, look, ink);

    item->sheet = sheet;
    gDraw(item);
}

static void Words(short id, short dx, short up, const char *text, short ink)
{
    PanelItem *item = Next(PANEL_WORDS, id, dx, 0, ink);

    item->up = up;
    item->text = text;
    if (id == UI_HUD_CLOCK && !ON_SE) item->at.size = UI_BIG;
    gDraw(item);
}

/* What is written plainly: white on the 1-bit panel, or as it says. */
#define PLAIN(ink) ((short)((ON_SE ? UI_WHITE : (ink)) | UI_PLAIN))

static void Number(short value, char *out)
{
    char tmp[8];
    short n = 0, i = 0;

    if (value < 0) value = 0;
    do {
        tmp[n++] = (char)('0' + value % 10);
        value = (short)(value / 10);
    } while (value != 0 && n < 7);
    while (n > 0) out[i++] = tmp[--n];
    out[i] = 0;
}

/* The clock has run out and the walls are closing, or rest before they take
 * the middle. */
static void SuddenDeath(short secondsLeft)
{
    char line[20];

    Text_Put(ROOM(line), "SUDDEN DEATH");
    if (secondsLeft < -1) {
        Text_Put(ROOM(line), "MIDDLE IN ");
        Number((short)(-1 - secondsLeft), line + 10);
    }
    Words(UI_HUD_SUDDEN, 0, 0, line,
          (short)(ON_SE ? UI_WHITE | UI_PLAIN : UI_WARN));
}

static void Clock(short secondsLeft)
{
    char line[12];
    short n, rest;

    if (secondsLeft < 0) {
        SuddenDeath(secondsLeft);
        return;
    }
    Number((short)(secondsLeft / 60), line);
    n = (short)strlen(line);
    rest = (short)(secondsLeft % 60);
    line[n++] = ':';
    line[n++] = (char)('0' + rest / 10);
    line[n++] = (char)('0' + rest % 10);
    line[n] = 0;
    Words(UI_HUD_CLOCK, 0, 0, line,
          (short)(secondsLeft <= HURRY ? UI_WARN : UI_WHITE));
}

void Panel_Header(short size, const HudState *hud, int parts, PanelDraw draw)
{
    gDraw = draw;
    gSize = size;
    gTop = 0;
    if (parts & PANEL_ALL) {
        Item(PANEL_FRAME, UI_HUD_HEADER, 0, (short)(hud->ask ? 1 : 0), 0);
        Words(UI_HUD_TITLE, 0, 0, hud->title,
              PLAIN(hud->ask ? UI_ACCENT : UI_WHITE));
        Words(UI_HUD_NOTE, 0, 0, hud->note,
              PLAIN(hud->ask ? UI_WHITE : UI_DIM));
    } else {
        Item(PANEL_CLEAR, UI_HUD_CLOCK_CALM, 0, 0, 0);
    }
    Clock(hud->secondsLeft);
    if (hud->muted && !hud->ask)        /* beside the clock */
        Cell(UI_HUD_MUTE, 0, UIS_MARK, MARK_MUTE, UI_INK_WHITE);
}

/* ==== A player's share ==== */

/* How far right of the first the i-th of a row stands. */
static short Across(short stepId, short i)
{
    LayPlace step;

    Layout_Get(gSize, stepId, &step);
    return (short)(i * step.x);
}

/* Held is its mark, not held a dot; lit behind while it is won or lost. */
static void Mark(const HudSlot *s, short i)
{
    short dx = Across(UI_HUD_MARK_STEP, i);
    int lit = i == 0 && s->pop > 0;
    short ink = (short)(lit ? UI_INK_BLACK : UI_INK_WHITE);

    if (lit) Item(PANEL_GLOW, UI_HUD_MARK, dx, 0, 0);
    if (s->marks & (HUD_MARK_SHIELD << i))
        Cell(UI_HUD_MARK, dx, UIS_MARK, i, ink);
    else
        Item(PANEL_DOT, UI_HUD_MARK, dx, 0, ink);
}

/* The marks that changed alone, on a Mac SE: in a fight they do so far more
 * often than the name, trophy and portrait, which take much longer. */
static void MarksAlone(const HudSlot *s, int parts)
{
    short i;

    for (i = 0; i < HUD_MARKS; i++) {
        if (!(parts & PANEL_MARK(i))) continue;
        Item(PANEL_CLEAR, UI_HUD_MARK, Across(UI_HUD_MARK_STEP, i), 0, 0);
        Mark(s, i);
    }
}

/* Face, name, trophy and marks. */
static void Top(const HudSlot *s)
{
    char num[8];
    short i, own = (short)(s->colour & 3);

    Item(PANEL_ICON, UI_HUD_FACE, 0, own, 0);
    Words(UI_HUD_NAME, 0, 0, s->name, PLAIN(s->alive ? UI_P0 + own : UI_DIM));
    Number(s->score, num);
    Words(UI_HUD_WINS, 0, 0, num, PLAIN(UI_ACCENT));
    if (ON_SE) Item(PANEL_ICON, UI_HUD_CUP, 0, ART_ICON_TROPHY, 0);
    else Cell(UI_HUD_CUP, 0, UIS_SIGN, SIGN_CUP, UI_INK_BLACK);
    if (s->alive) {
        for (i = 0; i < HUD_MARKS; i++) Mark(s, i);
        return;
    }
    if (!s->left)                       /* gone is not dead: no cross */
        Cell(UI_HUD_FACE, 0, UIS_CROSS, 0, UI_INK_WHITE);
    Words(UI_HUD_GONE, 0, 0, s->left ? "Left" : "Out", PLAIN(UI_WARN));
}

/* Flame, bomb, speed: the icons' order is the sheet's, HudSlot.lift's is
 * bombs, range, speed. */
static void Counts(const HudSlot *s, int parts)
{
    static const unsigned char kLiftOf[ART_POWER_SPEED + 1] = { 1, 0, 2 };
    char num[8];
    short i, dx;

    for (i = 0; i <= ART_POWER_SPEED; i++) {
        dx = Across(UI_HUD_POWER_STEP, i);
        if (parts & PANEL_ALL) Item(PANEL_POWER, UI_HUD_POWER, dx, i, 0);
        else if (parts & PANEL_COUNT(i))
            Item(PANEL_CLEAR, UI_HUD_COUNT_CALM, dx, 0, 0);
        else continue;
        Number(i == ART_POWER_BOMB ? s->bombs
                   : i == ART_POWER_FLAME ? s->range : s->speed, num);
        Words(UI_HUD_COUNT, dx, s->lift[kLiftOf[i]], num, UI_WHITE | UI_PLAIN);
    }
}

void Panel_Slot(short size, const HudState *hud, short slot, int parts,
                PanelDraw draw)
{
    const HudSlot *s = &hud->slot[slot];
    LayPlace first;

    Layout_Get(size, UI_HUD_SLOT, &first);
    gDraw = draw;
    gSize = size;
    gTop = (short)(slot * first.h);     /* the frame's place has the rest */
    if (parts & PANEL_ALL) Item(PANEL_FRAME, UI_HUD_SLOT, 0, 2, 0);
    gTop = (short)(gTop + first.y);
    if (!s->active) return;             /* a free seat: its card alone */
    if (parts & PANEL_TOP) Item(PANEL_CLEAR, UI_HUD_SLOT_TOP, 0, 0, 0);
    if (parts & (PANEL_ALL | PANEL_TOP)) Top(s);
    else if (parts & PANEL_MARKS) MarksAlone(s, parts);
    Counts(s, parts);
}

short Panel_Due(short size, short slot, int parts, LayPlace *at)
{
    LayPlace first;
    short i, n = 0, top;

    if (!parts) return 0;
    gSize = size;
    if (slot == PANEL_HEAD) {
        Layout_Get(size, parts & PANEL_ALL ? UI_HUD_HEADER : UI_HUD_CLOCK_CALM,
                   at);
        return 1;
    }
    Layout_Get(size, UI_HUD_SLOT, &first);
    top = (short)(slot * first.h);
    if (parts & PANEL_ALL) {
        Layout_At(size, UI_HUD_SLOT, 0, top, at);
        return 1;
    }
    top = (short)(top + first.y);
    if (parts & PANEL_TOP) Layout_At(size, UI_HUD_SLOT_TOP, 0, top, &at[n++]);
    for (i = 0; parts & PANEL_MARKS && i < HUD_MARKS; i++)
        if (parts & PANEL_MARK(i))
            Layout_At(size, UI_HUD_MARK, Across(UI_HUD_MARK_STEP, i), top,
                      &at[n++]);
    for (i = 0; i <= ART_POWER_SPEED; i++)
        if (parts & PANEL_COUNT(i))
            Layout_At(size, UI_HUD_COUNT_CALM, Across(UI_HUD_POWER_STEP, i),
                      top, &at[n++]);
    return n;
}
