/* Host tests for the classic renderer's pure parts and the 'snd ' parser. */
#include "blit1.h"
#include "sndres.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long gChecks = 0;
static long gFails = 0;

#define CHECK(c) do { gChecks++; if (!(c)) { gFails++; \
    printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define W_WORDS 6
#define ROWS    40
#define GUARD   4
#define SRC_ROW 3

static int Pixel(const unsigned short *base, int rowWords, int x, int y)
{
    return (base[y * rowWords + x / 16] >> (15 - x % 16)) & 1;
}

static void SetPixel(unsigned short *base, int rowWords, int x, int y, int v)
{
    unsigned short bit = (unsigned short)(0x8000 >> (x % 16));
    if (v) base[y * rowWords + x / 16] |= bit;
    else base[y * rowWords + x / 16] &= (unsigned short)~bit;
}

/* One pixel at a time: the meaning Blit1_Cell has to match. */
static void Reference(unsigned short *dst, int width, int height,
                      int x, int y, const unsigned short *src,
                      const unsigned short *mask, int w, int h)
{
    int i, j;

    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            int dx = x + i, dy = y + j;
            if (dx < 0 || dy < 0 || dx >= width || dy >= height
                || dx >= W_WORDS * 16) {
                continue;
            }
            if (mask != NULL && !Pixel(mask + j * SRC_ROW, SRC_ROW, i, 0)) {
                continue;
            }
            SetPixel(dst, W_WORDS, dx, dy,
                     Pixel(src + j * SRC_ROW, SRC_ROW, i, 0));
        }
    }
}

/* A packed cell has to draw what the plain one does, wherever it takes it. */
static void TestPacked(void)
{
    static unsigned short got[(ROWS + 2 * GUARD) * W_WORDS];
    static unsigned short want[(ROWS + 2 * GUARD) * W_WORDS];
    static unsigned short src[36 * SRC_ROW], mask[36 * SRC_ROW];
    static unsigned int pairs[36 * 2 * 2];
    Blit1Surf s;
    Blit1Src cell;
    static FramePlan plan;
    PlanSprite *q;
    Blit1Packed packed[6];
    Blit1Sheet sheets[2];
    int n, i, drawn = 0;

    memset(sheets, 0, sizeof(sheets));
    sheets[1].cells = packed;
    sheets[1].cols = 3;
    sheets[1].rows = 2;

    for (n = 0; n < 40000; n++) {
        int height = 1 + rand() % ROWS;
        int width = 40 + rand() % (W_WORDS * 16 - 39);
        int x = rand() % 130 - 20, y = rand() % 80 - 36;
        int h = (rand() & 1) ? 24 : 36, w = (rand() & 3) ? 24 : 16;
        int top = rand() % h, end = top + rand() % (h - top + 1);
        int skip = (rand() & 1) ? rand() % h : 0;

        for (i = 0; i < 36 * SRC_ROW; i++) {
            int row = i / SRC_ROW;
            src[i] = (unsigned short)rand();
            mask[i] = (unsigned short)(row >= top && row < end ? rand() : 0);
        }
        for (i = 0; i < (ROWS + 2 * GUARD) * W_WORDS; i++) {
            got[i] = want[i] = (unsigned short)rand();
        }
        s.base = got + GUARD * W_WORDS;
        s.rowWords = W_WORDS;
        s.width = (short)width;
        s.height = (short)height;
        cell.bits = src;
        cell.mask = mask;
        cell.rowWords = SRC_ROW;
        cell.w = (short)w;
        cell.h = (short)h;
        memset(packed, 0, sizeof(packed));
        i = rand() % 6;
        Blit1_Pack(&cell, pairs, 72, &packed[i]);
        CHECK(packed[i].rows >= 0 && packed[i].first + packed[i].rows <= h);
        /* the second of the plan's sprites; the first is not to be drawn */
        plan.count = 2;
        plan.draw[0] = 0;
        plan.draw[1] = 1;
        q = &plan.list[plan.now][1];
        q->x = (short)x;
        q->y = (short)(y + skip);
        q->w = (unsigned char)w;
        q->h = (unsigned char)(h - skip);
        q->which = 1;
        q->col = (unsigned char)(i % 3);
        q->row = (unsigned char)(i / 3);
        sheets[1].half = 72;
        sheets[1].h = (short)h;
        i = Blit1_DrawList(&s, sheets, &plan, 0);
        CHECK(i == 1 || i == 2);
        if (i == 2) {
            drawn++;
            Reference(want + GUARD * W_WORDS, width, height, x, y + skip,
                      src + skip * SRC_ROW, mask + skip * SRC_ROW, w,
                      h - skip);
        } else {
            CHECK(x < 0 || x + w > width || x / 16 + 3 > W_WORDS);
        }
        CHECK(memcmp(got, want, sizeof(got)) == 0);
    }
    CHECK(drawn > 10000);
    /* faint, or a sheet without packed cells: left to the caller */
    q = &plan.list[plan.now][1];
    q->x = q->y = 0;
    q->which = 1 | BLIT1_FAINT;
    CHECK(Blit1_DrawList(&s, sheets, &plan, 0) == 1);
    q->which = 0;
    CHECK(Blit1_DrawList(&s, sheets, &plan, 0) == 1);
    CHECK(Blit1_DrawList(&s, sheets, &plan, 2) == 2);
}

static void TestBlit(void)
{
    static unsigned short got[(ROWS + 2 * GUARD) * W_WORDS];
    static unsigned short want[(ROWS + 2 * GUARD) * W_WORDS];
    static unsigned short src[36 * SRC_ROW], mask[36 * SRC_ROW];
    static const short widths[4] = { 16, 24, 32, 7 };
    Blit1Surf s;
        Blit1Src cell;
    int n, i;

    srand(1);
    for (n = 0; n < 40000; n++) {
        int width = 1 + rand() % (W_WORDS * 16);
        int height = 1 + rand() % ROWS;
        int x = rand() % 150 - 40;
        int y = rand() % 80 - 36;
        int w = widths[rand() % 4];
        int h = (rand() & 1) ? 24 : 36;
        int masked = rand() % 4 != 0;

        for (i = 0; i < 36 * SRC_ROW; i++) {
            src[i] = (unsigned short)rand();
            mask[i] = (unsigned short)(rand() % 5 == 0 ? 0 : rand());
        }
        for (i = 0; i < (ROWS + 2 * GUARD) * W_WORDS; i++) {
            got[i] = want[i] = (unsigned short)rand();
        }
        s.base = got + GUARD * W_WORDS;
        s.rowWords = W_WORDS;
        s.width = (short)width;
        s.height = (short)height;
        cell.bits = src;
        cell.mask = masked ? mask : NULL;
        cell.rowWords = SRC_ROW;
        cell.w = (short)w;
        cell.h = (short)h;
        Blit1_Cell(&s, (short)x, (short)y, &cell);
        Reference(want + GUARD * W_WORDS, width, height, x, y, src,
                  masked ? mask : NULL, w, h);
        CHECK(memcmp(got, want, sizeof(got)) == 0);
        if (memcmp(got, want, sizeof(got)) != 0) {
            printf("  x=%d y=%d w=%d h=%d width=%d height=%d masked=%d\n",
                   x, y, w, h, width, height, masked);
            return;
        }
    }
}

#define PART_SRC 6              /* words a row of the part's picture */
#define PART_ROWS 20

/* Pixel by pixel what a part has to do: any place on both sides, the four
 * ways, clipped. */
static void TestPart(void)
{
    static unsigned short got[(ROWS + 2 * GUARD) * W_WORDS];
    static unsigned short want[(ROWS + 2 * GUARD) * W_WORDS];
    static unsigned short bits[PART_ROWS * PART_SRC];
    static unsigned short mask[PART_ROWS * PART_SRC];
    Blit1Surf s;
    Blit1Cut cut;
    Blit1Image img;
    int n, i, j, k;

    srand(3);
    for (n = 0; n < 40000; n++) {
        int width = 1 + rand() % (W_WORDS * 16);
        int height = 1 + rand() % ROWS;
        int w = 1 + rand() % (PART_SRC * 16);
        int h = 1 + rand() % PART_ROWS;
        int sx = rand() % (PART_SRC * 16 - w + 1);
        int sy = rand() % (PART_ROWS - h + 1);
        int x = rand() % 150 - 40;
        int y = rand() % 80 - 36;
        int how = rand() % 4;
        unsigned short *ref = want + GUARD * W_WORDS;

        for (i = 0; i < PART_ROWS * PART_SRC; i++) {
            bits[i] = (unsigned short)rand();
            mask[i] = (unsigned short)rand();
        }
        for (i = 0; i < (ROWS + 2 * GUARD) * W_WORDS; i++)
            got[i] = want[i] = (unsigned short)rand();
        s.base = got + GUARD * W_WORDS;
        s.rowWords = W_WORDS;
        s.width = (short)width;
        s.height = (short)height;
        img.bits = bits;
        img.mask = mask;
        img.rowWords = PART_SRC;
        cut.sx = (short)sx;
        cut.sy = (short)sy;
        cut.w = (short)w;
        cut.h = (short)h;
        Blit1_Part(&s, (short)x, (short)y, &img, &cut, how);
        for (j = 0; j < h; j++) {
            for (i = 0; i < w; i++) {
                int dx = x + i, dy = y + j, v;

                if (dx < 0 || dy < 0 || dx >= width || dy >= height
                    || dx >= W_WORDS * 16) continue;
                v = Pixel(bits, PART_SRC, sx + i, sy + j);
                k = Pixel(ref, W_WORDS, dx, dy);
                if (how == BLIT1_COPY) k = v;
                else if (how == BLIT1_OR) k |= v;
                else if (how == BLIT1_BIC) k &= !v;
                else k = (k & !Pixel(mask, PART_SRC, sx + i, sy + j)) | v;
                SetPixel(ref, W_WORDS, dx, dy, k);
            }
        }
        CHECK(memcmp(got, want, sizeof(got)) == 0);
        if (memcmp(got, want, sizeof(got)) != 0) {
            printf("  x=%d y=%d sx=%d sy=%d w=%d h=%d how=%d\n",
                   x, y, sx, sy, w, h, how);
            return;
        }
    }
}

/* Every start and end in a row, several rows, against a byte at a time. */
/* rows of the two sides differ: the SE's field is 32 bytes wide, its frame 40 */
static void CheckCopyRect(int dstRow, int srcRow, int first, int end)
{
    static unsigned int a[64], b[64], c[64];
    unsigned char *got = (unsigned char *)a;
    const unsigned char *from = (const unsigned char *)b;
    const unsigned char *was = (const unsigned char *)c;
    int rows = 1 + (first + end + 1) % 3;
    int i, x, y;

    for (i = 0; i < 64; i++) {
        a[i] = c[i] = (unsigned int)i * 0x01010101U;
        b[i] = (unsigned int)i * 0x9E3779B9U + 7U;
    }
    Copy_Rect(got, (short)dstRow, from, (short)srcRow, (short)first,
              (short)end, (short)rows);
    for (i = 0; i < 4 * dstRow; i++) {
        x = i % dstRow;
        y = i / dstRow;
        CHECK(got[i] == (y < rows && x >= first && x < end
                         ? from[y * srcRow + x] : was[i]));
    }
}

static void TestCopyRect(void)
{
    int dstRow, srcRow, first, end;

    for (dstRow = 4; dstRow <= 48; dstRow += 4) {
        for (srcRow = 4; srcRow <= 48; srcRow += 4) {
            int both = dstRow < srcRow ? dstRow : srcRow;
            for (first = 0; first <= both; first++) {
                for (end = first - 1; end <= both; end++) {
                    CheckCopyRect(dstRow, srcRow, first, end);
                }
            }
        }
    }
}

/* Every pattern of a row's dirty tiles, and the row under it. */
static void TestCopyTiles(void)
{
    enum { COLS = 10, DST = 32, SRC = 36, HIGH = 3 * SE_TILE };
    static unsigned int to[DST * HIGH / 4], from[SRC * HIGH / 4];
    unsigned char *got = (unsigned char *)to;
    unsigned char *src = (unsigned char *)from;
    TileBits grid[2];
    int n, i, x, y, bad;

    for (i = 0; i < SRC * HIGH; i++) src[i] = (unsigned char)(i * 7 % 251);
    for (n = 0; n < (1 << COLS); n++) {
        memset(to, 0xFF, sizeof(to));
        grid[0] = (TileBits)n;
        grid[1] = (TileBits)(n * 37 & ((1 << COLS) - 1));
        Copy_Tiles(got, DST, src, SRC, grid, 2);
        for (y = bad = 0; y < HIGH; y++) {
            for (x = 0; x < DST; x++) {
                int on = y < 2 * SE_TILE && (grid[y / SE_TILE] >> (x / 3)) & 1;

                bad += got[y * DST + x] != (on ? src[y * SRC + x] : 0xFF);
            }
        }
        CHECK(bad == 0);
    }
}

/* Two pictures that differ only in the tiles set are the same after it, and
 * nothing past the last column's extra byte is touched. */
static void TestShowTiles(void)
{
    enum { COLS = 10, HIGH = 3 * SE_TILE };
    static unsigned int to[SE_ROW * HIGH / 4], from[SE_ROW * HIGH / 4];
    unsigned char *got = (unsigned char *)to;
    unsigned char *src = (unsigned char *)from;
    TileBits grid[2];
    int n, i, x, y, bad;

    for (i = 0; i < SE_ROW * HIGH; i++) src[i] = (unsigned char)(i * 7 % 251);
    for (n = 0; n < (1 << COLS); n++) {
        grid[0] = (TileBits)n;
        grid[1] = (TileBits)(n * 37 & ((1 << COLS) - 1));
        for (y = 0; y < HIGH; y++) {
            for (x = 0; x < SE_ROW; x++) {
                int on = y < 2 * SE_TILE && (grid[y / SE_TILE] >> (x / 3)) & 1;
                int far = x > 3 * COLS || y >= 2 * SE_TILE;

                got[y * SE_ROW + x] = (unsigned char)(src[y * SE_ROW + x]
                                                      ^ (on || far ? 0xA5 : 0));
            }
        }
        Show_Tiles(got, src, grid, 2);
        for (y = bad = 0; y < HIGH; y++) {
            for (x = 0; x < SE_ROW; x++) {
                int far = x > 3 * COLS || y >= 2 * SE_TILE;

                bad += got[y * SE_ROW + x]
                    != (unsigned char)(src[y * SE_ROW + x] ^ (far ? 0xA5 : 0));
            }
        }
        CHECK(bad == 0);
    }
}

static void TestIris(void)
{
    int radius, dy;

    for (radius = 0; radius <= 700; radius += 7) {
        for (dy = -720; dy <= 720; dy += 5) {
            long w = Iris_Half((short)radius, (short)dy);
            long rest = (long)radius * radius - (long)dy * dy;
            if (rest <= 0) CHECK(w == 0);
            else CHECK(w * w <= rest && (w + 1) * (w + 1) > rest);
        }
    }
}

static void TestRuns(void)
{
    long v;

    for (v = 1; v < 0x10000L; v++) {        /* every row there can be */
        TileBits row = (TileBits)v, seen = 0;
        short start, len, last = -2;

        while (row) {
            Dirty_NextRun(&row, &start, &len);
            CHECK(len > 0 && start > last + 1 && start + len <= 16);
            seen |= (TileBits)(((1L << len) - 1) << start);
            last = (short)(start + len - 1);
        }
        CHECK(seen == (TileBits)v);
    }
}

/* Every set cell is taken exactly once, and a solid patch is one block. */
static void TestBlocks(void)
{
    TileBits grid[25], was[25];
    int n, i, j, left;

    srand(3);
    for (n = 0; n < 2000; n++) {
        DirtyBlock b;
        int rows = 1 + rand() % 25, cols = 1 + rand() % 16;
        int solid = 1 + rand() % 4;

        for (i = 0; i < 25; i++) {
            grid[i] = 0;
            for (j = 0; j < cols; j++)
                if (rand() % solid == 0) grid[i] |= (TileBits)(1 << j);
        }
        memcpy(was, grid, sizeof(was));
        b.row = 0;
        left = 0;
        while (Dirty_TakeBlock(grid, (short)rows, &b)) {
            TileBits run = (TileBits)(((1L << b.width) - 1) << b.col);

            left++;
            CHECK(b.width > 0 && b.height > 0);
            CHECK(b.row + b.height <= rows && b.col + b.width <= cols);
            for (i = b.row; i < b.row + b.height; i++) {
                CHECK((was[i] & run) == run);
                was[i] = (TileBits)(was[i] & ~run);
            }
        }
        if (solid == 1) CHECK(left == 1);
        for (i = 0; i < 25; i++) {
            if (i < rows) CHECK(was[i] == 0 && grid[i] == 0);
            else CHECK(grid[i] == was[i]);
        }
    }
}

static void TestClipAndLayout(void)
{
    CellClip c = { -4, 10, 32, 0, 32, 48 };

    CHECK(Clip_Cell(&c, 480, 40));
    CHECK(c.dx == 0 && c.sx == 36 && c.w == 28 && c.dy == 10 && c.h == 30);
    c.dx = 480; c.dy = 0; c.sx = 0; c.sy = 0; c.w = 32; c.h = 32;
    CHECK(!Clip_Cell(&c, 480, 416));
    c.dx = 0; c.dy = -16; c.sx = 0; c.sy = 0; c.w = 32; c.h = 48;
    CHECK(Clip_Cell(&c, 480, 416));
    CHECK(c.dy == 0 && c.sy == 16 && c.h == 32);
}

static void TestSum(void)
{
    unsigned int a[64], i;

    for (i = 0; i < 64; i++) a[i] = i * 2654435761U;
    for (i = 0; i < 64; i++) {
        unsigned long before = Band_Sum(a, sizeof(a));
        a[i] ^= 1;
        CHECK(Band_Sum(a, sizeof(a)) != before);
        a[i] ^= 1;
    }
}

static void Put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static void TestSnd(void)
{
    static const unsigned char head1[] = {
        0,1, 0,1, 0,5, 0,0,0,0x80, 0,1, 0x80,0x51, 0,0, 0,0,0,20
    };
    static const unsigned char head2[] = {
        0,2, 0,0, 0,1, 0x80,0x51, 0,0, 0,0,0,14
    };
    static unsigned char res[20 + 22 + 11025];
    long ticks = 0;

    memset(res, 0, sizeof(res));
    memcpy(res, head1, sizeof(head1));
    Put32(res + 24, 11025);                 /* length */
    Put32(res + 28, 11025UL << 16);         /* rate */
    CHECK(SndRes_Header(res, sizeof(res), &ticks) == 20);
    CHECK(ticks == 61);
    CHECK(SndRes_Header(res, sizeof(res) - 1, &ticks) == -1);
    CHECK(SndRes_Header(res, 30, &ticks) == -1);
    CHECK(SndRes_Header(res, 3, &ticks) == -1);
    res[40] = 0xFF;                         /* extended header */
    CHECK(SndRes_Header(res, sizeof(res), &ticks) == -1);

    memset(res, 0, sizeof(res));
    memcpy(res, head2, sizeof(head2));
    Put32(res + 18, 22050);
    Put32(res + 22, 0x56EE8BA3UL);          /* 22254.5 Hz */
    CHECK(SndRes_Header(res, 14 + 22 + 22050, &ticks) == 14);
    CHECK(ticks == (22050L * 60) / 22254 + 1);
}

/* The Sound Driver's loop, one tick of it: what it stores, sample by sample,
 * and where it is afterwards. */
static long DriverTick(unsigned char *out, const unsigned char *in, long at,
                       long length, unsigned long step, unsigned long *frac)
{
    long n;

    for (n = 0; n < SND_TICK_SAMPLES; n++) {
        out[n] = (unsigned char)(at < length ? in[at] : 0);
        if (at >= length) continue;
        *frac += step;
        at += (long)(*frac >> 16);
        *frac &= 0xFFFF;
    }
    return at;
}

static void TestStretch(void)
{
    static const unsigned long steps[] = {
        0x7EF1, 0x8000, 0x10000, 0xFDE2, 0x18000, 1
    };
    static unsigned char in[2000], out[2000 * 70], tick[SND_TICK_SAMPLES];
    unsigned int i;
    long n, length, at, ticks;

    for (i = 0; i < sizeof(in); i++) in[i] = (unsigned char)(1 + i % 251);
    for (i = 0; i < 6; i++) {
        unsigned long frac = 0;

        length = i == 5 ? 1 : 1999 - (long)i * 111;
        if (i == 5) {
            CHECK(SndRes_Ticks(length, steps[i]) == 65536L / 370 + 1);
            continue;
        }
        ticks = SndRes_Ticks(length, steps[i]);
        CHECK(ticks > 0 && ticks * SND_TICK_SAMPLES <= (long)sizeof(out));
        SndRes_Stretch(out, ticks, in, length, steps[i]);
        for (n = 0, at = 0; n < ticks; n++) {
            CHECK(at < length);
            at = DriverTick(tick, in, at, length, steps[i], &frac);
            CHECK(memcmp(tick, out + n * SND_TICK_SAMPLES, sizeof(tick)) == 0);
        }
        CHECK(at >= length);
    }
}

static void TestSpread(void)
{
    unsigned char in[48], words[2 * 48 + 2];
    short groups;
    int i, good;

    for (i = 0; i < 48; i++) in[i] = (unsigned char)(i + 1);
    for (groups = 0; groups <= 3; groups++) {
        memset(words, 0xEE, sizeof(words));
        SndRes_Spread(words, in, groups);
        for (i = 0, good = 1; i < 49; i++) {
            if (words[2 * i] != (i < groups * 16 ? in[i] : 0xEE)
                || words[2 * i + 1] != 0xEE) good = 0;
        }
        CHECK(good);
    }
}

/* a block repeated is each of its pixels again, every block's width and
 * height on, and nothing outside is touched */
static void TestRepeat(void)
{
    static unsigned short got[ROWS * W_WORDS], was[ROWS * W_WORDS];
    Blit1Surf s;
    Blit1Cut block;
    int n, i, j;

    srand(11);
    s.base = got;
    s.rowWords = W_WORDS;
    s.width = W_WORDS * 16;
    s.height = ROWS;
    for (n = 0; n < 3000; n++) {
        int w = 1 + rand() % 24, h = 1 + rand() % 8;
        int x = rand() % 20, y = rand() % 8;
        int wide = w + rand() % (W_WORDS * 16 - x - w);
        int high = h + rand() % (ROWS - y - h);

        for (i = 0; i < ROWS * W_WORDS; i++)
            got[i] = was[i] = (unsigned short)rand();
        block.sx = block.sy = 0;
        block.w = (short)w;
        block.h = (short)h;
        Blit1_Repeat(&s, (short)x, (short)y, &block, (short)wide,
                     (short)high);
        for (j = 0; j < ROWS; j++) {
            for (i = 0; i < W_WORDS * 16; i++) {
                int in = i >= x && i < x + wide && j >= y && j < y + high;
                int fx = in ? x + (i - x) % w : i;
                int fy = in ? y + (j - y) % h : j;

                if (Pixel(got, W_WORDS, i, j) != Pixel(was, W_WORDS, fx, fy))
                    break;
            }
            CHECK(i == W_WORDS * 16);
            if (i != W_WORDS * 16) return;
        }
    }
}

int main(void)
{
    TestBlit();
    TestPart();
    TestRepeat();
    TestPacked();
    TestCopyTiles();
    TestCopyRect();
    TestShowTiles();
    TestIris();
    TestRuns();
    TestBlocks();
    TestClipAndLayout();
    TestSum();
    TestSnd();
    TestStretch();
    TestSpread();
    printf("test_blit1: %ld checks, %ld failures\n", gChecks, gFails);
    return gFails ? 1 : 0;
}
