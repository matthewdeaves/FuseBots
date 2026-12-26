/*
 * main.c -- compose SCORES OUT PREVIEW GAME [effect.wav...]
 *
 * Reads SCORES/band.txt and every SCORES/NAME.score, and NAME.se.score for a
 * Mac SE. Writes OUT/{macse,mac11,mac22}/ (band.bank, NAME.tune, and NAME.wav of
 * a `sample`), OUT/modern/NAME.wav, and all of it as sound to PREVIEW. Every
 * piece is played to its end and measured; what must not be ends with 1.
 */
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../player/tune.h"
#include "measure.h"
#include "pack.h"
#include "score.h"
#include "emit.h"
#include "feel.h"

#define MOST_SCORES 160
#define MODERN_RATE 22050
#define OUT_OF_TUNE 6.0         /* cents */
#define UNDER       15.0        /* dB */
#define CLEAR       0.85
#define SLOW        0.4         /* seconds */
#define ROOM_ABOVE  0.93        /* a mixer behind the player rounds */

static Band sBand;
static StudioBand sPlays;           /* the same, for the studio */
static Studio *sStudio;
static StudioPiece sPiece[MOST_SCORES];
static int sPieces;
static Score sScore[MOST_SCORES];
static int sScores, sWrong;
static const char *sOut, *sPreview, *sGame;

static void Wrong(const char *who, const char *what)
{
    printf("    WRONG %s: %s\n", who, what);
    sWrong++;
}

static int By_Name(const void *a, const void *b)
{
    return strcmp((*(const struct dirent *const *)a)->d_name,
                  (*(const struct dirent *const *)b)->d_name);
}
static int Is_Score(const struct dirent *d)
{
    const size_t n = strlen(d->d_name);

    return n > 6 && !strcmp(d->d_name + n - 6, ".score");
}
static int By_Name2(const struct dirent **a, const struct dirent **b)
{
    return By_Name(a, b);
}

/* DIR/feelings.txt: what is meant with each piece, written before its notes. Where a game
 * has one, it alone says so. */
static void Read_Feelings(const char *dir)
{
    char line[320], name[64];
    FILE *f;
    int i;

    snprintf(line, sizeof(line), "%s/feelings.txt", dir);
    f = fopen(line, "r");
    if (!f) return;
    for (i = 0; i < sScores; i++)
        if (sScore[i].feeling[0]) Fail("%s: its feeling belongs into feelings.txt", sScore[i].file);
    while (fgets(line, sizeof(line), f)) {
        int at = 0, used = 0;

        if (line[0] == ';' || sscanf(line, "%63s %n", name, &at) != 1) continue;
        line[strcspn(line, "\n")] = 0;
        for (i = 0; i < sScores; i++) {
            if (strcmp(sScore[i].file, name)) continue;
            snprintf(sScore[i].feeling, sizeof(sScore[i].feeling), "%s", line + at);
            used = 1;
        }
        if (!used) printf("  not composed yet: %s\n", name);
    }
    fclose(f);
    for (i = 0; i < sScores; i++)
        if (!sScore[i].feeling[0]) Fail("%s: feelings.txt does not say what it is for", sScore[i].file);
}

static void Read_All(const char *dir)
{
    struct dirent **list;
    char path[512], name[64];
    int n, i;

    snprintf(path, sizeof(path), "%s/band.txt", dir);
    Band_Read(&sBand, path);
    n = scandir(dir, &list, Is_Score, By_Name2);
    for (i = 0; i < n; i++) {
        Score *s = &sScore[sScores++];
        char *dot;

        if (sScores > MOST_SCORES) Fail("too many scores");
        snprintf(path, sizeof(path), "%s/%s", dir, list[i]->d_name);
        snprintf(name, sizeof(name), "%.*s", (int)strlen(list[i]->d_name) - 6, list[i]->d_name);
        Score_Read(s, &sBand, path, name);
        snprintf(s->file, sizeof(s->file), "%.60s", list[i]->d_name);
        dot = strstr(s->file, ".se.score");
        s->se = dot != 0;
        *strchr(s->file, '.') = 0;
    }
    Read_Feelings(dir);
}

static void Write(const char *tier, const char *name, const char *end, const Bytes *b)
{
    char path[512];
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s", sOut, tier);
    mkdir(path, 0777);
    snprintf(path, sizeof(path), "%s/%s/%s.%s", sOut, tier, name, end);
    f = fopen(path, "wb");
    if (!f || fwrite(b->data, 1, (size_t)b->size, f) != (size_t)b->size) Fail("cannot write %s", path);
    fclose(f);
}

static void Preview(const Score *s, const char *tier, const float *x, int n, double rate, int bits)
{
    char path[512];

    snprintf(path, sizeof(path), "%s/%s-%s-%s.wav", sPreview, sGame, s->file, tier);
    Wav_Write(path, x, n, rate, bits);
}

/* ---- the notes that sound against those that are written ---- */

typedef struct { int notes, bad; double worst, sum; } Tuning;

/* x is one part alone. Notes long enough to be measured are. */
static void Check_Part(Tuning *t, const Score *s, int part, const float *x, int n, double rate)
{
    const double tick = rate / TICKS_A_SEC;
    const int in = s->part[part].instrument;
    int o, i, at = 0;

    if (in < 0) return;
    for (o = 0; o < s->orders; o++) {
        const Section *sec = &s->section[s->order[o]];
        int step = 0;

        for (i = 0; i < sec->notes[part]; i++) {
            const Note *q = &sec->note[part][i];
            const int pair = s->even + s->odd, to = step + q->steps;
            int from = step / 2 * pair + (step & 1) * s->even;
            int end = to / 2 * pair + (to & 1) * s->even;
            const double hz = q->pitch < 0 ? 0 : Note_Hz(q->pitch)
                * pow(2, sBand.instrument[in].detune / 2400.0 * (rate == MODERN_RATE));
            double got, cents;

            step = to;
            if (q->pitch < 0) continue;
            end -= q->touch & TOUCH_BRIEF ? (end - from) / 2 : sBand.instrument[in].gate;
            /* a slow one, once it is there and the one before is gone */
            if (sBand.instrument[in].attack < 1) from += (int)(18 / sBand.instrument[in].attack);
            if (end - from > 24) end = from + 24;
            if (sBand.instrument[in].vibrato > 0 && end - from > sBand.instrument[in].delay + 1)
                end = from + sBand.instrument[in].delay + 1;
            if ((end - from - 1) * tick < 4 * rate / hz || end - from < 4) continue;
            from += at;
            end += at;
            if (end * tick > n) continue;
            got = Measure_Pitch(x + (int)((from + 1) * tick), (int)((end - from - 1) * tick), rate, hz);
            t->notes++;
            cents = got > 0 ? 1200 * log2(got / hz) : 99;
            if (fabs(cents) > OUT_OF_TUNE) {
                t->bad++;
                if (t->bad < 4) printf("    %s %s: %d wanted %.1f Hz, %.1f cents off\n",
                                       sec->name, s->part[part].name, q->pitch, hz, cents);
            } else {
                t->sum += fabs(cents);
                if (fabs(cents) > t->worst) t->worst = fabs(cents);
            }
        }
        at += Section_Ticks(s, s->order[o]);
    }
}

/* ---- the old Macs ---- */

static int Voice_Of(const Score *s, int part)
{
    int i, v = 0;

    for (i = 0; i < part; i++) v += !s->part[i].modern_only;
    return v;
}

/* The layers in the preview: one more every `enter` bars. */
static int Entered(const Score *s, int tick)
{
    const int bar = s->bar * (s->even + s->odd) / 2;
    int n;

    if (!s->enter) return 255;
    n = tick / bar / s->enter + s->entered;
    return n > 6 ? 255 : (2 << n) - 1;
}

/* The most the voices could reach together with any choice of layers, and with
 * the loudest figure in the place of the voice that gives way. */
typedef struct { int *base, *up, *down; int figure; } Worst;

/* Plays a tune through the player, only the voices of `mute` missing. */
static int Play(const TuneBank *b, const Bytes *t, int ticks, int mute, float *x, const Score *joining)
{
    unsigned char out[TUNE_FAST];
    Tune tune;
    int i, j, on = 1;

    if (!Tune_Start(&tune, b, t->data, t->size)) return 0;
    tune.mute = (unsigned char)mute;
    for (i = 0; i < ticks; i++) {
        /* where a section ends every part must have come to its end */
        for (j = 0; tune.left == 0 && j < tune.voices; j++) on &= tune.voice[j].left == 0;
        if (joining) {
            Tune_Layers(&tune, (unsigned char)Entered(joining, i));
        }
        on &= Tune_Tick(&tune, out);
        for (j = 0; j < b->samples; j++) {
            if (x) x[i * b->samples + j] = (float)((out[j] - 128) / 128.0);
        }
    }
    return on && Tune_Tick(&tune, out) == t->data[5];
}

/* Whether each bar of a piece sounds, with its first `most` voices. */
static void Sounding(const TuneBank *b, const Bytes *t, int most, int bar, int bars, float *x, unsigned char *sounds)
{
    int i, j;

    Play(b, t, bars * bar / b->samples, 255 & ~((1 << most) - 1), x, 0);
    for (i = 0; i < bars; i++) {
        double sum = 0;

        for (j = 0; j < bar; j++) sum += x[i * bar + j] * x[i * bar + j];
        sounds[i] = sum / bar > 1e-5;
    }
}

/* A slow Mac plays only the first voices of a long piece: is it still one? The longest hole that is not in the
 * whole piece too, in bars. */
static void Few(const Score *s, const TuneBank *b, const Bytes *t, float *x)
{
    const int bar = s->bar * (s->even + s->odd) / 2 * b->samples, bars = Score_Ticks(s) * b->samples / bar;
    unsigned char *all = calloc((size_t)bars, 1), *few = calloc((size_t)bars, 1);
    int most, need = 2, i, bad = 0;

    if (s->loops && s->parts > 1 && all && few) {
        /* what an SE has too is for titles and cards, where music may take three times as much as in play */
        for (i = 0; i < sScores; i++) if (sScore[i].se && !strcmp(sScore[i].file, s->file)) need = 4;
        printf("  few %s%s, silent bars of %d, and how many running:", s->file, s->se ? " (macse)" : "", bars);
        Sounding(b, t, s->parts, bar, bars, x, all);
        for (most = 1; most < s->parts && most <= 4; most++) {
            int hole = 0, longest = 0, silent = 0;

            Sounding(b, t, most, bar, bars, x, few);
            for (i = 0; i < bars; i++) {
                hole = all[i] && !few[i] ? hole + 1 : 0;
                silent += hole > 0;
                if (hole > longest) longest = hole;
            }
            printf("  %d voice%s %d, %d", most, most > 1 ? "s" : "", silent, longest);
            bad |= most == need && longest > 2;
        }
        printf("\n");
        if (bad) Wrong(s->file, "has a hole when only its first voices play");
    }
    free(all);
    free(few);
}

static void Say(const char *tier, const Score *s, const Measure *m, const Tuning *t, long bytes)
{
    printf("  %-7s %-8s %5.1f s %5ld B  peak %3.0f%%  %5.1f dBA (most %5.1f)  "
           "<300 %2.0f%% mid %3.0f%% >6k %2.0f%%  seam %.3f of %.3f  %3d notes, worst %.1f mean %.1f cents\n",
           tier, s->file, Score_Ticks(s) / TICKS_A_SEC, bytes, 100 * m->peak, m->loud, m->most,
           100 * m->low, 100 * m->part, 100 * m->high, s->loops ? m->seam : 0, m->step,
           t->notes, t->worst, t->notes ? t->sum / t->notes : 0);
    if (t->bad) Wrong(s->file, "notes out of tune");
    if (s->loops && m->seam > m->step) Wrong(s->file, "clicks where it begins again");
}

/* Rounds the peaks off, so that an effect can be as loud as it is wanted. */
static void Drive(float *x, int n, double loud, Measure *m, double rate)
{
    double gain;
    int i;

    for (i = 0; i < n; i++) x[i] = (float)(0.95 * tanh(2 * x[i] / m->peak));
    Measure_Sound(m, x, n, rate);
    gain = pow(10, (loud - m->loud) / 20);
    if (gain * m->peak > 0.95) gain = 0.95 / m->peak;
    for (i = 0; i < n; i++) x[i] *= (float)gain;
    Measure_Sound(m, x, n, rate);
}

static void Add_Worst(Worst *w, const float *solo, int n, int layer, int gives_way)
{
    int i;

    for (i = 0; i < n; i++) {
        int up = (int)(solo[i] * 128), down = up;

        if (gives_way) {
            if (w->figure > up) up = w->figure;
            if (-w->figure < down) down = -w->figure;
        }
        if (layer == 0 && !gives_way) {
            w->base[i] += up;
        } else {
            if (up > 0) w->up[i] += up;
            if (down < 0) w->down[i] += down;
        }
    }
}

static double Worst_Peak(const Worst *w, int n)
{
    int i, most = 0;

    for (i = 0; i < n; i++) {
        if (w->base[i] + w->up[i] > most) most = w->base[i] + w->up[i];
        if (-(w->base[i] + w->down[i]) > most) most = -(w->base[i] + w->down[i]);
    }
    return most / 128.0;
}

/* The amplitude of the loudest figure, of 127. */
static int Loudest_Figure(void)
{
    double most = 0;
    int i;

    for (i = 0; i < sBand.figures; i++)
        if (pow(10, -0.1 * (sBand.figure[i].off + 1)) > most) most = pow(10, -0.1 * (sBand.figure[i].off + 1));
    return (int)(46 * most + 1);
}

/* 48 seconds as a player hears them: the second layer after a third of them, a
 * figure every six seconds, and once the silence of a narrow escape. */
static void Preview_Events(const Score *s, const TuneBank *b, const Bytes *t)
{
    static Score as;
    const int ticks = 48 * 60, every = 6 * 60;
    unsigned char out[TUNE_FAST];
    float *x = malloc((size_t)(ticks * b->samples) * sizeof(float));
    Tune tune;
    int i, j;

    Tune_Start(&tune, b, t->data, t->size);
    Tune_Layers(&tune, 0);
    for (i = 0; i < ticks; i++) {
        if (i == ticks / 3) Tune_Layers(&tune, 2);
        if (i % every == every / 2 && i / every != 5) Tune_Figure(&tune, (short)(i / every % sBand.figures));
        if (i == 5 * every + every / 2) Tune_Break(&tune, 48);
        Tune_Tick(&tune, out);
        for (j = 0; j < b->samples; j++) x[i * b->samples + j] = (float)((out[j] - 128) / 128.0);
    }
    as = *s;
    snprintf(as.file, sizeof(as.file), "%.50s-events", s->file);
    Preview(&as, "colourmac", x, i * b->samples, b->samples * TICKS_A_SEC, 8);
    free(x);
}

/* ---- what it must never cover ---- */

static char **sEffect;
static int sEffects;

/* How loud a band is to an ear, dB: the A curve. */
static double Ear(double hz)
{
    const double f = hz * hz;

    return 2 + 20 * log10(148693636.0 * f * f / ((f + 424.36) * (f + 148693636.0) *
                                                 sqrt((f + 11599.29) * (f + 544496.41))));
}

/* From a tenth of its peak to nine tenths, in seconds: an echo is there at once. */
static double Rise(const float *x, int n, double rate)
{
    const int hop = (int)(rate / 50);
    double most = 0, begin = -1;
    int pass, i, k;

    for (pass = 0; pass < 2; pass++)
        for (i = 0; i + hop <= n; i += hop) {
            double sum = 0;

            for (k = 0; k < hop; k++) sum += x[i + k] * x[i + k];
            sum = sqrt(sum / hop);
            if (!pass) most = sum > most ? sum : most;
            else if (begin < 0 && sum > most * .1) begin = i / rate;
            else if (sum > most * .9) return i / rate - begin;
        }
    return 0;
}

/* Of what an ear gets of the effect, this much has to lie in bands (a third of an octave)
 * where the music is well under it, both at the levels they have in their files. */
static void Under(const Score *s, const char *tier, const float *x, int n, double rate)
{
    char names[96], *w;
    double music[BANDS];
    int compared = 0;

    if (!s->under[0]) return;
    Measure_Bands(music, x, n, rate);
    snprintf(names, sizeof(names), "%s", s->under);
    for (w = strtok(names, " "); w; w = strtok(0, " ")) {
        int i;

        for (i = 0; i < sEffects; i++) {
            const char *name = strrchr(sEffect[i], '/') ? strrchr(sEffect[i], '/') + 1 : sEffect[i];
            double band[BANDS], clear = 0, all = 0, its;
            float *y;
            int m, b;

            if (!strstr(name, w) || !(m = Wav_Read(sEffect[i], &y, &its))) continue;
            Measure_Bands(band, y, m, its);
            free(y);
            for (b = 0; b < BANDS; b++) {
                const double heard = pow(10, (band[b] + Ear(Band_Hz(b))) / 10);

                all += heard;
                if (band[b] - music[b] >= UNDER) clear += heard;
            }
            printf("    %-7s %-8s leaves %3.0f%% of %s\n", tier, s->file, 100 * clear / all, name);
            if (clear < CLEAR * all) Wrong(s->file, "covers a sound that players must hear");
            compared++;
        }
    }
    if (strstr(s->under, "echo")) {
        printf("    %-7s %-8s rises in %.2f s\n", tier, s->file, Rise(x, n, rate));
        if (Rise(x, n, rate) < SLOW) Wrong(s->file, "begins as fast as an echo might");
    }
    if (!compared) Wrong(s->file, "none of the effects it must not cover was given");
}

static void Old_Mac(const Score *s, const Bank *k, const char *tier)
{
    const int ticks = Score_Ticks(s);
    TuneBank b;
    Bytes t;
    void *room = malloc((size_t)Tune_BankSize(k->bytes.data, k->bytes.size));
    float *x, *solo;
    int n, i;
    double worst;
    Worst w;
    Tuning tuning = { 0, 0, 0, 0 };
    Measure m;

    Pack_Tune(&t, k, s);
    Tune_Bank(&b, k->bytes.data, room);
    n = ticks * b.samples;
    x = calloc((size_t)n, sizeof(float));
    solo = calloc((size_t)n, sizeof(float));
    w.base = calloc((size_t)n, sizeof(int));
    w.up = calloc((size_t)n, sizeof(int));
    w.down = calloc((size_t)n, sizeof(int));
    w.figure = Loudest_Figure();
    if (!Play(&b, &t, ticks, 0, x, 0)) Wrong(s->file, "its parts do not keep together, or it ends at the wrong time");
    for (i = 0; i < s->parts; i++) {
        if (s->part[i].modern_only) continue;
        Play(&b, &t, ticks, ~(1 << Voice_Of(s, i)), solo, 0);
        Check_Part(&tuning, s, i, solo, n, b.samples * TICKS_A_SEC);
        Add_Worst(&w, solo, n, s->part[i].layer, i == s->gives_way);
    }
    worst = Worst_Peak(&w, n);
    if (worst > ROOM_ABOVE) {
        printf("    %.0f%%: ", 100 * worst);
        Wrong(s->file, "no room is left above its peaks");
    }
    Measure_Sound(&m, x, n, b.samples * TICKS_A_SEC);
    m.peak = worst;
    Say(tier, s, &m, &tuning, t.size);
    Under(s, tier, x, n, b.samples * TICKS_A_SEC);
    if (s->se) {
        Feel feel;

        Feel_Of(&feel, s, &sBand, m.loud);
        Feel_Say(&feel, s);
    }
    Write(tier, s->file, "tune", &t);
    if (s->enter) Play(&b, &t, ticks, 0, x, s);
    if (k->wide == 2 || s->se) Preview(s, s->se ? "macse" : "colourmac", x, n, b.samples * TICKS_A_SEC, 8);
    else if (s->loops) Preview(s, "mac11", x, n, b.samples * TICKS_A_SEC, 8);
    if (k->wide == 1) Few(s, &b, &t, x);
    if (k->wide == 2 && s->enter && s->gives_way >= 0) Preview_Events(s, &b, &t);
    if (s->sample) {                        /* an effect among the others */
        char path[512];

        /* what still sounds at the end goes in two ticks, or it would click */
        for (i = 0; i < 2 * b.samples && i < n; i++) x[n - 1 - i] *= (float)(i / (2.0 * b.samples));
        Drive(x, n, s->loud, &m, b.samples * TICKS_A_SEC);
        printf("    as a sample: peak %.0f%%, most %.1f dBA\n", 100 * m.peak, m.most);
        for (i = n - (int)(b.samples * .3); i < n; i++)
            if (fabs(x[i]) > .05) { Wrong(s->file, "is cut off in the middle of a note"); break; }
        snprintf(path, sizeof(path), "%s/%s/%s.wav", sOut, tier, s->file);
        Wav_Write(path, x, n, b.samples * TICKS_A_SEC, 8);
    }
    free(t.data);
    free(room);
    free(x);
    free(solo);
    free(w.base);
    free(w.up);
    free(w.down);
}

static void Old_Macs(const char *tier, int se, int wide)
{
    Bank k;
    int i;

    Pack_Bank(&k, &sBand, sScore, sScores, se, wide);
    if (k.bytes.size < 16) return;
    Write(tier, "band", "bank", &k.bytes);
    printf("%s: bank %ld bytes, %d waves, %d KB once they are at every level\n", tier,
           k.bytes.size, k.waves, k.waves * TUNE_WAVE * TUNE_LEVELS / 1024);
    for (i = 0; i < sScores; i++) if (sScore[i].se == se) Old_Mac(&sScore[i], &k, tier);
    free(k.bytes.data);
}

/* ---- modern computers ---- */

static float *Memory(long n)
{
    float *x = calloc((size_t)n + 1, sizeof(float));

    if (!x) Fail("no memory");
    return x;
}

/* What a game will hear: from the studio's own 16 bits, the layers coming in. */
static float *As_In_Game(const Score *s, const StudioPiece *piece, long *n)
{
    const int layers = Studio_Layers(piece);
    float *mixed = 0;
    int layer;
    long i;

    for (layer = 0; layer < STUDIO_LAYERS; layer++) {
        short *x;
        double in = 0;

        if (!(layers >> layer & 1)) continue;
        *n = Studio_Make(sStudio, piece, 1 << layer, MODERN_RATE, &x);
        if (!*n) Fail("the studio made nothing of %s", s->file);
        if (!mixed) mixed = Memory(*n);
        for (i = 0; i < *n; i++) {
            const int here = Entered(s, (int)(i * TICKS_A_SEC / MODERN_RATE)) >> layer & 1;

            in += (here - in) * 0.002;              /* 20 ms, no click */
            mixed[i] += (float)(x[i] / 32767.0 * (layer ? in : 1));
        }
        free(x);
    }
    return mixed;
}

/* Every part by itself, without the room, where the last note still rings. */
static void Check_Modern(Tuning *tuning, const Score *s, const StudioPiece *piece)
{
    static Band dry;
    StudioBand plays;
    Studio *studio;
    int i;

    dry = sBand;
    for (i = 0; i < dry.instruments; i++) dry.instrument[i].room = 0;
    Band_Of(&dry, &plays);
    studio = Studio_Open(&plays, 0, 0);
    for (i = 0; i < s->parts; i++) {
        StudioPart part = piece->part[i];
        StudioPiece alone = *piece;
        StudioSection *sec = calloc((size_t)s->sections, sizeof(*sec));
        float *solo;
        int j;
        long got;

        for (j = 0; j < s->sections; j++) {
            sec[j] = piece->section[j];
            sec[j].note += i;
            sec[j].notes += i;
        }
        alone.section = sec;
        alone.part = &part;
        alone.parts = 1;
        got = Studio_Sum(studio, &alone, 255, MODERN_RATE, &solo);
        Check_Part(tuning, s, i, solo, (int)got, MODERN_RATE);
        free(solo);
        free(sec);
    }
    Studio_Close(studio);
}

static void Modern(const Score *s)
{
    StudioPiece *piece = &sPiece[sPieces++];
    float *x;
    Measure m;
    Tuning tuning = { 0, 0, 0, 0 };
    Feel feel;
    long n;
    double gain;

    Piece_Of(s, piece);
    n = Studio_Sum(sStudio, piece, 255, MODERN_RATE, &x);
    Measure_Sound(&m, x, (int)n, MODERN_RATE);
    if (s->sample) {                        /* its peaks rounded off, to be as loud as wanted */
        long i;

        piece->drive = 2 / m.peak;
        for (i = 0; i < n; i++) x[i] = (float)tanh(piece->drive * x[i]);
        Measure_Sound(&m, x, (int)n, MODERN_RATE);
    }
    free(x);
    gain = pow(10, (s->loud - m.loud) / 20);
    if (gain * m.peak > 0.89) {
        printf("    %s: %.1f dB softer than asked, for its peaks\n", s->file,
               20 * log10(gain * m.peak / 0.89));
        gain = 0.89 / m.peak;
    }
    piece->gain = gain;
    m.peak *= gain;
    m.loud += 20 * log10(gain);
    m.most += 20 * log10(gain);
    m.seam *= gain;
    m.step *= gain;
    Check_Modern(&tuning, s, piece);
    Say("modern", s, &m, &tuning, 2 * n);
    Feel_Of(&feel, s, &sBand, m.loud);
    Feel_Say(&feel, s);
    x = As_In_Game(s, piece, &n);
    Under(s, "modern", x, (int)n, MODERN_RATE);
    Preview(s, "modern", x, (int)n, MODERN_RATE, 16);
    free(x);
}

/* ---- what rubs ---- */

/* The pitch a part holds at a step, or -1; `began` if it starts there. */
static int Holds(const Section *sec, int part, int step, int *began)
{
    int i, at = 0;

    for (i = 0; i < sec->notes[part]; at += sec->note[part][i++].steps)
        if (step < at + sec->note[part][i].steps) {
            *began = step == at;
            return sec->note[part][i].pitch;
        }
    return -1;
}

/* Two parts a semitone apart (or a major seventh, a minor ninth) for two
 * steps or more: meant, or a slip of the pen? */
static void Rubs(const Score *s)
{
    int i, a, b, step;

    for (i = 0; i < s->sections; i++)
        for (a = 0; a < s->parts; a++)
            for (b = a + 1; b < s->parts; b++) {
                int run = 0, was = -2, wb = -2;

                if (s->part[a].instrument < 0 || s->part[b].instrument < 0) continue;
                for (step = 0; step <= s->section[i].steps; step++) {
                    int x, pa = Holds(&s->section[i], a, step, &x);
                    int pb = Holds(&s->section[i], b, step, &x);
                    const int d = pa < 0 || pb < 0 ? 0 : abs(pa - pb) % 12;

                    if (pa == was && pb == wb) { run++; continue; }
                    if (run >= 2) printf("    rubs %s %s bar %d step %d: %s %d, %s %d for %d\n",
                        s->file, s->section[i].name, (step - run) / s->bar + 1, (step - run) % s->bar,
                        s->part[a].name, was, s->part[b].name, wb, run);
                    run = d == 1 || d == 11;
                    was = run ? pa : -2;
                    wb = run ? pb : -2;
                }
            }
}

/* ---- takes that are played by one machine after another ---- */

/* The tick at which a step of a section begins. */
static int Step_Tick(const Score *s, int step)
{
    return step / 2 * (s->even + s->odd) + (step & 1) * s->even;
}

/* The part of take `take` of a, and of the one after it of b: may the end of the one
 * sound together with the beginning of the other? One machine is up to `seams` ticks
 * behind the other, so any note there may meet any that can be reached so. */
static void Seam(const Score *a, const Score *b, int take)
{
    const Section *x = &a->section[a->order[(take + 1) * (a->orders / a->takes) - 1]];
    const Section *y = &b->section[b->order[(take + 1) * (b->orders / b->takes)]];
    const int end = Step_Tick(a, x->steps);
    int p, q, i, k;

    for (p = 0; p < a->parts; p++)
        for (q = 0; q < b->parts; q++) {
            int at = 0;

            if (a->part[p].instrument < 0 || b->part[q].instrument < 0) continue;
            for (i = 0; i < x->notes[p]; at += x->note[p][i++].steps) {
                const int gone = Step_Tick(a, at + x->note[p][i].steps);
                int from = 0;

                if (x->note[p][i].pitch < 0 || gone <= end - a->seams) continue;
                for (k = 0; k < y->notes[q]; from += y->note[q][k++].steps) {
                    const int d = abs(x->note[p][i].pitch - y->note[q][k].pitch) % 12;

                    /* `late` ticks late, a's note still sounds when b's begins */
                    if (y->note[q][k].pitch < 0 || Step_Tick(b, from) >= a->seams - (end - gone)) continue;
                    if (d != 1 && d != 11) continue;
                    printf("    WRONG %s take %d, %s %d, meets %s %s %d\n", a->file, take + 1,
                           a->part[p].name, x->note[p][i].pitch, b->file, b->part[q].name, y->note[q][k].pitch);
                    sWrong++;
                }
            }
        }
}

static void Seams(void)
{
    int a, b, take, pairs = 0;

    for (a = 0; a < sScores; a++)
        for (b = 0; b < sScores; b++) {
            const Score *x = &sScore[a], *y = &sScore[b];

            if (!x->seams || x->seams != y->seams || x->takes != y->takes || x->se != y->se) continue;
            for (take = 0; take + 1 < x->takes; take++) Seam(x, y, take);
            pairs++;
        }
    if (pairs) printf("  seams: %d pairs of pieces, each take against the next\n", pairs);
}

/* ---- the plan ---- */

/* Notes that begin or sound on the first and the third beat must belong. */
static int sLeans;

/* A note that leans on the beat: the next one follows at once, a half or a whole tone away, and is at home. */
static int Resolves(const Section *sec, int p, int i, int at)
{
    const Note *q = &sec->note[p][i], *next = q + 1;
    const Triad *t;

    if (i + 1 >= sec->notes[p] || next->pitch < 0 || abs(next->pitch - q->pitch) > 2 || next->pitch == q->pitch) return 0;
    t = Section_Triad(sec, at + q->steps);
    return t && (Triad_Notes(t) | t->more) >> next->pitch % 12 & 1;
}

static void Check_Belong(const Score *s, const Section *sec, int *strong, int *weak, int *free_)
{
    static const char *const kName[12] = { "c", "c#", "d", "eb", "e", "f", "f#", "g", "ab", "a", "bb", "b" };
    const int waltz = s->bar == 12;     /* three beats, of which one is strong */
    int p, i;

    for (p = 0; p < s->parts; p++) {
        int at = 0;

        if (s->part[p].instrument < 0) continue;
        for (i = 0; i < sec->notes[p]; at += sec->note[p][i++].steps) {
            const Note *q = &sec->note[p][i];
            int step;

            if (q->pitch < 0) continue;
            for (step = at; step < at + q->steps; step++) {
                const Triad *t = Section_Triad(sec, step);
                int belongs;

                if (step % (waltz ? 4 : s->bar / 4)) continue;
                belongs = (Triad_Notes(t) | t->more) >> q->pitch % 12 & 1;
                if (step % (waltz ? s->bar : s->bar / 2)) { *weak += 1; *free_ += !belongs; continue; }
                *strong += 1;
                if (belongs || q->free == FREE_PASSING) continue;
                if (q->free == FREE_LEANING && Resolves(sec, p, i, at)) { sLeans++; continue; }
                {
                    char name[8];

                    Triad_Name(t, name);
                    printf("    WRONG %s %s bar %d step %d: %s plays %s, the plan says %s\n", s->file,
                           sec->name, step / s->bar + 1, step % s->bar, s->part[p].name,
                           kName[q->pitch % 12], name);
                    sWrong++;
                }
            }
        }
    }
}

/* From one section into the next, and from the last into the first. */
static void Check_Join(const Score *s, int from, int to)
{
    const Section *a = &s->section[from], *b = &s->section[to];
    const Triad *t;
    Triad next;
    char one[8], two[8];
    int common, moved;

    if (a->triads < 1 || b->triads < 1) return;
    t = &a->walk[a->triads - 1];
    next = b->walk[0];
    common = Triad_Common(t, &next);
    moved = Triad_Lead(t, &next);
    Triad_Name(t, one);
    Triad_Name(&next, two);
    if (common == 0 && moved > 3) {
        printf("    WRONG %s: from %s to %s is a jolt, %s to %s\n", s->file, a->name, b->name, one, two);
        sWrong++;
    }
}

static void Walk(const Score *s)
{
    int i, j, strong = 0, weak = 0, away = 0, moved = 0, steps = 0, changes = 0, kept = 0;

    for (i = 0; i < s->sections; i++) if (!s->section[i].triads) return;
    sLeans = 0;
    printf("  walk %s%s\n", s->file, s->se ? " (macse)" : "");
    for (i = 0; i < s->sections; i++) {
        const Section *sec = &s->section[i];

        printf("    %-3s", sec->name);
        for (j = 0; j < sec->triads; j++) {
            const Triad *t = &sec->walk[j];
            char name[8];

            Triad_Name(t, name);
            if (j) {
                Triad to = *t;
                const int d = Triad_Lead(t - 1, &to);

                printf(" %s", t->move);
                moved += d;
                kept += Triad_Common(t - 1, t);
                changes++;
            }
            printf(" %s", name);
            steps += t->steps;
        }
        printf("\n");
        Check_Belong(s, sec, &strong, &weak, &away);
    }
    for (i = 0; i < s->orders; i++)
        if (i + 1 < s->orders || s->loops) Check_Join(s, s->order[i], s->order[(i + 1) % s->orders]);
    printf("    %d changes, %.1f of 3 tones kept, %.1f semitones a change over three voices, one every %.1f beats; "
           "%d notes on strong beats belong, %d lean and resolve, on weak ones %d of %d are free\n", changes,
           changes ? (double)kept / changes : 3, changes ? (double)moved / changes : 0,
           steps / (s->bar == 12 ? 4.0 : s->bar / 4.0) / (changes + s->sections), strong, sLeans, away, weak);
}

/* ---- does it tire? ---- */

/* The bars of the order one after the other, as numbers: the same number, the
 * same notes in every part an old Mac plays, or only in the tune, the part `lead` or the first; or
 * the same lengths in the tune, whatever its notes. */
enum { ALL_PARTS, THE_TUNE, RHYTHM, LOOKS };
static int Bars(const Score *s, int *bar, int what)
{
    static char text[1024][1400];
    static int known;
    int o, b, p, i, n = 0, tune = 0;

    known = 0;
    for (p = 0; p < s->parts; p++) if (!strcmp(s->part[p].name, "lead")) tune = p;
    for (o = 0; o < s->orders; o++) {
        const Section *sec = &s->section[s->order[o]];

        for (b = 0; b < sec->steps / s->bar; b++, n++) {
            char *t = text[known];
            size_t len = 0;
            int notes = 0;

            t[0] = 0;
            for (p = 0; p < s->parts; p++) {
                int at = 0;

                if (s->part[p].modern_only || (what != ALL_PARTS && p != tune)) continue;
                for (i = 0; i < sec->notes[p]; at += sec->note[p][i++].steps) {
                    if (at / s->bar != b || sec->note[p][i].pitch < 0) continue;
                    notes++;
                    if (len < sizeof(text[0]) - 24)
                        len += (size_t)snprintf(t + len, 24, "%d,%d,%d,%d ", p, at % s->bar,
                                                what == RHYTHM ? 0 : sec->note[p][i].pitch, sec->note[p][i].steps);
                }
            }
            for (i = 0; i < known; i++) if (!strcmp(text[i], t)) break;
            if (i == known && known < 1023) known++;
            bar[n] = notes ? i : -1;            /* -1: silent */
        }
    }
    return n;
}

/* Ten minutes as the game plays it: `heard` seconds, then the next take. */
static void Tired(const Score *s)
{
    int bar[1024], count[1024], what, i;
    const double bar_s = s->bar * (s->even + s->odd) / 2.0 / TICKS_A_SEC;

    for (what = 0; what < LOOKS; what++) {
        const int n = Bars(s, bar, what), a_take = n / s->takes;
        const int at_once = s->heard > 0 ? (int)(s->heard / bar_s) : n;
        const int all = (int)(600 / bar_s);
        int most = 0, different = 0, sounding = 0, first = 0, run = 0, longest = 0;

        memset(count, 0, sizeof(count));
        for (i = 0; i < a_take; i++) if (bar[i] >= 0 && !count[bar[i]]++) first++;
        memset(count, 0, sizeof(count));
        for (i = 0; i < all; i++) {
            const int b = bar[(i / at_once * a_take + i % at_once) % n];

            if (b < 0) continue;
            sounding++;
            if (!count[b]++) different++;
            if (count[b] > most) most = count[b];
        }
        for (i = 0; i < n; i++) {
            run = i && bar[i] >= 0 && bar[i] == bar[i - 1] ? run + 1 : bar[i] >= 0;
            if (run > longest) longest = run;
        }
        printf("  tired? %-8s %-9s %d of %d bars differ in the first take; ten minutes: %d bars sound, "
               "%d different, the commonest %d times, each %.1f times; at most %d running\n", s->file,
               what == ALL_PARTS ? "all parts" : what == THE_TUNE ? "the tune" : "its rhythm", first, a_take, sounding, different, most,
               different ? (double)sounding / different : 0, longest);
    }
}

int main(int argc, char **argv)
{
    char path[512];
    int i;

    if (argc < 5) {
        fprintf(stderr, "compose SCORES OUT PREVIEW GAME [effect.wav...]\n");
        return 2;
    }
    sOut = argv[2];
    sPreview = argv[3];
    sGame = argv[4];
    sEffect = argv + 5;
    sEffects = argc - 5;
    mkdir(sOut, 0777);
    Read_All(argv[1]);
    for (i = 0; i < sScores; i++) Rubs(&sScore[i]);
    for (i = 0; i < sScores; i++) Walk(&sScore[i]);
    Seams();
    for (i = 0; i < sScores; i++) if (sScore[i].loops && !sScore[i].se) Tired(&sScore[i]);
    Old_Macs("macse", 1, 1);
    Old_Macs("mac11", 0, 1);
    Old_Macs("mac22", 0, 2);
    printf("modern: %d Hz, 16 bits\n", MODERN_RATE);
    snprintf(path, sizeof(path), "%s/modern", sOut);
    mkdir(path, 0777);
    Band_Of(&sBand, &sPlays);
    sStudio = Studio_Open(&sPlays, 0, 0);
    for (i = 0; i < sScores; i++) if (!sScore[i].se) Modern(&sScore[i]);
    Emit(path, sGame, &sPlays, sPiece, sPieces);
    Studio_Close(sStudio);
    for (i = 5; i < argc; i++) {
        float *x;
        double rate;
        const int n = Wav_Read(argv[i], &x, &rate);
        Measure m;

        if (!n) { printf("  %s: not read\n", argv[i]); continue; }
        Measure_Sound(&m, x, n, rate);
        printf("  effect  %-14s %5.2f s  peak %3.0f%%  most %5.1f dBA  <300 %2.0f%% mid %3.0f%% >6k %2.0f%%\n",
               strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i], n / rate, 100 * m.peak,
               m.most, 100 * m.low, 100 * m.part, 100 * m.high);
        free(x);
    }
    printf("%d wrong\n", sWrong);
    return sWrong != 0;
}
