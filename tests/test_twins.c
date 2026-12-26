/*
 * test_twins.c -- The routines written for the 68000 against the C beside
 * them: the same input to both, then every byte they may have touched is
 * compared, and those around it. Built for a Mac SE and run in GameKit's
 * simulator (cmake/on68000.cmake), which also stops at an odd address. The C
 * has host tests of its own.
 */
#include "check.h"
#include "text.h"
#include "twins.h"
#include <string.h>

#define COLS 15
#define ROWS 13

static unsigned Word(void)
{
    return (unsigned)Roll(0x10000);
}

static void Noise(void *to, long bytes)
{
    unsigned short *w = (unsigned short *)to;

    for (; bytes > 0; bytes -= 2) *w++ = (unsigned short)Word();
}

/* ---- Cells ---- */

#define SPACE    8               /* rows around the surface that must not change */
#define HIGH    64
#define HALF    (2 * 4 * BLIT1_PACK_H)

static unsigned short sMine[(HIGH + 2 * SPACE) * SE_ROW / 2];
static unsigned short sHis[(HIGH + 2 * SPACE) * SE_ROW / 2];
static FramePlan sPlan, sTwin;

/* A cell whose mask has rows with nothing in them above and below */
static void Cell(Blit1Src *c, unsigned short *bits, unsigned short *mask)
{
    short top = (short)Roll(c->h), r, end = (short)(top + Roll(c->h - top + 1));

    Noise(bits, c->h * 4L);
    for (r = 0; r < c->h * 2; r++) {
        mask[r] = (unsigned short)(r / 2 < top || r / 2 >= end ? 0 :
                                   Roll(3) ? Word() : Roll(2) ? 0xFFFF : 0);
    }
    c->bits = bits;
    c->mask = mask;
    c->rowWords = 2;
}

/* The edges and all 16 places in a word come up in turn, the rest at random. */
static void Sprites(const Blit1Sheet *sheet, int width, int height, int n)
{
    static const short kEdge[] = { -1, 0, 1, 7, 8, 9, 15, 16 };
    PlanSprite *q = sPlan.list[0];
    int i;

    sPlan.count = 8;
    for (i = 0; i < sPlan.count; i++, q++) {
        short skip = (short)(Roll(3) ? 0 : Roll(sheet->h));

        q->which = (unsigned char)(Roll(20) ? 0 : BLIT1_FAINT);
        q->w = 24;
        q->h = (unsigned char)(sheet->h - skip);
        q->col = (unsigned char)Roll(2);
        q->row = (unsigned char)Roll(2);
        q->x = (short)(i & 1 ? width - 24 + kEdge[Roll(8)] - 8
                             : (n + i) % 16 + 16 * Roll((width - 24) / 16));
        q->y = (short)(i & 2 ? Roll(height) : (Roll(2) ? 0 : height - q->h)
                                                  + kEdge[Roll(8)]);
        sPlan.draw[i] = (unsigned char)(Roll(8) != 0);
    }
}

static void Test_Cells(void)
{
    static unsigned short bits[BLIT1_PACK_H * 2], mask[BLIT1_PACK_H * 2];
    static unsigned int pairs[2 * HALF];
    Blit1Packed packed[4];
    Blit1Sheet sheet;
    Blit1Surf mine, his;
    int n, i, all = 0;

    sheet.cells = packed;
    sheet.half = HALF;
    sheet.count = 4;
    sheet.cols = 2;
    for (n = 0; n < 1600; n++) {
        Blit1Src c;
        short a = 0, b = 0;

        c.w = 24;
        c.h = sheet.h = (short)(Roll(2) ? 24 : BLIT1_PACK_H);
        for (i = 0; i < 4; i++) {
            Cell(&c, bits, mask);
            Blit1_Pack(&c, pairs + i * BLIT1_PACK_H * 2, HALF, &packed[i]);
        }
        mine.rowWords = (short)(Roll(2) ? SE_ROW / 2 : 7 + Roll(20));
        mine.width = (short)(mine.rowWords * 16 - Roll(3) * 16);
        mine.height = (short)(40 + Roll(HIGH - 40));
        Noise(sMine, sizeof(sMine));
        memcpy(sHis, sMine, sizeof(sHis));
        his = mine;
        mine.base = sMine + SPACE * SE_ROW / 2;
        his.base = sHis + SPACE * SE_ROW / 2;
        Sprites(&sheet, mine.width, mine.height, n);
        /* past those that are the caller's */
        for (; a < sPlan.count && a == b; a++, b++) {
            a = Blit1_DrawList(&mine, &sheet, &sPlan, a);
            b = C_Blit1_DrawList(&his, &sheet, &sPlan, b);
            all += a == sPlan.count;
        }
        CHECK(a == b);
        CHECK(memcmp(sMine, sHis, sizeof(sMine)) == 0);
    }
    CHECK(all > 400);
}

/* ---- Tiles ---- */

static unsigned int sFrom[(ROWS * SE_TILE + 2) * 72 / 4];
static unsigned int sTo[(ROWS * SE_TILE + 2) * 72 / 4];
static unsigned int sToo[(ROWS * SE_TILE + 2) * 72 / 4];

static void Test_Tiles(void)
{
    static const short kRow[] = { 48, 56, 64, 72 };
    TileBits grid[ROWS];
    int n, r;

    Noise(sFrom, sizeof(sFrom));
    for (n = 0; n < 300; n++) {
        short to = kRow[n & 3], from = kRow[n >> 2 & 3];

        for (r = 0; r < ROWS; r++) {
            grid[r] = (TileBits)(Word() & (Roll(2) ? Word() : 0xFFFF)
                                 & ((1 << COLS) - 1));
            if (n < 3) grid[r] = (TileBits)(n == 0 ? 0 : n == 1 ? 1 << COLS >> 1
                                                                : (1 << COLS) - 1);
        }
        Noise(sTo, sizeof(sTo));
        memcpy(sToo, sTo, sizeof(sToo));
        Copy_Tiles((unsigned char *)sTo + to, to, (unsigned char *)sFrom, from,
                   grid, ROWS);
        C_Copy_Tiles((unsigned char *)sToo + to, to, (unsigned char *)sFrom, from,
                     grid, ROWS);
        CHECK(memcmp(sTo, sToo, sizeof(sTo)) == 0);
        Show_Tiles((unsigned char *)sTo + SE_ROW, (unsigned char *)sFrom, grid,
                   ROWS);
        C_Show_Tiles((unsigned char *)sToo + SE_ROW, (unsigned char *)sFrom,
                     grid, ROWS);
        CHECK(memcmp(sTo, sToo, sizeof(sTo)) == 0);
    }
}

/* ---- The plan ---- */

static void Fresh(PlanSprite *q)
{
    q->w = 24;
    q->h = (unsigned char)(Roll(3) ? 24 : 1 + Roll(48));
    q->x = (short)(Roll(3) ? 24 * Roll(COLS) : Roll(COLS * 24 + 60) - 30);
    q->y = (short)(Roll(3) ? 24 * Roll(ROWS) : Roll(ROWS * 24 + 60) - 30);
    q->which = (unsigned char)Roll(4);
    q->col = (unsigned char)Roll(4);
    q->row = (unsigned short)Roll(3);
}

/* The next frame's: most as they were, some another picture, moved, gone or
 * new. */
static void Frame(void)
{
    static PlanSprite now[64];
    static int count;
    int i, j;

    if (!Roll(40)) count = 0;
    for (i = j = 0; i < count; i++) {
        int what = Roll(24);

        if (what == 0) continue;
        now[j] = now[i];
        if (what == 1) Fresh(&now[j]);
        else if (what == 2) now[j].col ^= 1;
        else if (what == 3) now[j].row ^= 1;
        else if (what == 4) now[j].x = (short)(now[j].x + Roll(9) - 4);
        else if (what == 5) now[j].which ^= 1;
        j++;
    }
    while (j < 48 && Roll(j < 20 ? 8 : 2)) Fresh(&now[j++]);
    count = j;
    for (i = 0; i < count; i++) {
        *sPlan.next = *sTwin.next = now[i];
        Plan_Added(&sPlan);
        Plan_Added(&sTwin);
    }
}

static void Test_Plan(void)
{
    int n, drawn = 0, kept = 0, i;

    memset(&sPlan, 0, sizeof(sPlan));
    sPlan.cols = COLS;
    sPlan.rows = ROWS;
    sPlan.tile = 24;
    sTwin = sPlan;
    Plan_Reset(&sPlan);
    C_Plan_Reset(&sTwin);
    for (n = 0; n < 1500; n++) {
        const PlanSpan *a, *b;

        Plan_Begin(&sPlan);
        C_Plan_Begin(&sTwin);
        Frame();
        if (!Roll(10)) {
            short l = (short)Roll(300), t = (short)Roll(200);

            Plan_MarkArea(&sPlan, l, t, (short)(l + 40), (short)(t + 20));
            C_Plan_MarkArea(&sTwin, l, t, (short)(l + 40), (short)(t + 20));
        }
        Plan_Resolve(&sPlan);
        C_Plan_Resolve(&sTwin);
        a = sPlan.span[sPlan.now];
        b = sTwin.span[sTwin.now];
        CHECK(sPlan.count == sTwin.count && sPlan.now == sTwin.now);
        CHECK(memcmp(sPlan.dirty, sTwin.dirty, sizeof(sPlan.dirty)) == 0);
        CHECK(memcmp(sPlan.draw, sTwin.draw, (size_t)sPlan.count) == 0);
        CHECK(memcmp(a, b, sPlan.count * sizeof(*a)) == 0);
        for (i = 0; i < sPlan.count; i++) {
            drawn += sPlan.draw[i];
            kept += !sPlan.draw[i];
        }
        Plan_End(&sPlan);
        C_Plan_End(&sTwin);
    }
    CHECK(drawn > 5000 && kept > 5000);
}

/* ---- Sound ---- */

static void Test_Sound(void)
{
    static unsigned char in[SND_TICK_SAMPLES + 2];
    static unsigned short mine[SND_TICK_SAMPLES + 4], his[SND_TICK_SAMPLES + 4];
    int n;

    for (n = 0; n < 8; n++) {
        Noise(in, sizeof(in));
        Noise(mine, sizeof(mine));
        memcpy(his, mine, sizeof(his));
        SndRes_Tick((unsigned char *)(mine + 2), in);
        C_SndRes_Tick((unsigned char *)(his + 2), in);
        CHECK(memcmp(mine, his, sizeof(mine)) == 0);
    }
}

/* ---- Strings: the field behind stays as it was, on this compiler too ---- */

static void Test_Strings(void)
{
    struct { char to[9]; char behind[3]; } two;

    memset(&two, 'x', sizeof(two));
    Text_Put(ROOM(two.to), "Rusty");
    Text_Add(ROOM(two.to), " and more");
    CHECK(strcmp(two.to, "Rusty an") == 0 && two.behind[0] == 'x');
    Text_Put(ROOM(two.to), "Zig and Pip");
    CHECK(strcmp(two.to, "Zig and ") == 0 && two.behind[0] == 'x');
    CHECK(gTextCut == 2);
}

TESTS(Twins)
{
    Test_Strings();
    Test_Cells();
    Test_Tiles();
    Test_Plan();
    Test_Sound();
}
