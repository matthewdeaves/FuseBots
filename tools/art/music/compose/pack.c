/* pack.c -- see pack.h */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "pack.h"

#define TWO_PI 6.283185307179586
#define PEAK   46.0                 /* of a wave at the full level, of 127 */
#define HIT    40.0

static void Put8(Bytes *b, int v)
{
    b->data = realloc(b->data, (size_t)b->size + 1);
    b->data[b->size++] = (unsigned char)v;
}
static void Put16(Bytes *b, int v)
{
    if (v < 0 || v > 65535) Fail("%d does not fit 16 bits", v);
    Put8(b, (int)((unsigned)v >> 8));
    Put8(b, v & 255);
}
static void Put_All(Bytes *b, const void *from, long n)
{
    if (n <= 0) return;
    b->data = realloc(b->data, (size_t)(b->size + n));
    memcpy(b->data + b->size, from, (size_t)n);
    b->size += n;
}
static void Move(Bytes *to, Bytes *from)
{
    Put_All(to, from->data, from->size);
    free(from->data);
}
static int Clamp(double v, int most)
{
    const int n = (int)floor(v + 0.5);

    return n < 0 ? 0 : n > most ? most : n;
}

/* ---- the bank ---- */

static void Used(const Score *s, int se, int instrument, int *low, int *high)
{
    int i, p, n;

    for (p = 0; p < s->parts; p++) {
        if (s->se != se || s->part[p].modern_only || s->part[p].instrument != instrument) continue;
        for (i = 0; i < s->sections; i++)
            for (n = 0; n < s->section[i].notes[p]; n++) {
                const int pitch = s->section[i].note[p][n].pitch;

                if (pitch < 0) continue;
                if (pitch < *low) *low = pitch;
                if (pitch > *high) *high = pitch;
            }
    }
}

/* In any triad: from C of its lowest octave to a seventh over the highest root. */
static void Used_By_Figure(const Figure *f, int *low, int *high)
{
    int i;

    for (i = 0; i < f->notes; i++) {
        const int from = 12 * (f->octave[i] + 1);

        if (from < *low) *low = from;
        if (from + 21 > *high) *high = from + 21;
    }
}

static int Harmonics(const Instrument *in, int octave, double rate)
{
    const double top = Note_Hz(24 + 12 * octave + 11);
    int most = (int)(0.47 * rate / top);

    if (most < 1) most = 1;
    return most < in->harmonics ? most : in->harmonics;
}

/* A wave with the harmonics that fit its octave. All waves of an instrument
 * have the scale of the richest one, so that no octave jumps out. */
static void Put_Wave(Bytes *b, const Instrument *in, int most)
{
    double wave[256], peak = 0;
    int i, h;

    for (i = 0; i < 256; i++) {
        wave[i] = 0;
        for (h = 1; h <= most; h++)
            wave[i] += in->harmonic[h] * sin(TWO_PI * h * i / 256.0);
        if (fabs(wave[i]) > peak) peak = fabs(wave[i]);
    }
    for (i = 0; i < 256; i++) Put8(b, (int)floor(wave[i] / peak * PEAK + 0.5) & 255);
}

static void Put_Instrument(Bytes *b, const Instrument *in, int wave, int low, int octaves)
{
    Put8(b, Clamp(in->attack * 16, 255));
    Put16(b, Clamp(in->fall * 256, 3840));
    Put8(b, Clamp(in->hold, 15));
    Put8(b, Clamp(in->release * 16, 255));
    Put8(b, in->gate);
    Put8(b, Clamp(in->vibrato * 1.1834, 15));       /* 0.845 cents each */
    Put8(b, in->delay);
    Put8(b, wave);
    Put8(b, low);
    Put8(b, octaves);
    Put8(b, 0);
}

static void Put_Drums(Bytes *b, Bytes *hits, const Bank *k, const Band *band, double rate)
{
    static const double kSoft[3] = { 1, .631, .398 };       /* 4 and 8 dB: a plain one is 2 under full */
    int i, d;

    for (d = 0; d < 3 * band->drums; d++) {
        float *x;
        int n;

        if (k->drum[d / 3][d % 3] < 0) continue;
        n = (int)Studio_DrumSamples(&band->drum[d / 3], rate, &x);
        Put16(b, (int)(hits->size / 2));
        Put16(b, n);
        for (i = 0; i < n; i++) Put8(hits, (int)floor(x[i] * HIT * kSoft[d % 3] + 0.5) & 255);
        if (n & 1) Put8(hits, 0);
        free(x);
    }
}

static void Put_Figure(Bytes *b, const Bank *k, const Figure *f)
{
    int i;

    Put8(b, k->slot[f->instrument]);
    Put8(b, f->off + 1);
    for (i = 0; i < 7; i++) {
        Put8(b, i < f->notes ? 1 + f->octave[i] * 8 + f->degree[i] : 0);
        Put8(b, i < f->notes ? f->ticks[i] : 0);
    }
}

static int Soft_Drum(int touch)
{
    return touch & TOUCH_SOFT ? touch & TOUCH_FULL ? 2 : 1 : 0;
}

static int Drum_Used(const Score *s, int scores, int se, int drum, int soft)
{
    int i, n, p, q;

    for (q = 0; q < scores; q++) {
        if (s[q].se != se) continue;
        for (p = 0; p < s[q].parts; p++) {
            if (s[q].part[p].instrument >= 0 || s[q].part[p].modern_only) continue;
            for (i = 0; i < s[q].sections; i++)
                for (n = 0; n < s[q].section[i].notes[p]; n++)
                    if (s[q].section[i].note[p][n].pitch == drum && Soft_Drum(s[q].section[i].note[p][n].touch) == soft)
                        return 1;
        }
    }
    return 0;
}

void Pack_Bank(Bank *k, const Band *b, const Score *s, int scores, int se, int wide)
{
    const double rate = wide * 11127.2727;
    Bytes heads = { 0, 0 }, waves = { 0, 0 }, list = { 0, 0 }, hits = { 0, 0 };
    int i, j, o, slots = 0, drums = 0;

    memset(k, 0, sizeof(*k));
    k->wide = wide;
    for (i = 0; i < b->instruments; i++) {
        int low = 999, high = -1, first = k->waves;

        for (j = 0; j < scores; j++) Used(&s[j], se, i, &low, &high);
        for (j = 0; j < b->figures && !se; j++)
            if (b->figure[j].instrument == i) Used_By_Figure(&b->figure[j], &low, &high);
        k->slot[i] = high < 0 ? -1 : slots++;
        if (high < 0) continue;
        low = (low - 24) / 12;
        high = (high - 24) / 12;
        for (o = low; o <= high; o++) {
            /* octaves below, whose harmonics all fit, share one wave */
            if (o > low && Harmonics(&b->instrument[i], o, rate)
                        == Harmonics(&b->instrument[i], low, rate)) { low = o; continue; }
            Put_Wave(&waves, &b->instrument[i], Harmonics(&b->instrument[i], o, rate));
            k->waves++;
        }
        Put_Instrument(&heads, &b->instrument[i], first, low, k->waves - first);
    }
    for (i = 0; i < 3 * b->drums; i++) k->drum[i / 3][i % 3] = Drum_Used(s, scores, se, i / 3, i % 3) ? drums++ : -1;
    Put_Drums(&list, &hits, k, b, rate);
    Put_All(&k->bytes, "TB\2", 3);
    Put8(&k->bytes, wide);
    Put8(&k->bytes, slots);
    Put8(&k->bytes, k->waves);
    Put8(&k->bytes, drums);
    Put8(&k->bytes, se ? 0 : b->figures);
    Move(&k->bytes, &heads);
    Move(&k->bytes, &list);
    for (i = 0; i < b->figures && !se; i++) Put_Figure(&k->bytes, k, &b->figure[i]);
    Move(&k->bytes, &waves);
    Move(&k->bytes, &hits);
}

/* ---- a tune ---- */

static void Put_Triads(Bytes *b, const Section *sec)
{
    int i;

    for (i = 0; i < sec->triads; i++) {
        Put8(b, sec->walk[i].root | sec->walk[i].minor << 4);
        Put8(b, sec->walk[i].steps);
    }
}

/* 3 where a note is soft or short: then a length has 6 bits. */
static int Version(const Score *s)
{
    int i, p, n;

    for (i = 0; i < s->sections; i++)
        for (p = 0; p < s->parts; p++)
            for (n = 0; n < s->section[i].notes[p]; n++)
                if (!s->part[p].modern_only && s->section[i].note[p][n].pitch >= 0
                    && s->section[i].note[p][n].touch & (s->part[p].instrument < 0 ? 0 : TOUCH_SOFT | TOUCH_BRIEF)) return 3;
    return 2;
}

static void Put_Events(Bytes *b, const Bank *k, const Score *s, const Section *sec, int part)
{
    const int three = Version(s) == 3;
    const int drums = s->part[part].instrument < 0;
    int n;

    for (n = 0; n < sec->notes[part]; n++) {
        const Note *q = &sec->note[part][n];
        const int code = q->pitch < 0 ? 0 : drums ? k->drum[q->pitch][Soft_Drum(q->touch)] + 1 : q->pitch - 24 + 1;

        const int touch = code && !drums ? q->touch : 0;

        if (drums && q->touch & TOUCH_BRIEF) Fail("%s: a drum is as short as it is", s->file);
        if (three && q->steps > 63) Fail("%s: %d steps; beside soft notes one has at most 63", s->file, q->steps);
        Put8(b, code | (code && q->touch & TOUCH_FULL && (!drums || !(q->touch & TOUCH_SOFT)) ? 128 : 0));
        Put8(b, q->steps | (touch & TOUCH_SOFT ? 128 : 0) | (touch & TOUCH_BRIEF ? 64 : 0));
    }
}

void Pack_Tune(Bytes *t, const Bank *k, const Score *s)
{
    int part[MOST_PARTS], parts = 0, i, j, gives_way = 255;
    long table, events;
    Bytes all = { 0, 0 };

    memset(t, 0, sizeof(*t));
    for (i = 0; i < s->parts; i++) if (!s->part[i].modern_only) {
        if (i == s->gives_way) gives_way = parts;
        part[parts++] = i;
    }
    Put_All(t, "TU", 2);
    Put8(t, Version(s));
    Put8(t, k->wide);
    Put8(t, parts);
    Put8(t, s->loops);
    Put8(t, s->orders);
    Put8(t, s->even);
    Put8(t, s->odd);
    Put8(t, s->orders / s->takes);
    Put8(t, (s->bar * (s->even + s->odd)) / 2);
    Put8(t, gives_way);
    for (i = 0; i < parts; i++) {
        const Part *p = &s->part[part[i]];

        Put8(t, p->instrument < 0 ? 255 : k->slot[p->instrument]);
        Put8(t, p->layer << 4 | Clamp(p->off, 15));
    }
    for (i = 0; i < s->orders; i++) Put8(t, s->order[i]);
    if (s->orders & 1) Put8(t, 0);
    table = t->size;
    events = table + s->sections * (4 + 2 * parts);
    for (i = 0; i < s->sections; i++) {
        Put16(t, Section_Ticks(s, i));
        Put16(t, s->section[i].triads ? (int)(events + all.size) : 0);
        Put_Triads(&all, &s->section[i]);
        for (j = 0; j < parts; j++) {
            const Section *sec = &s->section[i];
            Bytes one = { 0, 0 };
            long at;

            if (sec->notes[part[j]] == 0) { Put16(t, 0); continue; }
            Put_Events(&one, k, s, sec, part[j]);
            /* the same notes elsewhere? */
            for (at = 0; at + one.size <= all.size; at += 2)
                if (!memcmp(all.data + at, one.data, (size_t)one.size)) break;
            if (at + one.size > all.size) {
                at = all.size;
                Put_All(&all, one.data, one.size);
            }
            Put16(t, (int)(events + at));
            free(one.data);
        }
    }
    Move(t, &all);
}
