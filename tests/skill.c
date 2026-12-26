/*
 * skill.c -- Rounds between robots of different skill or habit, which
 * balance.c cannot do: there all are alike.  Not part of `check`:
 * `make -C tests skill` prints the figures the gameplay council asks for, and
 *
 *   skill ROUNDS MAP WHO WHO [WHO [WHO]]
 *
 * any others.  MAP: a number, or 3 for all of them in turn.  WHO: easy, normal
 * or hard; hides, a normal one that never drops a bomb; greedy, a normal one
 * that drops one whenever it stands still; rush, a hard one that goes for
 * its rivals from the start; farm, a hard one that bombs only crates until the
 * robots turn hunters; idle, a person who does nothing.  The company moves on
 * by one seat each round.
 *
 *   SKILL_PEOPLE=1    every robot counts as a person, so the clock runs as it
 *                     does among people
 *   SKILL_TEAMS=1     two against two (needs four)
 *   SKILL_SPARKS=1    people who are out push crates wherever they can; 2: all
 *                     of them against seat 1, always at the best place
 *
 * The robots are bot.c, included here so that each can be given its own level.
 */
#define Bot_Think Real_Think
#define Bot_Plan Real_Plan
#define Bot_Replan Real_Replan
#define Bot_Steer Real_Steer
#include "../src/bot.c"
#undef Bot_Think
#undef Bot_Plan
#undef Bot_Replan
#undef Bot_Steer
#include "spark.h"
#include "tilemap.h"
#include <stdio.h>
#include <stdlib.h>

enum { EASY, NORMAL, HARD, HIDES, GREEDY, RUSH, FARM, IDLE, KINDS };
static const char *const kWho[KINDS] = { "easy", "normal", "hard", "hides",
                                         "greedy", "rush", "farm", "idle" };

/* What became of one kind. */
typedef struct {
    long seats, won, first;             /* rounds, wins, out before all others */
    long own, rival, wall, helped;      /* deaths: helped, own bomb set off */
} Fate;

static Fate fate[KINDS];
static int who[MAX_PLAYERS], players, shift;
static long secs[100000], waits[400000], nWaits, rounds, draws, walls, closed;
static long seat[MAX_PLAYERS], began, outAt[MAX_PLAYERS], landed;

static int Of(int slot)
{
    return who[(slot + shift) % players];
}

static void As(int slot)
{
    static const unsigned char kLevel[KINDS] = { 0, 1, 2, 1, 1, 2, 2, 1 };
    unsigned char l = slot < 0 || slot >= players ? 1 : kLevel[Of(slot)];

    if (gC->mBotLevel == l) return;
    gC->mBotLevel = l;
    gC->dangerOk = 0;
}

/* A habit: what it does with the bomb key. */
static void Habit(int slot, signed char *dx, signed char *dy, unsigned char *bomb)
{
    int blocks = 0, enemy = 0, col = Cell(&gC->a[slot]) % MAP_COLS,
        row = Cell(&gC->a[slot]) / MAP_COLS;

    if (*bomb && Of(slot) == FARM && !gC->pressing) {
        Aim(slot, col, row, &blocks, &enemy);
        if (!blocks) *bomb = 0;
    }
    if (Of(slot) == HIDES) *bomb = 0;
    if (Of(slot) == GREEDY && !*dx && !*dy && gC->now - gC->playStart > 120)
        *bomb = 1;
    if (Of(slot) == IDLE) *dx = *dy = *bomb = 0;
}

void Bot_Plan(void)
{
    As(gC->plan.slot);
    Real_Plan();
}

void Bot_Replan(int slot, short dt)
{
    unsigned char was = gC->pressing;

    As(slot);
    if (Of(slot) == RUSH) gC->pressing = 1;
    Real_Replan(slot, dt);
    if (Of(slot) == RUSH) gC->pressing = was;
}

void Bot_Think(int slot, short dt, signed char *dx, signed char *dy,
               unsigned char *bomb)
{
    unsigned char was = gC->pressing;

    As(slot);
    if (Of(slot) == RUSH) gC->pressing = 1;
    Real_Think(slot, dt, dx, dy, bomb);
    if (Of(slot) == RUSH) gC->pressing = was;
    Habit(slot, dx, dy, bomb);
}

void Bot_Steer(int slot, short dt, signed char *dx, signed char *dy,
               unsigned char *bomb)
{
    As(slot);
    Real_Steer(slot, dt, dx, dy, bomb);
    Habit(slot, dx, dy, bomb);
}

void Net_Out(unsigned long ip, unsigned char type, const void *d, int n)
{
    (void)ip;
    (void)type;
    (void)d;
    (void)n;
}

static int ByValue(const void *a, const void *b)
{
    long x = *(const long *)a, y = *(const long *)b;

    return (x > y) - (x < y);
}

/* Who has gone out since the last look? */
static void NoteDeaths(void)
{
    int i, k, before = 0;

    for (i = 0; i < players; i++) before += outAt[i] != 0;
    for (i = 0; i < players; i++) {
        Fate *f = &fate[Of(i)];

        if (gC->a[i].alive || outAt[i]) continue;
        k = gC->by[i];
        if (!before) f->first++;
        if (k == CAUGHT_WALL) f->wall++;
        else if (k == i) f->own++;
        else f->rival++;
        f->helped += k == i && gC->chain[i] != i;
        outAt[i] = gC->now;
    }
}

static void EndOfRound(void)
{
    int i, last = 0;

    NoteDeaths();
    secs[rounds] = (gC->now - began) / 60;
    closed += gC->closed > 0;
    for (i = 0; i < players; i++) {
        fate[Of(i)].seats++;
        if (outAt[i]) waits[nWaits++] = (gC->now - outAt[i]) / 60;
        if (outAt[i] > outAt[last]) last = i;
        if (gC->winner != WINNER_DRAW &&
            Round_Team(i) == Round_Team(gC->winner)) {
            fate[Of(i)].won++;
            seat[i]++;
        }
    }
    walls += gC->by[last] == CAUGHT_WALL;
    draws += gC->winner == WINNER_DRAW;
    rounds++;
    shift = (shift + 1) % players;
}

static void NewMatch(long now, int map, unsigned long seed)
{
    Session_Init(0x0A000002UL, "b", 1, seed);
    gC->bots = (unsigned char)(players - 1);
    gC->botLevel = 1;
    gC->mapId = (unsigned char)map;
    gC->bestOf = 5;
    gC->autopilot = 1;
    gC->teams = getenv("SKILL_TEAMS") != 0;
    gC->now = now;
    Session_EnterLobby();
    gC->ready = 1;
}

static void Kinds(void)
{
    int i;

    for (i = 0; i < players; i++) {
        if (getenv("SKILL_PEOPLE") || Of(i) == IDLE) {
            gC->a[i].kind = KIND_HUMAN;
            gC->a[i].ip = gC->myIp;
        } else if (i) {
            gC->a[i].kind = KIND_BOT;
        }
    }
}

/* The sparks: they run and push of themselves, or stand where they do the
 * first seat the most harm, faster than anybody could get there. */
static void Sparks(int how)
{
    const Actor *t = &gC->a[0];
    int i;

    /* whichever of the two here is out */
    gC->inBomb[0] = gC->inBomb[1] = (unsigned char)(how != 0);
    gC->inDx[0] = (signed char)(Rand(3) - 1);
    gC->inDy[0] = (signed char)(Rand(3) - 1);
    for (i = 0; how == 2 && i < players; i++) {
        if (!t->alive || !Spark_On(i)) continue;
        gC->spark[i].at = (short)((Spark_Nearest((t->x + UNIT / 2) / UNIT,
                                                 (t->y + UNIT / 2) / UNIT) +
                                   RIM_CELLS + Rand(5) - 2) % RIM_CELLS * UNIT);
    }
}

static void Play(long most, int map)
{
    const char *e = getenv("SKILL_SPARKS");
    long now = 1000, seed = 1;
    int phase = PHASE_LOBBY, how = e ? atoi(e) : 0;

    gC->phase = PHASE_OFF;
    while (rounds < most) {
        if (gC->phase <= PHASE_LOBBY)
            NewMatch(now, map, (unsigned long)(seed++ * 7919 + 31));
        now += 2;
        if (how && gC->phase == PHASE_PLAY) Sparks(how);
        Session_Tick(now, 2);
        if (gC->phase == PHASE_WAIT) Kinds();
        if (gC->phase == PHASE_PLAY && phase != PHASE_PLAY) {
            began = gC->now;
            memset(outAt, 0, sizeof(outAt));
        }
        if (gC->phase == PHASE_PLAY) NoteDeaths();
        landed += gC->events >> EV_LAND & 1;
        if (gC->phase == PHASE_SCORE && phase == PHASE_PLAY) EndOfRound();
        if (gC->phase >= PHASE_SCORE) Session_Continue();
        phase = gC->phase;
        gC->events = 0;
    }
}

static double Share(long n, long of)
{
    return of ? 100.0 * (double)n / (double)of : 0;
}

static void Print(void)
{
    long over = 0, k;
    int i;

    qsort(secs, (size_t)rounds, sizeof(secs[0]), ByValue);
    qsort(waits, (size_t)nWaits, sizeof(waits[0]), ByValue);
    printf("%ld rounds of %d: half under %ld s, nine tenths under %ld s, longest "
           "%ld s; draws %.0f%%, walls came in %.0f%%, ended %.1f%%\n",
           rounds, players, secs[rounds / 2], secs[rounds * 9 / 10],
           secs[rounds - 1], Share(draws, rounds), Share(closed, rounds),
           Share(walls, rounds));
    for (i = 0; i < KINDS; i++) {
        const Fate *f = &fate[i];
        long deaths = f->own + f->rival + f->wall;

        if (!f->seats) continue;
        printf("%-7s wins %5.1f%% of its rounds, out first in %4.1f%%; out by its "
               "own bomb %.0f%% (%.0f%% of those set off by another), a rival's "
               "%.0f%%, a wall %.0f%%\n", kWho[i], Share(f->won, f->seats),
               Share(f->first, f->seats), Share(f->own, deaths),
               Share(f->helped, f->own), Share(f->rival, deaths),
               Share(f->wall, deaths));
    }
    printf("wins by seat:");
    for (i = 0; i < players; i++) printf(" %.1f%%", Share(seat[i], rounds));
    printf("; who is out waits: half under %ld s, nine tenths under %ld s\n",
           nWaits ? waits[nWaits / 2] : 0, nWaits ? waits[nWaits * 9 / 10] : 0);
    for (k = 0; k < nWaits; k++) over += waits[k] >= 45;
    printf("%.1f%% of them wait 45 s and more; %.1f crates land in a round\n",
           Share(over, nWaits), rounds ? (double)landed / (double)rounds : 0);
}

/* A run of its own: figures and the company are counted from nothing. */
static void Run(long most, int map, int n, const int *company)
{
    memset(fate, 0, sizeof(fate));
    memset(seat, 0, sizeof(seat));
    landed = 0;
    rounds = nWaits = draws = walls = closed = 0;
    shift = 0;
    players = n;
    memcpy(who, company, (size_t)n * sizeof(who[0]));
    Play(most, map);
    Print();
}

int main(int argc, char **argv)
{
    static const int kDuel[4][2] = { { NORMAL, EASY }, { HARD, NORMAL },
                                     { NORMAL, NORMAL }, { HARD, HARD } };
    static const int kFour[3][4] = { { NORMAL, NORMAL, NORMAL, NORMAL },
                                     { HARD, HARD, HARD, HARD },
                                     { IDLE, NORMAL, NORMAL, NORMAL } };
    static const int kPlan[2] = { RUSH, FARM };
    int company[MAX_PLAYERS], i, k, n = 0;
    long most = argc > 1 ? atol(argv[1]) : 1000;

    if (most < 1 || most > 100000) most = 1000;
    for (i = 3; i < argc && n < MAX_PLAYERS; i++) {
        for (k = 0; k < KINDS && strcmp(argv[i], kWho[k]); k++) { }
        if (k < KINDS) company[n++] = k;
    }
    if (n >= 2) {
        Run(most, atoi(argv[2]), n, company);
        return 0;
    }
    for (i = 0; i < 4; i++) Run(most, MAP_ALL, 2, kDuel[i]);
    for (i = 0; i < 3; i++) Run(most, MAP_ALL, 4, kFour[i]);
    for (i = 0; i < MAP_COUNT; i++) {
        printf("%s:\n", Map_Name(i));
        Run(most, i, 2, kPlan);
    }
    return 0;
}
