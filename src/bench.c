/*
 * bench.c -- The classic timing build (bt_profile.h): profile.c's place on
 * these machines, with its report on screen and in a file beside the program
 * for a Mac that is read by eye. No network and no keyboard: a match against
 * three robots from a fixed seed, every frame four ticks long by the game's
 * clock however long it really takes, so every machine draws the same
 * scenes. "normal" is the start of a round; "busy" is four shielded robots,
 * long piercing blasts and crumbling crates. Then the cards after a round and
 * after a match.
 */
#include "bt_profile.h"
#include "game.h"
#include "screens.h"
#include "renderer.h"
#include "input.h"
#include "anim.h"
#include "core.h"
#include <clog.h>
#include <stdio.h>
#include <string.h>
#include <Gestalt.h>
#include <LowMem.h>
#include "gk_report.h"
#include <gk_text.h>

#define BENCH_DT        4       /* ticks a frame stands for */
#define BENCH_START     100000L /* the scene's clock when the match is set up */
#define BENCH_FRAMES    200     /* measured, per scene */
#define BENCH_WINDOW    16      /* frames in "the worst stretch" */
#define SCENES          2
#define BOMB_EVERY      6       /* busy: frames between bombs */
#define CARD_DT         10      /* ticks a picture of a card stands for */
#define CARD_BUILDS     4
#define CARD_PICTURES   16      /* measured, per card: then a new round comes */
#define SETTLE          45      /* busy: unmeasured frames to get going */
#define REPORT_LINES    22
#define LINE_STEP       14      /* 22 lines fit the SE's 342 */
#define LINE_LEN        120
#define STACK_FILL      0xA5A5A5A5UL
#define QUIT_AFTER      36000L  /* the report closes itself after 10 min */
#define QUIT_AFTER_SENT 300L    /* or 5 s, when it goes back to who sent it */

enum { ST_MENU, ST_COUNT, ST_NORMAL, ST_SETTLE, ST_BUSY, ST_CARD, ST_DONE };

typedef struct {
    unsigned long us[PROF_PHASES];  /* per frame */
    long          ticks;            /* the whole scene */
    long          worstFrame;       /* ticks */
    long          worstAt;          /* which frame that was */
    unsigned long worstUs[PROF_PHASES];     /* and where its time went */
    long          worstWindow;      /* ticks, BENCH_WINDOW frames */
    unsigned long check;            /* two runs that differ in it did not
                                     * play the same match */
} Scene;

static unsigned long gStart[PROF_PHASES];
static unsigned long gTotal[PROF_PHASES];
static unsigned long gBefore[PROF_PHASES];  /* gTotal, a frame ago */
static short gState = ST_MENU;
static long gClock = 1000;
static long gFrame = 0;             /* in the current state */
static unsigned long gPick = BENCH_SEED;
static Scene gScene[SCENES];
static long gWindow[BENCH_WINDOW];
static long gBegan, gLast, gSum;
static long gCardWorst, gCardTicks;     /* of both cards */
static char gLine[REPORT_LINES][LINE_LEN];
static short gLines = 0;

/* ---- Timing ---- */

void Prof_Begin(short phase)
{
    gStart[phase] = Prof_Clock();
}

void Prof_End(short phase)
{
    gTotal[phase] += Prof_Clock() - gStart[phase];
}

static void ResetTotals(void)
{
    short i;

    for (i = 0; i < PROF_PHASES; i++) gTotal[i] = gBefore[i] = 0;
}

long Prof_Ticks(long ticks)
{
    if (gState == ST_MENU || gState == ST_DONE) return ticks;
    gClock += gGame.deltaTicks;
    return gClock;
}

/* ---- Stack depth: fill what is free, see afterwards how far it got ---- */

static unsigned long *StackFloor(void)
{
    return (unsigned long *)(((unsigned long)GetApplLimit() + 19UL) & ~3UL);
}

static void StackFill(void)
{
    unsigned long *p = StackFloor();
    volatile char here = 0;
    const unsigned long *end = (const unsigned long *)(((unsigned long)&here - 512UL) & ~3UL);

    if (!p) return;
    while (p < end) *p++ = STACK_FILL;
}

/* Bytes of stack ever used since StackFill, and how many there are. */
static void StackUsed(long *used, long *size)
{
    unsigned long *p = StackFloor();
    unsigned long base = (unsigned long)LMGetCurStackBase();

    *size = (long)(base - (unsigned long)p);
    while ((unsigned long)p < base && *p == STACK_FILL) p++;
    *used = (long)(base - (unsigned long)p);
}

/* The deepest the game itself went, around the system's update drawing. */
static long gPlayUsed = 0;

/* cppcheck-suppress unusedFunction ; a build that counts a match has none */
void Prof_SystemDraw(short begin)
{
    long used, size;

    if (gState == ST_MENU) return;      /* nothing filled yet */
    if (begin) {
        StackUsed(&used, &size);
        if (used > gPlayUsed) gPlayUsed = used;
    } else {
        StackFill();
    }
}

/* ---- The scenes ---- */

static unsigned short Pick(unsigned short n)
{
    gPick = RANDOM_STEP(gPick);
    return (unsigned short)((gPick >> 16) % n);
}

static void DropBomb(void)
{
    int id, tries, col, row;

    for (id = 0; id < MAX_BOMBS && gC->bombs[id].on; id++) {}
    if (id == MAX_BOMBS) return;
    for (tries = 0; tries < 60; tries++) {
        col = 1 + Pick((unsigned short)(MAP_COLS - 2));
        row = 1 + Pick((unsigned short)(MAP_ROWS - 2));
        if (gC->map.tiles[row][col] == TILE_FLOOR && !gC->bombGrid[row][col]) {
            Round_AddBomb(id, col, row, 6, 1);
            return;
        }
    }
}

/* Before each frame of the busy scene. */
static void KeepBusy(long frame)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        Actor *a = &gC->a[i];
        if (a->alive) a->shields = (unsigned char)(a->broken + 1);
    }
    if (frame % BOMB_EVERY == 0) DropBomb();
}

/* The same match, and the same moment of every animation, however long the
 * program took to get here: a few ticks more or less at launch used to change
 * the map's items and the robots' choices, by 4% of the busy scene. */
static void Pin(void)
{
    qd.randSeed = BENCH_SEED;
    gClock = gC->now = BENCH_START;
    gC->rng = BENCH_SEED;
    gGame.deltaTicks = BENCH_DT;
    Anim_Init(gGame.isMacSE ? ANIM_TIER_SE : ANIM_TIER_COLOUR);
}

/* Into the lobby with three robots, and ready. */
static void Enter(void)
{
    StackFill();
    Pin();
    gC->bots = MAX_PLAYERS - 1;
    gC->nlocal = 1;
    gC->bestOf = 5;
    gC->botLevel = 1;
    gC->mapId = 0;
    gC->autopilot = 1;
    Session_EnterLobby();
    Screens_TransitionTo(SCREEN_LOBBY);
    gC->ready = 1;
    Session_Changed();
    gState = ST_COUNT;
}

void Prof_Scene(void)
{
    if (gState == ST_MENU) {
        if (gGame.currentScreen == SCREEN_MENU) Enter();
        return;
    }
    if (gState == ST_DONE) return;
    gGame.deltaTicks = gState == ST_CARD ? CARD_DT : BENCH_DT;
    if (gState == ST_SETTLE || gState == ST_BUSY) KeepBusy(gFrame);
}

static void StartScene(void)
{
    memset(gWindow, 0, sizeof(gWindow));
    ResetTotals();
    gFrame = 0;
    gSum = 0;
    gBegan = gLast = (long)TickCount();
}

/* What the scene came to: everyone's place and the map. */
static unsigned long Check(void)
{
    const unsigned char *t = &gC->map.tiles[0][0];
    unsigned long sum = gC->seed;
    unsigned short i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        sum = sum * 31UL + (unsigned long)gC->a[i].x;
        sum = sum * 31UL + (unsigned long)gC->a[i].y;
    }
    for (i = 0; i < sizeof(gC->map.tiles); i++) sum = sum * 31UL + t[i];
    return sum & 0xFFFFFFFFUL;
}

/* One frame of a measured scene. True when the scene has them all. */
static int Keep(Scene *s)
{
    long now = (long)TickCount();
    long took = now - gLast;
    short i;

    gLast = now;
    if (took > s->worstFrame) {
        s->worstFrame = took;
        s->worstAt = gFrame;
        for (i = 0; i < PROF_PHASES; i++) s->worstUs[i] = gTotal[i] - gBefore[i];
    }
    memcpy(gBefore, gTotal, sizeof(gBefore));
    gSum += took - gWindow[gFrame % BENCH_WINDOW];
    gWindow[gFrame % BENCH_WINDOW] = took;
    if (gFrame >= BENCH_WINDOW - 1 && gSum > s->worstWindow)
        s->worstWindow = gSum;
    if (++gFrame < BENCH_FRAMES) return 0;
    s->ticks = now - gBegan;
    s->check = Check();
    for (i = 0; i < PROF_PHASES; i++) s->us[i] = gTotal[i] / BENCH_FRAMES;
    return 1;
}

static void Finish(void);

/* Robot 1 has won the round, or with it the match: on to the card. */
static void ShowCard(int match)
{
    gC->phase = PHASE_PLAY;
    gC->mBestOf = (unsigned char)(match ? 1 : 5);
    Session_EndRound(0);
    gC->phaseStart = gC->now - (match ? SCORE_TICKS : ROUND_SETTLE_TICKS);
    gFrame = 0;
}

/* A picture of a card. The first ones build it, whole. True after the last. */
static int KeepCard(void)
{
    long now = (long)TickCount();
    long took = now - gLast;

    gLast = now;
    if (++gFrame <= CARD_BUILDS) return 0;
    if (took > gCardWorst) gCardWorst = took;
    gCardTicks += took;
    CLOG_DEBUG("card %ld: %ld ticks, phase %d", gFrame, took, (int)gC->phase);
    return gFrame == CARD_BUILDS + CARD_PICTURES;
}

void Prof_Frame(void)
{
    switch (gState) {
    case ST_COUNT:
        if (gC->phase == PHASE_PLAY) {
            gState = ST_NORMAL;
            StartScene();
        }
        break;
    case ST_NORMAL:
        if (!Keep(&gScene[0])) break;
        /* a fresh map full of crates, whatever became of the round */
        gC->phase = PHASE_PLAY;
        Round_Setup();
        Screens_Redraw();
        gState = ST_SETTLE;
        gFrame = 0;
        break;
    case ST_SETTLE:
        if (++gFrame < SETTLE) break;
        gState = ST_BUSY;
        StartScene();
        break;
    case ST_BUSY:
        if (!Keep(&gScene[1])) break;
        gState = ST_CARD;
        Prof_SystemDraw(1);     /* patching a screen is region work too */
        ShowCard(0);
        break;
    case ST_CARD:
        if (!KeepCard()) break;
        if (gC->phase != PHASE_MATCH) {
            ShowCard(1);
            break;
        }
        Prof_SystemDraw(0);
        Finish();
        break;
    default:
        break;
    }
}

/* ---- Report ---- */

/* A screen that isn't 8-bit has every pixel converted on its way there. */
static short ScreenBits(void)
{
    if (gGame.isMacSE) return 1;
    return (**(**GetMainDevice()).gdPMap).pixelSize;
}

static void AddLine(const char *text)
{
    if (gLines < REPORT_LINES) {
        GkText_Copy(GK_FIELD(gLine[gLines]), text);
        gLines++;
    }
    GkReport_Line(text);
    CLOG_WARN("bench: %s", text);
}

/* Frames a second, in tenths, for `frames` frames taking `ticks`. */
static long Fps10(long frames, long ticks)
{
    return ticks > 0 ? frames * 600L / ticks : 0;
}

static void SceneLine(const char *name, const Scene *s)
{
    char text[LINE_LEN];
    long avg = Fps10(BENCH_FRAMES, s->ticks);
    long worst = Fps10(BENCH_WINDOW, s->worstWindow);

    GkText_Form(GK_FIELD(text),
              "%s: %ld.%ld fps, worst %ld.%ld, slowest frame %ld ms", name,
              avg / 10, avg % 10, worst / 10, worst % 10,
              s->worstFrame * 50 / 3);
    AddLine(text);
}

static void PhaseLine(const char *name, short phase, const Scene *s)
{
    char text[LINE_LEN];

    GkText_Form(GK_FIELD(text), "  %s: %ld.%ld / %ld.%ld", name,
              (long)(s[0].us[phase] / 1000),
              (long)(s[0].us[phase] / 100 % 10),
              (long)(s[1].us[phase] / 1000), (long)(s[1].us[phase] / 100 % 10));
    AddLine(text);
}

/* A digest, eight digits */
static void Hex(char *to, unsigned long n)
{
    short i;

    for (i = 7; i >= 0; i--, n >>= 4) to[i] = "0123456789abcdef"[n & 15];
    to[8] = 0;
}

/* The slowest busy frame's phases, whole ms. */
static void WorstLine(const Scene *s)
{
    static const struct { const char *name; short phase; } kPart[] = {
        { "update", PROF_UPDATE }, { "(robots", PROF_BOTS },
        { ") draw", PROF_DRAW }, { "(restore", PROF_RESTORE },
        { ", sprites", PROF_SPRITES }, { ", panel", PROF_HUD },
        { ", show", PROF_PRESENT }
    };
    char text[LINE_LEN], one[24];
    short i;

    GkText_Form(GK_FIELD(text), "busy frame %ld:", s->worstAt);
    for (i = 0; i < (short)(sizeof(kPart) / sizeof(kPart[0])); i++) {
        GkText_Form(GK_FIELD(one), " %s %ld", kPart[i].name,
                  (long)(s->worstUs[kPart[i].phase] / 1000));
        GkText_Add(GK_FIELD(text), one);
    }
    GkText_Add(GK_FIELD(text), ")");
    AddLine(text);
}

/* Returns whether it goes back to a program that sent this one here. */
static int BuildReport(const Scene *s)
{
    int saved;
    char text[LINE_LEN], hex[2][9];
    long total, contig, used, size, version = 0;

    gLines = 0;
#if defined(__powerpc__) || defined(__ppc__)
    GkText_Form(GK_FIELD(text), "FuseBots benchmark, PowerPC, %d-bit, %d x %d",
#else
    GkText_Form(GK_FIELD(text), "FuseBots benchmark, 68K, %d-bit, %d x %d",
#endif
            (int)ScreenBits(),
            (int)gGame.winWidth, (int)gGame.winHeight);
    AddLine(text);
    version = Mac_Version(gestaltSystemVersion);
    GkText_Form(GK_FIELD(text), "System %ld.%ld.%ld, %d frames a scene",
              ((version >> 12) & 15) * 10 + ((version >> 8) & 15), (version >> 4) & 0xF, version & 0xF,
              BENCH_FRAMES);
    AddLine(text);
    SceneLine("normal", &s[0]);
    SceneLine("busy", &s[1]);
    GkText_Form(GK_FIELD(text), "ticks for the %d frames: %ld / %ld", BENCH_FRAMES,
              gScene[0].ticks, gScene[1].ticks);
    AddLine(text);
    Hex(hex[0], s[0].check);
    Hex(hex[1], s[1].check);
    GkText_Form(GK_FIELD(text), "the matches played: %s / %s", hex[0], hex[1]);
    AddLine(text);
    GkText_Form(GK_FIELD(text), "cards: %d pictures in %ld ticks, slowest %ld ticks",
              2 * CARD_PICTURES, gCardTicks, gCardWorst);
    AddLine(text);
    AddLine("ms a frame, normal / busy");
    PhaseLine("events", PROF_EVENTS, s);
    PhaseLine("net", PROF_NET, s);
    PhaseLine("keys, sound", PROF_INPUT, s);
    PhaseLine("update", PROF_UPDATE, s);
    PhaseLine("  robots", PROF_BOTS, s);
    PhaseLine("draw, all", PROF_DRAW, s);
    PhaseLine("  restore", PROF_RESTORE, s);
    PhaseLine("  sprites", PROF_SPRITES, s);
    PhaseLine("  side panel", PROF_HUD, s);
    PhaseLine("  to screen", PROF_PRESENT, s);
    WorstLine(&s[1]);
    PurgeSpace(&total, &contig);
    GkText_Form(GK_FIELD(text), "free memory %ld K, largest block %ld K",
              total / 1024, contig / 1024);
    AddLine(text);
    StackUsed(&used, &size);
    if (gPlayUsed > used) used = gPlayUsed;
    GkText_Form(GK_FIELD(text), "stack used %ld bytes of %ld%s", used, size,
              used > size - size / 4 ? ": FAILED, over 3/4" : "");
    AddLine(text);
    saved = GkReport_Save("FuseBots Bench");
    AddLine(saved & GK_REPORT_SAVED
                ? "Saved as FuseBots Bench. Key or click quits."
                : "Could not save the file. Key or click quits.");
    return saved & GK_REPORT_SENT;
}

/* The report is taller than the SE's game window. */
static void ReportWindow(void)
{
    Rect screen = qd.screenBits.bounds;
    short w = 400, h = (short)(REPORT_LINES * LINE_STEP + 8);

    if (w > screen.right - 8) w = (short)(screen.right - 8);
    if (h > screen.bottom - 30) h = (short)(screen.bottom - 30);
    MoveWindow(gGame.window, (short)((screen.right - w) / 2), 24, false);
    SizeWindow(gGame.window, w, h, false);
}

static void ShowReport(void)
{
    Rect all;
    short i;

    SetPort(gGame.window);
    ForeColor(blackColor);
    BackColor(whiteColor);
    SetRect(&all, 0, 0, 1024, 1024);
    EraseRect(&all);
    TextFont(0);
    TextSize(12);
    TextFace(0);
    for (i = 0; i < gLines; i++) {
        MoveTo(8, (short)(14 + i * LINE_STEP));
        DrawText(gLine[i], 0, (short)strlen(gLine[i]));
    }
}

static void WaitForKey(long wait)
{
    EventRecord event;
    long until = (long)TickCount() + wait;

    FlushEvents(everyEvent, 0);
    ShowReport();
    while ((long)TickCount() < until) {
        if (!WaitNextEvent(everyEvent, &event, 10, NULL)) continue;
        if (event.what == keyDown || event.what == mouseDown) return;
        if (event.what == updateEvt) {
            BeginUpdate((WindowPtr)event.message);
            ShowReport();
            EndUpdate((WindowPtr)event.message);
        }
    }
}

/* Report, save, wait, and leave the usual way. */
static void Finish(void)
{
    int sent;

    gState = ST_DONE;
    sent = BuildReport(gScene);
    ShowCursor();
    ReportWindow();
    WaitForKey(sent ? QUIT_AFTER_SENT : QUIT_AFTER);
    Game_RequestQuit();
}
