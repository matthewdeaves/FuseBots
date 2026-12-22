/*
 * test_frameplan.c -- Restoring only what changed must give the same picture
 * as drawing everything, and a covered window must repaint the side panel.
 */
#include "frameplan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLS 15
#define ROWS 13
#define TILE 24
#define W (COLS * TILE)
#define H (ROWS * TILE)

static long checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { failed++; \
    printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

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

static void Frame(PlanSprite *s, int n, int *drawn)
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
            Plan_Add(&plan, &p);
        }
    Plan_Resolve(&plan);
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            if (plan.dirty[y / TILE][x / TILE]) work[y][x] = 0;
    *drawn = 0;
    for (i = 0; i < plan.count; i++)
        if (plan.draw[i]) {
            Paint(work, &Plan_Sprites(&plan)[i]);
            (*drawn)++;
        }
    memset(want, 0, sizeof(want));
    for (i = 0; i < n; i++) Paint(want, &s[i]);
    CHECK(memcmp(work, want, sizeof(work)) == 0);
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
    for (f = 0; f < 4000; f++) {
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
    CHECK(drawn == 20);
    Frame(s, 20, &drawn);
    CHECK(drawn == 0);                  /* nothing changed */
    s[3].col = 1;
    Frame(s, 20, &drawn);
    CHECK(drawn == 1);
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
        CHECK(drawn == 2);
    }
    Frame(s, 1, &drawn);        /* the bubble is gone */
    CHECK(drawn == 1);
    Frame(s, 1, &drawn);
    CHECK(drawn == 0);
}

static void TestCover(void)
{
    int r, c;

    Plan_Reset(&plan);
    plan.hudValid = 1;                  /* the panel was drawn and shown */
    plan.fullPresent = 0;
    Plan_Begin(&plan);
    Plan_Resolve(&plan);
    Plan_Cover(&plan);                  /* an iris step */
    CHECK(!plan.hudValid);              /* so the panel is drawn again */
    CHECK(plan.fullPresent);
    Plan_End(&plan);
    Plan_Begin(&plan);                  /* and the whole field with it */
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) CHECK(plan.dirty[r][c]);
    Plan_Resolve(&plan);
    Plan_End(&plan);
    Plan_Begin(&plan);
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) CHECK(!plan.dirty[r][c]);
}

int main(void)
{
    plan.cols = COLS;
    plan.rows = ROWS;
    plan.tile = TILE;
    srand(1);
    TestSame();
    TestStill();
    TestBubble();
    TestCover();
    printf("test_frameplan: %ld checks, %ld failures\n", checks, failed);
    return failed != 0;
}
