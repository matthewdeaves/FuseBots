/* emit.c -- see emit.h */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "emit.h"

void Band_Of(const Band *b, StudioBand *out)
{
    out->instrument = b->instrument;
    out->drum = b->drum;
    out->figure = b->figure;
    out->instruments = b->instruments;
    out->drums = b->drums;
    out->figures = b->figures;
    out->ring = b->room;
    out->damp = b->damp;
}

static void Section_Of(const Section *sec, int parts, StudioSection *out)
{
    const StudioNote **list = calloc((size_t)parts, sizeof(*list));
    short *notes = calloc((size_t)parts, sizeof(*notes));
    StudioTriad *triad = calloc((size_t)sec->triads + 1, sizeof(*triad));
    int p, i;

    for (p = 0; p < parts; p++) {
        StudioNote *q = calloc((size_t)sec->notes[p] + 1, sizeof(*q));

        for (i = 0; i < sec->notes[p]; i++) {
            q[i].pitch = (signed char)sec->note[p][i].pitch;
            q[i].accent = (unsigned char)sec->note[p][i].accent;
            q[i].steps = (short)sec->note[p][i].steps;
        }
        list[p] = q;
        notes[p] = (short)sec->notes[p];
    }
    for (i = 0; i < sec->triads; i++) {
        triad[i].root = (unsigned char)sec->walk[i].root;
        triad[i].minor = (unsigned char)sec->walk[i].minor;
        triad[i].steps = (short)sec->walk[i].steps;
    }
    out->steps = (short)sec->steps;
    out->triads = (short)sec->triads;
    out->triad = triad;
    out->note = list;
    out->notes = notes;
}

void Piece_Of(const Score *s, StudioPiece *out)
{
    StudioPart *part = calloc((size_t)s->parts, sizeof(*part));
    StudioSection *sec = calloc((size_t)s->sections, sizeof(*sec));
    short *order = calloc((size_t)s->orders, sizeof(*order));
    int i;

    for (i = 0; i < s->parts; i++) {
        part[i].instrument = (short)s->part[i].instrument;
        part[i].layer = (short)s->part[i].layer;
        part[i].off = s->part[i].off;
    }
    for (i = 0; i < s->sections; i++) Section_Of(&s->section[i], s->parts, &sec[i]);
    for (i = 0; i < s->orders; i++) order[i] = (short)s->order[i];
    out->name = s->file;
    out->even = (short)s->even;
    out->odd = (short)s->odd;
    out->loops = (short)s->loops;
    out->parts = (short)s->parts;
    out->orders = (short)s->orders;
    out->part = part;
    out->section = sec;
    out->order = order;
    out->ring = s->ring;
    out->drive = 0;
    out->gain = 1;
}

/* ---- as C ---- */

static FILE *Open(const char *folder, const char *name)
{
    char path[512];
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s", folder, name);
    f = fopen(path, "w");
    if (!f) Fail("cannot write %s", path);
    fputs("/* Made by compose from the game's scores. Do not edit. */\n", f);
    return f;
}

/* A comma, and now and then a new line. */
static void Next(FILE *f, int i, int a_line)
{
    fputs(i % a_line == a_line - 1 ? ",\n " : ", ", f);
}

static void Emit_Band(FILE *f, const StudioBand *b)
{
    int i, j;

    fputs("static const StudioInstrument kInstrument[] = {\n", f);
    for (i = 0; i < b->instruments; i++) {
        const StudioInstrument *in = &b->instrument[i];

        fprintf(f, "{ \"%s\", { 0", in->name);
        for (j = 1; j <= in->harmonics; j++) fprintf(f, ", %.9g", in->harmonic[j]);
        fprintf(f, " }, %d, %.17g, %.17g, %.17g, %.17g, %d, %d, %.17g, %.17g, %.17g, %.17g },\n", in->harmonics,
                in->attack, in->fall, in->hold, in->release, in->gate, in->delay,
                in->vibrato, in->detune, in->room, in->bright);
    }
    fputs("};\nstatic const StudioDrum kDrum[] = {\n", f);
    for (i = 0; i < b->drums; i++) {
        const StudioDrum *d = &b->drum[i];

        fprintf(f, "{ \"%s\", %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g },\n", d->name,
                d->from, d->to, d->bend, d->tone, d->noise, d->length, d->dull, d->room);
    }
    if (!b->drums) fputs("{ \"\", 0, 0, 0, 0, 0, 0, 0, 0 }\n", f);
    fputs("};\n", f);
    if (b->figures) fputs("static const StudioFigure kFigure[] = {\n", f);
    for (i = 0; i < b->figures; i++) {
        const StudioFigure *g = &b->figure[i];
        const int *list[3] = { g->degree, g->octave, g->ticks };
        int k;

        fprintf(f, "{ \"%s\", %d, %d, %d", g->name, g->instrument, g->off, g->notes);
        for (k = 0; k < 3; k++) {
            for (j = 0; j < 7; j++) fprintf(f, "%s%d", j ? ", " : ", { ", j < g->notes ? list[k][j] : 0);
            fputs(" }", f);
        }
        fputs(" },\n", f);
    }
    fprintf(f, "%sconst StudioBand kBand = { kInstrument, kDrum, %s, %d, %d, %d, %.17g, %.17g };\n",
            b->figures ? "};\n" : "", b->figures ? "kFigure" : "0",
            b->instruments, b->drums, b->figures, b->ring, b->damp);
}

static int Sections(const StudioPiece *p)
{
    int i, most = 0;

    for (i = 0; i < p->orders; i++) if (p->order[i] > most) most = p->order[i];
    return most + 1;
}

static void Emit_Section(FILE *f, const StudioPiece *piece, int n, int s)
{
    const StudioSection *sec = &piece->section[s];
    int p, i;

    for (p = 0; p < piece->parts; p++) {
        fprintf(f, "static const StudioNote kN%d_%d_%d[] = {\n ", n, s, p);
        for (i = 0; i < sec->notes[p]; i++) {
            fprintf(f, "{%d,%d,%d}", sec->note[p][i].pitch, sec->note[p][i].accent, sec->note[p][i].steps);
            Next(f, i, 12);
        }
        fputs(sec->notes[p] ? "};\n" : "{-1,0,0} };\n", f);
    }
    if (sec->triads) {
        fprintf(f, "static const StudioTriad kT%d_%d[] = {\n ", n, s);
        for (i = 0; i < sec->triads; i++) {
            fprintf(f, "{%d,%d,%d}", sec->triad[i].root, sec->triad[i].minor, sec->triad[i].steps);
            Next(f, i, 12);
        }
        fputs("};\n", f);
    }
    fprintf(f, "static const StudioNote *const kL%d_%d[] = { ", n, s);
    for (p = 0; p < piece->parts; p++) fprintf(f, "kN%d_%d_%d, ", n, s, p);
    fprintf(f, "};\nstatic const short kC%d_%d[] = { ", n, s);
    for (p = 0; p < piece->parts; p++) fprintf(f, "%d, ", sec->notes[p]);
    fputs("};\n", f);
}

static void Emit_Piece(FILE *f, const StudioPiece *piece, int n)
{
    const int sections = Sections(piece);
    int i;

    fprintf(f, "\n/* ---- %s ---- */\n", piece->name);
    for (i = 0; i < sections; i++) Emit_Section(f, piece, n, i);
    fprintf(f, "static const StudioSection kS%d[] = {\n", n);
    for (i = 0; i < sections; i++) {
        const StudioSection *sec = &piece->section[i];

        fprintf(f, "{ %d, %d, ", sec->steps, sec->triads);
        if (sec->triads) fprintf(f, "kT%d_%d", n, i);
        else fputs("0", f);
        fprintf(f, ", kL%d_%d, kC%d_%d },\n", n, i, n, i);
    }
    fprintf(f, "};\nstatic const StudioPart kP%d[] = { ", n);
    for (i = 0; i < piece->parts; i++)
        fprintf(f, "{ %d, %d, %.17g }, ", piece->part[i].instrument, piece->part[i].layer, piece->part[i].off);
    fprintf(f, "};\nstatic const short kO%d[] = { ", n);
    for (i = 0; i < piece->orders; i++) fprintf(f, "%d, ", piece->order[i]);
    fputs("};\n", f);
}

void Emit(const char *folder, const char *game, const StudioBand *b, const StudioPiece *piece, int pieces)
{
    FILE *f = Open(folder, "music.h");
    char up[64];
    int i;

    snprintf(up, sizeof(up), "%.60s", game);
    for (i = 0; up[i]; i++) up[i] = (char)toupper((unsigned char)up[i]);
    fprintf(f, "#ifndef %s_MUSIC_H\n#define %s_MUSIC_H\n#include \"studio.h\"\n\nenum {\n", up, up);
    for (i = 0; i < pieces; i++) {
        char *c;

        snprintf(up, sizeof(up), "%.60s", piece[i].name);
        for (c = up; *c; c++) *c = (char)toupper((unsigned char)*c);
        fprintf(f, "    MUSIC_%s,\n", up);
    }
    fputs("    MUSIC_PIECES\n};\n\nextern const StudioBand kBand;\n"
          "extern const StudioPiece kPiece[MUSIC_PIECES];\n\n#endif\n", f);
    fclose(f);
    f = Open(folder, "music.c");
    fputs("#include \"music.h\"\n\n", f);
    Emit_Band(f, b);
    for (i = 0; i < pieces; i++) Emit_Piece(f, &piece[i], i);
    fputs("\nconst StudioPiece kPiece[MUSIC_PIECES] = {\n", f);
    for (i = 0; i < pieces; i++) {
        const StudioPiece *p = &piece[i];

        fprintf(f, "{ \"%s\", %d, %d, %d, %d, %d, kP%d, kS%d, kO%d, %.17g, %.17g, %.17g },\n", p->name,
                p->even, p->odd, p->loops, p->parts, p->orders, i, i, i, p->ring, p->drive, p->gain);
    }
    fputs("};\n", f);
    fclose(f);
}
