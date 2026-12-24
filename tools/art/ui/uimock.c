/*
 * uimock.c -- Puts a menu screen together from its pieces, as the game will:
 * the layouts beside this file are the places the code is to use.
 *
 *     uimock LAYOUT PIECES FONTS OUT.pam
 *
 * PIECES holds <name>.pam, FONTS the Mac's own bitmap fonts (ui.sh says how to
 * get them: they are Apple's and not in this repository).
 * One command a line; # begins a comment. Colours are rrggbb.
 *     size W H
 *     use FILE                         the commands of another layout
 *     rect X Y W H RGB
 *     img NAME X Y [SX SY W H]         a picture, or a part of it
 *     fade NAME X Y SX SY W H          the same, off: SE every other dot,
 *                                      colour half way to the panel's navy
 *     nine NAME C X Y W H              a frame: corners C, the rest repeats
 *     rows NAME C X Y W H              only up and down: W is the piece's own
 *     calm X Y W H                     words that follow must stay in here, on
 *                                      one flat colour, or it is an error
 *     text FONT L|C|R X Y RGB WORDS    Y is the top of the line
 *     head L|C|R X Y WORDS             the heading letters (ui-letters)
 *     stencil L|C|R X Y RGB WORDS      the same without their dark edge, in one colour
 * FONT is c12, c24, g9, g12, g14, g24; a b after it is bold.
 * NAME/N:K is the K-th (from 0) of N pictures standing one below the other.
 * Magenta is clear, as in the game's colour sheets.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pam.h"

#define MAX_PICS 128
#define MAX_FONT 9000
#define NAVY 0x141a34UL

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

static void Part(const Pam *a, int x, int y, int sx, int sy, int w, int h, int fade)
{
    int i, j;

    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            const unsigned char *p;
            unsigned long c;

            if (sx + i >= a->w || sy + j >= a->h) continue;
            p = a->px + 4L * ((sy + j) * a->w + sx + i);
            if (Clear(p)) continue;
            c = (unsigned long)p[0] << 16 | (unsigned long)p[1] << 8 | p[2];
            if (fade && sOut.w <= 512 && ((x + i + y + j) & 1)) continue;
            if (fade && sOut.w > 512) c = ((c >> 1) & 0x7f7f7fUL) + ((NAVY >> 1) & 0x7f7f7fUL);
            Pam_Dot(&sOut, x + i, y + j, c);
        }
}

/* the piece c wide at each end, its middle repeated; across too, or only down */
static void Frame(const Pam *a, int c, int x, int y, int w, int h, int across)
{
    int i, j, mw, mh = a->h - 2 * c, cx = across ? c : 0;

    mw = across ? a->w - 2 * c : a->w;
    if (mw < 1 || mh < 1 || h < 2 * c || w < 2 * cx) Stop("too small", "a frame");
    for (j = 0; j < h; j++) {
        int sy = j < c ? j : j >= h - c ? a->h - (h - j) : c + (j - c) % mh;

        for (i = 0; i < w; i++) {
            int sx = i < cx ? i : i >= w - cx ? a->w - (w - i) : cx + (i - cx) % mw;

            Part(a, x + i, y + j, sx, sy, 1, 1, 0);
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
    char name[16], align, words[160];
    int x, y, w, bold, times = 1;
    unsigned long rgb;
    const Font *t;

    if (sscanf(line, "%*s %15s %c %d %d %lx %159[^\n]", name, &align, &x, &y, &rgb, words) != 6)
        Stop("text", line);
    bold = name[strlen(name) - 1] == 'b';
    if (bold) name[strlen(name) - 1] = 0;
    if (!strcmp(name, "c24")) {
        strcpy(name, "c12");
        times = 2;
    }
    t = Type(name);
    w = Line(t, 0, 0, 0, words, bold, times, 0);
    if (align == 'C') x -= w / 2;
    else if (align == 'R') x -= w;
    Inside(x, y + sInkTop, w, sInkFoot - sInkTop, words);
    Line(t, x, y, rgb, words, bold, times, 1);
}

/* A to Z, 0 to 9 and !():'-. in 11 columns; a letter's ink says how wide */
#define OWN 0xff000000UL                    /* the letters in their own colours */

static int Heading(int x, int y, const char *s, int draw, unsigned long rgb)
{
    static const char kSet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!():'-.,";
    const Pam *a = Pic(sOut.w > 512 ? "ui-letters" : "ui-letters-se");
    int cw = a->w / 11, ch = a->h / 4, x0 = x, gap = 1;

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
                    if (draw && rgb != OWN && a->px[4L * ((n / 11 * ch + j) * a->w + n % 11 * cw + i)] > 0xb0) Pam_Dot(&sOut, x + i, y + j, rgb);
                    if (j < sInkTop) sInkTop = j;
                    if (j >= sInkFoot) sInkFoot = j + 1;
                }
        if (draw && rgb == OWN) Part(a, x, y, n % 11 * cw, n / 11 * ch, cw, ch, 0);
        x += wide + gap;
    }
    return x - x0 - gap;
}

static void Head(const char *line)
{
    char align, words[128];
    int x, y, w;
    unsigned long rgb = OWN;

    if (sscanf(line, "head %c %d %d %127[^\n]", &align, &x, &y, words) != 4 &&
        sscanf(line, "stencil %c %d %d %lx %127[^\n]", &align, &x, &y, &rgb, words) != 5)
        Stop("head", line);
    w = Heading(0, 0, words, 0, rgb);
    if (align == 'C') x -= w / 2;
    else if (align == 'R') x -= w;
    Inside(x, y + sInkTop, w, sInkFoot - sInkTop, words);
    Heading(x, y, words, 1, rgb);
}

static void Rect(int x, int y, int w, int h, unsigned long rgb)
{
    int i, j;

    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) Pam_Dot(&sOut, x + i, y + j, rgb);
}

static int Picture(const char *cmd, const char *line)
{
    char name[64];
    int n, x, y, a = 0, b = 0, w = 0, h = 0;

    n = sscanf(line, "%*s %63s %d %d %d %d %d %d", name, &x, &y, &a, &b, &w, &h);
    if (!strcmp(cmd, "img") || !strcmp(cmd, "fade")) {
        if (n < 7) a = b = 0, w = Pic(name)->w, h = Pic(name)->h;
        Part(Pic(name), x, y, a, b, w, h, cmd[0] == 'f');
    } else if (!strcmp(cmd, "nine") || !strcmp(cmd, "rows")) {  /* NAME C X Y W H */
        if (n != 6) Stop("numbers", line);
        Frame(Pic(name), x, y, a, b, w, cmd[0] == 'n');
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
            Rect(x, y, w, h, rgb);
        } else if (!strcmp(cmd, "calm") && sscanf(line, "%*s %d %d %d %d", &x, &y, &w, &h) == 4) {
            Calm(x, y, w, h);
        } else if (!strcmp(cmd, "text")) {
            Text(line);
        } else if (!strcmp(cmd, "head") || !strcmp(cmd, "stencil")) {
            Head(line);
        } else if (!Picture(cmd, line)) {
            Stop("not understood", line);
        }
    }
    fclose(f);
    sFile = was;
}

int main(int argc, char **argv)
{
    sFile = "uimock";
    if (argc != 5) Stop("usage", "uimock LAYOUT PIECES FONTS OUT.pam");
    sDir = argv[2];
    sFontDir = argv[3];
    Layout(argv[1]);
    sFile = argv[1];
    if (!sOut.px) Stop("no size", argv[1]);
    Pam_Write(&sOut, argv[4]);
    return sBad ? 2 : 0;
}
