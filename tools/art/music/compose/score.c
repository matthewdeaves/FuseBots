/* score.c -- see score.h. A line at a time, words between blanks. */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "score.h"

#define MOST_NAMED 64
#define MOST_TEXT  40000

typedef struct {
    char name[24];
    char *text;
} Named;

static Named sNamed[MOST_NAMED];
static int sNames, sLine;
static const char *sFile;

void Fail(const char *why, ...)
{
    va_list ap;

    va_start(ap, why);
    if (sFile) fprintf(stderr, "%s:%d: ", sFile, sLine);
    vfprintf(stderr, why, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(1);
}

double Note_Hz(int midi)
{
    return 440.0 * pow(2.0, (midi - 69) / 12.0);
}

static void Copy(char *to, size_t size, const char *from)
{
    if (strlen(from) >= size) Fail("too long: %s", from);
    snprintf(to, size, "%s", from);
}

/* The next word of a line, or 0. */
static char *Word(char **at)
{
    char *w = *at;

    while (isspace((unsigned char)*w)) w++;
    if (*w == 0) return 0;
    *at = w;
    while (**at && !isspace((unsigned char)**at)) (*at)++;
    if (**at) *(*at)++ = 0;
    return w;
}

static double Value(char **at, const char *what)
{
    char *w = Word(at), *end;
    double v;

    if (!w) Fail("%s wants a number", what);
    v = strtod(w, &end);
    if (*end) Fail("%s: %s is no number", what, w);
    return v;
}

static FILE *Open(const char *path)
{
    FILE *f = fopen(path, "r");

    sFile = path;
    sLine = 0;
    if (!f) Fail("cannot be read");
    return f;
}

/* The next line that says something, without its comment. */
static char *Line(FILE *f, char *line, int size)
{
    while (fgets(line, size, f)) {
        char *p = line;

        sLine++;
        line[strcspn(line, ";\n")] = 0;
        while (isspace((unsigned char)*p)) p++;
        if (*p) return p;
    }
    return 0;
}

/* ---- instruments ---- */

typedef struct { const char *name; size_t at; } Field;

static int Set(const Field *field, int fields, void *in, const char *word, char **p)
{
    int i;

    for (i = 0; i < fields; i++) {
        double v;

        if (strcmp(field[i].name, word)) continue;
        v = Value(p, word);
        memcpy((char *)in + field[i].at, &v, sizeof(v));
        return 1;
    }
    return 0;
}
#define FIELD(type, name) { #name, offsetof(type, name) }
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const Field kInstrument[] = {
    FIELD(Instrument, attack), FIELD(Instrument, fall), FIELD(Instrument, hold),
    FIELD(Instrument, release), FIELD(Instrument, vibrato),
    FIELD(Instrument, detune), FIELD(Instrument, room), FIELD(Instrument, bright)
};
static const Field kDrum[] = {
    FIELD(Drum, from), FIELD(Drum, to), FIELD(Drum, bend), FIELD(Drum, tone),
    FIELD(Drum, noise), FIELD(Drum, length), FIELD(Drum, dull), FIELD(Drum, room)
};

static void Instrument_Word(Instrument *in, const char *w, char **p)
{
    if (!strcmp(w, "harmonics")) {
        char *n;

        while ((n = Word(p)) != 0) {
            if (in->harmonics == MOST_HARMONICS) Fail("too many harmonics");
            in->harmonic[++in->harmonics] = atof(n);
        }
    } else if (!strcmp(w, "gate")) {
        in->gate = (int)Value(p, w);
    } else if (!strcmp(w, "delay")) {
        in->delay = (int)Value(p, w);
    } else if (!Set(kInstrument, COUNT(kInstrument), in, w, p)) {
        Fail("an instrument has no %s", w);
    }
}

static int Instrument_Named(const Band *b, const char *name)
{
    int i;

    for (i = 0; i < b->instruments; i++) if (!strcmp(b->instrument[i].name, name)) return i;
    Fail("no instrument %s", name);
    return 0;
}

/* figure NAME INSTRUMENT LEVEL R5.4 T5.4 Q5.8, the lengths in ticks */
static void Add_Figure(Band *b, char *p)
{
    static const char kDegree[] = "RTVQS";
    Figure *f = &b->figure[b->figures++];
    char *w = Word(&p), *in = Word(&p);

    if (!w || !in || b->figures > MOST_FIGURES) Fail("figure NAME INSTRUMENT LEVEL NOTES");
    Copy(f->name, sizeof(f->name), w);
    f->instrument = Instrument_Named(b, in);
    f->off = -(int)Value(&p, w);
    while ((w = Word(&p)) != 0) {
        const char *d = strchr(kDegree, w[0]);

        if (!d || !isdigit((unsigned char)w[1]) || w[2] != '.' || f->notes == 7) Fail("figure: %s", w);
        f->degree[f->notes] = (int)(d - kDegree);
        f->octave[f->notes] = w[1] - '0';
        f->ticks[f->notes++] = atoi(w + 3);
    }
}

/* mix PIECE loud -21 lead 0 bass -1 */
static void Add_Mix(Band *b, char *p)
{
    Mix *m = &b->mix[b->mixes++];
    char *w = Word(&p);

    if (!w || b->mixes > MOST_MIXES) Fail("mix PIECE loud DB, PART LEVEL ...");
    Copy(m->piece, sizeof(m->piece), w);
    m->loud = -20;
    while ((w = Word(&p)) != 0) {
        if (!strcmp(w, "loud")) {
            m->loud = Value(&p, w);
        } else {
            if (m->parts == MOST_PARTS) Fail("too many parts");
            Copy(m->part[m->parts], sizeof(m->part[0]), w);
            m->level[m->parts++] = Value(&p, w);
        }
    }
}

void Band_Read(Band *b, const char *path)
{
    char text[1024], *p, *w;
    FILE *f = Open(path);
    Instrument *in = 0;
    Drum *drum = 0;

    memset(b, 0, sizeof(*b));
    b->room = 0.74;
    b->damp = 0.45;
    while ((p = Line(f, text, sizeof(text))) != 0) {
        while ((w = Word(&p)) != 0) {
            if (!strcmp(w, "mix")) {
                Add_Mix(b, p);
                break;
            }
            if (!strcmp(w, "figure")) {
                Add_Figure(b, p);
                break;
            }
            if (!strcmp(w, "ring") || !strcmp(w, "damp")) {
                *(w[0] == 'r' ? &b->room : &b->damp) = Value(&p, w);
            } else if (!strcmp(w, "instrument")) {
                if (b->instruments == MOST_INSTRUMENTS) Fail("too many instruments");
                in = &b->instrument[b->instruments++];
                drum = 0;
                in->attack = 15;
                in->release = 3;
                in->bright = 1;
                if ((w = Word(&p)) != 0) Copy(in->name, sizeof(in->name), w);
            } else if (!strcmp(w, "drum")) {
                if (b->drums == MOST_DRUMS) Fail("too many drums");
                drum = &b->drum[b->drums++];
                in = 0;
                if ((w = Word(&p)) != 0) Copy(drum->name, sizeof(drum->name), w);
            } else if (in) {
                Instrument_Word(in, w, &p);
            } else if (!drum || !Set(kDrum, COUNT(kDrum), drum, w, &p)) {
                Fail("what is %s?", w);
            }
        }
    }
    fclose(f);
}

/* ---- notes ---- */

typedef struct {
    Score *score;
    const Band *band;
    int part, section, last;                /* the last length given */
    Note *note;
    int notes, steps;
} Writer;

static void Put(Writer *w, int pitch, int steps, int touch, int free_)
{
    if (w->notes == MOST_NOTES) Fail("too many notes");
    if (steps < 1 || steps > 255) Fail("a note of %d steps", steps);
    w->note[w->notes].pitch = pitch;
    w->note[w->notes].steps = steps;
    w->note[w->notes].free = free_;
    w->note[w->notes++].touch = touch;
    w->steps += steps;
}

/* c4 is 60; # and b behind the letter. -1: not a pitch. */
static int Pitch(const char **p)
{
    static const int kStep[7] = { 9, 11, 0, 2, 4, 5, 7 };
    const char *q = *p;
    int n;

    if (*q < 'a' || *q > 'g') return -1;
    n = kStep[*q++ - 'a'];
    if (*q == '#') { n++; q++; }
    else if (*q == 'b') { n--; q++; }
    if (!isdigit((unsigned char)*q)) return -1;
    n += 12 * (*q++ - '0' + 1);
    *p = q;
    return n;
}

static void Notes(Writer *w, const char *text, int up, int depth);

/* c4.2 and then: ! loud, p soft, pp hardly there; ' short; ~ passes, > leans. The rest of
 * them stand between: 0, 2, 6 and 10 dB under the part's level. */
static void Tail(Writer *w, const char *q, int pitch, const char *token)
{
    int touch = 0, free_ = FREE_NOT;

    if (*q == '.') {
        char *end;

        w->last = (int)strtol(q + 1, &end, 10);
        q = end;
    }
    for (; *q && strchr("!p'~>", *q); q++) {
        if (*q == '!') touch |= TOUCH_FULL;
        else if (*q == 'p') touch |= touch & TOUCH_SOFT ? TOUCH_FULL : TOUCH_SOFT;
        else if (*q == '\'') touch |= TOUCH_BRIEF;
        else free_ = *q == '~' ? FREE_PASSING : FREE_LEANING;
    }
    if (*q) Fail("what is %s?", token);
    Put(w, pitch, w->last, touch, free_);
}

const Triad *Section_Triad(const Section *sec, int step)
{
    int i;

    for (i = 0; i < sec->triads; i++)
        if (step < sec->walk[i].at + sec->walk[i].steps) return &sec->walk[i];
    return 0;
}

/* R3 T3 V3 Q3 S3: root, third, sharp fourth, fifth, flat seventh of the triad
 * of the plan; its root lies between C3 and B3. B3 the bang: the
 * tone that the next triad brings (or this one, if it begins here), above Q3.
 * x1 x2 x3: the triad's voices; x1^ and x1_ an octave higher, lower. */
static int From_Plan(const Writer *w, const char **p, int *pitch)
{
    static const char kLetter[] = "RTVQSB";
    const Section *sec = &w->score->section[w->section];
    const Triad *t = Section_Triad(sec, w->steps), *next;
    const char *q = *p, *at = strchr(kLetter, *q);
    int root, up;

    if ((*q != 'x' && (!*q || !at)) || !isdigit((unsigned char)q[1])) return 0;
    if (!t) Fail("%s: there is no walk here", *p);
    if (*q == 'x') {
        if (q[1] < '1' || q[1] > '3') Fail("voices are x1 x2 x3");
        *pitch = t->voice[q[1] - '1'];
        for (q += 2; *q == '^' || *q == '_'; q++) *pitch += *q == '^' ? 12 : -12;
        *p = q;
        return 1;
    }
    root = 12 * (q[1] - '0' + 1) + t->root;
    up = 0;
    switch (*q) {
    case 'T': up = t->minor ? 3 : 4; break;
    case 'V': up = 6; break;
    case 'Q': up = 7; break;
    case 'S': up = 10; break;
    case 'B':
        next = w->steps == t->at ? t : t + 1 < sec->walk + sec->triads ? t + 1 : t;
        if (next == sec->walk) Fail("B needs a triad before it or after it");
        up = (Triad_New(next - 1, next) - t->root + 24) % 12;
        /* above the fifth of the triad the fuse ran up */
        if (next == t) {
            root = 12 * (q[1] - '0' + 1) + (next - 1)->root;
            up = (Triad_New(next - 1, next) - (next - 1)->root + 24) % 12;
        }
        if (up <= 7) up += 12;
        break;
    default: break;
    }
    *pitch = root + up;
    *p = q + 2;
    return 1;
}

/* hold1 hold2 hold3: a voice of the plan through the whole section, struck
 * again only where it moves. */
static int Hold(Writer *w, const char *token)
{
    const Section *sec = &w->score->section[w->section];
    int v, i, run = 0;

    if (strncmp(token, "hold", 4) || token[4] < '1' || token[4] > '3' || token[5]) return 0;
    if (!sec->triads || w->steps) Fail("hold wants a walk and a section of its own");
    v = token[4] - '1';
    for (i = 0; i < sec->triads; i++) {
        run += sec->walk[i].steps;
        if (i + 1 < sec->triads && sec->walk[i + 1].voice[v] == sec->walk[i].voice[v]
            && run + sec->walk[i + 1].steps <= 128) continue;
        Put(w, sec->walk[i].voice[v], run, 0, 1);       /* the plan itself */
        run = 0;
    }
    return 1;
}

static void Token(Writer *w, const char *token, int up, int depth)
{
    const char *q = token;
    int drums = w->score->part[w->part].instrument < 0, pitch, i;
    size_t len;

    if (*q == '|') {
        if (w->steps % w->score->bar) Fail("the bar is at step %d", w->steps % w->score->bar);
        return;
    }
    if (*q == '$') {
        char name[24];
        int more = 0;

        len = strcspn(++q, "+-");
        if (q[len]) more = atoi(q + len);
        if (len >= sizeof(name)) Fail("too long: %s", token);
        memcpy(name, q, len);
        name[len] = 0;
        for (i = 0; i < sNames; i++) if (!strcmp(sNamed[i].name, name)) break;
        if (i == sNames || depth > 8) Fail("nothing is called %s", name);
        Notes(w, sNamed[i].text, up + more, depth + 1);
        return;
    }
    if (*q == 'r' && (q[1] == '.' || q[1] == 0)) {
        Tail(w, q + 1, -1, token);
        return;
    }
    if (drums) {
        len = strcspn(q, ".!");
        for (i = 0; i < w->band->drums; i++)
            if (strlen(w->band->drum[i].name) == len && !strncmp(w->band->drum[i].name, q, len)) break;
        if (i == w->band->drums) Fail("no drum %s", token);
        Tail(w, q + len, i, token);
        return;
    }
    if (Hold(w, token)) return;
    if (From_Plan(w, &q, &pitch)) {
        Tail(w, q, pitch, token);
        return;
    }
    pitch = Pitch(&q);
    if (pitch < 0) Fail("what is %s?", token);
    pitch += up;
    if (pitch < 24 || pitch > 24 + 95) Fail("%s is out of range", token);
    Tail(w, q, pitch, token);
}

/* Words, $names with +n or -n semitones, and ( ... )xN. */
static void Notes(Writer *w, const char *text, int up, int depth)
{
    char token[64];

    while (*text) {
        size_t n;

        if (isspace((unsigned char)*text)) { text++; continue; }
        if (*text == '(') {
            const char *end = text + 1;
            char *inner;
            int deep = 1, times;

            for (; *end; end++) {
                if (*end == '(') deep++;
                if (*end == ')' && --deep == 0) break;
            }
            if (*end != ')' || end[1] != 'x') Fail("( wants )xN");
            inner = strndup(text + 1, (size_t)(end - text - 1));
            times = (int)strtol(end + 2, (char **)&text, 10);
            while (times-- > 0) Notes(w, inner, up, depth);
            free(inner);
            continue;
        }
        n = strcspn(text, " \t(");
        if (n >= sizeof(token)) Fail("too long: %s", text);
        memcpy(token, text, n);
        token[n] = 0;
        text += n;
        Token(w, token, up, depth);
    }
}

/* ---- scores ---- */

static int Section_Named(const Score *s, const char *name)
{
    int i;

    for (i = 0; i < s->sections; i++)
        if (!strcmp(s->section[i].name, name)) return i;
    Fail("no section %s", name);
    return 0;
}

static void Add_Name(char *p)
{
    char *w = Word(&p);

    if (!w || sNames == MOST_NAMED) Fail("let wants a name");
    Copy(sNamed[sNames].name, sizeof(sNamed[0].name), w);
    sNamed[sNames++].text = strdup(p);
}

static void Add_Part(Score *s, const Band *b, char *p)
{
    char *name = Word(&p), *in = Word(&p), *w;
    Part *part = &s->part[s->parts++];

    if (!name || !in || s->parts > MOST_PARTS) Fail("part NAME INSTRUMENT [modern]");
    Copy(part->name, sizeof(part->name), name);
    part->instrument = -1;
    if (strcmp(in, "drums")) {
        part->instrument = Instrument_Named(b, in);
    }
    while ((w = Word(&p)) != 0) {
        if (!strcmp(w, "modern")) part->modern_only = 1;
        else if (!strcmp(w, "layer")) part->layer = (int)Value(&p, w);
        else if (!strcmp(w, "gives-way")) s->gives_way = s->parts - 1;
        else Fail("what is %s? Levels are in band.txt", w);
    }
}

static void Close_Section(const Score *s, const Section *sec)
{
    int i;

    if (sec->triads && sec->walk[sec->triads - 1].at + sec->walk[sec->triads - 1].steps != sec->steps)
        Fail("section %s: the walk has %d steps of %d", sec->name,
             sec->walk[sec->triads - 1].at + sec->walk[sec->triads - 1].steps, sec->steps);
    for (i = 0; i < s->parts; i++) {
        int steps = 0, n;

        for (n = 0; n < sec->notes[i]; n++) steps += sec->note[i][n].steps;
        if (sec->notes[i] && steps != sec->steps)
            Fail("section %s: %s has %d steps of %d", sec->name, s->part[i].name, steps, sec->steps);
    }
}

/* D or Ebm, then +c+g# for what else belongs. */
static void Triad_Read(Triad *t, const char *w)
{
    static const int kStep[7] = { 9, 11, 0, 2, 4, 5, 7 };
    const char *q = w;

    if (*q < 'A' || *q > 'G') Fail("%s is no triad", w);
    t->root = kStep[*q++ - 'A'];
    if (*q == '#') { t->root++; q++; }
    else if (*q == 'b') { t->root--; q++; }
    t->root = (t->root + 12) % 12;
    t->minor = *q == 'm';
    if (t->minor) q++;
    if (*q && *q != '+' && *q != '.') Fail("%s is no triad", w);
    while (*q == '+') {
        int n;

        if (*++q < 'a' || *q > 'g') Fail("%s: what is added?", w);
        n = kStep[*q++ - 'a'];
        if (*q == '#') { n++; q++; }
        else if (*q == 'b') { n--; q++; }
        t->more |= 1u << (n + 12) % 12;
    }
}

/* walk D.12 P=Dm.20 R=F+d.32: triads with their steps. The first is named, the
 * others are moves with the name they lead to, which must be true. */
static void Add_Walk(Score *s, char *p)
{
    Section *sec = &s->section[s->sections - 1];
    int last = s->bar;
    char *w;

    while ((w = Word(&p)) != 0) {
        Triad *t = &sec->walk[sec->triads], *was = sec->triads ? t - 1 : 0;
        char *name = strchr(w, '='), *dot = strchr(w, '.');

        if (*w == '|') continue;
        if (sec->triads == MOST_WALK) Fail("too long a walk");
        memset(t, 0, sizeof(*t));
        if (dot) last = atoi(dot + 1);
        t->steps = last;
        t->at = was ? was->at + was->steps : 0;
        Triad_Read(t, name ? name + 1 : w);
        if (name) {
            Triad to;

            *name = 0;
            Copy(t->move, sizeof(t->move), w);
            if (!was) Fail("a walk begins with a triad");
            if (!Triad_Move(was, w, &to)) Fail("%s is no move", w);
            if (to.root != t->root || to.minor != t->minor) {
                char is[8];

                Triad_Name(&to, is);
                Fail("%s does not lead to %s but to %s", w, name + 1, is);
            }
        } else if (was) {
            Fail("%s: how is it reached?", w);
        }
        if (t->steps & 1 || t->steps > 254) Fail("a triad of %d steps", t->steps);
        sec->triads++;
    }
}

/* voices a3 d4 f#4: where the three begin; from there each goes the shortest way. */
static void Add_Voices(Score *s, char *p)
{
    Section *sec = &s->section[s->sections - 1];
    int v, i;

    if (!sec->triads) Fail("voices come after the walk");
    for (v = 0; v < 3; v++) {
        const char *w = Word(&p);
        const int n = w ? Pitch(&w) : -1;

        if (n < 0 || *w) Fail("voices wants three notes");
        if (!(Triad_Notes(sec->walk) >> n % 12 & 1)) Fail("voice %d is not in the first triad", v + 1);
        sec->walk[0].voice[v] = n;
    }
    for (i = 1; i < sec->triads; i++) Triad_Lead(&sec->walk[i - 1], &sec->walk[i]);
}

static void Part_Line(Score *s, const Band *b, const char *name, const char *text)
{
    Section *sec = &s->section[s->sections - 1];
    Writer w;
    int i, n;

    for (i = 0; i < s->parts; i++) if (!strcmp(s->part[i].name, name)) break;
    if (i == s->parts || s->sections == 0) Fail("what is %s?", name);
    memset(&w, 0, sizeof(w));
    w.score = s;
    w.band = b;
    w.part = i;
    w.section = s->sections - 1;
    w.last = 4;
    if (!sec->note[i]) sec->note[i] = calloc(MOST_NOTES, sizeof(Note));
    w.note = sec->note[i];
    w.notes = sec->notes[i];
    for (n = 0; n < w.notes; n++) w.steps += w.note[n].steps;
    Notes(&w, text, 0, 0);
    sec->notes[i] = w.notes;
}

static int Header(Score *s, const char *w, char **p)
{
    char *v;

    if (!strcmp(w, "piece")) {
        while (isspace((unsigned char)**p)) (*p)++;
        Copy(s->title, sizeof(s->title), *p);
    } else if (!strcmp(w, "feeling")) {
        while (isspace((unsigned char)**p)) (*p)++;
        Copy(s->feeling, sizeof(s->feeling), *p);
    } else if (!strcmp(w, "under")) {
        while (isspace((unsigned char)**p)) (*p)++;
        Copy(s->under, sizeof(s->under), *p);
    } else if (!strcmp(w, "ticks")) {
        s->even = (int)Value(p, w);
        s->odd = (int)Value(p, w);
    } else if (!strcmp(w, "bar")) {
        s->bar = (int)Value(p, w);
    } else if (!strcmp(w, "enter")) {
        s->enter = (int)Value(p, w);
        s->entered = (int)Value(p, w);
    } else if (!strcmp(w, "ring")) {
        s->ring = Value(p, w);
    } else if (!strcmp(w, "seams")) {
        s->seams = (int)Value(p, w);
    } else if (!strcmp(w, "takes")) {
        s->takes = (int)Value(p, w);
    } else if (!strcmp(w, "heard")) {
        s->heard = Value(p, w);
    } else if (!strcmp(w, "loops")) {
        s->loops = 1;
    } else if (!strcmp(w, "sample")) {
        s->sample = 1;
    } else if (!strcmp(w, "order")) {
        while ((v = Word(p)) != 0) {
            if (s->orders == MOST_ORDER) Fail("too many sections in the order");
            s->order[s->orders++] = Section_Named(s, v);
        }
    } else {
        return 0;
    }
    return 1;
}

/* The levels of its parts; one that is not in the table is a mistake. */
static void Levels(Score *s, const Band *b, const char *name)
{
    int m, i, j;

    for (m = 0; m < b->mixes; m++) if (!strcmp(b->mix[m].piece, name)) break;
    if (m == b->mixes) Fail("band.txt has no mix %s", name);
    s->loud = b->mix[m].loud;
    for (i = 0; i < s->parts; i++) {
        for (j = 0; j < b->mix[m].parts; j++) if (!strcmp(b->mix[m].part[j], s->part[i].name)) break;
        if (j == b->mix[m].parts) Fail("mix %s says nothing of %s", name, s->part[i].name);
        s->part[i].off = -b->mix[m].level[j];
    }
}

/* Every take begins somewhere else in the order and is as long as the others. */
static void Check_Takes(const Score *s)
{
    const int n = s->orders / s->takes;
    int i, j, first = 0;

    if (s->orders % s->takes) Fail("the order does not divide into %d takes", s->takes);
    for (i = 0; i < s->takes; i++) {
        int ticks = 0;

        for (j = 0; j < n; j++) ticks += Section_Ticks(s, s->order[i * n + j]);
        if (i == 0) first = ticks;
        if (ticks != first) Fail("take %d is not as long as the first", i + 1);
    }
}

void Score_Read(Score *s, const Band *b, const char *path, const char *name)
{
    static char text[MOST_TEXT];
    char *p, *w;
    FILE *f = Open(path);
    int i;

    memset(s, 0, sizeof(*s));
    sNames = 0;
    s->bar = 16;
    s->takes = 1;
    s->gives_way = -1;
    while ((p = Line(f, text, sizeof(text))) != 0) {
        w = Word(&p);
        if (Header(s, w, &p)) continue;
        if (!strcmp(w, "let")) {
            Add_Name(p);
        } else if (!strcmp(w, "part")) {
            Add_Part(s, b, p);
        } else if (!strcmp(w, "section")) {
            Section *sec = &s->section[s->sections++];

            if (s->sections > MOST_SECTIONS) Fail("too many sections");
            w = Word(&p);
            if (!w) Fail("section NAME BARS");
            Copy(sec->name, sizeof(sec->name), w);
            sec->steps = (int)(Value(&p, "section") * s->bar);
        } else if (!strcmp(w, "walk") && s->sections) {
            Add_Walk(s, p);
        } else if (!strcmp(w, "voices") && s->sections) {
            Add_Voices(s, p);
        } else {
            Part_Line(s, b, w, p);
        }
    }
    fclose(f);
    if (!s->orders || !s->even) Fail("an order and ticks are wanted");
    for (i = 0; i < s->sections; i++) Close_Section(s, &s->section[i]);
    Check_Takes(s);
    Levels(s, b, name);
}

int Section_Ticks(const Score *s, int section)
{
    const int steps = s->section[section].steps;

    return steps / 2 * (s->even + s->odd) + (steps & 1) * s->even;
}

int Score_Ticks(const Score *s)
{
    int i, ticks = 0;

    for (i = 0; i < s->orders; i++) ticks += Section_Ticks(s, s->order[i]);
    return ticks;
}
