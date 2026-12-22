/*
 * frameplan.c -- See frameplan.h.
 */
#include "frameplan.h"
#include <string.h>

typedef struct { short c0, r0, c1, r1; } Span;

/* The tiles a rectangle of field pixels touches; FALSE when it is outside. */
static int Tiles(const FramePlan *p, short l, short t, short r, short b,
                 Span *s)
{
    if (p->tile <= 0 || r <= 0 || b <= 0 || r <= l || b <= t) return 0;
    s->c0 = (short)(l > 0 ? l / p->tile : 0);
    s->r0 = (short)(t > 0 ? t / p->tile : 0);
    s->c1 = (short)((r - 1) / p->tile);
    s->r1 = (short)((b - 1) / p->tile);
    if (s->c1 >= p->cols) s->c1 = (short)(p->cols - 1);
    if (s->r1 >= p->rows) s->r1 = (short)(p->rows - 1);
    return s->c0 <= s->c1 && s->r0 <= s->r1;
}

static int SpriteTiles(const FramePlan *p, const PlanSprite *q, Span *s)
{
    return Tiles(p, q->x, q->y, (short)(q->x + q->w), (short)(q->y + q->h), s);
}

static void MarkSpan(FramePlan *p, const Span *s)
{
    short c, r;

    for (r = s->r0; r <= s->r1; r++)
        for (c = s->c0; c <= s->c1; c++) p->dirty[r][c] = 1;
}

static int SpanDirty(const FramePlan *p, const Span *s)
{
    short c, r;

    for (r = s->r0; r <= s->r1; r++)
        for (c = s->c0; c <= s->c1; c++)
            if (p->dirty[r][c]) return 1;
    return 0;
}

static void MarkSprite(FramePlan *p, const PlanSprite *q)
{
    Span s;

    if (SpriteTiles(p, q, &s)) MarkSpan(p, &s);
}

void Plan_Reset(FramePlan *p)
{
    memset(p->dirty, 1, sizeof(p->dirty));
    memset(p->over, 0, sizeof(p->over));
    p->count = 0;
    p->prevCount = 0;
    p->hudValid = 0;
    p->fullPresent = 1;
}

void Plan_MarkArea(FramePlan *p, short l, short t, short r, short b)
{
    Span s;
    short c, row;

    if (!Tiles(p, l, t, r, b, &s)) return;
    MarkSpan(p, &s);
    for (row = s.r0; row <= s.r1; row++)
        for (c = s.c0; c <= s.c1; c++) p->over[row][c] = 1;
}

void Plan_Cover(FramePlan *p)
{
    Plan_MarkArea(p, 0, 0, (short)(p->cols * p->tile),
                  (short)(p->rows * p->tile));
    p->hudValid = 0;
    p->fullPresent = 1;
}

void Plan_Begin(FramePlan *p)
{
    short c, r;

    for (r = 0; r < p->rows; r++)
        for (c = 0; c < p->cols; c++) p->dirty[r][c] |= p->over[r][c];
    memset(p->over, 0, sizeof(p->over));
    p->count = 0;
}

void Plan_Add(FramePlan *p, short which, short col, short row, short x,
              short y, short w, short h)
{
    PlanSprite *q;

    if (p->count >= PLAN_SPRITES) return;
    q = &p->list[p->now][p->count++];
    q->x = x;
    q->y = y;
    q->w = (unsigned char)w;
    q->h = (unsigned char)h;
    q->which = (unsigned char)which;
    q->col = (unsigned char)col;
    q->row = (unsigned char)row;
}

static int Same(const PlanSprite *a, const PlanSprite *b)
{
    return a->x == b->x && a->y == b->y && a->col == b->col
        && a->row == b->row && a->which == b->which
        && a->w == b->w && a->h == b->h;
}

void Plan_Resolve(FramePlan *p)
{
    const PlanSprite *cur = p->list[p->now];
    const PlanSprite *prev = p->list[p->now ^ 1];
    short i, j, next = 0;   /* first of last frame's not yet paired */
    int again;
    Span s;

    /* pair with last frame's, keeping the order, so that two that swapped
     * places in it count as changed */
    for (i = 0; i < p->count; i++) {
        for (j = next; j < p->prevCount && !Same(&cur[i], &prev[j]); j++) {
        }
        if (j < p->prevCount) {
            while (next < j) MarkSprite(p, &prev[next++]);      /* gone */
            next++;
            p->draw[i] = 0;
        } else {
            MarkSprite(p, &cur[i]);                             /* new */
            p->draw[i] = 1;
        }
    }
    while (next < p->prevCount) MarkSprite(p, &prev[next++]);

    /* whatever stands on a tile to be restored is drawn again, and so its
     * own tiles are restored too */
    do {
        again = 0;
        for (i = 0; i < p->count; i++) {
            if (p->draw[i] || !SpriteTiles(p, &cur[i], &s)
                || !SpanDirty(p, &s)) continue;
            p->draw[i] = 1;
            MarkSpan(p, &s);
            again = 1;
        }
    } while (again);
}

const PlanSprite *Plan_Sprites(const FramePlan *p)
{
    return p->list[p->now];
}

void Plan_End(FramePlan *p)
{
    memset(p->dirty, 0, sizeof(p->dirty));
    p->prevCount = p->count;
    p->count = 0;
    p->now ^= 1;
}
