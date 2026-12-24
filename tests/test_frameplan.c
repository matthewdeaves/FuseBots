/*
 * test_frameplan.c -- Restoring only what changed must give the same picture
 * as drawing everything, and a covered window must repaint the side panel.
 */
#include "frameplan.h"
#include "test_util.h"
#include <stdlib.h>
#include <string.h>

#define COLS 15
#define ROWS 13
#define TILE 24
#define W (COLS * TILE)
#define H (ROWS * TILE)

#define MUST(x) CHECK(x, #x)

static FramePlan plan;
static unsigned short work[H][W], want[H][W];

/* A sprite with holes, so that drawing order shows. */
static void Paint(unsigned short pic[H][W], const PlanSprite *q)
{
    int x, y;

    for (y = 0; y < q->h; y++)
        for (x = 0; x < q->w; x++) {
            int px = q->x + x, py = q->y + y;
            if (px < 0 || py < 0 || px >= W || py >= H) continue;
            if ((x + y + q->col) % 3 == 0) continue;
            pic[py][px] = (unsigned short)(1 + q->col + 16 * q->which);
        }
}

/* Plan_Resolve written plainly, dividing and searching: the answer the faster
 * one must give. */
typedef struct { int c0, r0, c1, r1; } RefSpan;

static int RefTiles(const PlanSprite *q, RefSpan *s)
{
    int l = q->x, t = q->y, r = q->x + q->w, b = q->y + q->h;

    if (r <= 0 || b <= 0 || r <= l || b <= t) return 0;
    s->c0 = l > 0 ? l / plan.tile : 0;
    s->r0 = t > 0 ? t / plan.tile : 0;
    s->c1 = (r - 1) / plan.tile;
    s->r1 = (b - 1) / plan.tile;
    if (s->c1 >= plan.cols) s->c1 = plan.cols - 1;
    if (s->r1 >= plan.rows) s->r1 = plan.rows - 1;
    return s->c0 <= s->c1 && s->r0 <= s->r1;
}

static void RefMark(TileBits d[MAX_GRID_ROWS],
                    const PlanSprite *q)
{
    RefSpan s;
    int c, r;

    if (!RefTiles(q, &s)) return;
    for (r = s.r0; r <= s.r1; r++)
        for (c = s.c0; c <= s.c1; c++) d[r] |= (TileBits)(1 << c);
}

static int RefSame(const PlanSprite *a, const PlanSprite *b)
{
    return a->x == b->x && a->y == b->y && a->col == b->col
        && a->row == b->row && a->which == b->which && a->w == b->w
        && a->h == b->h;
}

/* The next picture of what was there, or the same thing less than a tile
 * away. */
static int RefFollows(const PlanSprite *a, const PlanSprite *b)
{
    if (RefSame(a, b)) return 0;
    if (a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h) return 1;
    return a->which == b->which && abs(a->x - b->x) < plan.tile
        && abs(a->y - b->y) < plan.tile;
}

static void RefResolve(TileBits d[MAX_GRID_ROWS],
                       unsigned char *draw)
{
    const PlanSprite *cur = plan.list[plan.now];
    const PlanSprite *prev = plan.list[plan.now ^ 1];
    int i, j, c, r, again, dirty, next = 0;
    RefSpan s;

    for (i = 0; i < plan.count; i++) {
        j = next;
        if (j < plan.prevCount && RefFollows(&cur[i], &prev[j])) {
            RefMark(d, &prev[next++]);
            RefMark(d, &cur[i]);
            draw[i] = 1;
            continue;
        }
        while (j < plan.prevCount && !RefSame(&cur[i], &prev[j])) j++;
        if (j < plan.prevCount) {
            while (next < j) RefMark(d, &prev[next++]);
            next++;
            draw[i] = 0;
        } else {
            RefMark(d, &cur[i]);
            draw[i] = 1;
        }
    }
    while (next < plan.prevCount) RefMark(d, &prev[next++]);
    do {
        again = 0;
        for (i = 0; i < plan.count; i++) {
            if (draw[i] || !RefTiles(&cur[i], &s)) continue;
            dirty = 0;
            for (r = s.r0; r <= s.r1; r++)
                for (c = s.c0; c <= s.c1; c++) dirty |= d[r] >> c & 1;
            if (!dirty) continue;
            draw[i] = 1;
            RefMark(d, &cur[i]);
            again = 1;
        }
    } while (again);
}

static void Resolve(void)
{
    static TileBits d[MAX_GRID_ROWS];
    static unsigned char draw[PLAN_SPRITES];

    memcpy(d, plan.dirty, sizeof(d));
    RefResolve(d, draw);
    Plan_Resolve(&plan);
    MUST(memcmp(d, plan.dirty, sizeof(d)) == 0);
    MUST(memcmp(draw, plan.draw, (size_t)plan.count) == 0);
}

/* A frame up to the moment it is shown. */
static void Draw(PlanSprite *s, int n, int *drawn)
{
    int i, x, y;

    Plan_Begin(&plan);
    for (i = 0; i < n; i++)
        {
            PlanSprite p;
            p.x = s[i].x;
            p.y = s[i].y;
            p.w = (unsigned char)s[i].w;
            p.h = (unsigned char)s[i].h;
            p.which = (unsigned char)s[i].which;
            p.col = (unsigned char)s[i].col;
            p.row = (unsigned char)s[i].row;
            *plan.next = p; Plan_Added(&plan);
        }
    Resolve();
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            if ((plan.dirty[y / TILE] >> (x / TILE) & 1)) work[y][x] = 0;
    *drawn = 0;
    for (i = 0; i < plan.count; i++)
        if (plan.draw[i]) {
            Paint(work, &Plan_Sprites(&plan)[i]);
            (*drawn)++;
        }
    memset(want, 0, sizeof(want));
    for (i = 0; i < n; i++) Paint(want, &s[i]);
    MUST(memcmp(work, want, sizeof(work)) == 0);
}

static void Frame(PlanSprite *s, int n, int *drawn)
{
    Draw(s, n, drawn);
    Plan_End(&plan);
}

static void Random(PlanSprite *s)
{
    memset(s, 0, sizeof(*s));
    s->x = (short)(rand() % W - 12);
    s->y = (short)(rand() % H - 18);
    s->w = TILE;
    s->h = (unsigned char)((rand() & 1) ? TILE : TILE * 3 / 2);
    s->which = (unsigned char)(rand() % 4);
    s->col = (unsigned char)(rand() % 6);
}

static void TestSame(void)
{
    static PlanSprite s[64];
    int n = 0, f, k, i, drawn;

    Plan_Reset(&plan);
    for (f = 0; f < TIMES(4000); f++) {
        for (k = rand() % 4; k > 0; k--) {
            switch (rand() % 6) {
            case 0:                                     /* appear */
                if (n < 40) {
                    i = rand() % (n + 1);
                    memmove(&s[i + 1], &s[i], (n - i) * sizeof(s[0]));
                    Random(&s[i]);
                    n++;
                }
                break;
            case 1:                                     /* go */
                if (n > 0) {
                    i = rand() % n;
                    memmove(&s[i], &s[i + 1], (n - i - 1) * sizeof(s[0]));
                    n--;
                }
                break;
            case 2:                                     /* walk */
                if (n > 0) s[rand() % n].x += (short)(rand() % 7 - 3);
                break;
            case 3:                                     /* animate */
                if (n > 0) s[rand() % n].col = (unsigned char)(rand() % 6);
                break;
            case 4:                                     /* change order */
                if (n > 1) {
                    PlanSprite t = s[0];
                    i = rand() % n;
                    s[0] = s[i];
                    s[i] = t;
                }
                break;
            default:
                break;
            }
        }
        if (rand() % 50 == 0) {     /* text over the field */
            short x = (short)(rand() % W), y = (short)(rand() % H);
            int px, py;
            Frame(s, n, &drawn);
            Plan_MarkArea(&plan, x, y, (short)(x + 90), (short)(y + 20));
            for (py = y; py < y + 20 && py < H; py++)
                for (px = x; px < x + 90 && px < W; px++) work[py][px] = 999;
        }
        Frame(s, n, &drawn);
    }
}

/* READY, 3-2-1 and GO mark only their own rectangle: with sprites moving
 * under it the window must still be what a full redraw would show. */
static void TestBanner(void)
{
    static PlanSprite s[8];
    static unsigned short window[H][W];
    int f, i, x, y, drawn, shown = 0, tiles = 0;

    for (i = 0; i < 8; i++) {
        Random(&s[i]);
        s[i].x = (short)(W / 2 - 3 * TILE + i * TILE * 3 / 4);
        s[i].y = (short)(H / 2 - TILE);
    }
    Plan_Reset(&plan);
    memset(window, 0, sizeof(window));
    for (f = 0; f < TIMES(300); f++) {
        int word = f / 60, on = word < 4;           /* the last: banner gone */
        short bw = (short)(TILE * (1 + word % 3)), bh = TILE;
        short bx = (short)((W - bw) / 2);
        short by = (short)((H - bh) / 2 - (f % 24 < 12 ? f % 12 : 0));

        for (i = 0; i < 8; i++) {
            if (f % 3 == i % 3) s[i].col = (unsigned char)(rand() % 6);
            if (i & 1) s[i].y += (short)((f / 30) & 1 ? 1 : -1);
        }
        Draw(s, 8, &drawn);
        if (on) {
            Plan_MarkArea(&plan, bx, by, (short)(bx + bw), (short)(by + bh));
            for (y = by; y < by + bh; y++)
                for (x = bx; x < bx + bw; x++)
                    if ((x + y + word) % 4) {       /* letters have holes */
                        work[y][x] = (unsigned short)(900 + word);
                        want[y][x] = work[y][x];
                    }
        }
        /* the window gets the dirty tiles only, as Renderer_EndFrame does */
        for (y = 0; y < H; y++)
            for (x = 0; x < W; x++)
                if ((plan.dirty[y / TILE] >> (x / TILE) & 1)) window[y][x] = work[y][x];
        for (y = 0; y < ROWS; y++)
            for (x = 0; x < COLS; x++) shown += plan.dirty[y] >> x & 1;
        tiles += ROWS * COLS;
        MUST(memcmp(window, want, sizeof(window)) == 0);
        Plan_End(&plan);
    }
    printf("banner: %d%% of the tiles shown (all of them before)\n",
           shown * 100 / tiles);
    MUST(shown < tiles / 2);
}

static void TestStill(void)
{
    static PlanSprite s[20];
    int i, drawn;

    Plan_Reset(&plan);
    memset(s, 0, sizeof(s));
    for (i = 0; i < 20; i++) {
        s[i].x = (short)((i % 10) * TILE);
        s[i].y = (short)((i / 10) * 3 * TILE);
        s[i].w = s[i].h = TILE;
    }
    Frame(s, 20, &drawn);
    MUST(drawn == 20);
    Frame(s, 20, &drawn);
    MUST(drawn == 0);                  /* nothing changed */
    s[3].col = 1;
    Frame(s, 20, &drawn);
    MUST(drawn == 1);
}

/* A bubble over a standing actor: each new frame redraws both, and the
 * frame after the last one leaves no trace (Frame checks the pixels). */
static void TestBubble(void)
{
    PlanSprite s[2];
    int f, drawn;

    Plan_Reset(&plan);
    Random(&s[0]);
    s[0].x = 48;
    s[0].y = 40;
    s[0].w = 24;
    s[0].h = 36;
    s[1] = s[0];
    s[1].which = (unsigned char)(s[0].which + 1);
    for (f = 0; f < 11; f++) {
        s[1].col = (unsigned char)f;
        Frame(s, 2, &drawn);
        MUST(drawn == 2);
    }
    Frame(s, 1, &drawn);        /* the bubble is gone */
    MUST(drawn == 1);
    Frame(s, 1, &drawn);
    MUST(drawn == 0);
}

/* Long lists, many alike, some off the field or empty, at each tile size. */
static void TestCrowd(int tile)
{
    static PlanSprite s[PLAN_SPRITES];
    int n = 0, f, i, k;
    PlanSprite p;

    memset(&plan, 0, sizeof(plan));
    plan.cols = COLS;
    plan.rows = ROWS;
    plan.tile = (short)tile;
    Plan_Reset(&plan);
    for (f = 0; f < TIMES(3000); f++) {
        int most = f % 500 < 50 ? PLAN_SPRITES : 60;
        for (k = rand() % 8; k >= 0; k--) {
            i = n ? rand() % n : 0;
            memset(&p, 0, sizeof(p));
            p.x = (short)(rand() % (COLS * tile + 80) - 40);
            p.y = (short)(rand() % (ROWS * tile + 80) - 40);
            p.w = (unsigned char)(rand() % 20 ? tile : 0);
            p.h = (unsigned char)(rand() % 20 ? tile * 3 / 2 : 0);
            p.col = (unsigned char)(rand() % 3);
            switch (rand() % 5) {
            case 0: if (n < most) s[n++] = p; break;
            case 1: if (n) s[n] = s[i], n += n < most - 1; break;
            case 2: if (n) s[i] = s[--n]; break;
            case 3: if (n) s[i] = p; break;
            default: if (n) s[i].col = p.col; break;
            }
        }
        if (n > most) n = most;
        Plan_Begin(&plan);
        for (i = 0; i < n; i++) {
            *plan.next = s[i];
            Plan_Added(&plan);
        }
        Resolve();
        Plan_End(&plan);
    }
}

/* A sprite that only touches the field from outside, or has no size, is on
 * none of its tiles; one a pixel further in is. */
static void TestEdges(void)
{
    static const struct { short x, y, w, h, tiles; } kAt[] = {
        { -TILE, 24, TILE, TILE, 0 }, { 24, -TILE, TILE, TILE, 0 },
        { W, 24, TILE, TILE, 0 }, { 24, H, TILE, TILE, 0 },
        { 24, 24, 0, TILE, 0 }, { 24, 24, TILE, 0, 0 },
        { 1 - TILE, 24, TILE, TILE, 1 }, { 24, 1 - TILE, TILE, TILE, 1 },
        { W - 1, 24, TILE, TILE, 1 }, { 24, H - 1, TILE, TILE, 1 },
        { 24, 24, TILE, TILE, 1 }, { 25, 25, TILE, TILE, 4 }
    };
    int i, r, c, tiles;

    for (i = 0; i < (int)(sizeof(kAt) / sizeof(kAt[0])); i++) {
        Plan_Reset(&plan);
        Plan_Begin(&plan);
        Plan_Resolve(&plan);
        Plan_End(&plan);
        Plan_Begin(&plan);
        memset(plan.next, 0, sizeof(*plan.next));
        plan.next->x = kAt[i].x;
        plan.next->y = kAt[i].y;
        plan.next->w = (unsigned char)kAt[i].w;
        plan.next->h = (unsigned char)kAt[i].h;
        Plan_Added(&plan);
        Plan_Resolve(&plan);
        for (r = tiles = 0; r < ROWS; r++)
            for (c = 0; c < COLS; c++) tiles += plan.dirty[r] >> c & 1;
        CHECK_EQ(tiles, kAt[i].tiles, "tiles under it");
        Plan_End(&plan);
    }
}

static void TestCover(void)
{
    int r, c;

    plan.hudValid = 1;
    plan.fullPresent = 0;
    Plan_Reset(&plan);
    MUST(!plan.hudValid && plan.fullPresent);
    plan.hudValid = 1;                  /* the panel was drawn and shown */
    plan.fullPresent = 0;
    Plan_Begin(&plan);
    Plan_Resolve(&plan);
    Plan_Cover(&plan);                  /* an iris step */
    MUST(!plan.hudValid);              /* so the panel is drawn again */
    MUST(plan.fullPresent);
    Plan_End(&plan);
    Plan_Begin(&plan);                  /* and the whole field with it */
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) MUST(plan.dirty[r] >> c & 1);
    Plan_Resolve(&plan);
    Plan_End(&plan);
    Plan_Begin(&plan);
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) MUST(!(plan.dirty[r] >> c & 1));
}

int main(void)
{
    plan.cols = COLS;
    plan.rows = ROWS;
    plan.tile = TILE;
    srand(1);
    TestSame();
    TestStill();
    TestBanner();
    TestBubble();
    TestCover();
    TestEdges();
    TestCrowd(16);
    TestCrowd(TILE);
    TestCrowd(32);
    TestCrowd(80);                      /* a field wider than the table */
    return TEST_RESULT();
}
