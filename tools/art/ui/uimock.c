/*
 * uimock.c -- Puts a menu screen together from its pieces, as the game will:
 * the layouts beside this file are the places the code is to use.
 *
 *     uimock LAYOUT PIECES FONTS OUT.pam
 *     uimock -w WORDS PLACES PIECES FONTS   the widths of the lines of WORDS
 *                                      against the room PLACES gives them
 *
 * PIECES holds <name>.pam, FONTS the Mac's own bitmap fonts (ui.sh says how to
 * get them: they are Apple's and not in this repository).
 *     uimock -l WORDS PIECES FONTS     only the widths, for layouts.sh
 * One command a line; # begins a comment. Colours are rrggbb.
 *     size W H
 *     use FILE                         the commands of another layout
 *     rect X Y W H RGB
 *     img NAME X Y [SX SY W H]         a picture, or a part of it
 *     cell NAME COLS ROWS C R X Y      one cell of a sheet of COLS x ROWS
 *     dots NAME COLS ROWS C R X Y RGB  the same, all its dark dots in one colour
 *     nine NAME C X Y W H              a frame: corners C, the rest repeats
 *     calm X Y W H                     words that follow must stay in here, on
 *                                      one flat colour, or it is an error
 *     text SIZE L|C|R X Y RGB WORDS    Y is the top of the line
 *     fit ROOM                         the next text or cap is cut to ROOM
 *     head L|C|R X Y WORDS             the heading letters (ui-letters)
 *     stencil L|C|R X Y RGB WORDS      the same without their dark edge, in one colour
 * SIZE is S, U, N or B, the game's small, strong, normal and big (renderer.h).
 * With -2 as a fifth word the layout is drawn twice as large, as SDL does it,
 * from pieces of that size and the SDL build's own letters (font.pam).
 * NAME/N:K is the K-th (from 0) of N pictures standing one below the other.
 * Magenta is clear, as in the game's colour sheets.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pam.h"
#include "../../../src/sdl_font.h"

#define MAX_PICS 128
#define MAX_FONT 9000

static int sTimes = 1;                      /* 2: an SDL window */
static int sFit;                            /* the next words are cut to this */

typedef struct {
    char name[16];
    unsigned char b[MAX_FONT];
} Font;

static Pam sOut, sPic[MAX_PICS];
static char sName[MAX_PICS][64];
static int sPics, sFonts, sCalm[4], sBad;
static Font sFont[8];
static const char *sDir, *sFontDir, *sFile;

static void Stop(const char *why, const char *what)
{
    fprintf(stderr, "%s: %s: %s\n", sFile, why, what);
    exit(1);
}

static const Pam *Pic(const char *name)
{
    char path[512], sheet[64];
    int i, n = 1, k = 0;

    for (i = 0; i < sPics; i++)
        if (!strcmp(sName[i], name)) return &sPic[i];
    if (sPics == MAX_PICS) Stop("too many pictures", name);
    snprintf(sName[sPics], sizeof(sName[0]), "%s", name);
    if (sscanf(name, "%63[^/]/%d:%d", sheet, &n, &k) < 1 || n < 1) Stop("name", name);
    snprintf(path, sizeof(path), "%s/%s.pam", sDir, sheet);
    Pam_Read(&sPic[sPics], path);
    sPic[sPics].h /= n;
    sPic[sPics].px += 4L * sPic[sPics].w * sPic[sPics].h * k;
    return &sPic[sPics++];
}

static int Clear(const unsigned char *p)
{
    return p[3] < 128 || (p[0] > 250 && p[1] < 5 && p[2] > 250);
}

/* over what is there, as much as the piece's edge says */
static void Mix(int x, int y, const unsigned char *p)
{
    const unsigned char *was = sOut.px + 4L * (y * sOut.w + x);
    unsigned long c = 0;
    int i;

    if (x < 0 || y < 0 || x >= sOut.w || y >= sOut.h) return;
    for (i = 0; i < 3; i++)
        c = c << 8 | (unsigned long)((p[i] * p[3] + was[i] * (255 - p[3]) + 127) / 255);
    Pam_Dot(&sOut, x, y, c);
}

static void Part(const Pam *a, int x, int y, int sx, int sy, int w, int h)
{
    int i, j;

    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            const unsigned char *p;

            if (sx + i >= a->w || sy + j >= a->h) continue;
            p = a->px + 4L * ((sy + j) * a->w + sx + i);
            if (sTimes == 1 ? !Clear(p) : p[3] > 0) Mix(x + i, y + j, p);
        }
}

/* corners c wide as they are, edges and middle repeated, cut off at the end */
static void Frame(const Pam *a, int c, int x, int y, int w, int h)
{
    int i, j, mw = a->w - 2 * c, mh = a->h - 2 * c;

    if (mw < 1 || mh < 1 || h < 2 * c || w < 2 * c) Stop("too small", "a frame");
    for (j = 0; j < h; j++) {
        int sy = j < c ? j : j >= h - c ? a->h - (h - j) : c + (j - c) % mh;

        for (i = 0; i < w; i++) {
            int sx = i < c ? i : i >= w - c ? a->w - (w - i) : c + (i - c) % mw;

            Part(a, x + i, y + j, sx, sy, 1, 1);
        }
    }
}

static int Word(const unsigned char *p)
{
    return p[0] << 8 | p[1];
}

static const Font *Type(const char *name)
{
    static const char *const kFile[][2] = {
        { "c", "chicago" }, { "g", "geneva" }
    };
    char path[512];
    int i;
    FILE *f;

    for (i = 0; i < sFonts; i++)
        if (!strcmp(sFont[i].name, name)) return &sFont[i];
    if (sFonts == 8) Stop("too many fonts", name);
    snprintf(path, sizeof(path), "%s/%s%s.nfnt", sFontDir,
             kFile[name[0] == 'g'][1], name + 1);
    f = fopen(path, "rb");
    if (!f || fread(sFont[sFonts].b, 1, MAX_FONT, f) < 100) Stop("font", path);
    fclose(f);
    snprintf(sFont[sFonts].name, sizeof(sFont[0].name), "%s", name);
    return &sFont[sFonts++];
}

static int sInkTop, sInkFoot;               /* of the last line or heading, from its y */

/* One line as QuickDraw sets it, or only its width. `times` doubles the dots,
 * which is how a Mac makes a size it has no font for. */
static int Line(const Font *t, int x, int y, unsigned long rgb, const char *s,
                int bold, int times, int draw)
{
    const unsigned char *b = t->b;
    int first = Word(b + 2), last = Word(b + 4), kern = (short)Word(b + 8);
    int high = Word(b + 14), row = Word(b + 24) * 2, x0 = x;
    const unsigned char *bits = b + 26, *loc = bits + (long)row * high,
                        *ow = loc + (last - first + 3) * 2;

    sInkTop = high * times;
    sInkFoot = 0;
    for (; *s; s++) {
        int c = (unsigned char)*s, i, j, k, from, to, v;

        c = c < first || c > last || Word(ow + (c - first) * 2) == 0xffff
                ? last - first + 1 : c - first;
        from = Word(loc + c * 2);
        to = Word(loc + c * 2 + 2);
        v = Word(ow + c * 2);
        for (j = 0; j < high * times; j++)
            for (i = from * times; i < to * times; i++) {
                int at = i / times;

                if (!(bits[j / times * row + at / 8] & (0x80 >> (at & 7)))) continue;
                if (j < sInkTop) sInkTop = j;
                if (j >= sInkFoot) sInkFoot = j + 1;
                for (k = 0; draw && k <= bold; k++)
                    Pam_Dot(&sOut, x + ((v >> 8) + kern) * times + i - from * times + k, y + j, rgb);
            }
        x += (v & 255) * times + bold;
    }
    return x - x0;
}

/* The same with the SDL build's letters. */
static int SdlLine(int size, int x, int y, unsigned long rgb, const char *s, int draw)
{
    int x0 = x;

    sInkTop = kSdlFontLine[size];
    sInkFoot = 0;
    for (; *s; s++) {
        const SdlGlyph *g = &kSdlFont[size][*s - SDL_FONT_FIRST];
        int i, j;

        for (j = 0; j < g->h; j++)
            for (i = 0; i < g->w; i++) {
                const Pam *a = Pic("font");
                unsigned char p[4];

                p[3] = a->px[4L * ((g->y + j) * a->w + g->x + i) + 3];
                if (!p[3]) continue;
                if (g->yoff + j < sInkTop) sInkTop = g->yoff + j;
                if (g->yoff + j >= sInkFoot) sInkFoot = g->yoff + j + 1;
                p[0] = (unsigned char)(rgb >> 16);
                p[1] = (unsigned char)(rgb >> 8);
                p[2] = (unsigned char)rgb;
                if (draw) Mix(x + g->xoff + i, y + g->yoff + j, p);
            }
        x += g->adv;
    }
    return x - x0;
}

/* A size of the game's (renderer.h) on machine 0 SE, 1 colour, 2 SDL: draws
 * the line, or only measures it. */
static int Set(char size, int machine, int x, int y, unsigned long rgb, const char *s, int draw)
{
    static const char *const kFont[2][4] = { { "g9", "c12", "c12", "c12" }, { "g12", "g12", "g14", "g24" } };
    static const char kSizes[] = "SUNB";
    static const int kSdl[4] = { 0, 0, 1, 2 };
    const char *at = strchr(kSizes, size);
    int k = at ? (int)(at - kSizes) : 0;

    if (!at) Stop("size", s);
    if (machine == 2) return SdlLine(kSdl[k], x, y, rgb, s, draw);
    return Line(Type(kFont[machine][k]), x, y, rgb, s, machine && k, !machine && k == 3 ? 2 : 1, draw);
}

static int Machine(void)
{
    return sTimes == 2 ? 2 : sOut.w > 512;
}

static unsigned long At(int x, int y)
{
    const unsigned char *p = sOut.px + 4L * (y * sOut.w + x);

    if (x < 0 || y < 0 || x >= sOut.w || y >= sOut.h) return 0xffffffffUL;
    return (unsigned long)p[0] << 16 | (unsigned long)p[1] << 8 | p[2];
}

/* a calm area is flat before any word stands in it */
static void Calm(int x, int y, int w, int h)
{
    int i, j;

    sCalm[0] = x; sCalm[1] = y; sCalm[2] = w; sCalm[3] = h;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            if (At(i, j) != At(x, y)) {
                fprintf(stderr, "%s: calm %d %d %d %d is not flat at %d,%d\n", sFile, x, y, w, h, i, j);
                sBad++;
                return;
            }
}

static void Inside(int x, int y, int w, int h, const char *s)
{
    if (!sCalm[2]) return;
    if (x < sCalm[0] || y < sCalm[1] || x + w > sCalm[0] + sCalm[2] || y + h > sCalm[1] + sCalm[3]) {
        fprintf(stderr, "%s: \"%s\" (%d,%d %dx%d) leaves its calm area %d %d %d %d\n", sFile, s,
                x, y, w, h, sCalm[0], sCalm[1], sCalm[2], sCalm[3]);
        sBad++;
    }
}

static void Text(const char *line)
{
    char size, align, words[160];
    int x, y, w;
    unsigned long rgb;

    if (sscanf(line, "%*s %c %c %d %d %lx %159[^\n]", &size, &align, &x, &y, &rgb, words) != 6)
        Stop("text", line);
    x *= sTimes;
    y *= sTimes;
    w = Set(size, Machine(), 0, 0, 0, words, 0);
    while (sFit && w > sFit * sTimes && strlen(words) > 1) {
        words[strlen(words) - 1] = 0;
        w = Set(size, Machine(), 0, 0, 0, words, 0);
    }
    sFit = 0;
    if (align == 'C') x -= w / 2;
    else if (align == 'R') x -= w;
    Inside(x, y + sInkTop, w, sInkFoot - sInkTop, words);
    Set(size, Machine(), x, y, rgb, words, 1);
}

/* A to Z, 0 to 9 and !():'-. in 11 columns; a letter's ink says how wide */
static int Heading(int x, int y, const char *s, int draw)
{
    static const char kSet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!():'-.,";
    const Pam *a = Pic(sTimes == 1 && sOut.w <= 512 ? "ui-letters-se" : "ui-letters");
    int cw = a->w / 11, ch = a->h / 4, x0 = x, gap = sTimes;

    sInkTop = ch;
    sInkFoot = 0;

    for (; *s; s++) {
        const char *at = strchr(kSet, *s);
        int n = at ? (int)(at - kSet) : -1, i, j, wide = 0;

        if (n < 0) {
            x += cw / 3;
            continue;
        }
        for (j = 0; j < ch; j++)
            for (i = 0; i < cw; i++)
                if (!Clear(a->px + 4L * ((n / 11 * ch + j) * a->w + n % 11 * cw + i))) {
                    if (i >= wide) wide = i + 1;
                    if (j < sInkTop) sInkTop = j;
                    if (j >= sInkFoot) sInkFoot = j + 1;
                }
        for (j = 0; draw && sOut.w <= 512 && j < ch; j++)       /* SE: its dots, white */
            for (i = 0; i < cw; i++)
                if (!Clear(a->px + 4L * ((n / 11 * ch + j) * a->w + n % 11 * cw + i)))
                    Pam_Dot(&sOut, x + i, y + j, 0xffffff);
        if (draw && sOut.w > 512) Part(a, x, y, n % 11 * cw, n / 11 * ch, cw, ch);
        x += wide + gap;
    }
    return x - x0 - gap;
}

static void Head(const char *line)
{
    char align, words[128];
    int x, y, w;

    if (sscanf(line, "head %c %d %d %127[^\n]", &align, &x, &y, words) != 4) Stop("head", line);
    x *= sTimes;
    y *= sTimes;
    w = Heading(0, 0, words, 0);
    if (align == 'C') x -= w / 2;
    else if (align == 'R') x -= w;
    Inside(x, y + sInkTop, w, sInkFoot - sInkTop, words);
    Heading(x, y, words, 1);
}

static void Rect(int x, int y, int w, int h, unsigned long rgb)
{
    int i, j;

    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) Pam_Dot(&sOut, x + i, y + j, rgb);
}

static int Cell(const char *cmd, const char *line)
{
    char name[64];
    int cols, rows, c, r, x, y, w, h, i, j, n;
    unsigned long rgb = 0;
    const Pam *a;

    n = sscanf(line, "%*s %63s %d %d %d %d %d %d %lx", name, &cols, &rows, &c, &r, &x, &y, &rgb);
    if (n != (cmd[0] == 'd' ? 8 : 7)) Stop("numbers", line);
    a = Pic(name);
    w = a->w / cols;
    h = a->h / rows;
    if (cmd[0] == 'c') {
        Part(a, x * sTimes, y * sTimes, c * w, r * h, w, h);
        return 1;
    }
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            const unsigned char *p = a->px + 4L * ((r * h + j) * a->w + c * w + i);

            if (p[3] > 127 && p[0] < 128) Pam_Dot(&sOut, x + i, y + j, rgb);
        }
    return 1;
}

static int Picture(const char *cmd, const char *line)
{
    char name[64];
    int n, x, y, a = 0, b = 0, w = 0, h = 0, k = sTimes;

    if (!strcmp(cmd, "cell") || !strcmp(cmd, "dots")) return Cell(cmd, line);
    n = sscanf(line, "%*s %63s %d %d %d %d %d %d", name, &x, &y, &a, &b, &w, &h);
    if (!strcmp(cmd, "img") && (n == 3 || n == 7)) {
        if (n == 3) w = Pic(name)->w, h = Pic(name)->h;
        else a *= k, b *= k, w *= k, h *= k;
        Part(Pic(name), x * k, y * k, a, b, w, h);
    } else if (!strcmp(cmd, "nine") && n == 6) {        /* NAME C X Y W H */
        Frame(Pic(name), x * k, y * k, a * k, b * k, w * k);
    } else {
        return 0;
    }
    return 1;
}

static void Layout(const char *path)
{
    char line[300], cmd[16], more[400];
    int x, y, w, h;
    unsigned long rgb;
    const char *was = sFile;
    FILE *f = fopen(path, "r");

    sFile = path;
    if (!f) Stop("cannot read", path);
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (sscanf(line, "%15s", cmd) != 1 || cmd[0] == '#') continue;
        if (!strcmp(cmd, "size") && sscanf(line, "%*s %d %d", &sOut.w, &sOut.h) == 2) {
            sOut.w *= sTimes;
            sOut.h *= sTimes;
            sOut.px = calloc(4, (size_t)sOut.w * sOut.h);
            Rect(0, 0, sOut.w, sOut.h, 0);
        } else if (!strcmp(cmd, "use") && sscanf(line, "%*s %255s", more + 100) == 1) {
            const char *slash = strrchr(path, '/');
            char full[600];

            snprintf(full, sizeof(full), "%.*s%s", slash ? (int)(slash - path) + 1 : 0, path, more + 100);
            Layout(full);
            sFile = path;
        } else if (!strcmp(cmd, "rect") &&
                   sscanf(line, "%*s %d %d %d %d %lx", &x, &y, &w, &h, &rgb) == 5) {
            Rect(x * sTimes, y * sTimes, w * sTimes, h * sTimes, rgb);
        } else if (!strcmp(cmd, "calm") && sscanf(line, "%*s %d %d %d %d", &x, &y, &w, &h) == 4) {
            Calm(x * sTimes, y * sTimes, w * sTimes, h * sTimes);
        } else if (sscanf(line, "fit %d", &x) == 1) {
            sFit = x;
        } else if (!strcmp(cmd, "text")) {
            Text(line);
        } else if (!strcmp(cmd, "head")) {
            Head(line);
        } else if (!Picture(cmd, line)) {
            Stop("not understood", line);
        }
    }
    fclose(f);
    sFile = was;
}

/* The line of uiplaces.def that names a text: its size and the room it has. */
static void Room(const char *places, const char *name, char *size, int *room)
{
    char line[300], got[64], align;
    int x, y;
    FILE *f = fopen(places, "r");

    if (!f) Stop("cannot read", places);
    while (fgets(line, sizeof(line), f))
        if (sscanf(line, "UI_TEXT(%63[^,], %c, %c, %d,%d,%d, %d,%d,%d", got, &align, size, &x, &y, &room[0],
                   &x, &y, &room[1]) == 9 && !strcmp(got, name)) {
            fclose(f);
            room[2] = 2 * room[1];                      /* SDL */
            return;
        }
    Stop("no such place", name);
}

/* SIZE WORDS a line: how wide on the SE and a colour Mac, for layouts.sh */
static void Widths(const char *path)
{
    char line[300], size;
    FILE *f = fopen(path, "r");

    if (!f) Stop("cannot read", path);
    while (fgets(line, sizeof(line), f)) {
        int m;

        line[strcspn(line, "\n")] = 0;
        size = line[0];
        for (m = 0; m < 2; m++) {
            sOut.w = m ? 640 : 512;
            printf("%d ", size == 'H' ? Heading(0, 0, line + 2, 0) : Set(size, m, 0, 0, 0, line + 2, 0));
        }
        printf("%s\n", line + 2);
    }
    fclose(f);
}

static int Words(const char *path, const char *places)
{
    char line[300], place[64], size, words[200];
    int m, w, room[3];
    FILE *f = fopen(path, "r");

    if (!f) Stop("cannot read", path);
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (line[0] == '#' || sscanf(line, "%63s %199[^\n]", place, words) != 2) continue;
        Room(places, place, &size, room);
        printf("%-16s", place);
        for (m = 0; m < 3; m++) {
            sTimes = m == 2 ? 2 : 1;
            sOut.w = m ? 640 : 512;
            w = size == 'H' ? Heading(0, 0, words, 0) * sTimes : Set(size, m, 0, 0, 0, words, 0);
            printf(" %4d/%-4d%c", w, room[m], w > room[m] ? '!' : ' ');
            sBad += w > room[m];
        }
        printf(" %s\n", words);
    }
    fclose(f);
    return sBad ? 2 : 0;
}

int main(int argc, char **argv)
{
    sFile = "uimock";
    if (argc == 6 && !strcmp(argv[1], "-w")) {
        sDir = argv[4];
        sFontDir = argv[5];
        return Words(argv[2], argv[3]);
    }
    if (argc == 5 && !strcmp(argv[1], "-l")) {
        sDir = argv[3];
        sFontDir = argv[4];
        Widths(argv[2]);
        return 0;
    }
    if (argc == 6 && !strcmp(argv[5], "-2")) sTimes = 2;
    else if (argc != 5) Stop("usage", "uimock LAYOUT PIECES FONTS OUT.pam [-2]");
    sDir = argv[2];
    sFontDir = argv[3];
    Layout(argv[1]);
    sFile = argv[1];
    if (!sOut.px) Stop("no size", argv[1]);
    Pam_Write(&sOut, argv[4]);
    return sBad ? 2 : 0;
}
