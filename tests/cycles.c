/*
 * cycles.c -- What the busy routines, and the rules in a match, cost a Mac SE:
 * cycles of its 8 MHz 68000 without the wait for video, in GameKit's
 * simulator. tests/budget.txt has the most each may be.
 */
#include "ask.h"
#include "core.h"
#include "gk_wire.h"
#include "net_wire.h"
#include "tilemap.h"
#include "twins.h"
#include <string.h>

static unsigned sFrom;

#define COST(name, call) \
    do { \
        sFrom = (unsigned)Ask(3, 0); \
        call; \
        sFrom = (unsigned)Ask(3, 0) - sFrom; \
        Say(name ": "); \
        Number(sFrom); \
        Say("\n"); \
    } while (0)

/* ---- What draws a frame ---- */

#define HIGH    342

static unsigned short sScreen[HIGH * SE_ROW / 2], sBuffer[HIGH * SE_ROW / 2];
static FramePlan sPlan;

static void Cells(void)
{
    static const struct { const char *name; short x; } kAt[] = {
        { "cycles: sprite, on the word grid", 48 },
        { "cycles: sprite, off it by 8", 72 },
        { "cycles: sprite, off it by 5", 53 },
        { "cycles: sprite, off it by 12", 60 }
    };
    static unsigned short bits[48], mask[48];
    static unsigned int pairs[96];
    Blit1Surf surf;
    Blit1Src cell;
    Blit1Packed packed;
    Blit1Sheet sheet;
    PlanSprite *q = sPlan.list[0];
    int i;

    for (i = 0; i < 48; i++) mask[i] = (unsigned short)(i & 1 ? 0xFF00 : 0xFFFF);
    cell.bits = bits;
    cell.mask = mask;
    cell.rowWords = 2;
    cell.w = cell.h = sheet.h = 24;
    Blit1_Pack(&cell, pairs, 48, &packed);
    sheet.cells = &packed;
    sheet.half = 48;
    sheet.count = 1;
    sheet.cols = 1;
    surf.base = sScreen;
    surf.rowWords = SE_ROW / 2;
    surf.width = 512;
    surf.height = HIGH;
    q->w = q->h = 24;
    sPlan.draw[0] = 1;
    sPlan.count = 1;
    for (i = 0; i < 4; i++) {
        q->x = kAt[i].x;
        Say(kAt[i].name);
        COST("", (void)Blit1_DrawList(&surf, &sheet, &sPlan, 0));
    }
}

static void Tiles(void)
{
    TileBits grid[MAP_ROWS];
    int r;

    for (r = 0; r < MAP_ROWS; r++) grid[r] = (TileBits)(r & 1 ? 0x0843 : 0x1008);
    COST("cycles: 40 tiles restored",
         Copy_Tiles((unsigned char *)sBuffer, SE_ROW, (unsigned char *)sScreen,
                    48, grid, MAP_ROWS));
    COST("cycles: 40 tiles shown",
         Show_Tiles((unsigned char *)sScreen, (unsigned char *)sBuffer, grid,
                    MAP_ROWS));
}

/* 100 sprites, every `each`th with another picture than the frame before */
static void List(int each)
{
    int i;

    Plan_Begin(&sPlan);
    for (i = 0; i < 100; i++) {
        PlanSprite *q = sPlan.next;

        q->x = (short)(i % MAP_COLS * 24);
        q->y = (short)(i / MAP_COLS * 48);
        q->w = q->h = 24;
        q->which = (unsigned char)(i & 3);
        if (each && i % each == 0) q->col ^= 1;
        q->row = 0;
        Plan_Added(&sPlan);
    }
}

/* The same with 30 new flames in the middle of the list. */
static void Chain(void)
{
    PlanSprite *q, *l;
    int i;

    List(0);
    l = sPlan.next - sPlan.count;
    memmove(l + 80, l + 50, 50 * sizeof(*l));
    sPlan.count = 50;
    for (i = 0; i < 30; i++) {
        q = l + 50 + i;
        memset(q, 0, sizeof(*q));
        q->x = (short)(i % MAP_COLS * 24);
        q->y = (short)((i / MAP_COLS * 2 + 1) * 24);
        q->w = q->h = 24;
        q->which = 9;
    }
    sPlan.count = 130;
    sPlan.next = l + 130;
}

static void Plan(void)
{
    memset(&sPlan, 0, sizeof(sPlan));
    sPlan.cols = MAP_COLS;
    sPlan.rows = MAP_ROWS;
    sPlan.tile = 24;
    Plan_Reset(&sPlan);
    List(0);
    Plan_Resolve(&sPlan);
    Plan_End(&sPlan);
    List(0);
    Plan_Resolve(&sPlan);
    Plan_End(&sPlan);
    List(0);
    COST("cycles: plan, 100 sprites as they were", Plan_Resolve(&sPlan));
    Plan_End(&sPlan);
    List(3);
    COST("cycles: plan, a third with another picture", Plan_Resolve(&sPlan));
    Plan_End(&sPlan);
    List(3);
    Plan_Resolve(&sPlan);
    Plan_End(&sPlan);
    Chain();
    COST("cycles: plan, a chain brings 30 flames", Plan_Resolve(&sPlan));
    Plan_End(&sPlan);
}

/* ---- Sound and messages ---- */

static void Rest(void)
{
    static unsigned short words[SND_TICK_SAMPLES];
    static unsigned char in[SND_TICK_SAMPLES];
    unsigned char m[8];
    GkWire w;

    COST("cycles: a tick of sound", SndRes_Tick((unsigned char *)words, in));
    COST("cycles: 16 bits written", NetWire_PutU16(m, 0x1234));
    COST("cycles: 16 bits read", (void)NetWire_GetU16(m));
    GkWire_Open(&w, m, sizeof(m));
    COST("cycles: 16 bits written by GkWire", GkWire_Put16(&w, 0x1234));
    GkWire_Read(&w, m, sizeof(m));
    COST("cycles: 16 bits read by GkWire", (void)GkWire_Get16(&w));
}

/* ---- The rules ---- */

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    (void)ip;
    (void)type;
    (void)data;
    (void)len;
}

/* An SE alone against three hard robots, 15 updates a second: the first round
 * of three, whatever is in it, sudden death too. */
static void Match(void)
{
    unsigned most = 0, all = 0, took;
    int n = 0;
    long t;

    Session_Init(1, "SE", 0, 42);
    Session_EnterLobby();
    gC->bots = 3;
    gC->botLevel = 2;
    gC->autopilot = gC->ready = 1;
    for (t = 1000; t < 40000 && gC->matchRound < 2; t += 4) {
        took = (unsigned)Ask(3, 0);
        Session_Tick(t, 4);
        took = (unsigned)Ask(3, 0) - took;
        gC->events = 0;
        gC->nBurnt = 0;
        if (gC->phase != PHASE_PLAY) continue;
        all += took;
        if (took > most) most = took;
        n++;
    }
    Say("cycles: rules, a frame on average: ");
    Number(n ? all / (unsigned)n : 0);
    Say("\ncycles: rules, the dearest frame: ");
    Number(most);
    Say("\nframes in the round played: ");
    Number(n);
    Say("\n");
}

void Sim_Main(int a, int b)
{
    (void)a;
    (void)b;
    Cells();
    Tiles();
    Plan();
    Rest();
    Match();
    Ask(0, 0);
}
