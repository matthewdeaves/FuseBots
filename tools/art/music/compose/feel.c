/* feel.c -- see feel.h */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "feel.h"

#define LEAST 2.0               /* seconds: shorter ones are signals, not music */
#define NONE  0.35              /* below this no feeling stands out */

static const char *const kName[FEELINGS] = { "happy", "sad", "peaceful", "scary" };

/* The part that holds the highest note at a step, and that note; -1: silence. */
static const Note *Top(const Score *s, const Section *sec, int step, int *voices, int *begins, int *instrument)
{
    const Note *top = 0;
    int p, i;

    *voices = *begins = 0;
    for (p = 0; p < s->parts; p++) {
        int at = 0;

        if (s->part[p].instrument < 0) continue;
        for (i = 0; i < sec->notes[p] && at + sec->note[p][i].steps <= step; i++) at += sec->note[p][i].steps;
        if (i == sec->notes[p] || sec->note[p][i].pitch < 0) continue;
        *voices += 1;
        *begins |= at == step;
        if (top && top->pitch >= sec->note[p][i].pitch) continue;
        top = &sec->note[p][i];
        *instrument = s->part[p].instrument;
    }
    return top;
}

/* Where the middle of an instrument's harmonics lies, 1 is the note itself. */
static double Middle(const Instrument *in)
{
    double sum = 0, all = 0;
    int h;

    for (h = 1; h <= in->harmonics; h++) {
        sum += h * in->harmonic[h];
        all += in->harmonic[h];
    }
    return all > 0 ? sum / all : 1;
}

/* From -1 at `low` to 1 at `high`, by octaves or evenly. */
static double Place(double v, double low, double high)
{
    const double at = 2 * (v - low) / (high - low) - 1;

    return at < -1 ? -1 : at > 1 ? 1 : at;
}

/* The roots of the shares of EMOTION.md's table, with their signs. */
static void Add_Up(Feel *f)
{
    /*                    major pace  high  loud  short bright */
    static const double kWeight[FEELINGS][6] = {
        /* happy */     {  .69,  .35,  .30,  .00,  .14,  .00 },
        /* sad */       { -.73, -.46, -.10, -.10, -.20, -.10 },
        /* peaceful */  {  .22, -.39,  .24, -.37, -.10, -.36 },
        /* scary */     { -.28,  .10, -.39,  .28,  .00,  .14 }
    };
    double cue[6];
    int i, c;

    cue[0] = f->major < 0 ? 0 : 2 * f->major - 1;
    cue[1] = Place(log2(f->pace), log2(1.2), log2(6));
    cue[2] = Place(f->top, 53, 89);
    cue[3] = Place(f->loud, -30, -16);
    cue[4] = -Place(log2(f->length), log2(.12), log2(1.2));
    cue[5] = Place(log2(f->bright), log2(500), log2(4000));
    for (i = 0; i < FEELINGS; i++)
        for (f->hears[i] = 0, c = 0; c < 6; c++) f->hears[i] += kWeight[i][c] * cue[c];
}

void Feel_Of(Feel *f, const Score *s, const Band *b, double loud)
{
    const double a_step = (s->even + s->odd) / 2.0 / TICKS_A_SEC;
    double sounding = 0, steps = 0, begun = 0, tops = 0, planned = 0;
    int o, i;

    memset(f, 0, sizeof(*f));
    for (o = 0; o < s->orders; o++) {
        const Section *sec = &s->section[s->order[o]];
        const Note *was = 0;

        for (i = 0; i < sec->triads; i++) {
            planned += sec->walk[i].steps;
            if (!sec->walk[i].minor) f->major += sec->walk[i].steps;
        }
        for (i = 0; i < sec->steps; i++) {
            int voices, begins, in = 0;
            const Note *top = Top(s, sec, i, &voices, &begins, &in);

            steps++;
            f->dense += voices;
            begun += begins;
            if (top) {
                sounding++;
                f->top += top->pitch;
                f->bright += log2(Middle(&b->instrument[in]) * Note_Hz(top->pitch));
                tops += top != was;
            }
            was = top;
        }
    }
    if (sounding < 1) return;
    f->pace = begun / (steps * a_step);
    f->major = planned > 0 ? f->major / planned : -1;
    f->top /= sounding;
    f->bright = exp2(f->bright / sounding);
    f->length = sounding * a_step / tops;
    f->dense /= steps;
    f->loud = loud;
    Add_Up(f);
}

/* Only the words before the colon count: after it stands why. */
static int Means(const Score *s, int feeling)
{
    const char *at = strstr(s->feeling, kName[feeling]);

    return at && at < s->feeling + strcspn(s->feeling, ":");
}

void Feel_Say(const Feel *f, const Score *s)
{
    int i, best = 0, meant = 0;
    char major[8];

    if (Score_Ticks(s) < LEAST * TICKS_A_SEC) return;
    for (i = 0; i < FEELINGS; i++) if (f->hears[i] > f->hears[best]) best = i;
    snprintf(major, sizeof(major), f->major < 0 ? "-" : "%.0f%%", 100 * f->major);
    printf("  feel %-10s%s pace %4.1f  major %4s  top %4.1f  notes %4.2f s  %5.1f dBA  bright %4.0f Hz  voices %.1f |",
           s->file, s->se ? " (macse)" : "", f->pace, major, f->top, f->length, f->loud, f->bright, f->dense);
    for (i = 0; i < FEELINGS; i++) printf(" %s %+.2f", kName[i], f->hears[i]);
    printf(" | meant %.*s", s->feeling[0] ? (int)strcspn(s->feeling, ":") : 7, s->feeling[0] ? s->feeling : "NOTHING");
    for (i = 0; i < FEELINGS; i++) meant += Means(s, i);
    if (!strncmp(s->feeling, "none", 4) && f->hears[best] > NONE) printf(" -- CONTRADICTED: it sounds %s", kName[best]);
    /* what is meant has to be among as many of the strongest */
    for (i = 0; i < FEELINGS; i++) {
        int j, above = 0;

        if (!Means(s, i)) continue;
        for (j = 0; j < FEELINGS; j++) above += f->hears[j] > f->hears[i];
        if (above >= meant) printf(" -- CONTRADICTED: it sounds %s", kName[best]);
    }
    puts("");
}
