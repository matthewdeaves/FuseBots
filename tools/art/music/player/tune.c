/*
 * tune.c -- see tune.h. Files are bytes, high byte first:
 *
 * bank: 'T' 'B' 2, samples a tick / 185, instruments, waves, drums, figures
 *       instruments * 12: attack (levels a tick * 16), fall (levels a tick
 *           * 256, 2 bytes), hold (level), release (levels a tick * 16), gate
 *           (ticks before the end), vibrato, its delay, first wave, lowest
 *           octave, waves, 0
 *       drums * 4: offset from the samples' start / 2, length
 *       figures * 16: instrument, levels taken off, then up to 7 notes: 1 +
 *           octave * 8 + root, third, sharp fourth, fifth or seventh (0 to
 *           4), and ticks; 0 ends it
 *       waves * 256 signed bytes, then the drums' samples, signed
 * tune: 'T' 'U' 2, samples a tick / 185, voices, loops, sections in order,
 *       ticks of an even step, of an odd one, sections a take, ticks a bar,
 *       the voice that gives way to a figure (255: none)
 *       voices * 2: instrument (255 drums), layer * 16 + levels taken off
 *       a byte a section in order, padded to even
 *       sections * (4 + 2 * voices): length in ticks, where the triads are,
 *           where each voice's events are (0: none)
 *       triads: root (0 is C) + 16 if minor, and length in steps
 *       events: note (0 rest, 1 is C1; bit 7: accent) and length in steps
 */
#include "tune.h"
#include "tune_sum.h"

enum { ATTACK = 0, FALL = 1, HOLD = 3, RELEASE = 4, GATE = 5, VIBRATO = 6,
       DELAY = 7, WAVE = 8, OCTAVE = 9, WAVES = 10, INSTR = 12,
       HEAD = 12, FIGURE = 16 };
#define DRUMS    255
#define FULL     ((TUNE_LEVELS - 1) << 8)

/* 256ths of a wave a sample, times 65536, of C8 to B8 at 11127.27 Hz */
static const unsigned long kStep[12] = {
    6311482UL, 6686782UL, 7084399UL, 7505659UL, 7951969UL, 8424817UL,
    8925783UL, 9456538UL, 10018853UL, 10614605UL, 11245782UL, 11914491UL
};
/* 2 dB apart, 256 is full */
static const short kLevel[TUNE_LEVELS] = {
    8, 10, 13, 16, 20, 26, 32, 41, 51, 64, 81, 102, 128, 162, 203, 256
};
static const signed char kSway[16] = {
    0, 3, 6, 7, 8, 7, 6, 3, 0, -3, -6, -7, -8, -7, -6, -3
};

static unsigned short Get16(const unsigned char *p)
{
    return (unsigned short)(p[0] << 8 | p[1]);
}

long Tune_BankSize(const unsigned char *data, long size)
{
    if (size < 8 || data[0] != 'T' || data[1] != 'B' || data[2] != 2) return 0;
    return (long)data[5] * TUNE_WAVE * TUNE_LEVELS;
}

void Tune_Bank(TuneBank *b, const unsigned char *data, void *memory)
{
    signed char *to = (signed char *)memory;
    const signed char *wave;
    short w, l, i;

    b->samples = (short)(data[3] * TUNE_SLOW);
    b->instr = data + 8;
    b->drum = b->instr + data[4] * INSTR;
    b->scaled = to;
    b->figure = b->drum + data[6] * 4;
    b->figures = data[7];
    wave = (const signed char *)b->figure + data[7] * FIGURE;
    b->hits = wave + data[5] * TUNE_WAVE;
    for (w = 0; w < data[5]; w++, wave += TUNE_WAVE)
        for (l = 0; l < TUNE_LEVELS; l++)
            for (i = 0; i < TUNE_WAVE; i++)
                *to++ = (signed char)((short)(wave[i] * kLevel[l] + 128) >> 8);
}

static void Silence(unsigned char *out, short n)
{
    while (n-- > 0) *out++ = 128;
}

static const unsigned char *Section(const Tune *t, short number)
{
    const unsigned char *order = t->data + HEAD + 2 * t->voices;

    return order + ((t->sections + 1) & ~1)
           + order[number] * (4 + 2 * t->voices);
}

static void Enter(Tune *t, short number)
{
    const unsigned char *s = Section(t, number);
    const unsigned short chord = Get16(s + 2);
    short i;

    t->section = number;
    t->left = (short)Get16(s);
    t->bar = 0;
    t->chord = chord ? t->data + chord - 2 : 0;
    t->chordLeft = 0;
    for (i = 0; i < t->voices; i++) {
        const unsigned short at = Get16(s + 4 + 2 * i);

        t->voice[i].at = at ? t->data + at : 0;
        t->voice[i].left = at ? 0 : t->left;
        t->voice[i].odd = 0;
        if (!at) t->voice[i].held = 0;
    }
}

static void Pitch(const TuneBank *b, TuneVoice *v, short note)
{
    const unsigned char *in = v->instr;
    const short octave = (short)(note / 12);
    short wave = (short)(octave - in[OCTAVE]);

    v->step = kStep[note % 12] >> (7 - octave);
    if (b->samples == TUNE_FAST) v->step >>= 1;
    if (wave < 0) wave = 0;
    if (wave >= in[WAVES]) wave = (short)(in[WAVES] - 1);
    v->wave = b->scaled + (long)(in[WAVE] + wave) * (TUNE_WAVE * TUNE_LEVELS);
}

/* Whether a voice may begin a note now. */
static int Heard(const Tune *t, const TuneVoice *v)
{
    return t->rest == 0 && (v->layer & t->heard);
}

/* The next event of a voice. */
static void Event(const Tune *t, TuneVoice *v)
{
    const short note = (short)((v->at[0] & 127) - 1), steps = v->at[1];
    const short even = t->data[7], odd = t->data[8];

    v->soft = (short)(1 - (v->at[0] >> 7));
    v->left = (short)((steps >> 1) * (even + odd));
    if (steps & 1) v->left = (short)(v->left + (v->odd ? odd : even));
    v->odd ^= (unsigned char)(steps & 1);
    v->at += 2;
    v->held = 0;
    if (note < 0 || !Heard(t, v)) return;
    if (v->drums) {
        const unsigned char *d = t->bank->drum + 4 * note;

        if (t->faded >= 3 << 8) return;         /* drums do not fade: stop */
        v->hit = t->bank->hits + 2L * Get16(d);
        v->hits = (short)Get16(d + 2);
        return;
    }
    Pitch(t->bank, v, note);
    v->on = v->held = 1;
    v->age = 0;
}

/* One tick of a note's rise and fall. */
static void Shape(TuneVoice *v)
{
    const unsigned char *in = v->instr;

    v->left--;
    if (v->left < in[GATE]) v->held = 0;
    if (!v->held) {
        v->level = (short)(v->level - (in[RELEASE] << 4));
        if (v->level < 0) v->level = v->on = 0;
        return;
    }
    if (v->age * in[ATTACK] < 15 * 16) {
        v->level = (short)((v->age + 1) * in[ATTACK] << 4);
        if (v->level > FULL) v->level = FULL;
    } else if (v->level > in[HOLD] << 8) {
        v->level = (short)(v->level - Get16(in + FALL));
        if (v->level < in[HOLD] << 8) v->level = (short)(in[HOLD] << 8);
    }
    v->age++;
}

/* The wave of a voice at its level now, or 0 when it is not heard. */
static const signed char *Wave(const Tune *t, const TuneVoice *v, short off)
{
    const short level = (short)((v->level >> 8) - v->soft - off - (t->faded >> 8));

    if (level < 0) return 0;
    return v->wave + (long)level * TUNE_WAVE;
}

/* The step now, with the vibrato. */
static unsigned long Sway(const TuneVoice *v)
{
    const short age = (short)(v->age - v->instr[DELAY]);
    const short depth = v->instr[VIBRATO];

    if (depth == 0 || age <= 0) return v->step;
    return (unsigned long)((long)v->step
        + (((long)(short)(v->step >> 8) * (short)(kSway[age & 15] * depth)) >> 6));
}

/* Silent from now on, each in its own way of ending. */
static void Let_Go(Tune *t)
{
    short i;

    for (i = 0; i < t->voices; i++)
        if (!Heard(t, &t->voice[i])) t->voice[i].held = 0;
}

/* What does not belong to a voice: bars, harmony, a silence. */
static void Clock(Tune *t)
{
    if (t->bar == 0) {
        t->bar = t->data[10];
        if (t->heard != t->layers) {
            t->heard = t->layers;
            Let_Go(t);
        }
    }
    t->bar--;
    if (t->rest) t->rest--;
    if (t->chord && t->chordLeft == 0) {
        t->chord += 2;
        /* a triad has an even number of steps, compose sees to it */
        t->chordLeft = (short)((t->chord[1] >> 1) * (t->data[7] + t->data[8]));
    }
    t->chordLeft--;
}

/* The next note of the figure. Its notes are counted from the root of the triad
 * that sounds. */
static void Next_Of_Figure(Tune *t)
{
    static const signed char kUp[2][5] = { { 0, 4, 6, 7, 10 }, { 0, 3, 6, 7, 10 } };
    TuneVoice *v = &t->figure;
    const short code = (short)(v->at[0] - 1);

    v->held = 0;
    if (code < 0) {
        v->at = 0;
        return;
    }
    v->left = v->at[1];
    v->at += 2;
    Pitch(t->bank, v, (short)(12 * (code >> 3) - 12 + (t->chord[0] & 15)
                              + kUp[t->chord[0] >> 4][code & 7]));
    v->on = v->held = 1;
    v->age = 0;
}

int Tune_Figure(Tune *t, short figure)
{
    const unsigned char *f;

    if (!t->data || !t->chord || t->data[11] == 255
        || figure < 0 || figure >= t->bank->figures) return 0;
    f = t->bank->figure + figure * FIGURE;
    t->figure.instr = t->bank->instr + f[0] * INSTR;
    t->figure.soft = f[1];
    t->figure.at = f + 2;
    t->figure.left = 0;
    return 1;
}

void Tune_Layers(Tune *t, unsigned char bits)
{
    t->layers = (unsigned char)(bits | 1);
}

void Tune_Break(Tune *t, short ticks)
{
    t->rest = ticks;
    if (ticks > 0 && t->data) Let_Go(t);
}

/* All that sound, two at a time; then the drums. */
static void Sum(Tune *t, unsigned char *out)
{
    static const signed char kQuiet[TUNE_WAVE];
    const short samples = t->bank->samples;
    TuneVoice *v = t->voice, *const end = v + t->voices, *who[TUNE_VOICES];
    const unsigned char *off = t->data + HEAD + 1;
    const int figure = t->figure.at || t->figure.on;
    const signed char *wave[TUNE_VOICES + 1];
    Pair p;
    short i, j, n = 0;

    for (i = 0; v < end; i++, v++, off += 2) {
        if (t->mute && t->mute >> i & 1) continue;
        if (figure && i == t->data[11]) {
            wave[n] = Wave(t, &t->figure, 0);
            if (wave[n]) who[n++] = &t->figure;
        } else if (v->on) {
            wave[n] = Wave(t, v, (short)(*off & 15));
            if (wave[n]) who[n++] = v;
        }
    }
    wave[n] = kQuiet;
    for (i = 0; i < n; i += 2) {
        p.out = out;
        p.eights = (short)(samples >> 3);
        p.rest = (short)(samples & 7);
        for (j = 0; j < 2; j++) {
            const int real = i + j < n;

            p.wave[j] = wave[i + j];
            p.phase[j] = real ? who[i + j]->phase : 0;
            p.step[j] = real ? Sway(who[i + j]) : 0;
        }
        if (i == 0) Tune_First(&p);
        else Tune_More(&p);
        who[i]->phase = p.phase[0];
        if (i + 1 < n) who[i + 1]->phase = p.phase[1];
    }
    if (n == 0) Silence(out, samples);
    for (i = 0, v = t->voice; v < end; i++, v++) {
        const short hits = v->hits < samples ? v->hits : samples;

        if (hits == 0) continue;
        if (!(t->mute >> i & 1)) Add_Hit(out, v->hit, hits);
        v->hit += hits;
        v->hits = (short)(v->hits - hits);
    }
}

int Tune_Start(Tune *t, const TuneBank *b, const unsigned char *tune, long size)
{
    short i;

    t->data = 0;
    t->bank = b;
    if (size < HEAD || tune[0] != 'T' || tune[1] != 'U' || tune[2] != 2
        || tune[3] * TUNE_SLOW != b->samples || tune[4] > TUNE_VOICES) return 0;
    t->data = tune;
    t->voices = tune[4];
    t->sections = tune[6];
    t->fade = t->faded = 0;
    t->mute = 0;
    for (i = 0; i < t->voices; i++) {
        TuneVoice *v = &t->voice[i];
        const unsigned char instr = tune[HEAD + 2 * i];

        v->drums = instr == DRUMS;
        v->instr = v->drums ? 0 : b->instr + instr * INSTR;
        v->on = v->held = 0;
        v->hits = v->level = v->age = v->soft = 0;
        v->phase = v->step = 0;
        v->layer = (unsigned char)(1 << (tune[HEAD + 1 + 2 * i] >> 4));
    }
    t->figure.at = 0;
    t->figure.on = t->figure.held = 0;
    t->figure.level = t->figure.age = 0;
    t->figure.phase = t->figure.step = 0;
    t->layers = t->heard = 255;
    t->rest = 0;
    Enter(t, 0);
    return 1;
}

void Tune_Take(Tune *t, short take)
{
    const short a_take = t->data ? t->data[9] : 0;

    if (a_take && take >= 0) Enter(t, (short)(take % (t->sections / a_take) * a_take));
}

void Tune_Fade(Tune *t, short ticks)
{
    if (ticks < 1) ticks = 1;
    t->fade = (short)((TUNE_LEVELS << 8) / ticks);
    if (t->fade < 1) t->fade = 1;
}

int Tune_Tick(Tune *t, unsigned char *out)
{
    TuneVoice *v = t->voice, *const end = v + t->voices;

    if (t->data && t->left == 0) {
        if (t->section + 1 < t->sections) Enter(t, (short)(t->section + 1));
        else if (t->data[5]) Enter(t, 0);
        else t->data = 0;
    }
    if (t->data && t->fade) {
        t->faded = (short)(t->faded + t->fade);
        if (t->faded >= TUNE_LEVELS << 8) t->data = 0;
    }
    if (!t->data) {
        if (out) Silence(out, t->bank->samples);
        return 0;
    }
    t->left--;
    Clock(t);
    for (; v < end; v++) {
        if (v->left == 0 && v->at) Event(t, v);
        if (v->drums || !(v->on | v->held)) v->left--;
        else Shape(v);
    }
    if (t->figure.at && t->figure.left == 0) Next_Of_Figure(t);
    if (t->figure.on) Shape(&t->figure);
    if (out) Sum(t, out);
    else for (v = t->voice; v < end; v++) v->hits = 0;
    return 1;
}

void Tune_Words(unsigned char *words, const unsigned char *in)
{
    Twice(words, in, TUNE_SLOW);
}
