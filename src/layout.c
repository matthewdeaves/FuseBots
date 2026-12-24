/*
 * layout.c -- uiplaces.def as a table (layout.h).  Numbers only: no drawing,
 * no platform, so that a host test can hold every one of them to the window.
 */
#include "layout.h"

/* text's h is 0 */
typedef struct {
    signed char align, size;
    short at[LAY_SIZES][4];
} Entry;

#define L UI_LEFT
#define C UI_CENTRE
#define R UI_RIGHT
#define S UI_SMALL
#define U UI_STRONG
#define N UI_NORMAL
#define B UI_BIG
#define H LAY_HEAD

static const Entry kPlace[UI_PLACES] = {
#define UI_BOX(n, a, b, c, d, e, f, g, h) \
    { 0, 0, { { a, b, c, d }, { e, f, g, h } } },
#define UI_TEXT(n, al, sz, a, b, c, d, e, f) \
    { al, sz, { { a, b, c, 0 }, { d, e, f, 0 } } },
#define UI_SHEET(n, f, c, r, sw, sh, sc, how, cw, ch, cc, gr)
#include "uiplaces.def"
#undef UI_BOX
#undef UI_TEXT
#undef UI_SHEET
};

static const LaySheet kSheet[UIS_SHEETS][LAY_SIZES] = {
#define UI_BOX(n, a, b, c, d, e, f, g, h)
#define UI_TEXT(n, al, sz, a, b, c, d, e, f)
#define UI_SHEET(n, f, c, r, sw, sh, sc, how, cw, ch, cc, gr) \
    { { sw, sh, sc, c, r }, { cw, ch, cc, c, r } },
#include "uiplaces.def"
#undef UI_BOX
#undef UI_TEXT
#undef UI_SHEET
};

void Layout_Sheet(short size, short sheet, LaySheet *out)
{
    *out = kSheet[sheet][size];
}

void Layout_At(short size, short id, short dx, short dy, LayPlace *out)
{
    const Entry *e = &kPlace[id];
    const short *at = e->at[size];

    out->x = (short)(at[0] + dx);
    out->y = (short)(at[1] + dy);
    out->w = at[2];
    out->h = at[3];
    out->align = (short)e->align;
    out->size = (short)e->size;
}

void Layout_Get(short size, short id, LayPlace *out)
{
    Layout_At(size, id, 0, 0, out);
}

void Layout_Row(short size, short row, LayPlace *out)
{
    /* row -> its column's first drawer, and how many down it */
    static const short kColumn[ROWS] = { UI_LOBBY_LEFT, UI_LOBBY_LEFT,
        UI_LOBBY_LEFT, UI_LOBBY_MAP, UI_LOBBY_READY, UI_LOBBY_RIGHT,
        UI_LOBBY_RIGHT, UI_LOBBY_RIGHT };
    static const short kDown[ROWS] = { 0, 1, 2, 0, 0, 0, 1, 2 };
    short step = kPlace[UI_LOBBY_DOWN].at[size][1];

    Layout_At(size, kColumn[row], 0, (short)(kDown[row] * step), out);
}

short Layout_Column(short size, short i, short n)
{
    short w = (short)(size == LAY_SE ? LAY_SE_W : LAY_COLOUR_W);
    short step = kPlace[UI_CARD_STEP].at[size][0];

    return (short)(w / 2 - (n - 1) * step / 2 + i * step);
}
