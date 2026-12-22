/*
 * profile.c -- The timing build (bt_profile.h): one fixed, seeded four-player
 * round with a fixed step, so every machine does the same work, and the
 * median, 95th percentile and worst time of each phase over it. Run it with
 * no other FuseBots on the network.
 */
#include "bt_profile.h"

#ifdef BT_PROFILE
#include "app.h"
#include "core.h"
#include "screens.h"
#include <clog.h>

#define FRAMES      600          /* 20 seconds of play */
#define SCENE_SEED  12345UL
#define BLAST_RANGE 6

enum { ROW_WORK, ROW_NET, ROW_INPUT, ROW_RULES, ROW_BOTS, ROW_DRAWING,
       ROW_PRESENT, ROW_RESTORE, ROW_SPRITES, ROW_HUD, ROWS };

static const char *const kName[ROWS] = {
    "work", "net", "input", "update", "bots", "drawing",
    "present", "restore", "sprites", "hud"
};

/* Every timed frame plays the same length of game, whatever the machine. */
#define STEP_TICKS 2

static unsigned long sStart[PROF_PHASES], sNow[PROF_PHASES];
static unsigned long sSample[ROWS][FRAMES];
static unsigned long sCheck = 0;
static long sTicks = 1000;
static int sCount = 0, sRunning = 0, sDone = 0;
static unsigned short sArmed = 0;

void Prof_Begin(short phase)
{
    sStart[phase] = Prof_Clock();
}

void Prof_End(short phase)
{
    sNow[phase] += Prof_Clock() - sStart[phase];
}

long Prof_Ticks(long ticks)
{
    if (!sRunning) return ticks;
    sTicks += STEP_TICKS;
    return sTicks;
}

/* Everyone starts each round with long blasts, four bombs and a shield. */
static void Arm(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        Actor *a = &gC->a[i];

        a->range = BLAST_RANGE;
        a->bombsMax = 4;
        a->shields = (unsigned char)(a->broken + 1);
    }
    sArmed = gC->round;
}

void Prof_Scene(void)
{
    if (!sRunning) {
        if (sDone || gGame.currentScreen != SCREEN_MENU) return;
        sRunning = 1;
        Session_EnterLobby();
        Screens_TransitionTo(SCREEN_LOBBY);
        gC->autopilot = 1;
        gC->nlocal = 1;
        gC->bots = MAX_PLAYERS - 1;
        gC->bestOf = 9;
        gC->botLevel = 2;
        gC->colour = 0;
        gC->rng = SCENE_SEED;
        gC->ready = 1;
        Session_Changed();
    }
    gGame.deltaTicks = STEP_TICKS;
    if (gC->phase == PHASE_PLAY && gC->round != sArmed) Arm();
}

/* A figure that differs if two runs did not play the same round. */
static void Check(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];

        sCheck = (sCheck * 31UL + (unsigned long)a->x * 7UL +
                  (unsigned long)a->y * 3UL + a->alive) & 0xFFFFFFFFUL;
    }
}

static void Sort(unsigned long *v, int n)
{
    int gap, i, j;

    for (gap = n / 2; gap > 0; gap /= 2) {
        for (i = gap; i < n; i++) {
            unsigned long x = v[i];

            for (j = i; j >= gap && v[j - gap] > x; j -= gap) v[j] = v[j - gap];
            v[j] = x;
        }
    }
}

static void Report(void)
{
    int row;

    CLOG_WARN("prof: %d frames of play, check %lu; microseconds", sCount,
              sCheck);
    for (row = 0; row < ROWS && sCount > 0; row++) {
        unsigned long *v = sSample[row];

        Sort(v, sCount);
        if (v[sCount - 1] == 0) continue;
        CLOG_WARN("prof %s: median %lu p95 %lu worst %lu", kName[row],
                  v[sCount / 2], v[(long)sCount * 95 / 100], v[sCount - 1]);
    }
}

static void Keep(void)
{
    int i = sCount++;

    sSample[ROW_WORK][i] = sNow[PROF_NET] + sNow[PROF_INPUT] +
                           sNow[PROF_UPDATE] + sNow[PROF_DRAW];
    sSample[ROW_NET][i] = sNow[PROF_NET];
    sSample[ROW_INPUT][i] = sNow[PROF_INPUT];
    sSample[ROW_RULES][i] = sNow[PROF_UPDATE] - sNow[PROF_BOTS];
    sSample[ROW_BOTS][i] = sNow[PROF_BOTS];
    sSample[ROW_DRAWING][i] = sNow[PROF_DRAW] - sNow[PROF_PRESENT];
    sSample[ROW_PRESENT][i] = sNow[PROF_PRESENT];
    sSample[ROW_RESTORE][i] = sNow[PROF_RESTORE];
    sSample[ROW_SPRITES][i] = sNow[PROF_SPRITES];
    sSample[ROW_HUD][i] = sNow[PROF_HUD];
    Check();
}

void Prof_Frame(void)
{
    int i, over;

    if (sRunning) {
        if (gC->phase == PHASE_PLAY) Keep();
        over = sCount > 0 && gC->phase == PHASE_LOBBY;
        if (sCount >= FRAMES || over) {
            Report();
            sRunning = 0;
            sDone = 1;
            Game_RequestQuit();
        }
    }
    for (i = 0; i < PROF_PHASES; i++) sNow[i] = 0;
}
#else
typedef int ProfileNotBuilt;    /* ISO C wants something in the file */
#endif /* BT_PROFILE */
