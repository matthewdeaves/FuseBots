/*
 * tune_sum.h -- The loops of tune.c, over the samples: in assembler for a
 * 68000, and the same in C. Only tune.c includes it.
 */
#ifndef TUNE_SUM_H
#define TUNE_SUM_H

/* Two voices for one tick. The loops below know where these lie. */
typedef struct {
    unsigned char *out;             /* 0 */
    const signed char *wave[2];     /* 4, 8 */
    unsigned long phase[2];         /* 12, 16: a word whole, a word between */
    unsigned long step[2];          /* 20, 24 */
    short eights, rest;             /* 28, 30: samples / 8, and what is left */
} Pair;

#if defined(__GNUC__) && defined(__mc68000__)
#define EIGHT(x) x x x x x x x x

/* A sample of two voices takes 60 cycles for the first two, 56 for two more.
 * The whole part of a phase is the index: a byte, which wraps by itself. */
void Tune_First(Pair *p);
void Tune_More(Pair *p);
#define FETCH "move.b 0(%a1,%d2.w),%d0\n\tadd.b 0(%a2,%d4.w),%d0\n\t"
#define STEP \
    "add.w %a3,%d1\n\taddx.b %d5,%d2\n\tadd.w %a4,%d3\n\taddx.b %d6,%d4\n\t"
#define ROUTINE(name, put) \
    __asm__(".text\n\t.even\n\t.globl " name "\n" name ":\n\t" \
        "move.l 4(%sp),%a0\n\t" \
        "movem.l %d2-%d7/%a2-%a5,-(%sp)\n\t" \
        "move.l %a0,%a5\n\t" \
        "movem.l (%a5),%a0-%a2\n\t" \
        "move.w 12(%a5),%d2\n\tmove.w 14(%a5),%d1\n\t" \
        "move.w 16(%a5),%d4\n\tmove.w 18(%a5),%d3\n\t" \
        "move.w 20(%a5),%d5\n\tmove.w 22(%a5),%a3\n\t" \
        "move.w 24(%a5),%d6\n\tmove.w 26(%a5),%a4\n\t" \
        "move.w 28(%a5),%d7\n\tbra 2f\n" \
        "1:\t" EIGHT(FETCH put STEP) \
        "\n2:\tdbra %d7,1b\n\t" \
        "move.w 30(%a5),%d7\n\tbra 4f\n" \
        "3:\t" FETCH put STEP \
        "\n4:\tdbra %d7,3b\n\t" \
        "move.w %d2,12(%a5)\n\tmove.w %d1,14(%a5)\n\t" \
        "move.w %d4,16(%a5)\n\tmove.w %d3,18(%a5)\n\t" \
        "movem.l (%sp)+,%d2-%d7/%a2-%a5\n\trts\n")
ROUTINE("Tune_First", "add.b #-128,%d0\n\tmove.b %d0,(%a0)+\n\t");
ROUTINE("Tune_More", "add.b %d0,(%a0)+\n\t");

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

/* Each sample into two words, 32 cycles. */
static void Twice(unsigned char *words, const unsigned char *in, short n)
{
#define PUT(a, b) \
    "move.b (%1)+,%%d0\n\tmove.b %%d0," a "(%0)\n\tmove.b %%d0," b "(%0)\n\t"
    short eights = (short)(n >> 3), rest = (short)(n & 7);

    __asm__ volatile (
        "bra 2f\n"
        "1:\t" PUT("0", "2") PUT("4", "6") PUT("8", "10") PUT("12", "14")
               PUT("16", "18") PUT("20", "22") PUT("24", "26") PUT("28", "30")
        "lea 32(%0),%0\n"
        "2:\tdbra %2,1b\n\tbra 4f\n"
        "3:\t" PUT("0", "2") "addq.l #4,%0\n"
        "4:\tdbra %3,3b"
        : "+a"(words), "+a"(in), "+d"(eights), "+d"(rest)
        : : "d0", "cc", "memory");
}
#else
static void Sum_Pair(Pair *p, int first)
{
    short n = (short)(p->eights * 8 + p->rest);

    for (; n > 0; n--, p->out++) {
        *p->out = (unsigned char)((first ? 128 : *p->out)
                                  + p->wave[0][p->phase[0] >> 16]
                                  + p->wave[1][p->phase[1] >> 16]);
        p->phase[0] = (p->phase[0] + p->step[0]) & 0xFFFFFFUL;
        p->phase[1] = (p->phase[1] + p->step[1]) & 0xFFFFFFUL;
    }
}
#define Tune_First(p) Sum_Pair(p, 1)
#define Tune_More(p)  Sum_Pair(p, 0)

static void Add_Hit(unsigned char *out, const signed char *from, short n)
{
    for (; n > 0; n--, out++) *out = (unsigned char)(*out + *from++);
}

static void Twice(unsigned char *words, const unsigned char *in, short n)
{
    for (; n > 0; n--, words += 4) words[0] = words[2] = *in++;
}
#endif

#endif
