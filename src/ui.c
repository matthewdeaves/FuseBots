/*
 * ui.c -- The menus' pieces and words at the places of layout.h (ui.h).
 */
#include "ui.h"
#include "screens.h"
#include <gk_text.h>
#include "core.h"
#include <string.h>

short Ui_Size(void)
{
    return (short)(gGame.isMacSE ? LAY_SE : LAY_COLOUR);
}

short Ui_Scaled(short v)
{
    return (short)(gGame.winWidth >= LAY_COLOUR_W * 2 ? v * 2 : v);
}

void Ui_Place(short id, short dx, short dy, LayPlace *p)
{
    Layout_At(Ui_Size(), id, dx, dy, p);
    p->x = Ui_Scaled(p->x);
    p->y = Ui_Scaled(p->y);
    p->w = Ui_Scaled(p->w);
    p->h = Ui_Scaled(p->h);
}

/* a number of the table's, in the window's pixels */
static void Sheet(short sheet, LaySheet *s)
{
    Layout_Sheet(Ui_Size(), sheet, s);
    s->cw = Ui_Scaled(s->cw);
    s->ch = Ui_Scaled(s->ch);
    s->corner = Ui_Scaled(s->corner);
}

/* A w x h piece of a sheet at (sx, sy), for the next Renderer_UiPart. */
static const UiRect *Cut(short sx, short sy, short w, short h)
{
    static UiRect part;

    part.left = sx;
    part.top = sy;
    part.right = (short)(sx + w);
    part.bottom = (short)(sy + h);
    return &part;
}

int Ui_Cell(short sheet, short col, short row, short x, short y, short ink)
{
    LaySheet s;

    Sheet(sheet, &s);
    return Renderer_UiPart(sheet, Cut((short)(col * s.cw), (short)(row * s.ch),
                                      s.cw, s.ch), x, y, ink);
}

void Ui_Piece(short id, short dx, short dy, short sheet, short col,
              short row, short ink)
{
    LayPlace p;

    Ui_Place(id, dx, dy, &p);
    Ui_Cell(sheet, col, row, p.x, p.y, ink);
}

/* Across one line of a frame's three: the left corner, the middle repeated,
 * the right corner. */
static void Strip(short sheet, const LaySheet *s, short sy, short h, short x,
                  short y, short w)
{
    short c = s->corner, mid = (short)(s->cw - 2 * c);
    short at, n;

    Renderer_UiPart(sheet, Cut(0, sy, c, h), x, y, UI_INK_BLACK);
    for (at = c; at < w - c; at = (short)(at + n)) {
        n = (short)(w - c - at < mid ? w - c - at : mid);
        Renderer_UiPart(sheet, Cut(c, sy, n, h), (short)(x + at), y,
                        UI_INK_BLACK);
    }
    Renderer_UiPart(sheet, Cut((short)(s->cw - c), sy, c, h),
                    (short)(x + w - c), y, UI_INK_BLACK);
}

/* The same frame with one tile of each edge and of the middle drawn and the
 * rest copied from it: a Mac SE takes a fifth of the time. */
static void Tiled(short sheet, const LaySheet *s, short top, short x, short y,
                  short w, short h)
{
    short c = s->corner, across = (short)(w - 2 * c), down = (short)(h - 2 * c);
    short mw = (short)(s->cw - 2 * c), mh = (short)(s->ch - 2 * c);
    short sr = (short)(s->cw - c), sb = (short)(top + s->ch - c);
    short rx = (short)(x + w - c), by = (short)(y + h - c);
    short cx = (short)(x + c), cy = (short)(y + c);

    if (mw > across) mw = across;
    if (mh > down) mh = down;
    Renderer_UiPart(sheet, Cut(sr, top, c, c), rx, y, UI_INK_BLACK);
    Renderer_UiPart(sheet, Cut(0, sb, c, c), x, by, UI_INK_BLACK);
    Renderer_UiPart(sheet, Cut(sr, sb, c, c), rx, by, UI_INK_BLACK);
    Renderer_UiPart(sheet, Cut(c, top, mw, c), cx, y, UI_INK_BLACK);
    Renderer_UiRepeat(cx, y, mw, c, across, c);
    Renderer_UiPart(sheet, Cut(c, sb, mw, c), cx, by, UI_INK_BLACK);
    Renderer_UiRepeat(cx, by, mw, c, across, c);
    Renderer_UiPart(sheet, Cut(0, (short)(top + c), c, mh), x, cy,
                    UI_INK_BLACK);
    Renderer_UiRepeat(x, cy, c, mh, c, down);
    Renderer_UiPart(sheet, Cut(sr, (short)(top + c), c, mh), rx, cy,
                    UI_INK_BLACK);
    Renderer_UiRepeat(rx, cy, c, mh, c, down);
    Renderer_UiPart(sheet, Cut(c, (short)(top + c), mw, mh), cx, cy,
                    UI_INK_BLACK);
    Renderer_UiRepeat(cx, cy, mw, mh, across, down);
}

short Ui_Ink(short state)
{
    if (state == UI_BTN_PRESSED ||
        (state == UI_BTN_OFF && Ui_Size() == LAY_SE))
        return UI_WHITE | UI_PLAIN;
    return UI_INK;
}

/* Without its picture a piece is an outline on black: where black words go on
 * it, the face is painted white so they can still be read. */
static void PlainFrame(short sheet, short row, short x, short y, short w,
                       short h)
{
    int light = sheet == UIS_BUTTON || sheet == UIS_DRAWER ||
                sheet == UIS_PLATE || sheet == UIS_KEY || sheet == UIS_VALUE;

    Renderer_DrawBox(UI_BOX_FRAME, x, y, w, h, row);
    if (light && Ui_Ink(row) == UI_INK)
        Renderer_DrawPaper((short)(x + 3), (short)(y + 3), (short)(w - 6),
                           (short)(h - 6), UI_WHITE);
}

void Ui_Frame(short sheet, short row, short x, short y, short w, short h)
{
    LaySheet s;
    short c, mid, top, at, n;

    if (Renderer_Untouched(x, y, w, h)) return;
    Sheet(sheet, &s);
    c = s.corner;
    mid = (short)(s.ch - 2 * c);
    top = (short)(row * s.ch);
    if (!Renderer_UiPart(sheet, Cut(0, top, c, c), x, y, UI_INK_BLACK)) {
        PlainFrame(sheet, row, x, y, w, h);
        return;
    }
    if (w > 2 * c && h > 2 * c && Renderer_UiRepeats(sheet)) {
        Tiled(sheet, &s, top, x, y, w, h);
        return;
    }
    Strip(sheet, &s, top, c, x, y, w);
    for (at = c; at < h - c; at = (short)(at + n)) {
        n = (short)(h - c - at < mid ? h - c - at : mid);
        Strip(sheet, &s, (short)(top + c), n, x, (short)(y + at), w);
    }
    Strip(sheet, &s, (short)(top + s.ch - c), c, x, (short)(y + h - c), w);
}

void Ui_Box(short id, short dx, short dy, short sheet, short row)
{
    LayPlace p;

    Ui_Place(id, dx, dy, &p);
    Ui_Frame(sheet, row, p.x, p.y, p.w, p.h);
}

void Ui_Button(short hit, short id, short dx, short dy, short state)
{
    LayPlace p;

    Ui_Place(id, dx, dy, &p);
    Screens_AddHit(hit, p.x, p.y, p.w, p.h);
    Ui_Frame(UIS_BUTTON, state, p.x, p.y, p.w, p.h);
}

short Ui_SparkBeat(void)
{
    return (short)(gC->now >> 4 & 1);
}

void Ui_SparkRect(const LayPlace *chosen, UiRect *out)
{
    int se = Ui_Size() == LAY_SE;

    out->left = (short)(chosen->x - Ui_Scaled((short)(se ? 9 : 10)));
    out->top = (short)(chosen->y + chosen->h / 2 -
                       Ui_Scaled((short)(se ? 9 : 12)));
    out->right = (short)(out->left + Ui_Scaled((short)(se ? 19 : 24)));
    out->bottom = (short)(out->top + Ui_Scaled((short)(se ? 18 : 24)));
}

void Ui_Spark(const LayPlace *chosen)
{
    UiRect at;

    Ui_SparkRect(chosen, &at);
    Ui_Cell(UIS_SPARK, 0, Ui_SparkBeat(), at.left, at.top, UI_INK_BLACK);
}

/* It hangs in the wind: slices of it a little up and down, one after the
 * other. */
void Ui_Hang(short id, short sheet)
{
    static const signed char kLift[8] = { 0, 1, 2, 2, 1, 0, -1, -1 };
    LaySheet s;
    LayPlace p;
    short x, n;

    Ui_Place(id, 0, 0, &p);
    Sheet(sheet, &s);
    for (x = 0; x < s.cw; x = (short)(x + n)) {
        n = (short)(s.cw / 64);
        Renderer_UiPart(sheet, Cut(x, 0, n, s.ch), (short)(p.x + x),
                        (short)(p.y + kLift[(gC->now / 6 + x / n / 2) & 7]),
                        UI_INK_BLACK);
    }
}

void Ui_Arrow(short x, short y, short n, int left, short ink)
{
    short one = Ui_Scaled(1), i, high;

    for (i = 0; i < n; i++) {
        high = (short)(2 * (left ? i : n - 1 - i) + 1);
        Renderer_DrawPaper((short)(x + i * one),
                           (short)(y - high / 2 * one), one,
                           (short)(high * one), (short)(ink & ~UI_PLAIN));
    }
}

void Ui_Arrows(short id, short dx, short dy, short ink)
{
    LayPlace p;
    short one = Ui_Scaled(1), mid;

    Ui_Place(id, dx, dy, &p);
    mid = (short)(p.y + p.h / 2);
    Ui_Arrow(p.x, mid, UI_ARROW, TRUE, ink);
    Ui_Arrow((short)(p.x + p.w - UI_ARROW * one), mid, UI_ARROW, FALSE, ink);
}

/* ---- the heading letters ---- */

static const char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!():'-.,";

/* 1 and how far its drawing reaches, or 0 until measured */
static unsigned char gInk[sizeof(kLetters) - 1];

/* Writes `text` from x, or only measures it; returns its width, 0 if there is
 * no sheet. */
static short Letters(short x, short y, const char *text, int draw)
{
    LaySheet s;
    short at = 0, gap = Ui_Scaled(1), w, i;
    const char *found;

    Sheet(UIS_LETTERS, &s);
    for (; *text != '\0'; text++) {
        found = strchr(kLetters, *text);
        if (found == NULL) {
            at = (short)(at + s.cw / 3 + gap);
            continue;
        }
        i = (short)(found - kLetters);
        if (!gInk[i]) {
            w = Renderer_UiInkWidth(UIS_LETTERS, (short)(i % s.cols * s.cw),
                                    (short)(i / s.cols * s.ch), s.cw, s.ch);
            if (w == 0) return 0;
            gInk[i] = (unsigned char)(w + 1);
        }
        if (draw && !Ui_Cell(UIS_LETTERS, (short)(i % s.cols),
                             (short)(i / s.cols), (short)(x + at), y,
                             UI_INK_WHITE)) return 0;
        at = (short)(at + gInk[i] - 1 + gap);
    }
    return (short)(at - gap);
}

short Ui_HeadWidth(const char *text)
{
    short w = Letters(0, 0, text, 0);

    return w ? w : Renderer_TextWidth(text, UI_NORMAL);
}

void Ui_Head(short x, short y, const char *text)
{
    LaySheet s;
    short w;

    Sheet(UIS_LETTERS, &s);
    if (Renderer_Untouched(0, y, gGame.winWidth, s.ch)) return;
    w = Letters(0, 0, text, 0);
    /* their widths are known for good, the sheet may not have come back */
    if (!w || !Letters((short)(x - w / 2), y, text, 1))
        Renderer_DrawText(x, y, text, UI_NORMAL, UI_CENTRE, UI_WHITE);
}

short gUiTooWide;

static void Words(short id, short dx, short dy, const char *text, short colour,
                  int whole)
{
    LayPlace p;
    char cut[UI_WORDS_MAX];
    size_t n;

    Ui_Place(id, dx, dy, &p);
    /* however it is aligned, and with its outline */
    if (p.size != LAY_HEAD &&
        Renderer_Untouched((short)(p.x - p.w - 2), (short)(p.y - 2),
                           (short)(2 * p.w + 4),
                           (short)(Renderer_LineHeight(p.size) + 4))) return;
    GkText_Copy(GK_FIELD(cut), text);
    n = strlen(cut);
    if (p.size == LAY_HEAD) {   /* all centred, on signs that fit them */
        Ui_Head(p.x, p.y, cut);
        return;
    }
    if (Renderer_TextWidth(cut, p.size) > p.w && whole) gUiTooWide++;
    while (n > 3 && Renderer_TextWidth(cut, p.size) > p.w) cut[--n] = '\0';
    Renderer_DrawText(p.x, p.y, cut, p.size, p.align, colour);
}

void Ui_Words(short id, short dx, short dy, const char *text, short colour)
{
    Words(id, dx, dy, text, colour, 1);
}

void Ui_Name(short id, short dx, short dy, const char *name, short colour)
{
    Words(id, dx, dy, name, colour, 0);
}

static void Cap(short x, short y, short w, short h, const char *word)
{
    if (Renderer_Untouched(x, y, w, h)) return;
    Ui_Frame(UIS_KEY, 0, x, y, w, h);
    Renderer_DrawText((short)(x + w / 2),
                      (short)(y + Ui_Scaled((short)(Ui_Size() == LAY_SE
                                                        ? 1 : -1))),
                      word, UI_SMALL, UI_CENTRE, UI_INK);
}

void Ui_Cap(short id, const char *word)
{
    LayPlace p;

    Ui_Place(id, 0, 0, &p);
    Cap(p.x, p.y, p.w, p.h, word);
}

/* A cap is its word and this; then the gaps to its words and to the next. */
#define CAP_PAD 12

/* What a key and its words take of the row, and the gap after them. */
static short KeyWidth(const UiKey *k, int se, short *after)
{
    short w = 0, n;

    *after = 0;
    if (k->cap[0] != '\0') {
        w = (short)(Renderer_TextWidth(k->cap, UI_SMALL) +
                    Ui_Scaled(CAP_PAD));
        *after = Ui_Scaled((short)(se ? 4 : 6));
    }
    if (k->words[0] != '\0') {
        n = (short)strlen(k->words);
        w = (short)(w + *after + Renderer_TextWidth(k->words, UI_SMALL));
        *after = Ui_Scaled((short)(k->words[n - 1] == ':' ? (se ? 4 : 6)
                                                         : (se ? 16 : 20)));
    }
    return w;
}

void Ui_Keys(short id, const UiKey *keys, short n)
{
    int se = Ui_Size() == LAY_SE;
    short high = Ui_Scaled((short)(se ? 14 : 18));
    short wide = 0, after = 0, x, i, w, cap, ty;
    LayPlace p;

    Ui_Place(id, 0, 0, &p);
    for (i = 0; i < n; i++) {
        wide = (short)(wide + after);
        wide = (short)(wide + KeyWidth(&keys[i], se, &after));
    }
    x = (short)(p.x - wide / 2);
    ty = (short)(p.y + Ui_Scaled((short)(se ? 1 : -1)));
    for (i = 0; i < n; i++) {
        w = KeyWidth(&keys[i], se, &after);
        if (keys[i].hit != HIT_NONE)
            Screens_AddHit(keys[i].hit, x, p.y, w, high);
        cap = 0;
        if (keys[i].cap[0] != '\0') {
            cap = (short)(Renderer_TextWidth(keys[i].cap, UI_SMALL) +
                          Ui_Scaled(CAP_PAD));
            Cap(x, p.y, cap, high, keys[i].cap);
            cap = (short)(cap + Ui_Scaled((short)(se ? 4 : 6)));
        }
        if (keys[i].words[0] != '\0')
            Renderer_DrawText((short)(x + cap), ty, keys[i].words, UI_SMALL,
                              UI_LEFT, UI_WHITE | UI_PLAIN);
        x = (short)(x + w + after);
    }
}
