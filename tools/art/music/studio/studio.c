/* studio.c -- see studio.h. From the composer's repo, studio/ at 5fccf93; this is
 * the one to change now. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "chord.h"
#include "studio.h"

#define TABLE  2048
#define BLOCK  32              /* samples from one look at the envelope to the next */
#define PEAK   0.35            /* of a figure */
#define TWO_PI 6.283185307179586

typedef struct {
    float full[TABLE + 2], dull[TABLE + 2];     /* a phase just under 1 may round to 1 */
} Timbre;

struct Studio {
    const StudioBand *band;
    int (*stop)(void *);
    void *about;
    Timbre *known[STUDIO_INSTRUMENTS][STUDIO_HARMONICS + 1];
};

/* Where a piece is put together. */
typedef struct {
    double rate;
    float *dry, *wet;
    int n, round;                       /* a loop: what passes its end is at its start */
} Room;

/* The full wave, and the softer one it turns into as it dies away. 0 without
 * memory. */
static const Timbre *Timbre_Of(Studio *studio, int slot, int most)
{
    const StudioInstrument *in = &studio->band->instrument[slot];
    Timbre *t = studio->known[slot][most];
    int i, h;

    if (t) return t;
    t = studio->known[slot][most] = (Timbre *)calloc(1, sizeof(*t));
    if (!t) return 0;
    for (i = 0; i < TABLE + 2; i++)
        for (h = 1; h <= most; h++) {
            const double v = in->harmonic[h] * sin(TWO_PI * h * i / TABLE);

            t->full[i] += (float)v;
            t->dull[i] += (float)(v / pow(h, 0.9));
        }
    return t;
}

/* phase from 0 up to 1 */
static float Look(const float *wave, double phase)
{
    const float at = (float)(phase * TABLE);
    const int i = (int)at;

    return wave[i] + (at - (float)i) * (wave[i + 1] - wave[i]);
}

static double Onward(double phase, double step)
{
    phase += step;
    return phase >= 1 ? phase - 1 : phase;
}

/* How loud, `at` ticks into a note held for `held`, in levels: 15 is full. */
static double Level(const StudioInstrument *in, double at, double held)
{
    const double up = 15.0 / in->attack;
    double v = 15;

    if (at > held) return Level(in, held, held + 1) - (at - held) * in->release;
    if (at > up) {
        v = 15 - (at - up) * in->fall;
        if (v < in->hold) v = in->hold < 15 ? in->hold : 15;
    }
    return v;
}

static double Hz(int pitch)
{
    return 440 * pow(2, (pitch - 69) / 12.0);
}

/* Levels of 2 dB that a touch takes off */
static double Touch(int touch)
{
    static const double kOff[4] = { 1, 0, 3, 5 };

    return kOff[touch & (STUDIO_FULL | STUDIO_SOFT)];
}

/* A note under way. The loudness goes straight from block to block. */
typedef struct {
    const StudioInstrument *in;
    const Timbre *t;
    double a, b;                /* where in the wave; b: of the second reed */
    double up;                  /* samples to its full loudness */
    double held, loud, clear, tick;
    float amp, bright, amp_step, bright_step;
} Voice;

/* Loudness and brightness of the block at sample i. 0: it has died away. */
static int Next_Block(Voice *v, int i)
{
    const double level = Level(v->in, i / v->tick, v->held);
    const double next = Level(v->in, (i + BLOCK) / v->tick, v->held);

    if (level <= -15) return 0;
    if (i == 0) {
        v->amp = (float)(v->loud * pow(10, (level - 15) * 0.1));
        v->bright = (float)(v->clear * pow(10, (level - 15) * 0.05));
    }
    v->amp_step = ((float)(v->loud * pow(10, (next - 15) * 0.1)) - v->amp) / BLOCK;
    v->bright_step = ((float)(v->clear * pow(10, (next - 15) * 0.05)) - v->bright) / BLOCK;
    return 1;
}

static double Vibrato(const StudioInstrument *in, double at)
{
    const double since = at - in->delay;

    if (in->vibrato <= 0 || since <= 0) return 1;
    return 1 + in->vibrato / 1731 * sin(TWO_PI * since / 16) * (since < 24 ? since / 24 : 1);
}

/* Sample i of the note */
static float Reeds(Voice *v, int i, double step, double apart)
{
    const Timbre *t = v->t;
    float sum = v->bright * Look(t->full, v->a) + (1 - v->bright) * Look(t->dull, v->a);

    v->a = Onward(v->a, step);
    if (v->in->detune > 0) {
        sum = 0.62f * (sum + v->bright * Look(t->full, v->b)
                       + (1 - v->bright) * Look(t->dull, v->b));
        v->b = Onward(v->b, step * apart);
    }
    sum *= i < v->up ? v->amp * (float)(i / v->up) : v->amp;
    v->amp += v->amp_step;
    v->bright += v->bright_step;
    return sum;
}

/* 0 without memory. */
static int Play_Note(Studio *studio, Room *room, int slot, const StudioNote *q,
                     double from, double ticks, double off)
{
    const StudioInstrument *in = &studio->band->instrument[slot];
    const double hz = Hz(q->pitch), tick = room->rate / STUDIO_TICKS;
    const double apart = pow(2, in->detune / 1200.0), least = 0.003 * room->rate;
    const int start = (int)(from * tick);
    int most = (int)(0.45 * room->rate / hz), i, j, at_out = start;
    Voice v;

    if (most > in->harmonics) most = in->harmonics;
    memset(&v, 0, sizeof(v));
    v.in = in;
    v.t = Timbre_Of(studio, slot, most);
    if (!v.t) return 0;
    v.b = 0.31;
    v.tick = tick;
    v.up = 15.0 / in->attack * tick;
    if (v.up < least) v.up = least;
    if (q->touch & STUDIO_BRIEF) v.held = ticks / 2;
    else v.held = ticks > in->gate + 1 ? ticks - in->gate : ticks * 0.6;
    v.loud = pow(10, -(off + Touch(q->touch)) * 0.1);
    /* what is touched softly is duller too */
    v.clear = in->bright * (q->touch & STUDIO_SOFT ? pow(10, -Touch(q->touch) * 0.05) : 1);
    for (i = 0; (room->round || start + i < room->n) && Next_Block(&v, i); i += BLOCK) {
        const double step = hz / room->rate * Vibrato(in, i / tick);

        for (j = 0; j < BLOCK; j++, at_out++) {
            const float sum = Reeds(&v, i + j, step, apart);

            if (at_out == room->n) {
                if (!room->round) return 1;
                at_out = 0;
            }
            room->dry[at_out] += sum;
            room->wet[at_out] += sum * (float)in->room;
        }
    }
    return 1;
}

long Studio_DrumSamples(const StudioDrum *d, double rate, float **out)
{
    const int n = (int)(d->length * rate);
    unsigned seed = 0x5EED1234u;
    double phase = 0, low = 0, last = 0;
    int i;

    *out = (float *)calloc((size_t)n + 1, sizeof(float));
    if (!*out) return 0;
    for (i = 0; i < n; i++) {
        const double at = i / rate, left = 1.0 - (double)i / n;
        const double hz = d->to + (d->from - d->to) * exp(-3.0 * at / (d->bend > 0 ? d->bend : 1e-3));
        double hiss, start = at < 0.0015 ? at / 0.0015 : 1;

        /* noise that is the same length whatever the rate */
        seed = seed * 1664525u + 1013904223u;
        hiss = (double)(int)seed / 2147483648.0;
        low += (hiss - low) * (1.0 - 0.9 * d->dull);
        hiss = d->dull > 0 ? low * (1 + 1.5 * d->dull) : (hiss - last) * 0.6;
        last = (double)(int)seed / 2147483648.0;
        phase += hz / rate;
        (*out)[i] = (float)(start * left * left
            * (d->tone * sin(TWO_PI * phase) + d->noise * hiss));
    }
    return n;
}

/* 0 without memory. */
static int Play_Drum(Room *room, const StudioDrum *d, double from, double off, int touch)
{
    const int start = (int)(from * room->rate / STUDIO_TICKS);
    const double loud = pow(10, -(off + Touch(touch)) * 0.1);
    float *x;
    const long n = Studio_DrumSamples(d, room->rate, &x);
    int i;

    if (!x) return 0;
    for (i = 0; i < n && (room->round || start + i < room->n); i++) {
        room->dry[(start + i) % room->n] += (float)(loud * x[i]);
        room->wet[(start + i) % room->n] += (float)(loud * x[i] * d->room);
    }
    free(x);
    return 1;
}

/* Ticks from a section's start to one of its steps. */
static double Ticks(const StudioPiece *piece, int step)
{
    return step / 2 * (piece->even + piece->odd) + (step & 1) * piece->even;
}

/* 0 without memory, or when stopped. */
static int Play_Part(Studio *studio, Room *room, const StudioPiece *piece, int p)
{
    const StudioPart *part = &piece->part[p];
    double at = 0;
    int o, n;

    for (o = 0; o < piece->orders; o++) {
        const StudioSection *sec = &piece->section[piece->order[o]];
        int step = 0;

        for (n = 0; n < sec->notes[p]; n++) {
            const StudioNote *q = &sec->note[p][n];
            const double from = Ticks(piece, step), end = Ticks(piece, step + q->steps);
            int fine;

            step += q->steps;
            if (q->pitch < 0) continue;
            if (studio->stop && studio->stop(studio->about)) return 0;
            if (part->instrument < 0)
                fine = Play_Drum(room, &studio->band->drum[q->pitch], at + from, part->off, q->touch);
            else
                fine = Play_Note(studio, room, part->instrument, q, at + from, end - from, part->off);
            if (!fine) return 0;
        }
        at += Ticks(piece, sec->steps);
    }
    return 1;
}

/* A delay that gives back what it was given `d` samples ago. */
static int Comb(const float *in, float *out, int n, int times, int d, float damp, float ring)
{
    float *line = (float *)calloc((size_t)d, sizeof(float)), low = 0;
    int i, r, k = 0;

    if (!line) return 0;
    for (r = 1; r <= times; r++)
        for (i = 0; i < n; i++) {
            const float y = line[k];

            low += (y - low) * (1 - damp);
            line[k] = in[i] + low * ring;
            if (++k == d) k = 0;
            if (r == times) out[i] += y * 0.25f;
        }
    free(line);
    return 1;
}

static int All_Pass(float *x, int n, int times, int d)
{
    float *line = (float *)calloc((size_t)d, sizeof(float));
    int i, r, k = 0;

    if (!line) return 0;
    for (r = 1; r <= times; r++)
        for (i = 0; i < n; i++) {
            const float y = line[k], in = x[i] + 0.6f * y;

            line[k] = in;
            if (++k == d) k = 0;
            if (r == times) x[i] = y - 0.6f * in;
        }
    free(line);
    return 1;
}

/* A small room: four combs side by side, two all-passes behind them. A loop goes
 * through twice, so that its start hears its end. */
static int Add_Room(Room *room, const StudioBand *b)
{
    static const double kComb[4] = { 0.0297, 0.0371, 0.0411, 0.0437 };
    static const double kPass[2] = { 0.0050, 0.0017 };
    const int times = room->round ? 2 : 1;
    float *sum = (float *)calloc((size_t)room->n, sizeof(float));
    int c, i, fine = 1;

    if (!sum) return 0;
    for (c = 0; c < 4 && fine; c++)
        fine = Comb(room->wet, sum, room->n, times, (int)(kComb[c] * room->rate),
                    (float)b->damp, (float)b->ring);
    for (c = 0; c < 2 && fine; c++) fine = All_Pass(sum, room->n, times, (int)(kPass[c] * room->rate));
    for (i = 0; i < room->n && fine; i++) room->dry[i] += sum[i];
    free(sum);
    return fine;
}

static int Enter_Room(Room *room, double rate, long n, int round)
{
    room->rate = rate;
    room->n = (int)n;
    room->round = round;
    room->dry = (float *)calloc((size_t)n, sizeof(float));
    room->wet = (float *)calloc((size_t)n, sizeof(float));
    return room->dry && room->wet;
}

/* The finished sound, or 0 if something went wrong on the way. What is left at
 * the end fades within the last 50 ms. */
static long Leave_Room(Room *room, int fine, int fades, float **out)
{
    const int fade = (int)(room->rate / 20);
    int i;

    free(room->wet);
    if (!fine) {
        free(room->dry);
        return 0;
    }
    for (i = 0; fades && i < fade; i++) room->dry[room->n - 1 - i] *= (float)i / (float)fade;
    *out = room->dry;
    return room->n;
}

Studio *Studio_Open(const StudioBand *band, int (*stop)(void *), void *about)
{
    Studio *studio = (Studio *)calloc(1, sizeof(*studio));

    if (!studio) return 0;
    studio->band = band;
    studio->stop = stop;
    studio->about = about;
    return studio;
}

void Studio_Close(Studio *studio)
{
    int i, h;

    if (!studio) return;
    for (i = 0; i < STUDIO_INSTRUMENTS; i++)
        for (h = 0; h <= STUDIO_HARMONICS; h++) free(studio->known[i][h]);
    free(studio);
}

long Studio_Sum(Studio *studio, const StudioPiece *piece, int layers, double rate, float **out)
{
    const double tail = piece->loops ? 0 : piece->ring > 0 ? piece->ring : 0.6;
    double ticks = 0;
    Room room;
    int p, o, fine;

    for (o = 0; o < piece->orders; o++) ticks += Ticks(piece, piece->section[piece->order[o]].steps);
    fine = Enter_Room(&room, rate, (long)(ticks * rate / STUDIO_TICKS + 0.5) + (long)(tail * rate), piece->loops);
    for (p = 0; p < piece->parts && fine; p++)
        if (layers >> piece->part[p].layer & 1) fine = Play_Part(studio, &room, piece, p);
    if (fine) fine = Add_Room(&room, studio->band);
    return Leave_Room(&room, fine, !piece->loops, out);
}

/* To 16 bits; frees x. */
static long Round(float *x, long n, double gain, short **out)
{
    long i;

    *out = (short *)malloc((size_t)n * sizeof(short));
    for (i = 0; i < n && *out; i++) (*out)[i] = (short)floor((float)(x[i] * (float)gain) * 32767 + 0.5);
    free(x);
    return *out ? n : 0;
}

long Studio_Make(Studio *studio, const StudioPiece *piece, int layers, int rate, short **out)
{
    float *x;
    const long n = Studio_Sum(studio, piece, layers, rate, &x);
    long i;

    if (!n) return 0;
    if (piece->drive > 0) for (i = 0; i < n; i++) x[i] = (float)tanh(piece->drive * x[i]);
    return Round(x, n, piece->gain, out);
}

int Studio_Layers(const StudioPiece *piece)
{
    int p, bits = 0;

    for (p = 0; p < piece->parts; p++) bits |= 1 << piece->part[p].layer;
    return bits;
}

long Studio_MakeFigure(Studio *studio, int figure, const StudioTriad *triad, int rate, short **out)
{
    const StudioFigure *f = &studio->band->figure[figure];
    int i, ticks = 0, at = 0, fine;
    double peak = 0;
    float *x;
    long n;
    Room room;

    for (i = 0; i < f->notes; i++) ticks += f->ticks[i];
    fine = Enter_Room(&room, rate, (long)((ticks / STUDIO_TICKS + 0.25) * rate), 0);
    for (i = 0; i < f->notes && fine; i++) {
        StudioNote q = { 0, 0, 0 };

        q.pitch = (signed char)(12 * (f->octave[i] + 1) + triad->root + kChord[triad->minor][f->degree[i]]);
        fine = Play_Note(studio, &room, f->instrument, &q, at, f->ticks[i], f->off);
        at += f->ticks[i];
    }
    if (fine) fine = Add_Room(&room, studio->band);
    n = Leave_Room(&room, fine, 1, &x);
    if (!n) return 0;
    for (i = 0; i < n; i++) if (fabs(x[i]) > peak) peak = fabs(x[i]);
    return Round(x, n, peak > 0 ? PEAK / peak : 0, out);
}

const StudioTriad *Studio_TriadAt(const StudioPiece *piece, long sample, int rate)
{
    double ticks = sample * STUDIO_TICKS / rate;
    int o, i;

    for (o = 0; o < piece->orders; o++) {
        const StudioSection *sec = &piece->section[piece->order[o]];
        const double all = Ticks(piece, sec->steps);
        int step = 0;

        if (ticks >= all) {
            ticks -= all;
            continue;
        }
        for (i = 0; i < sec->triads; i++) {
            step += sec->triad[i].steps;
            if (ticks < Ticks(piece, step)) return &sec->triad[i];
        }
        return 0;
    }
    return 0;
}
