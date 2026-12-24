/*
 * uipal.c -- Makes room in the colour Macs' one palette for the menus.
 *
 *     uipal [-n] GFX PLACES PAM...     PAM: the pieces, TrueColorAlpha
 *
 * The PNGs in GFX are the game's sheets, all with the same 256 colours, all in use.
 * The PLACES colours that are missed least are given up: each of their dots
 * takes the nearest colour that stays. The free places go to what the menus
 * need most. Then every sheet and every piece (GFX/ui-....png, magenta for
 * clear, by the file's name) is written in the new palette. Prints how far the
 * sheets' dots have moved, as CIE76 distances: under 2.3 nobody sees it. -n
 * only prints. A second run finds the menus' colours there and moves nothing.
 */
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "pam.h"

#define MAX_SHEETS 48
#define KEY 1                               /* magenta */
#define TILE_COLS 13                        /* artdefs.h, ART_TILE_COLS */
#define THEMES 3

typedef struct {
    char path[300];
    int w, h, piece;
    unsigned char *at;
} Sheet;

typedef struct {
    double l, a, b;
} Lab;

typedef struct {
    unsigned char c[3];
    double n;
} Dot;

static Sheet sSheet[MAX_SHEETS];
static int sSheets;
static unsigned char sPal[256][3];
static Lab sLab[256];
static double sUse[256];

/* colours that the code writes and draws with (reduce.py, UI) and the ends */
static const unsigned long kFixed[] = {
    0xffffff, 0xff00ff, 0x000000, 0x8c94b8, 0xffcc22, 0xff563e, 0xe9ebf2, 0xf0483c,
    0x4886ff, 0xffc61a, 0x141a34, 0x4a5c9c, 0x161022
};

static void Stop(const char *what, const char *which)
{
    fprintf(stderr, "uipal: %s %s\n", what, which);
    exit(1);
}

static unsigned long Long(const unsigned char *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
}

static Lab ToLab(const unsigned char *c)
{
    static const double kM[3][3] = { { .4124, .3576, .1805 }, { .2126, .7152, .0722 }, { .0193, .1192, .9505 } };
    static const double kWhite[3] = { .9505, 1, 1.089 };
    double lin[3], f[3];
    Lab out;
    int i, j;

    for (i = 0; i < 3; i++) {
        double v = c[i] / 255.0;

        lin[i] = v <= .04045 ? v / 12.92 : pow((v + .055) / 1.055, 2.4);
    }
    for (i = 0; i < 3; i++) {
        double v = 0;

        for (j = 0; j < 3; j++) v += kM[i][j] * lin[j];
        v /= kWhite[i];
        f[i] = v > .008856 ? cbrt(v) : 7.787 * v + 16 / 116.0;
    }
    out.l = 116 * f[1] - 16;
    out.a = 500 * (f[0] - f[1]);
    out.b = 200 * (f[1] - f[2]);
    return out;
}

static double Far(Lab p, Lab q)
{
    return sqrt((p.l - q.l) * (p.l - q.l) + (p.a - q.a) * (p.a - q.a) + (p.b - q.b) * (p.b - q.b));
}

/* the nearest place that is not barred and never the key's */
static int Nearest(Lab c, const char *bar, double *far)
{
    int i, best = 0;
    double d, least = 1e9;

    for (i = 0; i < 256; i++) {
        if (i == KEY || (bar && bar[i])) continue;
        d = Far(c, sLab[i]);
        if (d < least) least = d, best = i;
    }
    if (far) *far = least;
    return best;
}

/* ---- the sheets: PNG, 8 bit, a palette, no interlace ---- */

static int Paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);

    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

static void Unfilter(Sheet *s, const unsigned char *raw)
{
    int x, y;

    for (y = 0; y < s->h; y++, raw += s->w + 1) {
        unsigned char *to = s->at + (long)y * s->w, *up = y ? to - s->w : NULL;

        for (x = 0; x < s->w; x++) {
            int a = x ? to[x - 1] : 0, b = up ? up[x] : 0, c = x && up ? up[x - 1] : 0;
            int add = raw[0] == 0 ? 0 : raw[0] == 1 ? a : raw[0] == 2 ? b : raw[0] == 3 ? (a + b) / 2 : Paeth(a, b, c);

            to[x] = (unsigned char)(raw[x + 1] + add);
        }
    }
}

static void ReadSheet(const char *path)
{
    Sheet *s = &sSheet[sSheets++];
    FILE *f = fopen(path, "rb");
    unsigned char *file, *p, *end, *zip, *raw;
    long size, zipped = 0;
    uLongf full;

    if (!f || sSheets == MAX_SHEETS) Stop("cannot read", path);
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    rewind(f);
    file = malloc((size_t)size);
    zip = malloc((size_t)size);
    if (fread(file, 1, (size_t)size, f) != (size_t)size) Stop("cannot read", path);
    fclose(f);
    snprintf(s->path, sizeof(s->path), "%s", path);
    s->piece = 0;
    end = file + size;
    for (p = file + 8; p + 12 <= end; p += 12 + Long(p)) {
        const unsigned char *in = p + 8;

        if (!memcmp(p + 4, "IHDR", 4)) {
            s->w = (int)Long(in);
            s->h = (int)Long(in + 4);
            if (in[8] != 8 || in[9] != 3 || in[12]) Stop("not 8 bit with a palette:", path);
        } else if (!memcmp(p + 4, "PLTE", 4)) {
            if (Long(p) != 768 || (sSheets > 1 && memcmp(sPal, in, 768))) Stop("another palette:", path);
            memcpy(sPal, in, 768);
        } else if (!memcmp(p + 4, "IDAT", 4)) {
            memcpy(zip + zipped, in, Long(p));
            zipped += (long)Long(p);
        }
    }
    full = (uLongf)(s->w + 1) * (uLongf)s->h;
    raw = malloc(full);
    s->at = malloc((size_t)s->w * (size_t)s->h);
    if (uncompress(raw, &full, zip, (uLong)zipped) != Z_OK) Stop("broken", path);
    Unfilter(s, raw);
    free(raw);
    free(zip);
    free(file);
}

static void Chunk(FILE *f, const char *kind, const unsigned char *data, unsigned long n)
{
    unsigned char b[4];
    uLong crc = crc32(crc32(0, (const Bytef *)kind, 4), data, (uInt)n);
    int i;

    if (!n) crc = crc32(0, (const Bytef *)kind, 4);
    for (i = 0; i < 4; i++) b[i] = (unsigned char)(n >> (24 - 8 * i));
    fwrite(b, 1, 4, f);
    fwrite(kind, 1, 4, f);
    fwrite(data, 1, n, f);
    for (i = 0; i < 4; i++) b[i] = (unsigned char)(crc >> (24 - 8 * i));
    fwrite(b, 1, 4, f);
}

static void WriteSheet(const Sheet *s)
{
    unsigned char head[13] = { 0 }, *raw = malloc((size_t)(s->w + 1) * (size_t)s->h), *zip;
    uLong full = (uLong)(s->w + 1) * (uLong)s->h;
    uLongf n = compressBound(full);
    FILE *f = fopen(s->path, "wb");
    int y;

    if (!f) Stop("cannot write", s->path);
    zip = malloc(n);
    for (y = 0; y < s->h; y++) {
        raw[(long)y * (s->w + 1)] = 0;
        memcpy(raw + (long)y * (s->w + 1) + 1, s->at + (long)y * s->w, (size_t)s->w);
    }
    compress2(zip, &n, raw, full, 9);
    head[2] = (unsigned char)(s->w >> 8), head[3] = (unsigned char)s->w;
    head[6] = (unsigned char)(s->h >> 8), head[7] = (unsigned char)s->h;
    head[8] = 8, head[9] = 3;
    fwrite("\211PNG\r\n\032\n", 1, 8, f);
    Chunk(f, "IHDR", head, 13);
    Chunk(f, "PLTE", &sPal[0][0], 768);
    Chunk(f, "IDAT", zip, n);
    Chunk(f, "IEND", head, 0);
    fclose(f);
    free(zip);
    free(raw);
}

/* ---- giving up places ---- */

static int Fixed(int i)
{
    unsigned long c = (unsigned long)sPal[i][0] << 16 | (unsigned long)sPal[i][1] << 8 | sPal[i][2];
    size_t k;

    for (k = 0; k < sizeof(kFixed) / sizeof(kFixed[0]); k++)
        if (kFixed[k] == c) return 1;
    return 0;
}

/* Lets go of the colour whose dots would move least in all, a dot that moves
 * far counting for much more; again until `places` are free. */
static void GiveUp(int places, char *gone, int *to)
{
    double use[256];
    int i, k;

    memcpy(use, sUse, sizeof(use));
    for (i = 0; i < 256; i++) to[i] = i;
    for (k = 0; k < places; k++) {
        int best = -1, near = 0;
        double least = 1e30;

        for (i = 0; i < 256; i++) {
            double d, cost;
            int j;

            if (gone[i] || Fixed(i)) continue;
            gone[i] = 1;
            j = Nearest(sLab[i], gone, &d);
            gone[i] = 0;
            cost = use[i] > 0 ? d * d * d * d * (200 + use[i]) : 0;
            if (cost < least) least = cost, best = i, near = j;
        }
        gone[best] = 1;
        use[near] += use[best];
        for (i = 0; i < 256; i++)
            if (to[i] == best) to[i] = near;
    }
    for (i = 0; i < 256; i++)                   /* a taker may have gone too */
        if (gone[i]) to[i] = Nearest(sLab[i], gone, NULL);
}

static void Report(const int *to)
{
    double most = 0, sum = 0, n = 0, moved = 0;
    int i, k;

    for (k = 0; k < sSheets; k++) {
        const Sheet *s = &sSheet[k];
        double m = 0, t = 0, c = 0;
        long p, all = (long)s->w * s->h, dots = 0;

        if (s->piece) continue;
        for (p = 0; p < all; p++) {
            double d = Far(sLab[s->at[p]], sLab[to[s->at[p]]]);

            if (s->at[p] == KEY) continue;
            dots++;
            t += d;
            c += d > 0;
            if (d > m) m = d;
        }
        printf("%-34s moved %5.2f %%  most %5.2f  mean %6.4f\n", s->path, 100 * c / dots, m, t / dots);
        if (m > most) most = m;
        sum += t, n += (double)dots, moved += c;
    }
    printf("%-34s moved %5.2f %%  most %5.2f  mean %6.4f\n", "all", 100 * moved / n, most, sum / n);
    for (i = 0; i < 256; i++)
        if (to[i] != i)
            printf("  place %3d %02x%02x%02x, %6.0f dots, %5.2f to %02x%02x%02x\n", i, sPal[i][0], sPal[i][1], sPal[i][2],
                   sUse[i], Far(sLab[i], sLab[to[i]]), sPal[to[i]][0], sPal[to[i]][1], sPal[to[i]][2]);
}

/* ---- the menus' own colours ---- */

static int ByColour(const void *p, const void *q)
{
    return memcmp(((const Dot *)p)->c, ((const Dot *)q)->c, 3);
}

/* every colour of the pieces once, with its share; a small piece counts as
 * much as a middling one, the great picture not more than ten */
static Dot *Wanted(char **path, int n, long *count)
{
    Dot *all = NULL;
    long have = 0, i, out = 0;
    int k;

    for (k = 0; k < n; k++) {
        Pam p;
        long dots;

        Pam_Read(&p, path[k]);
        dots = (long)p.w * p.h;
        all = realloc(all, (size_t)(have + dots) * sizeof(Dot));
        for (i = 0; i < dots; i++)
            if (p.px[4 * i + 3] > 127) {
                memcpy(all[have].c, p.px + 4 * i, 3);
                all[have++].n = dots > 200000 ? 40000.0 / dots : dots < 4000 ? 4000.0 / dots : 1;
            }
        free(p.px);
    }
    qsort(all, (size_t)have, sizeof(Dot), ByColour);
    for (i = 1; i < have; i++)
        if (!ByColour(&all[out], &all[i])) all[out].n += all[i].n;
        else all[++out] = all[i];
    *count = have ? out + 1 : 0;
    return all;
}

/* fills the free places: each round every colour goes to its nearest place,
 * and the free ones move to the middle of what they got */
static void Settle(const Dot *dot, long n, const char *freed)
{
    char empty[256];
    double (*sum)[4] = malloc(256 * sizeof(*sum));
    Lab *lab = malloc((size_t)n * sizeof(Lab));
    int k, round;
    long i;

    memcpy(empty, freed, 256);
    for (i = 0; i < n; i++) lab[i] = ToLab(dot[i].c);
    for (k = 0; k < 256; k++) {                 /* seeds: what is worst off */
        double worst = 0, d;
        long at = 0;

        if (!empty[k]) continue;
        for (i = 0; i < n; i++) {
            Nearest(lab[i], empty, &d);
            d = d * d * sqrt(dot[i].n);
            if (d > worst) worst = d, at = i;
        }
        memcpy(sPal[k], dot[at].c, 3);
        sLab[k] = ToLab(sPal[k]);
        empty[k] = 0;
    }
    for (round = 0; round < 12; round++) {
        memset(sum, 0, 256 * sizeof(*sum));
        for (i = 0; i < n; i++) {
            k = Nearest(lab[i], NULL, NULL);
            sum[k][0] += dot[i].c[0] * dot[i].n;
            sum[k][1] += dot[i].c[1] * dot[i].n;
            sum[k][2] += dot[i].c[2] * dot[i].n;
            sum[k][3] += dot[i].n;
        }
        for (k = 0; k < 256; k++) {
            int c;

            if (!freed[k] || sum[k][3] <= 0) continue;
            for (c = 0; c < 3; c++) sPal[k][c] = (unsigned char)(sum[k][c] / sum[k][3] + .5);
            sLab[k] = ToLab(sPal[k]);
        }
    }
    free(lab);
    free(sum);
}

/* The great picture is dithered (errors carried on to the dots still to come),
 * every other piece takes the nearest colour: its flat parts stay flat. */
static void Piece(const char *gfx, const char *path)
{
    const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    Sheet *s = &sSheet[sSheets++];
    Pam p;
    double *err, far = 0, d;
    int x, y, c, spread;

    if (sSheets == MAX_SHEETS) Stop("too many sheets", path);
    Pam_Read(&p, path);
    spread = (long)p.w * p.h > 200000;
    s->w = p.w, s->h = p.h, s->piece = 1;
    snprintf(s->path, sizeof(s->path), "%s/%.*s.png", gfx, (int)strcspn(name, "."), name);
    s->at = malloc((size_t)p.w * (size_t)p.h);
    err = calloc((size_t)(p.w + 2) * (size_t)(p.h + 1), 3 * sizeof(double));
    for (y = 0; y < p.h; y++)
        for (x = 0; x < p.w; x++) {
            const unsigned char *in = p.px + 4L * (y * p.w + x);
            double *e = err + 3L * (y * (p.w + 2) + x + 1), v[3];
            unsigned char want[3];
            int at;

            for (c = 0; c < 3; c++) {
                v[c] = in[c] + (spread ? e[c] : 0);
                want[c] = (unsigned char)(v[c] < 0 ? 0 : v[c] > 255 ? 255 : v[c] + .5);
            }
            at = in[3] > 127 ? Nearest(ToLab(want), NULL, &d) : KEY;
            s->at[(long)y * p.w + x] = (unsigned char)at;
            if (at == KEY) continue;
            far += d;
            for (c = 0; c < 3; c++) {
                double left = (v[c] - sPal[at][c]) * .85;       /* less than all: no worms */

                e[3 + c] += left * 7 / 16;
                e[3L * (p.w + 2) - 3 + c] += left * 3 / 16;
                e[3L * (p.w + 2) + c] += left * 5 / 16;
                e[3L * (p.w + 2) + 3 + c] += left / 16;
            }
        }
    printf("%-34s off by %5.2f in the mean\n", s->path, far / ((double)p.w * p.h));
    free(err);
    free(p.px);
}

/* leaves only the first `w` columns of dots */
static void Narrow(Sheet *s, int w)
{
    int y;

    if (s->w <= w) return;
    for (y = 1; y < s->h; y++) memmove(s->at + (long)y * w, s->at + (long)y * s->w, (size_t)w);
    s->w = w;
}

/* The mark for the next wall to fall is the tiles' last column, in every row. */
static void Falling(void)
{
    Sheet *tiles = NULL, *mark = NULL;
    unsigned char *wide;
    int k, y, w;

    for (k = 0; k < sSheets; k++) {
        if (strstr(sSheet[k].path, "/tiles.png")) tiles = &sSheet[k];
        if (strstr(sSheet[k].path, "/falling.png")) mark = &sSheet[k];
    }
    if (!tiles || !mark) return;
    w = mark->w * TILE_COLS;
    wide = calloc((size_t)w, (size_t)tiles->h);
    for (y = 0; y < tiles->h; y++) {
        memcpy(wide + (long)y * w, tiles->at + (long)y * tiles->w, (size_t)(w - mark->w));
        memcpy(wide + (long)y * w + w - mark->w, mark->at + (long)(y % mark->h) * mark->w, (size_t)mark->w);
    }
    free(tiles->at);
    tiles->at = wide;
    tiles->w = w;
    mark->path[0] = 0;                          /* no sheet of its own */
}

int main(int argc, char **argv)
{
    int dry = argc > 1 && !strcmp(argv[1], "-n"), places, k, i, to[256];
    char gone[256] = { 0 };
    const char *gfx;
    struct dirent **list;
    Dot *dot;
    long n;

    argv += dry, argc -= dry;
    if (argc < 4) Stop("usage:", "uipal [-n] GFX PLACES PAM...");
    gfx = argv[1];
    places = atoi(argv[2]);
    n = scandir(gfx, &list, NULL, alphasort);
    for (i = 0; i < n; i++) {
        char path[300];

        if (!strstr(list[i]->d_name, ".png") || !strncmp(list[i]->d_name, "ui-", 3) ||
            !strcmp(list[i]->d_name, "backdrop.png")) continue;
        snprintf(path, sizeof(path), "%s/%s", gfx, list[i]->d_name);
        ReadSheet(path);
    }
    for (k = 0; k < sSheets; k++)               /* the falling mark is a piece */
        if (strstr(sSheet[k].path, "/tiles.png")) Narrow(&sSheet[k], sSheet[k].h / THEMES * (TILE_COLS - 1));
    for (i = 0; i < 256; i++) sLab[i] = ToLab(sPal[i]);
    for (k = 0; k < sSheets; k++)
        for (n = 0; n < (long)sSheet[k].w * sSheet[k].h; n++) sUse[sSheet[k].at[n]]++;
    GiveUp(places, gone, to);
    Report(to);
    for (k = 0; k < sSheets; k++)
        for (n = 0; n < (long)sSheet[k].w * sSheet[k].h; n++) sSheet[k].at[n] = (unsigned char)to[sSheet[k].at[n]];
    dot = Wanted(argv + 3, argc - 3, &n);
    Settle(dot, n, gone);
    for (i = 3; i < argc; i++) Piece(gfx, argv[i]);
    Falling();
    if (!dry)
        for (k = 0; k < sSheets; k++)
            if (sSheet[k].path[0]) WriteSheet(&sSheet[k]);
    return 0;
}
