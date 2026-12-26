/* net.c -- see net.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"

static int Bits(unsigned v)
{
    int n = 0;

    for (; v; v &= v - 1) n++;
    return n;
}

unsigned Triad_Notes(const Triad *t)
{
    return 1u << t->root | 1u << (t->root + (t->minor ? 3 : 4)) % 12 | 1u << (t->root + 7) % 12;
}

void Triad_Name(const Triad *t, char *out)
{
    static const char *const kName[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

    sprintf(out, "%s%s", kName[t->root], t->minor ? "m" : "");
}

int Triad_Move(const Triad *from, const char *move, Triad *to)
{
    /* what is added to the root of a major triad, and of a minor one */
    static const struct { char name; int major, minor; } kMove[] = {
        { 'P', 0, 0 }, { 'R', 9, 3 }, { 'L', 4, 8 },
        { 'N', 5, 7 }, { 'S', 1, 11 }, { 'H', 8, 4 }
    };
    int i;

    to->root = from->root;
    to->minor = from->minor;
    for (; *move; move++) {
        for (i = 0; i < 6; i++) if (kMove[i].name == *move) break;
        if (i == 6) return 0;
        to->root = (to->root + (to->minor ? kMove[i].minor : kMove[i].major)) % 12;
        to->minor = !to->minor;
    }
    return 1;
}

int Triad_Common(const Triad *a, const Triad *b)
{
    return Bits(Triad_Notes(a) & Triad_Notes(b));
}

int Triad_Lead(const Triad *from, Triad *to)
{
    static const int kWay[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
    const int tone[3] = { to->root, to->root + (to->minor ? 3 : 4), to->root + 7 };
    int best = 999, w, v;

    for (w = 0; w < 6; w++) {
        int go[3], sum = 0;

        for (v = 0; v < 3; v++) {
            go[v] = ((tone[kWay[w][v]] - from->voice[v]) % 12 + 12) % 12;
            if (go[v] > 6) go[v] -= 12;
            sum += abs(go[v]);
        }
        if (sum >= best) continue;
        best = sum;
        for (v = 0; v < 3; v++) to->voice[v] = from->voice[v] + go[v];
    }
    return best;
}

int Triad_New(const Triad *a, const Triad *b)
{
    const unsigned had = Triad_Notes(a), has = Triad_Notes(b);
    int i;

    for (i = 0; i < 12; i++)
        if ((has & ~had) >> (b->root + i) % 12 & 1) return (b->root + i) % 12;
    return b->root;
}
