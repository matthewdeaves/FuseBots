/*
 * stall.c -- Test builds on the black and white Macs only. When no frame has
 * been drawn for a long while, says on the screen where the program is: a
 * retrace task looks through the stack of whatever it interrupted and writes
 * the return addresses into screen memory, once a second. A photograph of
 * that is enough to find the call that never came back.
 *
 * First row: phase (bt_profile.h; +80 once it has ended), seconds without a
 * frame, then where the program was interrupted. The rows below are the
 * return addresses, innermost first. Each is a tag and six digits: 1 and 2
 * are offsets into that CODE resource, F is a ROM address, 0 any other.
 */
#include "bt_profile.h"

#ifdef BT_STALL
#include "game.h"
#include <Retrace.h>
#include <Resources.h>
#include <LowMem.h>

#define STALL_TICKS  900        /* longer than any load */
#define TASK_TICKS   60
#define SEGMENTS     2
#define ROM_BYTES    0x40000UL
#define ROW_CELLS    8
#define ROWS         6
#define CELLS        ((ROWS - 1) * ROW_CELLS)
#define DIGITS       7
#define GLYPH_H      8

/* The task runs at interrupt time: all it needs is here, or on the stack. */
typedef struct {
    long a5;                    /* just before the task: StallEntry reads it */
    VBLTask task;
    unsigned char *screen;
    long rowBytes;
    unsigned long code[SEGMENTS], codeEnd[SEGMENTS];
    unsigned long rom, ramEnd, stackEnd;
    volatile unsigned long beat;
    volatile unsigned char phase;
} Stall;

static Stall gStall;
static int gOn;

/* 0 to F, five wide and seven high, the leftmost pixel in bit 7 */
static const unsigned char kHex[16][GLYPH_H] = {
    { 0x70, 0x88, 0x98, 0xA8, 0xC8, 0x88, 0x70, 0 },
    { 0x20, 0x60, 0x20, 0x20, 0x20, 0x20, 0x70, 0 },
    { 0x70, 0x88, 0x08, 0x30, 0x40, 0x80, 0xF8, 0 },
    { 0xF8, 0x08, 0x10, 0x30, 0x08, 0x88, 0x70, 0 },
    { 0x10, 0x30, 0x50, 0x90, 0xF8, 0x10, 0x10, 0 },
    { 0xF8, 0x80, 0xF0, 0x08, 0x08, 0x88, 0x70, 0 },
    { 0x38, 0x40, 0x80, 0xF0, 0x88, 0x88, 0x70, 0 },
    { 0xF8, 0x08, 0x10, 0x20, 0x40, 0x40, 0x40, 0 },
    { 0x70, 0x88, 0x88, 0x70, 0x88, 0x88, 0x70, 0 },
    { 0x70, 0x88, 0x88, 0x78, 0x08, 0x10, 0xE0, 0 },
    { 0x20, 0x50, 0x88, 0x88, 0xF8, 0x88, 0x88, 0 },
    { 0xF0, 0x88, 0x88, 0xF0, 0x88, 0x88, 0xF0, 0 },
    { 0x70, 0x88, 0x80, 0x80, 0x80, 0x88, 0x70, 0 },
    { 0xF0, 0x88, 0x88, 0x88, 0x88, 0x88, 0xF0, 0 },
    { 0xF8, 0x80, 0x80, 0xF0, 0x80, 0x80, 0xF8, 0 },
    { 0xF8, 0x80, 0x80, 0xF0, 0x80, 0x80, 0x80, 0 }
};

static void ShowCell(const Stall *s, int row, int cell, unsigned long v)
{
    unsigned char *at = s->screen + row * (long)GLYPH_H * s->rowBytes
                        + cell * (long)(DIGITS + 1);
    int i, y;

    for (i = DIGITS - 1; i >= 0; i--) {
        unsigned char *p = at + i;

        for (y = 0; y < GLYPH_H; y++, p += s->rowBytes) *p = kHex[v & 15][y];
        v >>= 4;
    }
    for (y = 0; y < GLYPH_H; y++) at[y * s->rowBytes + DIGITS] = 0;
}

static int IsMemory(const Stall *s, unsigned long v)
{
    if (v & 1) return FALSE;
    return (v >= 0x1000 && v < s->ramEnd)
        || (v >= s->rom + 6 && v < s->rom + ROM_BYTES);
}

/* Does a call, or a trap, come just before it? */
static int IsReturn(const Stall *s, unsigned long v)
{
    const unsigned short *p = (const unsigned short *)v;

    if (!IsMemory(s, v)) return FALSE;
    return (p[-1] & 0xF000) == 0xA000               /* trap */
        || (p[-1] & 0xFFF8) == 0x4E90               /* JSR (An) */
        || ((p[-1] & 0xFF00) == 0x6100 && (p[-1] & 0xFF))   /* BSR.S */
        || p[-2] == 0x6100                          /* BSR.W */
        || (p[-2] >= 0x4EA8 && p[-2] <= 0x4EBB && p[-2] != 0x4EB9)
        || p[-3] == 0x4EB9;                         /* JSR.L */
}

static unsigned long Tagged(const Stall *s, unsigned long v)
{
    int i;

    for (i = 0; i < SEGMENTS; i++) {
        if (v >= s->code[i] && v < s->codeEnd[i])
            return ((unsigned long)(i + 1) << 24) | (v - s->code[i]);
    }
    return v >= s->rom ? 0xF000000UL | v : v;
}

/* Interrupt level. sp is the lowest word that is not this code's own. */
void StallTick(Stall *s, const unsigned short *sp);
void StallTick(Stall *s, const unsigned short *sp)
{
    const unsigned short *end = (const unsigned short *)s->stackEnd;
    unsigned long quiet = LMGetTicks() - s->beat;
    int n = 0, found = FALSE;

    s->task.vblCount = TASK_TICKS;
    if (quiet < STALL_TICKS) return;
    ShowCell(s, 0, 0, s->phase);
    ShowCell(s, 0, 1, quiet / 60);
    for (; sp + 2 < end && n < CELLS; sp++) {
        unsigned long v = ((unsigned long)sp[0] << 16) | sp[1];

        if (!found) {           /* the interrupt's own frame: SR, then PC */
            v = ((unsigned long)sp[1] << 16) | sp[2];
            if ((sp[0] & 0xFFE0) != 0x2000 || !IsMemory(s, v)) continue;
            ShowCell(s, 0, 2, Tagged(s, v));
            found = TRUE;
            sp += 2;
        } else if (IsReturn(s, v)) {
            ShowCell(s, 1 + n / ROW_CELLS, n % ROW_CELLS, Tagged(s, v));
            n++;
        }
    }
}

/* A0 is the task. A retrace task may change only A0-A3 and D0-D3. */
void StallEntry(void);
__asm__(
    "    .text\n"
    "    .even\n"
    "    .globl StallEntry\n"
    "StallEntry:\n"
    "    move.l %a5,-(%sp)\n"
    "    move.l -4(%a0),%a5\n"
    "    pea 4(%sp)\n"
    "    pea -4(%a0)\n"
    "    jsr StallTick\n"
    "    addq.l #8,%sp\n"
    "    move.l (%sp)+,%a5\n"
    "    rts\n"
);

void Stall_Beat(void)
{
    gStall.beat = LMGetTicks();
}

void Stall_Phase(short phase)
{
    gStall.phase = (unsigned char)phase;
}

void Stall_Start(void)
{
    int i;

    if (gOn || qd.screenBits.rowBytes != 64) return;    /* one bit deep */
    for (i = 0; i < SEGMENTS; i++) {
        Handle h = GetResource('CODE', (short)(i + 1));

        if (h == NULL || *h == NULL) return;
        gStall.code[i] = (unsigned long)StripAddress(*h);
        gStall.codeEnd[i] = gStall.code[i] + (unsigned long)GetHandleSize(h);
    }
    gStall.a5 = (long)LMGetCurrentA5();
    gStall.screen = (unsigned char *)qd.screenBits.baseAddr;
    gStall.rowBytes = qd.screenBits.rowBytes;
    gStall.rom = (unsigned long)LMGetROMBase();
    gStall.ramEnd = (unsigned long)LMGetMemTop();
    gStall.stackEnd = (unsigned long)LMGetCurStackBase();
    Stall_Beat();
    gStall.task.qType = vType;
    gStall.task.vblAddr = (VBLUPP)StallEntry;
    gStall.task.vblCount = TASK_TICKS;
    gStall.task.vblPhase = 0;
    gOn = VInstall((QElemPtr)&gStall.task) == noErr;
}

void Stall_Stop(void)
{
    if (gOn) VRemove((QElemPtr)&gStall.task);
    gOn = FALSE;
}
#endif
