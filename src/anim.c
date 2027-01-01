/*
 * anim.c -- See anim.h. Everything here is for show: it reads the game state
 * and keeps its own clocks, and nothing flows back.
 *
 * Effects and bounces come from comparing the state with last frame's, not
 * from the event bits (which say what happened, not where).
 */
#include "anim.h"
#include "artdefs.h"
#include "nearmiss.h"
#include <string.h>

#define STRIDE          320     /* units walked in one six frame cycle */
#define STOP_TICKS      5       /* this long without moving is standing */
#define IDLE_AFTER      180     /* three seconds */
#define IDLE_STEP       12
#define IDLE_LOOP       (8 * IDLE_STEP)
#define MOOD_LOOP       (3 * IDLE_LOOP)     /* one fidget in each */
#define FIDGET_STEP     8
#define WORRY_STEP      10
#define WORRY_TILES     2       /* a lit bomb so near, in his row or column */
#define LOOP            3072    /* every shared loop's period divides this */
#define SPAWN_STEP      6
#define SPAWN_STAGGER   6
#define SPAWN_END       (ART_SPAWN_FRAMES * SPAWN_STEP + \
                         (MAX_PLAYERS - 1) * SPAWN_STAGGER)
#define BOMB_HOT_TICKS  40
#define BOMB_FLASH      10      /* three flashes a second at most */
#define BOMB_SLOW_END   90
#define FLAME_BURST     3       /* ticks per burst frame */
#define FLAME_DIE       4       /* ticks of the dying flame */
#define FX_STEP         4
#define FX_LIFE         (ART_FX_FRAMES * FX_STEP)
#define LIFT_TICKS      24
#define SHAKE_TICKS     14
#define SHIELD_STEP     8       /* ticks per frame of the bubble */
#define BREAK_STEP      5
#define BREAK_TICKS     (ART_SHIELD_BREAK_FRAMES * BREAK_STEP)
#define BLINK_TICKS     10      /* three flashes a second at most */
#define IRIS_TICKS      32
#define CLOSE_TICKS_A   24      /* the iris closing before the card */
#define GO_TICKS        40
#define COUNT_AT        40      /* card: the score ticks up */
#define TROPHY_TICKS    48
#define HOP_TICKS       18      /* a player who only just got away */
#define PUFF_TICKS      16
#define TICKS_MAX       16000   /* every one-shot clock stops here */

typedef struct {
    short x, y, age;
    unsigned char on, kind, item;
} Fx;

typedef struct {
    short x, y;                 /* last seen */
    short still;                /* ticks since it last moved */
    short walked;               /* units into the stride */
    short sinceDust;
    short lift[3];              /* ticks left of each HUD bounce */
    short breakT;               /* ticks left of a shield shattering */
    short markT;                /* ticks left of the HUD shield mark's pop */
    unsigned char held;         /* had a shield last frame */
    unsigned char rest;         /* a long frame: do not blink it out */
    unsigned char bombs, range, speed, moved, broken;
} Track;

static struct {
    short          tier, fxMax;
    short          loop;
    unsigned short confetti;        /* ticks, for the pieces on a card */
    unsigned short round;
    unsigned char  inRound, phase, card;
    short          pace;            /* ticks a picture, on average, times 8 */
    unsigned char  slow;
    short          roundT, goT, shakeT, cardT, irisT, openT, trophyT;
    short          count, countT;       /* the start count and its age */
    short          hopT, hopSlot;       /* who only just got away, and when */
    short          puffX, puffY;        /* where, units */
    unsigned char  missed;              /* not yet asked about */
    short          ix, iy;              /* iris centre */
    short          closeLeft;           /* ticks until the card */
    Fx             fx[ANIM_FX_MAX];
    Track          p[MAX_PLAYERS];
    short          seatT[ANIM_SEATS];
    unsigned char  flame[MAP_ROWS][ROW_BYTES];      /* for ANY4: after a short */
    unsigned char  crumble[MAP_ROWS][ROW_BYTES];
    unsigned char  seatOn[ANIM_SEATS];
    unsigned char  bomb[MAX_BOMBS];
    unsigned char  taken[MASK_BYTES];
    unsigned short takenSeq;
    unsigned short lit, tileSeq;    /* as in Core */
    short          power;           /* the power-ups' frame, before the tile */
} g;

/* ---- Easing ---- */

static int Clamp(int t, int dur)
{
    return t < 0 ? 0 : t > dur ? dur : t;
}

int Anim_EaseIn(int t, int dur, int range)
{
    if (dur <= 0) return range;
    t = Clamp(t, dur);
    return (int)((long)range * t / dur * t / dur);
}

int Anim_Arc(int t, int dur, int height)
{
    /* at rest, as nearly always: a 68000 divides slowly */
    if (dur <= 0 || t <= 0 || t >= dur) return 0;
    return (int)((long)height * 4 * t / dur * (dur - t) / dur);
}

int Anim_Settle(int t, int dur, int height)
{
    int fall = dur / 2, first = dur * 3 / 10;

    if (t >= dur) return 0;
    if (t < 0) t = 0;
    if (t < fall) return height - Anim_EaseIn(t, fall, height);
    if (t < fall + first) return Anim_Arc(t - fall, first, height / 5);
    return Anim_Arc(t - fall - first, dur - fall - first, height / 16);
}

static void Advance(short *t, short dt)
{
    *t = (short)(*t > TICKS_MAX - dt ? TICKS_MAX : *t + dt);
}

/* ---- Effects ---- */

/* Which may push which out of a full pool. */
static int Weight(int kind)
{
    return kind == ART_FX_PICKUP || kind == ANIM_FX_BURN ? 3 :
           kind == ART_FX_CHIPS ? 2 : 1;
}

static void SpawnItem(int kind, int x, int y, int item)
{
    int i, pick = -1;

    /* the SE keeps only what says something happened */
    if (g.tier == ANIM_TIER_SE && Weight(kind) < 2) return;
    for (i = 0; i < g.fxMax; i++) {
        if (!g.fx[i].on) {
            pick = i;
            break;
        }
        if (Weight(g.fx[i].kind) <= Weight(kind) &&
            (pick < 0 || Weight(g.fx[i].kind) < Weight(g.fx[pick].kind) ||
             (Weight(g.fx[i].kind) == Weight(g.fx[pick].kind) &&
              g.fx[i].age > g.fx[pick].age)))
            pick = i;
    }
    if (pick < 0) return;
    g.fx[pick].on = 1;
    g.fx[pick].kind = (unsigned char)kind;
    g.fx[pick].x = (short)x;
    g.fx[pick].y = (short)y;
    g.fx[pick].age = 0;
    g.fx[pick].item = (unsigned char)item;
}

static void Spawn(int kind, int x, int y)
{
    SpawnItem(kind, x, y, 0);
}

int Anim_Effect(int i, AnimFx *out)
{
    const Fx *f;

    if (i < 0 || i >= g.fxMax) return 0;
    f = &g.fx[i];
    if (!f->on) return 0;
    out->x = f->x;
    out->y = f->y;
    out->kind = f->kind;
    out->frame = (short)(f->age / FX_STEP);
    out->item = f->item;
    return 1;
}

/* The frame of a flame with so many ticks left.  A tile kills until the last
 * of them, so it shows fire to the end; smoke is the harmless effect that
 * follows (ART_FX_SMOKE). */
static int FlameFrame(int left)
{
    int age;

    if (left <= FLAME_DIE) return ART_FLAME_DIE;
    age = Clamp(FLAME_TICKS - left, FLAME_TICKS);
    if (age < ART_FLAME_BURN * FLAME_BURST) return age / FLAME_BURST;
    return ART_FLAME_BURN +
           ((age - ART_FLAME_BURN * FLAME_BURST) / 4) %
           (ART_FLAME_DIE - ART_FLAME_BURN);
}

/* The Mac SE draws every new frame of every flame on the 68000, so there a
 * flame has two: the burst and the fire. */
static int FlameFrameSE(int left)
{
    return left > FLAME_TICKS - ART_FLAME_BURN * FLAME_BURST
               ? ART_FLAME_BURN - 1 : ART_FLAME_BURN;
}

/* The same, worked out once: a big blast asks for dozens every frame. */
static unsigned char gFlameFrame[FLAME_TICKS + 1];   /* [0] stays 0 */

int Anim_EffectSlots(void)
{
    return g.fxMax;
}

/* ---- Following the state ---- */

int Anim_Full(void)
{
    return g.tier == ANIM_TIER_FULL;
}

void Anim_Init(int tier)
{
    int left;

    for (left = 1; left <= FLAME_TICKS; left++)
        gFlameFrame[left] = (unsigned char)(tier == ANIM_TIER_SE
                                ? FlameFrameSE(left) : FlameFrame(left));
    memset(&g, 0, sizeof(g));
    g.tier = (short)tier;
    g.fxMax = (short)(tier == ANIM_TIER_SE ? 4 :
                      tier == ANIM_TIER_COLOUR ? 16 : ANIM_FX_MAX);
    g.irisT = g.openT = g.goT = g.shakeT = g.cardT = g.trophyT = TICKS_MAX;
    g.hopT = TICKS_MAX;
    Near_Reset();
}

void Anim_OpenScreen(void)
{
    g.openT = 0;
}

/* A bomb's tile + 1, or 0 for no bomb. */
static unsigned char BombCell(const CBomb *b)
{
    return (unsigned char)(b->on ? b->row * MAP_COLS + b->col + 1 : 0);
}

/* Take the state as it is, with nothing to animate from before. */
static void Snapshot(const Core *c)
{
    int i;

    memcpy(g.flame, c->flameT, sizeof(g.flame));
    memcpy(g.crumble, c->crumbleT, sizeof(g.crumble));
    memcpy(g.taken, c->taken, sizeof(g.taken));
    g.takenSeq = c->takenSeq;
    g.lit = c->lit;
    g.tileSeq = c->tileSeq;
    for (i = 0; i < MAX_BOMBS; i++) g.bomb[i] = BombCell(&c->bombs[i]);
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &c->a[i];
        Track *p = &g.p[i];
        memset(p, 0, sizeof(*p));
        p->x = a->x;
        p->y = a->y;
        p->still = STOP_TICKS;
        p->bombs = a->bombsMax;
        p->range = a->range;
        p->speed = a->speed;
        p->broken = a->broken;
        p->held = a->shields > a->broken;
    }
}

static void NewRound(const Core *c)
{
    int i;

    memset(g.fx, 0, sizeof(g.fx));
    Snapshot(c);
    g.round = c->round;
    g.roundT = 0;
    g.irisT = 0;
    g.goT = TICKS_MAX;
    g.shakeT = TICKS_MAX;
    g.cardT = g.trophyT = TICKS_MAX;
    g.hopT = TICKS_MAX;
    g.missed = 0;
    Near_Reset();
    g.card = 0;
    g.count = 0;
    g.ix = (short)(MAP_COLS * UNIT / 2);
    g.iy = (short)(MAP_ROWS * UNIT / 2);
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (c->a[i].kind != KIND_NONE && c->a[i].ip == c->myIp &&
            c->a[i].localIdx == 0) {
            g.ix = (short)(c->a[i].x + UNIT / 2);
            g.iy = (short)(c->a[i].y + UNIT / 2);
        }
    }
}

static void TrackShield(const Actor *a, Track *p, short dt)
{
    p->breakT = (short)(p->breakT > dt ? p->breakT - dt : 0);
    if (a->broken > p->broken) p->breakT = BREAK_TICKS;
    p->broken = a->broken;
    p->markT = (short)(p->markT > dt ? p->markT - dt : 0);
    if ((a->shields > a->broken) != p->held) p->markT = LIFT_TICKS;
    p->held = a->shields > a->broken;
    /* a frame as long as a blink could land on the dark beat every time */
    p->rest = dt >= BLINK_TICKS && !p->rest;
}

/* A number on the side panel: lifts for a moment when it has gone up. */
static void TrackStat(short *lift, unsigned char *seen, unsigned char now,
                      short dt)
{
    if (*lift) *lift = (short)(*lift > dt ? *lift - dt : 0);
    if (now == *seen) return;
    if (now > *seen) *lift = LIFT_TICKS;
    *seen = now;
}

static void TrackPlayer(const Core *c, int i, short dt)
{
    const Actor *a = &c->a[i];
    Track *p = &g.p[i];
    int dx = a->x - p->x, dy = a->y - p->y, d, k;

    TrackShield(a, p, dt);
    d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
    p->x = a->x;
    p->y = a->y;
    /* a jump (a remote machine catching up) is not a step */
    /* a long frame walks further at once than a short one */
    if (a->alive && d > 0 && d <= (dt > 10 ? 4 * UNIT : UNIT)) {
        p->still = 0;
        p->moved = 1;
        k = p->walked + d; /* a few strides past the end at most */
        while (k >= STRIDE) k -= STRIDE;
        p->walked = (short)k;
        p->sinceDust = (short)(p->sinceDust + d);
        if (p->sinceDust >= STRIDE * 2) {
            p->sinceDust = 0;
            Spawn(ART_FX_DUST, a->x, a->y + UNIT / 8);
        }
    } else {
        long s = (long)p->still + dt;
        while (s >= IDLE_AFTER + MOOD_LOOP) s -= MOOD_LOOP;
        p->still = (short)s;
        if (p->still >= STOP_TICKS) p->walked = 0;
    }
    TrackStat(&p->lift[0], &p->bombs, a->bombsMax, dt);
    TrackStat(&p->lift[1], &p->range, a->range, dt);
    TrackStat(&p->lift[2], &p->speed, a->speed, dt);
}

/* A pickup has gone from a tile: taken, or burnt by a blast. */
static void PickupGone(const Core *c, int cell, int x, int y)
{
    int i;

    for (i = 0; i < c->nBurnt; i++) {
        if (c->burnCell[i] == cell) {
            SpawnItem(ANIM_FX_BURN, x, y, c->burnItem[i] - 1);
            return;
        }
    }
    Spawn(ART_FX_PICKUP, x, y);
}

/* Smoke where a flame was, never over a bomb.  True when a blast is new. */
static int TrackFlames(const Core *c)
{
    unsigned short rows = (unsigned short)(c->lit | g.lit);
    int col, row, blast = 0;

    g.lit = c->lit;
    for (row = 0; row < MAP_ROWS && rows; row++, rows >>= 1) {
        const unsigned char *flame = c->flameT[row];
        unsigned char *was = g.flame[row];

        if (!(rows & 1)) continue;
        for (col = 0; col < MAP_COLS; col++, flame++, was++) {
            if (!(col & 3) && !ANY4(flame) && !ANY4(was)) {
                col += 3;
                flame += 3;
                was += 3;
                continue;
            }
            if (*flame == *was) continue;
            if (*flame > *was) blast = 1;
            if (!*flame && !c->bombGrid[row][col])
                Spawn(ART_FX_SMOKE, col * UNIT, row * UNIT);
            *was = *flame;
        }
    }
    return blast;
}

/* jscpd:ignore-start  the walk is TrackFlames', what it looks for is not */
/* Chips fly from a block as it starts to crumble, which is as its tile turns
 * to floor: nothing to look for until a tile changes. */
static void TrackBlocks(const Core *c)
{
    unsigned short rows = c->lit;
    int col, row;

    if (c->tileSeq == g.tileSeq) return;
    g.tileSeq = c->tileSeq;
    for (row = 0; row < MAP_ROWS && rows; row++, rows >>= 1) {
        const unsigned char *left = c->crumbleT[row];
        unsigned char *was = g.crumble[row];

        if (!(rows & 1)) continue;
        for (col = 0; col < MAP_COLS; col++, left++, was++) {
            if (*left > *was) Spawn(ART_FX_CHIPS, col * UNIT, row * UNIT);
            *was = *left;
        }
    }
}
/* jscpd:ignore-end */

static void TrackPickups(const Core *c)
{
    int i, bit, cell;

    if (c->takenSeq == g.takenSeq) return;
    g.takenSeq = c->takenSeq;
    for (i = 0; i < MASK_BYTES; i++) {
        unsigned char gone = (unsigned char)(c->taken[i] & ~g.taken[i]);

        g.taken[i] = c->taken[i];
        for (bit = 0; gone; bit++, gone >>= 1) {
            if (!(gone & 1)) continue;
            cell = i * 8 + bit;
            PickupGone(c, cell, cell % MAP_COLS * UNIT, cell / MAP_COLS * UNIT);
        }
    }
}

static void TrackBombs(const Core *c)
{
    int i;

    for (i = 0; i < MAX_BOMBS; i++) {
        unsigned char at = BombCell(&c->bombs[i]);

        if (at == g.bomb[i]) continue;
        if (at) {               /* put down here, or kicked away from there */
            int from = (g.bomb[i] ? g.bomb[i] : at) - 1;
            Spawn(ART_FX_DUST, from % MAP_COLS * UNIT,
                  from / MAP_COLS * UNIT + UNIT / 8);
        }
        g.bomb[i] = at;
    }
}

static void TrackField(const Core *c)
{
    TrackBlocks(c);
    TrackPickups(c);
    /* smoke, dust and shaking: the SE shows none of them */
    if (g.tier == ANIM_TIER_SE) return;
    if (TrackFlames(c)) g.shakeT = 0;
    TrackBombs(c);
}

/* The same moment screen_game.c swaps the field for the card. */
static long CardDue(const Core *c)
{
    return ROUND_SETTLE_TICKS -
           (long)((unsigned long)c->now - (unsigned long)c->phaseStart);
}

/* The timers that run whether or not a round is on. */
static void Clocks(short dt)
{
    int i;

    {   /* a 32-bit remainder only when the loop comes round */
        long loop = (long)g.loop + dt;
        g.loop = (short)(loop < LOOP ? loop : loop % LOOP);
    }
    g.power = (short)MOD16(g.loop >> (g.tier == ANIM_TIER_SE ? 4 : 3),
                           ART_POWER_FRAMES);
    g.confetti = (unsigned short)(g.confetti + dt);
    Advance(&g.openT, dt);
    for (i = 0; i < ANIM_SEATS; i++) Advance(&g.seatT[i], dt);
}

static void AgeEffects(short dt)
{
    int i;

    for (i = 0; i < g.fxMax; i++) {
        if (!g.fx[i].on) continue;
        Advance(&g.fx[i].age, dt);
        if (g.fx[i].age >= FX_LIFE) g.fx[i].on = 0;
    }
}

/* No round is shown. */
static void Rest(int phase)
{
    g.inRound = 0;
    g.card = 0;
    g.phase = (unsigned char)phase;
    g.goT = g.shakeT = g.irisT = TICKS_MAX;
    memset(g.fx, 0, sizeof(g.fx));
}

static void RoundClocks(short dt)
{
    Advance(&g.roundT, dt);
    Advance(&g.irisT, dt);
    Advance(&g.goT, dt);
    Advance(&g.shakeT, dt);
    Advance(&g.cardT, dt);
    Advance(&g.trophyT, dt);
    Advance(&g.countT, dt);
}

/* The iris closes on the winner, or the middle, and then the card opens. */
static void CloseRound(const Core *c)
{
    long due = CardDue(c);
    int card = c->phase == PHASE_MATCH || (c->phase == PHASE_SCORE && due <= 0);

    if (card && !g.card) {
        g.cardT = 0;
        g.openT = 0;
    }
    g.card = (unsigned char)card;
    g.closeLeft = TICKS_MAX;
    if (c->phase != PHASE_SCORE || due <= 0 || due > CLOSE_TICKS_A) return;
    g.closeLeft = (short)due;
    if (c->winner < MAX_PLAYERS) {
        g.ix = (short)(c->a[c->winner].x + UNIT / 2);
        g.iy = (short)(c->a[c->winner].y + UNIT / 2);
    } else {
        g.ix = (short)(MAP_COLS * UNIT / 2);
        g.iy = (short)(MAP_ROWS * UNIT / 2);
    }
}

static void TrackMiss(const Core *c, short dt)
{
    int slot = Near_Tick(c, dt);

    if (g.hopT < TICKS_MAX) Advance(&g.hopT, dt);
    if (slot < 0) return;
    g.hopSlot = (short)slot;
    g.hopT = 0;
    g.missed = 1;
    g.puffX = c->a[slot].x;
    g.puffY = c->a[slot].y;
}

/* Slow: under fifteen pictures a second, until it is over twenty.  The
 * winner's pose does not count: it is quick, and the circle after it is not. */
static void Pace(short dt)
{
    g.pace = (short)(g.pace - (g.pace >> 3) + dt);      /* dt: 30 at most */
    if (g.pace >= 4 * 8) g.slow = 1;
    else if (g.pace < 3 * 8 && g.phase != PHASE_SCORE) g.slow = 0;
}

void Anim_Tick(const Core *c, short dt)
{
    int i;

    if (dt < 0) dt = 0;
    if (dt > TICKS_MAX) dt = TICKS_MAX;
    Pace(dt);
    Clocks(dt);
    AgeEffects(dt);
    if (c == NULL || c->phase < PHASE_WAIT) {
        Rest(c != NULL ? c->phase : PHASE_OFF);
        return;
    }
    if (!g.inRound || c->round != g.round) {
        g.inRound = 1;
        g.phase = c->phase;
        NewRound(c);
    } else {
        RoundClocks(dt);
    }
    if (g.phase == PHASE_WAIT && c->phase == PHASE_PLAY) g.goT = 0;
    if (g.phase != PHASE_MATCH && c->phase == PHASE_MATCH) g.trophyT = 0;
    g.phase = c->phase;
    for (i = 0; i < MAX_PLAYERS; i++) TrackPlayer(c, i, dt);
    TrackField(c);
    if (c->phase == PHASE_PLAY) TrackMiss(c, dt);
    else g.hopT = TICKS_MAX;
    CloseRound(c);
}

/* ---- Frames ---- */

static int Idle(int slot, int still)
{
    static const unsigned char kIdle[8] = { 0, 0, 1, 1, 0, 0, 2, 3 };

    /* each player starts somewhere else in the loop */
    return ART_POSE_IDLE + kIdle[(DIV16(still, IDLE_STEP) + slot * 2 +
                                  (slot >> 1)) & 7];
}

static int Dying(int ticks)
{
    return ART_POSE_DEATH + Clamp(ticks * ART_DEATH_FRAMES / DEATH_TICKS,
                                  ART_DEATH_FRAMES - 1);
}

/* The moods are not for a Mac SE: a look round for bombs for each robot in
 * every picture, and 14 K of sheets.
 * Stands in reach of a lit bomb: walls between them do not calm him. */
static int Worried(const Core *c, const Actor *a)
{
    int i, col = (a->x + UNIT / 2) / UNIT;
    int row = (a->y + UNIT / 2) / UNIT, dc, dr;

    for (i = 0; i < MAX_BOMBS; i++) {
        if (!c->bombs[i].on) continue;
        dc = c->bombs[i].col - col;
        dr = c->bombs[i].row - row;
        if ((dc == 0 && dr <= WORRY_TILES && dr >= -WORRY_TILES) ||
            (dr == 0 && dc <= WORRY_TILES && dc >= -WORRY_TILES)) return 1;
    }
    return 0;
}

/* Standing a while: each robot's own habit once, then breathing. */
static int Standing(int slot, int still)
{
    if (still < ART_MOOD_FIDGET_FRAMES * FIDGET_STEP &&
        g.tier != ANIM_TIER_SE)
        return ART_POSE_MOOD + ART_MOOD_FIDGET + still / FIDGET_STEP;
    return Idle(slot, still);
}

/* On the spot, while he lives. */
static int Still(const Core *c, int slot)
{
    const Track *p = &g.p[slot];

    if (g.tier != ANIM_TIER_SE && c->phase == PHASE_PLAY &&
        Worried(c, &c->a[slot]))
        return ART_POSE_MOOD + ART_MOOD_WORRY +
               (DIV16(g.loop, WORRY_STEP) & 1);
    if (p->still >= IDLE_AFTER) return Standing(slot, p->still - IDLE_AFTER);
    return ART_POSE_STAND(c->a[slot].facing);
}

/* The first that fits, in this order */
int Anim_PlayerPose(const Core *c, int slot)
{
    const Actor *a;
    const Track *p;
    int t;

    if (slot < 0 || slot >= MAX_PLAYERS) return -1;
    a = &c->a[slot];
    p = &g.p[slot];
    if (a->kind == KIND_NONE || a->left) return -1;
    if (!a->alive) return a->deathT > 0 ? Dying(DEATH_TICKS - a->deathT) : -1;
    if (c->phase >= PHASE_SCORE && c->winner == slot)
        return ART_POSE_WIN + MOD16(DIV16(g.loop, 8), ART_WIN_FRAMES);
    if (p->still < STOP_TICKS)
        return ART_POSE_WALK(a->facing,
                             DIV16(p->walked * ART_WALK_FRAMES, STRIDE));
    /* pop in at the start, unless already off and walking */
    if (!p->moved && g.roundT < SPAWN_END) {
        t = g.roundT - slot * SPAWN_STAGGER;
        if (t < ART_SPAWN_FRAMES * SPAWN_STEP)
            return ART_POSE_SPAWN + (t < 0 ? 0 : t / SPAWN_STEP);
    }
    return Still(c, slot);
}

int Anim_ShieldFrame(const Core *c, int slot)
{
    const Actor *a;

    if (slot < 0 || slot >= MAX_PLAYERS) return -1;
    a = &c->a[slot];
    if (a->kind == KIND_NONE || a->left || !a->alive) return -1;
    if (g.p[slot].breakT > 0)
        return ART_SHIELD_BREAK +
               (BREAK_TICKS - g.p[slot].breakT) / BREAK_STEP;
    if (a->shields <= a->broken) return -1;
    /* players side by side glint out of step */
    return ART_SHIELD_LOOP +
           MOD16(DIV16(g.loop, SHIELD_STEP) + slot * 2,
                 ART_SHIELD_LOOP_FRAMES);
}

int Anim_Blink(const Core *c, int slot)
{
    const Actor *a = &c->a[slot];

    return a->alive && a->safeT > 0 && !g.p[slot].rest &&
           (DIV16(a->safeT - 1, BLINK_TICKS) & 1);
}

int Anim_BombDue(const CBomb *b)
{
    return ART_BOMB_HOT + (b->fuse > 0 ? DIV16(b->fuse, BOMB_FLASH) & 1 : 0);
}

int Anim_BombFrame(const CBomb *b)
{
    int age;

    if (b->fuse <= BOMB_HOT_TICKS) return Anim_BombDue(b);
    age = Clamp(FUSE_TICKS - b->fuse, FUSE_TICKS);
    /* the spark runs faster for the second half */
    age = age < BOMB_SLOW_END
              ? DIV16(age, 8)
              : BOMB_SLOW_END / 8 + DIV16(age - BOMB_SLOW_END, 5);
    return ART_BOMB_TICK + MOD16(age, ART_BOMB_TICK_FRAMES);
}

int Anim_BombLook(const CBomb *b)
{
    int size = b->range <= 2 ? 0 : b->range <= 4 ? 1 : 2;

    return b->pierce ? size + ART_MARK_SIZES : size;
}

int Anim_NearMiss(void)
{
    int missed = g.missed;

    g.missed = 0;
    return missed;
}

int Anim_Hop(int slot)
{
    return slot == g.hopSlot ? Anim_Arc(g.hopT, HOP_TICKS, UNIT / 4) : 0;
}

int Anim_Puff(short *x, short *y)
{
    if (g.hopT >= PUFF_TICKS) return 0;
    *x = g.puffX;
    *y = g.puffY;
    return 1;
}

const unsigned char *Anim_FlameFrames(void)
{
    return gFlameFrame;
}

int Anim_CrumbleFrame(const Core *c, int col, int row)
{
    int left = c->crumbleT[row][col];

    if (!left) return -1;
    return Clamp((CRUMBLE_TICKS - left) * ART_CRUMBLE_FRAMES / CRUMBLE_TICKS,
                 ART_CRUMBLE_FRAMES - 1);
}

int Anim_PowerFrame(int col, int row)
{
    return MOD16(g.power + col * 2 + row, ART_POWER_FRAMES);
}

int Anim_Life(short theme, LifeCell *out)
{
    /* ticks a picture, and for how many: the flowers nod once, the valve
     * turns four times, a light runs over the crystals */
    static const unsigned char kStep[ART_THEMES] = { 24, 9, 7 };
    static const unsigned char kFor[ART_THEMES] = { 96, 144, 28 };
    /* The places along the top have their turns so far apart, and none after
     * one beside it. */
    static const short kEighth[] = { 192, 64, 32 };
    static const unsigned char kColumn[LIFE_PLACES] = { 1, 10, 4, 12, 6 };
    short eighth = kEighth[g.tier], turn = (short)DIV16(g.loop, eighth);
    short t = (short)(g.loop - turn * eighth), frame;
    int n = 0;

    for (; t < kFor[theme]; t = (short)(t + eighth), turn--) {
        frame = (short)(DIV16(t, kStep[theme]) & 3);
        if (frame >= ART_LIFE_FRAMES) continue;
        out[n].c = kColumn[MOD16(turn + LIFE_PLACES, LIFE_PLACES)];
        out[n].r = 0;
        out[n++].frame = (unsigned char)frame;
    }
    return n;
}

/* ---- Shake, HUD, banner ---- */

void Anim_Shake(short *dx, short *dy)
{
    int amp;

    *dx = *dy = 0;
    if (g.shakeT >= SHAKE_TICKS) return;
    amp = 16 * (SHAKE_TICKS - g.shakeT) / SHAKE_TICKS;
    *dx = (short)((g.shakeT / 2) & 1 ? amp : -amp);
    *dy = (short)((g.shakeT / 3) & 1 ? amp / 2 : -(amp / 2));
}

int Anim_HudMoves(int slot)
{
    const Track *p;

    if (slot < 0 || slot >= MAX_PLAYERS) return 0;
    p = &g.p[slot];
    return (p->lift[0] | p->lift[1] | p->lift[2] | p->markT) != 0;
}

int Anim_HudLift(int slot, int stat)
{
    if (slot < 0 || slot >= MAX_PLAYERS || stat < 0 || stat > 2) return 0;
    return Anim_Arc(LIFT_TICKS - g.p[slot].lift[stat], LIFT_TICKS, UNIT / 8);
}

int Anim_HudPop(int slot)
{
    if (slot < 0 || slot >= MAX_PLAYERS) return 0;
    return Anim_Arc(LIFT_TICKS - g.p[slot].markT, LIFT_TICKS, UNIT / 6);
}

void Anim_Count(int count)
{
    if (!g.inRound || count < 0 || count > ANIM_COUNT_MAX) count = 0;
    if (count == g.count) return;
    g.count = (short)count;
    g.countT = 0;
}

int Anim_Banner(short *lift)
{
    *lift = 0;
    if (!g.inRound) return ANIM_BANNER_NONE;
    if (g.count) {
        *lift = (short)Anim_Settle(g.countT, 24, UNIT);
        return ANIM_BANNER_ONE + g.count - 1;
    }
    if (g.phase == PHASE_WAIT) {
        *lift = (short)Anim_Settle(g.roundT, 30, UNIT * 2);
        return ANIM_BANNER_READY;
    }
    if (g.phase == PHASE_PLAY && g.goT < GO_TICKS) {
        *lift = (short)Anim_Arc(g.goT, 16, UNIT / 2);
        return ANIM_BANNER_GO;
    }
    return ANIM_BANNER_NONE;
}

/* ---- Iris ---- */

/* The SE takes a few large steps, a small colour Mac half as many. */
static short Step(int step)
{
    int grain = g.tier == ANIM_TIER_SE ? 4 : g.tier == ANIM_TIER_COLOUR ? 2 : 1;

    return (short)(Clamp(step, 16) / grain * grain);
}

int Anim_Iris(short *x, short *y, short *step)
{
    *x = g.ix;
    *y = g.iy;
    *step = 16;
    if (g.slow) return ANIM_IRIS_NONE;
    if (g.inRound && g.irisT < IRIS_TICKS && !g.card) {
        *step = Step(g.irisT * 16 / IRIS_TICKS);
        return ANIM_IRIS_AT;
    }
    /* closing on the winner: the screen is black when the card arrives */
    if (g.inRound && g.phase == PHASE_SCORE && !g.card &&
        g.closeLeft <= CLOSE_TICKS_A) {
        *step = Step(g.closeLeft * 16 / CLOSE_TICKS_A);
        return ANIM_IRIS_AT;
    }
    if (g.openT < IRIS_TICKS) {
        *step = Step(g.openT * 16 / IRIS_TICKS);
        return ANIM_IRIS_CENTRE;
    }
    return ANIM_IRIS_NONE;
}

/* ---- Cards ---- */

int Anim_DancePose(void)
{
    return ART_POSE_WIN + (g.loop / 8) % ART_WIN_FRAMES;
}

int Anim_LoserPose(int seat, int clap)
{
    /* slumped, a long sigh, then a sporting round of applause */
    static const unsigned char kStep[16] = {
        0, 0, 0, 0, 1, 1, 0, 0, 2, 3, 2, 3, 2, 3, 0, 0
    };
    /* a slow machine redraws less often */
    static const unsigned char kTicks[3] = { 18, 14, 12 };
    int k = kStep[(g.loop / kTicks[g.tier] + seat * 5) & 15];

    if (k > 1 && !clap) k = 0;
    return ART_CARD_LOSE + k;
}

/* A small machine moves fewer pieces, less often: every step redraws the
 * card. */
int Anim_ConfettiStep(void)
{
    static const unsigned char kTicks[3] = { 10, 6, 3 };

    return g.confetti / kTicks[g.tier];
}

int Anim_Confetti(int i, short *x, short *y, short *width)
{
    static const unsigned char kPieces[3] = { 10, 24, 60 };
    static const unsigned char kTurn[6] = { 4, 3, 2, 1, 2, 3 };
    long fall;

    if (i < 0 || i >= kPieces[g.tier]) return 0;
    fall = (long)g.confetti * (3 + i % 4) / 2;
    *x = (short)((i * 397L + 13) % 1000 + (((g.confetti / 8 + i) & 4) ? 6 : 0));
    *y = (short)((i * 631L + fall) % 1000);
    *width = kTurn[(Anim_ConfettiStep() + i) % 6];
    return 1;
}

int Anim_TrophyLift(void)
{
    return Anim_Settle(g.trophyT, TROPHY_TICKS, UNIT * 3);
}

int Anim_Score(const Core *c, int slot, short *lift)
{
    int score = c->scores[slot];

    *lift = 0;
    /* two against two: both of a side count and hop together */
    if (c->winner >= MAX_PLAYERS || !score
        || (slot >> c->mTeams) != (c->winner >> c->mTeams))
        return score;
    if (g.cardT < COUNT_AT) return score - 1;
    *lift = (short)Anim_Arc(g.cardT - COUNT_AT, LIFT_TICKS, UNIT / 4);
    return score;
}

/* ---- Menu and lobby ---- */

int Anim_SeatPose(int seat, int present, int ready, short *lift)
{
    int t;

    *lift = 0;
    if (seat < 0 || seat >= ANIM_SEATS) return -1;
    if (!present) {
        g.seatOn[seat] = 0;
        return -1;
    }
    if (!g.seatOn[seat]) {
        g.seatOn[seat] = 1;
        g.seatT[seat] = 0;
    }
    t = g.seatT[seat];
    if (t < 30) {
        *lift = (short)Anim_Settle(t, 30, UNIT);
        return ART_POSE_STAND(DIR_DOWN);
    }
    if (ready) return ART_POSE_WIN + (g.loop / 8 + seat * 2) % ART_WIN_FRAMES;
    return Idle(seat, g.loop % IDLE_LOOP);
}
