/*
 * foley.c -- The small sounds of all games, from recipes. Nothing is recorded: things are struck, rubbed,
 * blown and called here as sums.
 *
 *   foley RECIPES OUT PREVIEW     OUT/{macse,mac11,mac22,modern}/NAME-n.wav, OUT/sounds.h, OUT/table.md,
 *                                 PREVIEW-{macse,modern}.wav: every sound in the order of the recipes
 *
 * and it says WRONG of whatever breaks a rule: see Judge.
 */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../compose/measure.h"

#define TAU     6.283185307179586
#define MAC     (22254.5454545 * 2)     /* made at this rate, then halved: no fold-over */
#define MODERN  44100.0
#define MOST    (44510 * 4)
#define LAYERS  12
#define SOUNDS  64
#define TAKES   16

typedef struct { double from, to; int slot, end; } Line;    /* a slide; slot n, end n: the take's note */

typedef struct {
    char kind[8], stuff[12], vowel[8];
    Line pitch, rate;
    double t, l, a, in, out, d, q, h, vib, every, fall, size, rough, breath, trem, hard;
    int x;
} Layer;

typedef struct {
    char name[20], when[160];
    int takes, se, rank, often, loop, layers, notes[2], stuffs, load, instead;
    double loud, spread, cut, note[2][TAKES];
    char stuff[TAKES][12];
    Layer layer[LAYERS];
} Sound;

static Sound sSound[SOUNDS];
static int sSounds, sWrong, sKeys, sKey[12];
static double sBudget;
static char sGame[20];

void Fail(const char *format, ...);
void Fail(const char *format, ...)
{
    va_list a;

    va_start(a, format);
    vfprintf(stderr, format, a);
    va_end(a);
    fputc('\n', stderr);
    exit(1);
}

static void Wrong(const char *format, ...)
{
    va_list a;

    printf("    WRONG ");
    va_start(a, format);
    vprintf(format, a);
    va_end(a);
    putchar('\n');
    sWrong++;
}

/* ---- recipes ---- */

/* e5, f#4, bb3; or a number of Hz */
static double Pitch(const char *w, int *name)
{
    static const int kStep[7] = { 9, 11, 0, 2, 4, 5, 7 };
    const char *p = w;
    int n;

    *name = -1;
    if (isdigit((unsigned char)*w)) return atof(w);
    if (*p < 'a' || *p > 'g') Fail("not a pitch: %s", w);
    n = kStep[*p++ - 'a'];
    if (*p == '#') { n++; p++; }
    if (*p == 'b') { n--; p++; }
    if (!isdigit((unsigned char)*p)) Fail("not a pitch: %s", w);
    n += 12 * (*p - '0' + 1);
    *name = n;
    return 440 * pow(2, (n - 69) / 12.0);
}

static Line Slide(const char *w)
{
    Line l;
    char a[40], *b;
    int n, m;

    l.slot = l.end = 0;
    if (w[0] == '$') {
        l.slot = w[1] == '2' ? 2 : 1;       /* $, $2, or $>$2 */
        l.end = strchr(w, '>') ? 2 : l.slot;
        l.from = l.to = 0;
        return l;
    }
    snprintf(a, sizeof(a), "%s", w);
    b = strchr(a, '>');
    if (b) *b++ = 0;
    l.from = Pitch(a, &n);
    if (n >= 0) l.slot = l.end = -1;    /* a note: it is not spread */
    m = n;
    l.to = b ? Pitch(b, &m) : l.from;
    if (sKeys && ((n >= 0 && !sKey[n % 12]) || (m >= 0 && !sKey[m % 12]))) Wrong("%s is not in the key", w);
    return l;
}

static void Read_Layer(Sound *s, char **word, int words)
{
    Layer *l = &s->layer[s->layers++];
    int i = 1;

    if (s->layers > LAYERS) Fail("%s: too many layers", s->name);
    memset(l, 0, sizeof(*l));
    snprintf(l->kind, sizeof(l->kind), "%s", word[0]);
    l->l = .1; l->a = 1; l->in = .001; l->out = .008; l->q = 1; l->h = 1.5; l->x = 1;
    l->every = .1; l->fall = 1; l->size = 1; l->hard = 1;
    strcpy(l->vowel, "a");
    if (!strcmp(l->kind, "rub")) l->rate = Slide(word[i++]);
    if (!strcmp(l->kind, "hit") || !strcmp(l->kind, "rub")) snprintf(l->stuff, sizeof(l->stuff), "%s", word[i++]);
    l->pitch = Slide(word[i++]);
    for (; i < words; i++) {
        char *v = strchr(word[i], '=');
        static const struct { const char *name; size_t at; } kName[] = {
#define N(n) { #n, offsetof(Layer, n) }
            N(t), N(l), N(a), N(in), N(out), N(d), N(q), N(h), N(vib), N(every), N(fall), N(size), N(rough),
            N(breath), N(trem), N(hard)
        };
        size_t k;

        if (!v) Fail("%s: %s?", s->name, word[i]);
        *v++ = 0;
        if (!strcmp(word[i], "x")) { l->x = atoi(v); continue; }
        if (!strcmp(word[i], "v")) { snprintf(l->vowel, sizeof(l->vowel), "%s", v); continue; }
        for (k = 0; k < sizeof(kName) / sizeof(*kName); k++) if (!strcmp(word[i], kName[k].name)) break;
        if (k == sizeof(kName) / sizeof(*kName)) Fail("%s: %s=?", s->name, word[i]);
        *(double *)(void *)((char *)l + kName[k].at) = atof(v);
    }
}

static void Read(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[400];
    Sound *s = 0;

    if (!f) Fail("no %s", path);
    while (fgets(line, sizeof(line), f)) {
        char *word[40], *p, *bar;
        int n = 0, i, name;

        if (line[0] == ';') continue;
        if ((p = strchr(line, '\n')) != 0) *p = 0;
        bar = strchr(line, '|');
        if (bar) *bar++ = 0;
        for (p = strtok(line, " \t"); p && n < 40; p = strtok(0, " \t")) word[n++] = p;
        if (!n) continue;
        if (!strcmp(word[0], "game")) snprintf(sGame, sizeof(sGame), "%s", word[1]);
        else if (!strcmp(word[0], "budget")) sBudget = atof(word[1]);
        else if (!strcmp(word[0], "key")) {
            memset(sKey, 0, sizeof(sKey));      /* for the sounds that follow */
            for (i = 1; i < n; i++) { (void)Pitch(word[i], &name); sKey[name % 12] = 1; sKeys++; }
        } else if (!strcmp(word[0], "sound")) {
            if (sSounds == SOUNDS) Fail("too many sounds");
            s = &sSound[sSounds++];
            snprintf(s->name, sizeof(s->name), "%s", word[1]);
            s->takes = atoi(word[2]);
            s->se = s->takes;
            s->loud = -20;
            s->spread = 5;
            s->load = -1;
            if (!bar || s->takes < 1 || s->takes > TAKES) Fail("%s: NAME TAKES ... | when", word[1]);
            while (*bar == ' ') bar++;
            snprintf(s->when, sizeof(s->when), "%s", bar);
            for (i = 3; i < n; i++) {
                if (!strcmp(word[i], "often")) s->often = 1;
                else if (!strcmp(word[i], "loop")) s->loop = 1;
                else if (!strcmp(word[i], "instead")) s->instead = 1;       /* in the place of others counted already */
                else if (i + 1 == n) Fail("%s: %s?", s->name, word[i]);
                else if (!strcmp(word[i], "se")) s->se = atoi(word[++i]);
                else if (!strcmp(word[i], "loaded")) s->load = atoi(word[++i]);
                else if (!strcmp(word[i], "rank")) s->rank = atoi(word[++i]);
                else if (!strcmp(word[i], "loud")) s->loud = atof(word[++i]);
                else if (!strcmp(word[i], "cut")) s->cut = atof(word[++i]);
                else if (!strcmp(word[i], "spread")) s->spread = atof(word[++i]);
                else Fail("%s: %s?", s->name, word[i]);
            }
        } else if (!s) Fail("%s before a sound", word[0]);
        else if (!strncmp(word[0], "notes", 5)) {
            const int k = word[0][5] == '2';

            for (i = 1; i < n; i++) {
                s->note[k][s->notes[k]++] = Pitch(word[i], &name);
                if (sKeys && (name < 0 || !sKey[name % 12])) Wrong("%s: %s is not in the key", s->name, word[i]);
            }
        } else if (!strcmp(word[0], "stuffs")) {
            for (i = 1; i < n; i++) snprintf(s->stuff[s->stuffs++], 12, "%s", word[i]);
        } else Read_Layer(s, word, n);
    }
    fclose(f);
}

/* ---- things ---- */

typedef struct { const char *name; double over[6], loud[6], decay[6], touch; } Stuff;

/* What a thing rings with when struck: how many times its lowest tone, how loud, how fast it dies. */
static const Stuff kStuff[] = {
    { "wood",   { 1, 2.76, 5.4, 0, 0, 0 },          { 1, .5, .25, 0, 0, 0 },      { 34, 60, 110, 0, 0, 0 },     .5 },
    { "log",    { 1, 1.47, 2.09, 2.93, 4.1, 0 },    { 1, .8, .6, .4, .25, 0 },    { 42, 55, 75, 110, 160, 0 },  .9 },
    { "plank",  { 1, 1.71, 2.4, 3.3, 4.6, 6.1 },    { .7, 1, .7, .5, .4, .2 },    { 30, 38, 50, 70, 100, 140 }, .7 },
    { "steel",  { 1, 2.76, 5.4, 8.93, 0, 0 },       { 1, .7, .4, .2, 0, 0 },      { 9, 14, 24, 40, 0, 0 },      .4 },
    { "blade",  { 1, 1.41, 1.93, 2.63, 3.3, 4.12 }, { .7, 1, .8, .7, .5, .4 },    { 14, 17, 21, 26, 34, 44 },   .7 },
    { "tin",    { 1, 1.59, 2.14, 2.92, 3.56, 4.9 }, { 1, .7, .8, .5, .4, .2 },    { 24, 30, 38, 50, 64, 80 },   .6 },
    { "rail",   { 1, 1.5, 2.37, 3.73, 5.1, 0 },     { 1, .6, .7, .4, .3, 0 },     { 26, 34, 44, 60, 80, 0 },    .6 },
    { "bell",   { 1, 2, 2.4, 3, 4, 5.4 },           { .5, 1, .5, .3, .35, .15 },  { 2.6, 4, 5, 6, 8, 14 },      .2 },
    { "chime",  { 1, 2.76, 5.4, 0, 0, 0 },          { 1, .3, .1, 0, 0, 0 },       { 5, 10, 22, 0, 0, 0 },       .15 },
    { "glass",  { 1, 2.32, 4.25, 6.63, 0, 0 },      { 1, .5, .3, .15, 0, 0 },     { 13, 20, 32, 50, 0, 0 },     .25 },
    { "skin",   { 1, 1.59, 2.14, 2.3, 2.65, 2.9 },  { 1, .6, .4, .3, .2, .2 },    { 16, 22, 28, 32, 40, 44 },   .5 },
    { "stone",  { 1, 1.9, 3.1, 4.6, 6.3, 0 },       { 1, .8, .7, .5, .3, 0 },     { 85, 100, 120, 150, 180, 0 }, 1 },
    { "bone",   { 1, 2.4, 3.9, 5.7, 0, 0 },         { 1, .6, .4, .2, 0, 0 },      { 70, 90, 120, 150, 0, 0 },   .7 },
    { "piece",  { 1, 2.724, 5.034, 8.31, 0, 0 },    { .6, .9, .55, .3, 0, 0 },    { 65, 89, 137, 216, 0, 0 },   .9 },
    { "cork",   { 1, 1.8, 2.7, 0, 0, 0 },           { 1, .3, .1, 0, 0, 0 },       { 48, 80, 120, 0, 0, 0 },     .3 },
    { "rubber", { 1, 2, 3, 4.1, 5.2, 0 },           { 1, .8, .5, .3, .2, 0 },     { 60, 70, 90, 110, 130, 0 },  .2 }
};

static const Stuff *Stuff_Named(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof(kStuff) / sizeof(*kStuff); i++) if (!strcmp(kStuff[i].name, name)) return kStuff + i;
    Fail("what is %s?", name);
    return 0;
}

typedef struct { double a, b; } Ring;

/* One step of something that rings at f and widens by `wide` Hz. */
static double Rings(Ring *r, double in, double f, double wide, double rate)
{
    const double k = exp(-TAU / 2 * wide / rate), v = in + 2 * k * cos(TAU * f / rate) * r->a - k * k * r->b;

    r->b = r->a;
    r->a = v;
    return v;
}

static unsigned long sDice;

static double Noise(void)               /* -1 to 1 */
{
    sDice = (sDice * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
    return (double)(sDice >> 16) / 32768.0 - 1;
}

static double Along(Line l, double p) { return l.from * pow(l.to / l.from, p); }

/* The three places where a throat rings, and how loud: a e i o u m */
static void Vowel(char c, double *f)
{
    static const double kForm[6][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 300, 2200, 2950 },
                                        { 500, 850, 2400 }, { 320, 800, 2240 }, { 260, 1000, 2100 } };
    const char *at = strchr("aeioum", c);
    int i;

    if (!at || !c) Fail("vowel %c", c);
    for (i = 0; i < 3; i++) f[i] = kForm[at - "aeioum"][i];
}

static double Clamp(double x, double most) { return x < most ? x : most; }

/* One stroke of a layer, from sample `from` on. */
static void Stroke(const Layer *l, double *x, long from, double rate, double loud, double bend)
{
    const long n = (long)(l->l * rate);
    double phase = 0, low = 0, other = 0, turn = 0, was = 0;
    Ring ring[6];
    long i;
    int k;

    memset(ring, 0, sizeof(ring));
    for (i = 0; i < n && from + i < MOST; i++) {
        const double t = i / rate, p = t / l->l, f = Along(l->pitch, p) * bend * pow(2, l->vib / 1200 * sin(TAU * 6 * t));
        double v = 0, shape = Clamp(t / l->in, 1) * Clamp((l->l - t) / l->out, 1) * exp(-l->d * t);

        if (l->trem > 0) shape *= .55 + .45 * cos(TAU * l->trem * t);
        phase += TAU * f / rate;
        if (!strcmp(l->kind, "tone")) {
            for (k = 1; k < 16 && k * f < 9000; k++) v += sin(k * phase) / pow(k, l->h) * (k > 1 && l->h > 8 ? 0 : 1);
            v += l->breath * Rings(&ring[0], Noise() * .06, f * 2, 500, rate);
        } else if (!strcmp(l->kind, "blow")) {          /* noise round a pitch: air, steam, brushes */
            v = Rings(&ring[0], Noise(), f, f / l->q, rate) * sin(TAU * Clamp(f / rate, .25)) * sqrt(1 / l->q) * .5;
            low += Clamp(f / rate, .4) * (v - low);     /* nothing far below it */
            v -= low * .7;
        } else if (!strcmp(l->kind, "drop")) {          /* a bubble: it rises as it closes */
            v = sin(phase * (1 + .35 * p));
            shape *= sin(TAU / 2 * p);
        } else if (!strcmp(l->kind, "hit")) {
            const Stuff *s = Stuff_Named(l->stuff);

            for (k = 0; k < 6; k++) {
                const double at = f * s->over[k];

                if (s->over[k] == 0 || at > 9000) continue;
                v += s->loud[k] * pow(l->hard, k) * sin(TAU * at * t) * exp(-t * s->decay[k] * (1 + l->rough) * sqrt(Along(l->pitch, 0) / 600));
            }
            /* the touch itself */
            low += Clamp(TAU * 3500 * l->hard / rate, 1) * (Noise() - low);
            v += s->touch * l->hard * low * exp(-t * 320) * 1.6;
        } else if (!strcmp(l->kind, "rub")) {           /* it sticks and slips, so many times a second */
            const Stuff *s = Stuff_Named(l->stuff);
            const double slips = Along(l->rate, p);

            turn += slips / rate * (1 + l->rough * Noise() * 6);
            if (turn >= 1) { turn -= floor(turn); other = 1 - .5 * l->rough * fabs(Noise()); } else other = 0;
            for (k = 0; k < 6; k++)
                if (s->over[k] > 0 && f * s->over[k] < 9000)
                    v += s->loud[k] * Rings(&ring[k], other, f * s->over[k], s->decay[k] * 1.3, rate)
                         * sin(TAU * f * s->over[k] / rate);
            v += l->breath * Rings(&ring[5], Noise() * .1, f * 2.5, f * 2, rate) * .3;
        } else if (!strcmp(l->kind, "voice")) {
            double a[3], b[3], g;

            Vowel(l->vowel[0], a);
            Vowel(l->vowel[1] == '>' ? l->vowel[2] : l->vowel[0], b);
            /* breath pushes the folds apart: a soft saw, a little uneven, every second one weaker when rough */
            turn += f / rate * (1 + .02 * Noise());
            if (turn >= 1) { turn -= 1; other = 1 - other; }
            g = turn < .6 ? .5 - .5 * cos(TAU / 2 * turn / .6) : Clamp((.72 - turn) / .12, 1);
            if (g < 0) g = 0;
            g *= 1 - l->rough * other;
            g += l->breath * Noise() * .25;
            v = g - was;
            was = g;
            for (g = 0, k = 0; k < 3; k++) {
                static const double kLoud[3] = { 1, .75, .35 }, kWide[3] = { 90, 120, 200 };
                const double at = (a[k] + (b[k] - a[k]) * Clamp(p * 1.4, 1)) * l->size;

                g += kLoud[k] * Rings(&ring[k], v, at, kWide[k], rate);
            }
            v = g * .3;
        } else Fail("%s?", l->kind);
        x[from + i] += v * shape * loud * l->a;
    }
}

/* Take n of a sound at `rate`; how many samples. */
static long Make(const Sound *s, int take, double rate, double *x)
{
    /* where the takes lie apart from each other, in spreads */
    static const double kApart[TAKES] = { 0, -1, .8, -.45, 1.4, -1.5, .4, -.75, 1.1, -.2, 1.7, -1.2, .6, -1.7, .2, -.6 };
    long most = 0;
    int i, r;

    memset(x, 0, MOST * sizeof(*x));
    sDice = 77 + (unsigned long)take * 9973;
    for (i = 0; s->name[i]; i++) sDice = sDice * 31 + (unsigned char)s->name[i];
    for (i = 0; i < s->layers; i++) {
        Layer l = s->layer[i];
        double t = l.t, bend = 1, loud = 1;

        if (l.stuff[0] == '%') snprintf(l.stuff, sizeof(l.stuff), "%s", s->stuff[take % s->stuffs]);
        if (l.pitch.slot > 0) {
            const int k = l.pitch.slot - 1, e = l.pitch.end - 1;

            if (!s->notes[k] || !s->notes[e]) Fail("%s has no notes", s->name);
            l.pitch.from = s->note[k][take % s->notes[k]];
            l.pitch.to = s->note[e][take % s->notes[e]];
        } else if (l.pitch.slot == 0) bend = pow(2, kApart[take] * s->spread / 100 * 1.44);
        l.rate.from *= 1 + kApart[(take + 3) % TAKES] * s->spread / 100;
        l.rate.to *= 1 + kApart[(take + 5) % TAKES] * s->spread / 100;
        if (i) t *= 1 + kApart[(take + i) % TAKES] * s->spread / 60;
        for (r = 0; r < l.x; r++) {
            const long from = (long)(t * rate);

            Stroke(&l, x, from, rate, loud, l.pitch.slot || l.x == 1 ? bend : bend * (1 + Noise() * s->spread / 100));
            if (from + (long)(l.l * rate) > most) most = from + (long)(l.l * rate);
            loud *= l.fall;
            t += l.every * (1 + (l.x > 1 ? Noise() * s->spread / 50 : 0));
        }
    }
    return most < MOST ? most : MOST;
}

/* ---- made to fit ---- */

/* Half the rate, and what does not fit in it gone. */
static long Halve(double *x, long n)
{
    static double y[MOST];
    double tap[32];
    long i;
    int k;

    for (k = 0; k < 32; k++) {
        const double at = k - 15.5;

        tap[k] = sin(TAU / 2 * at * .46) / (TAU / 2 * at) * (.42 - .5 * cos(TAU * (k + .5) / 32) + .08 * cos(2 * TAU * (k + .5) / 32));
    }
    for (i = 0; i < n / 2; i++)
        for (y[i] = 0, k = 0; k < 32; k++) {
            const long at = 2 * i + k - 15;

            if (at >= 0 && at < n) y[i] += tap[k] * x[at];
        }
    memcpy(x, y, (size_t)(n / 2) * sizeof(*x));
    return n / 2;
}

/* dB(A) of the loudest eighth of a second: how loud a short sound seems */
static double Loud(const float *x, long n, double rate)
{
    const long part = (long)(rate / 8);
    float *y = calloc((size_t)(n + part), sizeof(float));
    double most = -120;
    long i;

    if (!y) Fail("no memory");
    memcpy(y, x, (size_t)n * sizeof(float));
    for (i = 0; i == 0 || i + part / 2 < n; i += part / 4) {
        Measure m;

        Measure_Sound(&m, y + i, (int)part, rate);
        if (m.loud > most) most = m.loud;
    }
    free(y);
    return most;
}

/* As loud as wanted, its peaks rounded off if they must be. What was reached. */
static double Drive(const double *x, float *y, long n, double wanted, double rate)
{
    double top = 1e-9, gain, step = 24, got = 0;
    long i;
    int turn;

    for (i = 0; i < n; i++) if (fabs(x[i]) > top) top = fabs(x[i]);
    gain = -30;
    for (turn = 0; turn < 14; turn++) {
        for (i = 0; i < n; i++) y[i] = (float)(.94 * tanh(x[i] / top * pow(10, gain / 20)));
        got = Loud(y, n, rate);
        if (got < wanted && gain < 12) gain += step;
        else gain -= step;
        step /= 1.7;
    }
    return got;
}

/* ---- what may go out ---- */

typedef struct { long n; double loud, low, bright, band[BANDS]; float *x; } Take;

static void Look(Take *t, double rate)
{
    Measure m;
    double sum = 0, all = 1e-12;
    int i;
    float *y = calloc((size_t)t->n + (size_t)rate, sizeof(float));

    if (!y) Fail("no memory");
    memcpy(y, t->x, (size_t)t->n * sizeof(float));
    Measure_Sound(&m, t->x, (int)t->n, rate);
    Measure_Bands(t->band, y, (int)(t->n + (long)(rate / 4)), rate);
    for (i = 0; i < BANDS; i++) {
        const double e = pow(10, t->band[i] / 10);

        sum += e * log(Band_Hz(i));
        all += e;
    }
    t->low = m.low;
    t->bright = exp(sum / all);
    free(y);
}

/* A tone or a struck thing that is given as a note must be that note. */
static void Tuned(const Sound *s, int take)
{
    static double x[MOST];
    static float y[MOST];
    int i;

    for (i = 0; i < s->layers; i++) {
        const Layer *l = &s->layer[i];
        Sound one = *s;
        double hz, got;
        long n, k;

        if ((strcmp(l->kind, "tone") && strcmp(l->kind, "hit")) || !l->pitch.slot || l->pitch.slot != l->pitch.end || l->vib > 0 || l->trem > 0
            || l->pitch.from != l->pitch.to) continue;
        one.layers = 1;
        one.layer[0] = *l;
        one.layer[0].t = 0;
        one.layer[0].x = 1;
        hz = l->pitch.slot > 0 ? s->note[l->pitch.slot - 1][take % s->notes[l->pitch.slot - 1]] : l->pitch.from;
        if (l->l * hz < 14) continue;           /* a click has no pitch */
        n = Halve(x, Halve(x, Make(&one, take, MAC, x)));
        for (k = 0; k < n; k++) y[k] = (float)x[k];
        n = (long)(n < 1400 ? n : 1400);
        got = Measure_Pitch(y + 60, (int)n - 60, MAC / 4, hz);
        if (!strcmp(l->kind, "hit")) {          /* its overtones are no octaves: only the lowest counts */
            const double want = hz;
            double re = 0, im = 0, best = 0, f;

            for (got = 0, f = want * .97; f < want * 1.03; f *= 1.0006) {
                for (re = im = 0, k = 60; k < n; k++) { re += y[k] * cos(TAU * f * k / (MAC / 4)); im += y[k] * sin(TAU * f * k / (MAC / 4)); }
                if (re * re + im * im > best) { best = re * re + im * im; got = f; }
            }
        }
        if (got <= 0 || fabs(1200 * log(got / hz) / log(2)) > 15)
            Wrong("%s-%d layer %d: %.1f Hz wanted, %.1f heard", s->name, take + 1, i + 1, hz, got);
    }
}

static void Judge(const Sound *s, const Take *take, int takes, const char *tier)
{
    int a, b, i;

    for (a = 0; a < takes; a++) {
        if (fabs(take[a].loud - s->loud) > 1.5) Wrong("%s %s-%d: %.1f dBA, wanted %.1f", tier, s->name, a + 1, take[a].loud, s->loud);
        if (take[a].low > .6) Wrong("%s %s-%d: %.0f%% of it lies below 300 Hz, an SE's speaker says nothing", tier, s->name, a + 1, 100 * take[a].low);
        if (!s->loop && (fabs(take[a].x[0]) > .06 || fabs(take[a].x[take[a].n - 1]) > .02)) Wrong("%s %s-%d clicks", tier, s->name, a + 1);
        if (s->often && take[a].n > .36 * MAC / 4) Wrong("%s %s-%d: heard often, and %.2f s long", tier, s->name, a + 1, take[a].n / (MAC / 4));
        for (b = 0; b < a; b++) {
            double sum = 0;
            const long n = take[a].n < take[b].n ? take[a].n : take[b].n;
            double same = 0, x = 1e-9, y = 1e-9;

            for (i = 0; i < BANDS; i++) {
                const double u = fmax(take[a].band[i], -60), v = fmax(take[b].band[i], -60);

                sum += (u - v) * (u - v);
            }
            for (i = 0; i < n; i++) { same += take[a].x[i] * take[b].x[i]; x += take[a].x[i] * take[a].x[i]; y += take[b].x[i] * take[b].x[i]; }
            if (sqrt(sum / BANDS) < .8 && fabs(same / sqrt(x * y)) > .9) Wrong("%s %s-%d is %s-%d again", tier, s->name, a + 1, s->name, b + 1);
        }
    }
    /* takes with notes of their own are told apart by them */
    for (a = 0; s->notes[0] && a < takes; a++)
        for (b = 0; b < a; b++)
            if (s->note[0][a % s->notes[0]] == s->note[0][b % s->notes[0]]
                && (!s->notes[1] || s->note[1][a % s->notes[1]] == s->note[1][b % s->notes[1]])
                && (!s->stuffs || !strcmp(s->stuff[a % s->stuffs], s->stuff[b % s->stuffs])))
                Wrong("%s %s-%d and %d: the same notes", tier, s->name, b + 1, a + 1);
    if (s->often && s->takes < 3) Wrong("%s: heard often, and only %d takes", s->name, s->takes);
    if (s->often && s->loud > -19) Wrong("%s: heard often, and so loud", s->name);
}

/* ---- out ---- */

static float sRow[2][44100 * 200];
static long sAt[2];

static void Save(const char *out, const char *tier, const Sound *s, int take, const float *x, long n, double rate, int bits)
{
    char path[500];

    if (snprintf(path, sizeof(path), "%s/%s/%s-%d.wav", out, tier, s->name, take + 1) >= (int)sizeof(path)) Fail("path too long");
    Wav_Write(path, x, (int)n, rate, bits);
}

/* The end into the beginning, so that it can go round. */
static long Round(double *x, long n)
{
    const long over = n / 5;
    long i;

    for (i = 0; i < over; i++) x[i] = x[i] * sqrt((double)i / over) + x[n - over + i] * sqrt(1 - (double)i / over);
    return n - over;
}

static const char *const kNumber[TAKES + 1] = { "", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16" };

/* A take for the Macs' 11 kHz: whole, or cut short for an SE. */
static void Eleven(const char *out, const char *tier, const Sound *s, int i, double cut, Take *t)
{
    static double x[MOST];
    static float y[MOST];
    long k, n = Halve(x, Halve(x, Make(s, i, MAC, x)));

    if (cut > 0 && n > cut * MAC / 4) {
        const long fade = (long)(cut * MAC / 4 * .3);

        n = (long)(cut * MAC / 4);
        for (k = 0; k < fade; k++) x[n - 1 - k] *= .5 - .5 * cos(TAU / 2 * k / fade);
    }
    if (s->loop) n = Round(x, n);
    n &= ~1L;
    t->loud = Drive(x, y, n, s->loud, MAC / 4);
    t->n = n;
    t->x = malloc((size_t)n * sizeof(float));
    if (!t->x) Fail("no memory");
    memcpy(t->x, y, (size_t)n * sizeof(float));
    Look(t, MAC / 4);
    Save(out, tier, s, i, y, n, MAC / 4, 8);
}

static void Heard_Next(int row, const Sound *s, const float *y, long n, double rate)
{
    int r;

    for (r = 0; r < (s->loop ? 3 : 1); r++) { memcpy(sRow[row] + sAt[row], y, (size_t)n * sizeof(float)); sAt[row] += n; }
    sAt[row] += (long)(rate * .3);
    if (sAt[row] > 44100L * 190) Fail("the preview is full");
}

static void One(const char *out, const Sound *s, FILE *table)
{
    static double x[MOST];
    static float y[MOST];
    Take take[TAKES], small[TAKES];
    double kb = 0, longest = 0, shortest = 99, bright = 0;
    int i;

    memset(take, 0, sizeof(take));
    memset(small, 0, sizeof(small));
    for (i = 0; i < s->takes; i++) {
        long n = Halve(x, Make(s, i, MODERN, x));

        if (s->loop) n = Round(x, n);
        Drive(x, y, n, s->loud, MODERN / 2);
        Save(out, "modern", s, i, y, n, MODERN / 2, 16);
        Heard_Next(0, s, y, n, MODERN / 2);
        n = Halve(x, Make(s, i, MAC, x));
        if (s->loop) n = Round(x, n);
        Drive(x, y, n, s->loud, MAC / 2);
        Save(out, "mac22", s, i, y, n, MAC / 2, 8);
        Eleven(out, "mac11", s, i, 0, &take[i]);
        longest = fmax(longest, take[i].n / (MAC / 4));
        shortest = fmin(shortest, take[i].n / (MAC / 4));
        bright += take[i].bright / s->takes;
        if (i < s->se) {
            Eleven(out, "macse", s, i, s->cut, &small[i]);
            Heard_Next(1, s, small[i].x, small[i].n, MAC / 4);
            if (s->load < 0 || i < s->load) kb += (small[i].n + 42) / 1024.0;
        }
        Tuned(s, i);
    }
    sAt[0] += (long)(MODERN / 2 * .35);
    sAt[1] += (long)(MAC / 4 * .35);
    Judge(s, take, s->takes, "mac11");
    Judge(s, small, s->se, "macse");
    printf("  %-10s %2d takes %4.2f to %4.2f s  %5.1f dBA  about %4.0f Hz  low %2.0f%%  rank %d  SE %d, %4.1f KB%s%s\n", s->name, s->takes,
           shortest, longest, take[0].loud, bright, 100 * take[0].low, s->rank, s->se, kb, s->often ? "  often" : "", s->loop ? "  loop" : "");
    fprintf(table, "| `%s-1`%s%s%s | %s | %.2f s | %.0f | %d | ", s->name, s->takes > 1 ? " to " : "", s->takes > 1 ? kNumber[s->takes] : "",
            s->loop ? ", loops" : "", s->when, longest, s->loud, s->rank);
    if (s->se) fprintf(table, "%d, %.1f KB%s |\n", s->se, kb, s->instead ? ", in place of the other people's" : "");
    else fprintf(table, "none |\n");
    if (!s->instead) sBudget -= kb;
    for (i = 0; i < s->takes; i++) free(take[i].x);
    for (i = 0; i < s->se; i++) free(small[i].x);
}

static void Header(const char *path)
{
    FILE *f = fopen(path, "w");
    int i, k, at = 0;

    if (!f) Fail("no %s", path);
    fprintf(f, "/* Made by foley from sounds/%s.txt: do not edit. NAME-1.wav is number SND_NAME, NAME-2.wav the next. */\n", sGame);
    fprintf(f, "enum {\n");
    for (i = 0; i < sSounds; i++) {
        fprintf(f, "    SND_");
        for (k = 0; sSound[i].name[k]; k++) fputc(toupper((unsigned char)sSound[i].name[k]), f);
        fprintf(f, " = %d,\n", at);
        at += sSound[i].takes;
    }
    fprintf(f, "    SOUNDS = %d\n};\n", at);
    fprintf(f, "/* For each sound: how many takes, how many of them on a Mac SE, its rank. Sounds in order. */\n");
    fprintf(f, "#define SOUND_TAKES { \\\n");
    for (at = 0, i = 0; i < sSounds; at += sSound[i++].takes)
        fprintf(f, "    { %d, %d, %d, %d }%s /* %s */ \\\n", at, sSound[i].takes, sSound[i].se, sSound[i].rank,
                i + 1 < sSounds ? "," : "", sSound[i].name);
    fprintf(f, "}\n");
    if (fclose(f)) Fail("no %s", path);
}

/* foley -m FILES: what there is already. .snd: samples after a header of 42 bytes. */
static int Heard(int n, char **file)
{
    int i;

    for (i = 0; i < n; i++) {
        const char *name = strrchr(file[i], '/') ? strrchr(file[i], '/') + 1 : file[i];
        double rate = 11127.27, peak = 0;
        Take t;
        long k;

        if (strstr(name, ".snd")) {
            static unsigned char b[400000];
            FILE *f = fopen(file[i], "rb");

            if (!f) Fail("no %s", file[i]);
            t.n = (long)fread(b, 1, sizeof(b), f) - 42;
            fclose(f);
            if (t.n < 1) Fail("%s is empty", file[i]);
            t.x = malloc((size_t)t.n * sizeof(float));
            if (!t.x) Fail("no memory");
            for (k = 0; k < t.n; k++) t.x[k] = (float)((b[k + 42] - 128) / 128.0);
        } else t.n = Wav_Read(file[i], &t.x, &rate);
        for (k = 0; k < t.n; k++) if (fabs(t.x[k]) > peak) peak = fabs(t.x[k]);
        Look(&t, rate);
        printf("| %.*s | %.2f | %.1f | %.2f | %.0f | %.0f |\n", (int)strcspn(name, "."), name, t.n / rate, Loud(t.x, t.n, rate), peak,
               t.bright, 100 * t.low);
        free(t.x);
    }
    return 0;
}

/* foley -s SCENE SOUNDS OUT: a moment of play, as a preview. SCENE: "music FILE DB [FROM]", and lines
 * "SECONDS NAME [TIMES EVERY [DB]]", the takes going round. */
static int Scene(char **a)
{
    const double rate = MODERN / 2;
    const long most = (long)(rate * 90);
    float *mix = calloc((size_t)most, sizeof(float));
    FILE *f = fopen(a[0], "r");
    char line[300], name[200], path[600];
    long last = 0, i;
    int over = 0;

    if (!f || !mix) Fail("no %s", a[0]);
    while (fgets(line, sizeof(line), f)) {
        double at, its, every = .5, db = 0, from = 0;
        float *x;
        int times = 1, take = 1, k, n;

        if (line[0] == ';' || line[0] == '\n') continue;
        if (sscanf(line, "music %199s %lf %lf", name, &db, &from) >= 2) {
            n = Wav_Read(name, &x, &its);
            if (!n) Fail("no %s", name);
            for (i = 0; i < most && i + (long)(from * its) < n; i++) mix[i] += x[i + (long)(from * its)] * (float)pow(10, -db / 20);
            free(x);
            continue;
        }
        if (sscanf(line, "%lf %199s %d %lf %lf", &at, name, &times, &every, &db) < 2) Fail("scene: %s", line);
        if (strchr(name, '#')) { take = atoi(strchr(name, '#') + 1); *strchr(name, '#') = 0; }
        for (k = 0; k < times; k++) {
            const long to = (long)((at + k * every * (1 + .04 * (k * 7 % 5 - 2) / 2.0)) * rate);

            snprintf(path, sizeof(path), "%.300s/%.100s-%d.wav", a[1], name, take++);
            n = Wav_Read(path, &x, &its);
            if (!n) {                       /* round again */
                snprintf(path, sizeof(path), "%.300s/%.100s-1.wav", a[1], name);
                take = 2;
                n = Wav_Read(path, &x, &its);
            }
            if (!n) Fail("scene: no %s", name);
            for (i = 0; i < n && to + i < most; i++) mix[to + i] += x[i] * (float)pow(10, -db / 20);
            if (to + n > last) last = to + n < most ? to + n : most;
            free(x);
        }
    }
    fclose(f);
    for (i = 0; i < last; i++) if (fabs(mix[i]) > .99) { over++; mix[i] = mix[i] > 0 ? .99F : -.99F; }
    for (i = 0; i < rate / 2 && i < last; i++) mix[last - 1 - i] *= (float)(i / (rate / 2));
    Wav_Write(a[2], mix, (int)last, rate, 16);
    printf("%s: %.0f s, %d samples clipped\n", strrchr(a[2], '/') ? strrchr(a[2], '/') + 1 : a[2], last / rate, over);
    free(mix);
    return over > 20;
}

/* foley -o MUSIC DB SOUNDS: how much of what an ear gets of each sound lies in bands where it is louder than the
 * music, that being turned down by DB and at its loudest in that band. */
static int Over(int n, char **file)
{
    double music[BANDS], rate, least = 1, sum = 0;
    float *x;
    int m, i, b, few = 0;

    if (n < 3 || !(m = Wav_Read(file[0], &x, &rate))) Fail("no music");
    Measure_Bands(music, x, m, rate);
    free(x);
    printf("  over %s, %s dB down:", strrchr(file[0], '/') ? strrchr(file[0], '/') + 1 : file[0], file[1]);
    for (i = 2; i < n; i++) {
        double clear = 0, all = 1e-12;
        Take t;

        t.n = Wav_Read(file[i], &t.x, &rate);
        if (!t.n) Fail("no %s", file[i]);
        Look(&t, rate);
        free(t.x);
        for (b = 0; b < BANDS; b++) {
            const double f = Band_Hz(b) * Band_Hz(b);
            const double ear = 2 + 20 * log10(148693636.0 * f * f / ((f + 424.36) * (f + 148693636.0) * sqrt((f + 11599.29) * (f + 544496.41))));
            const double heard = pow(10, (t.band[b] + ear) / 10);

            all += heard;
            if (t.band[b] > music[b] - atof(file[1])) clear += heard;
        }
        clear /= all;
        sum += clear;
        if (clear < least) least = clear;
        if (clear < .5) {
            const char *name = strrchr(file[i], '/') ? strrchr(file[i], '/') + 1 : file[i];

            printf(" %.*s %.0f%%", (int)strcspn(name, "."), name, 100 * clear);
            few++;
        }
    }
    printf("%s mean %.0f%%, least %.0f%%, %d of %d under half\n", few ? ";" : "", 100 * sum / (n - 2), 100 * least, few, n - 2);
    return 0;
}

int main(int argc, char **argv)
{
    char path[500];
    double budget;
    FILE *table;
    int i, files = 0;

    if (argc > 2 && !strcmp(argv[1], "-m")) return Heard(argc - 2, argv + 2);
    if (argc == 5 && !strcmp(argv[1], "-s")) return Scene(argv + 2);
    if (argc > 2 && !strcmp(argv[1], "-o")) return Over(argc - 2, argv + 2);
    if (argc != 4) return 2;
    Read(argv[1]);
    budget = sBudget;
    snprintf(path, sizeof(path), "%s/table.md", argv[2]);
    table = fopen(path, "w");
    if (!table) Fail("no %s", path);
    fprintf(table, "| File | When | Length | dB(A) | Rank | SE: takes, KB |\n|---|---|---|---|---|---|\n");
    for (i = 0; i < sSounds; i++) { One(argv[2], &sSound[i], table); files += sSound[i].takes; }
    fclose(table);
    snprintf(path, sizeof(path), "%s/sounds.h", argv[2]);
    Header(path);
    snprintf(path, sizeof(path), "%s-modern.wav", argv[3]);
    Wav_Write(path, sRow[0], (int)sAt[0], MODERN / 2, 16);
    snprintf(path, sizeof(path), "%s-macse.wav", argv[3]);
    Wav_Write(path, sRow[1], (int)sAt[1], MAC / 4, 8);
    if (sBudget < 0) Wrong("%.1f KB on a Mac SE, %.0f allowed", budget - sBudget, budget);
    printf("%s: %d sounds, %d files, %.1f of %.0f KB on a Mac SE, %d wrong\n", sGame, sSounds, files, budget - sBudget, budget, sWrong);
    return sWrong != 0;
}
