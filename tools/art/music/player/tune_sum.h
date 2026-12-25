/*
 * tune_sum.h -- The loops of tune.c, over the samples: in assembler for a
 * 68000, and the same in C. Only tune.c includes it.
 */
#ifndef TUNE_SUM_H
#define TUNE_SUM_H

/* Two voices for one tick, or one. The loops below know where these lie. */
typedef struct {
    unsigned char *out;             /* 0 */
    const signed char *wave[2];     /* 4, 8 */
    unsigned long phase[2];         /* 12, 16: a word whole, a word between */
    unsigned long step[2];          /* 20, 24 */
    unsigned char *eights, *end;    /* 28, 32: where out / 8 is even, and out ends */
} Pair;

#if defined(__GNUC__) && defined(__mc68000__)
#define EIGHT(x) x x x x x x x x

/* One_First and Pair_First write, with 128 for silence; Pair_More adds. A sample
 * takes 36, 58 and 58 cycles. The whole part of a phase is the index: a byte,
 * which wraps by itself. There are some samples before `eights` and before `end`. */
void Tune_One_First(Pair *p);
void Tune_Pair_First(Pair *p);
void Tune_Pair_More(Pair *p);
#define FETCH_ONE  "move.b 0(%a1,%d2.w),%d0\n\t"
#define FETCH_PAIR FETCH_ONE "add.b 0(%a2,%d4.w),%d0\n\t"
#define FIRST      "add.b %d7,%d0\n\tmove.b %d0,(%a0)+\n\t"
#define MORE       "add.b %d0,(%a0)+\n\t"
#define STEP_ONE   "add.w %a3,%d1\n\taddx.b %d5,%d2\n\t"
#define STEP_PAIR  STEP_ONE "add.w %a4,%d3\n\taddx.b %d6,%d4\n\t"
#define ROUTINE(name, sample) \
    __asm__(".text\n\t.even\n\t.globl " name "\n" name ":\n\t" \
        "move.l 4(%sp),%a0\n\t" \
        "movem.l %d2-%d7/%a2-%a5,-(%sp)\n\t" \
        "move.l %a0,%a5\n\t" \
        "movem.l (%a5),%a0-%a2\n\t" \
        "move.w 12(%a5),%d2\n\tmove.w 14(%a5),%d1\n\t" \
        "move.w 16(%a5),%d4\n\tmove.w 18(%a5),%d3\n\t" \
        "move.w 20(%a5),%d5\n\tmove.w 22(%a5),%a3\n\t" \
        "move.w 24(%a5),%d6\n\tmove.w 26(%a5),%a4\n\t" \
        "moveq #-128,%d7\n\t" \
        "move.l 32(%a5),-(%sp)\n\tmove.l 28(%a5),%a5\n" \
        "1:\t" EIGHT(sample) "cmp.l %a5,%a0\n\tbne 1b\n\t" \
        "move.l (%sp)+,%a5\n" \
        "2:\t" sample "cmp.l %a5,%a0\n\tbne 2b\n\t" \
        "move.l 44(%sp),%a5\n\t" \
        "move.w %d2,12(%a5)\n\tmove.w %d1,14(%a5)\n\t" \
        "move.w %d4,16(%a5)\n\tmove.w %d3,18(%a5)\n\t" \
        "movem.l (%sp)+,%d2-%d7/%a2-%a5\n\trts\n")
ROUTINE("Tune_One_First", FETCH_ONE FIRST STEP_ONE);
ROUTINE("Tune_Pair_First", FETCH_PAIR FIRST STEP_PAIR);
ROUTINE("Tune_Pair_More", FETCH_PAIR MORE STEP_PAIR);

/* Adds n samples. 20 cycles each. */
static void Add_Hit(unsigned char *out, const signed char *from, short n)
{
    short eights = (short)(n >> 3), rest = (short)(n & 7);

    __asm__ volatile (
        "bra 2f\n"
        "1:\t" EIGHT("move.b (%1)+,%%d0\n\tadd.b %%d0,(%0)+\n\t")
        "\n2:\tdbra %2,1b\n\tbra 4f\n"
        "3:\tmove.b (%1)+,%%d0\n\tadd.b %%d0,(%0)+\n"
        "4:\tdbra %3,3b"
        : "+a"(out), "+a"(from), "+d"(eights), "+d"(rest)
        : : "d0", "cc", "memory");
}

#else
static void Sum_Voices(Pair *p, int first, int voices)
{
    for (; p->out < p->end; p->out++) {
        int sum = first ? 128 : *p->out, i;

        for (i = 0; i < voices; i++) {
            sum += p->wave[i][p->phase[i] >> 16];
            p->phase[i] = (p->phase[i] + p->step[i]) & 0xFFFFFFUL;
        }
        *p->out = (unsigned char)sum;
    }
}
#define Tune_One_First(p)  Sum_Voices(p, 1, 1)
#define Tune_Pair_First(p) Sum_Voices(p, 1, 2)
#define Tune_Pair_More(p)  Sum_Voices(p, 0, 2)

static void Add_Hit(unsigned char *out, const signed char *from, short n)
{
    for (; n > 0; n--, out++) *out = (unsigned char)(*out + *from++);
}
#endif

#endif
