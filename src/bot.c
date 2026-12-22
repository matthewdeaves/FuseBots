/*
 * bot.c -- Computer players. Run on the machine that owns the actor (bots:
 * the referee) and produce the same intent a keyboard would.
 *
 * One breadth-first search is in progress at a time and Bot_Plan expands at
 * most NODES_PER_SLICE tiles of it per frame, so the cost per frame is flat
 * however many bots there are.
 */
#include "core.h"
#include "tilemap.h"
#include "raycast.h"
#include <string.h>

#define NODES_PER_SLICE 40
#define ENOUGH_NODES    90
#define ESCAPE_DEPTH    8
#define MARGIN          20    /* ticks to spare when crossing a blast */
#define NO_CELL         0xFF

static const short kDC[4] = { 0, 0, -1, 1 };
static const short kDR[4] = { -1, 1, 0, 0 };
static const short kReact[3] = { 36, 18, 5 };

static int Rand(int n)
{
    gC->rng = (gC->rng * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
    return (int)((gC->rng >> 16) % (unsigned long)n);
}

static int Level(void)
{
    return gC->mBotLevel > 2 ? 2 : gC->mBotLevel;
}

static int Cell(const Actor *a)
{
    return ((a->y + UNIT / 2) / UNIT) * MAP_COLS + (a->x + UNIT / 2) / UNIT;
}

void Bot_Reset(void)
{
    memset(gC->bot, 0, sizeof(gC->bot));
    gC->plan.slot = -1;
}

/* Ticks (as fuse/4 + 1) until flame reaches a tile: keep the soonest. */
static void Mark(unsigned char *d, int cell, int t)
{
    if (!d[cell] || t < d[cell]) d[cell] = (unsigned char)t;
}

static void MarkBlast(unsigned char *d, int col, int row, int range, int t)
{
    int dir, i, reach, hit;

    Mark(d, row * MAP_COLS + col, t);
    for (dir = 0; dir < 4; dir++) {
        reach = Ray_Reach((short)col, (short)row, kDC[dir], kDR[dir],
                          (short)range, MAP_COLS, MAP_ROWS,
                          &gC->map.tiles[0][0], &hit);
        for (i = 1; i <= reach; i++)
            Mark(d, (row + kDR[dir] * i) * MAP_COLS + col + kDC[dir] * i, t);
    }
}

/* Flames already there, and every bomb at its own fuse. */
static void MarkFlamesAndBombs(unsigned char *d)
{
    int i, c, r;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (gC->flameT[r][c]) d[r * MAP_COLS + c] = 1;
        }
    }
    for (i = 0; i < MAX_BOMBS; i++) {
        const CBomb *b = &gC->bombs[i];
        if (!b->on) continue;
        MarkBlast(d, b->col, b->row, b->range,
                  (b->fuse > 0 ? b->fuse : 0) / 4 + 1);
    }
}

/* Chains: a bomb in a sooner blast goes off with it. */
static void MarkChains(unsigned char *d)
{
    int i, pass, changed, t, cell;

    for (pass = 0, changed = 1; changed && pass < 3; pass++) {
        changed = 0;
        for (i = 0; i < MAX_BOMBS; i++) {
            const CBomb *b = &gC->bombs[i];
            if (!b->on) continue;
            cell = b->row * MAP_COLS + b->col;
            t = (b->fuse > 0 ? b->fuse : 0) / 4 + 1;
            if (d[cell] < t) {
                MarkBlast(d, b->col, b->row, b->range, d[cell]);
                changed = 1;
            }
        }
    }
}

/* Sudden death: the next walls to fall. */
static void MarkClosing(unsigned char *d)
{
    int i, c, r;

    for (i = 0; i < 6 && gC->closed + i < Map_CloseCount(); i++) {
        Map_CloseCell(gC->closed + i, &c, &r);
        Mark(d, r * MAP_COLS + c, (i + 1) * CLOSE_TICKS / 4 + 1);
    }
}

static void BuildDanger(unsigned char *d)
{
    memset(d, 0, MAP_CELLS);
    MarkFlamesAndBombs(d);
    if (Level() > 0) MarkChains(d);      /* easy bots forget */
    if (gC->closed) MarkClosing(d);
}

/* Can a walker be in this tile `ticks` from now and get out again? */
static int Passable(const unsigned char *d, int cell, int ticks, int speed)
{
    if (!d[cell]) return 1;
    return ticks + speed + MARGIN < (d[cell] - 1) * 4;
}

static int Walkable(int col, int row)
{
    return !Round_Solid(col, row) && !gC->bombGrid[row][col];
}

/* If I drop a bomb here, is there somewhere to run? */
static int CanEscape(const Actor *a, int cell)
{
    static unsigned char d[MAP_CELLS], dist[MAP_CELLS], queue[MAP_CELLS];
    int head = 0, tail = 1, dir, c, n, col, row;
    int speed = Round_SpeedTicks(a->speed);

    BuildDanger(d);
    /* dropped in the path of another blast, it goes off with that one */
    MarkBlast(d, cell % MAP_COLS, cell / MAP_COLS, a->range,
              d[cell] ? d[cell] : FUSE_TICKS / 4 + 1);
    memset(dist, NO_CELL, MAP_CELLS);
    dist[cell] = 0;
    queue[0] = (unsigned char)cell;
    while (head < tail) {
        c = queue[head++];
        if (!d[c]) return 1;
        if (dist[c] >= ESCAPE_DEPTH) continue;
        col = c % MAP_COLS;
        row = c / MAP_COLS;
        for (dir = 0; dir < 4; dir++) {
            if (!Walkable(col + kDC[dir], row + kDR[dir])) continue;
            n = c + kDR[dir] * MAP_COLS + kDC[dir];
            if (dist[n] != NO_CELL ||
                !Passable(d, n, (dist[c] + 1) * speed, speed))
                continue;
            dist[n] = (unsigned char)(dist[c] + 1);
            queue[tail++] = (unsigned char)n;
        }
    }
    return 0;
}

static int EnemyAt(int slot, int cell)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (i != slot && gC->a[i].kind != KIND_NONE && gC->a[i].alive &&
            Cell(&gC->a[i]) == cell)
            return 1;
    }
    return 0;
}

/* What a bomb here would reach: blocks, and (for better bots) rivals. */
static void Aim(int slot, int col, int row, int *blocks, int *enemy)
{
    int dir, i, reach, hit;

    for (dir = 0; dir < 4; dir++) {
        reach = Ray_Reach((short)col, (short)row, kDC[dir], kDR[dir],
                          gC->a[slot].range, MAP_COLS, MAP_ROWS,
                          &gC->map.tiles[0][0], &hit);
        if (hit) (*blocks)++;
        for (i = 1; i <= reach && Level() > 0; i++) {
            if (EnemyAt(slot, (row + kDR[dir] * i) * MAP_COLS +
                              col + kDC[dir] * i))
                *enemy = 1;
        }
    }
    if (EnemyAt(slot, row * MAP_COLS + col)) *enemy = 1;
}

/* Steps to the nearest rival, as the crow flies (30 if none). */
static int NearestRival(int slot, int col, int row)
{
    int i, dc, dr, near = 30;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (i == slot || gC->a[i].kind == KIND_NONE || !gC->a[i].alive)
            continue;
        dc = col - gC->a[i].x / UNIT;
        if (dc < 0) dc = -dc;
        dr = row - gC->a[i].y / UNIT;
        if (dr < 0) dr = -dr;
        if (dc + dr < near) near = dc + dr;
    }
    return near;
}

/* How good is walking to this safe tile? *bomb: and dropping one there. */
static int Score(int slot, int col, int row, int dist, int *bomb)
{
    int score, best = -1000, blocks = 0, enemy = 0;

    *bomb = 0;
    if (Round_Powerup(col, row) != PW_NONE) return 120 - dist * 3;
    if (!gC->bombGrid[row][col]) Aim(slot, col, row, &blocks, &enemy);
    if (enemy) {
        best = (Level() == 2 ? 100 : 70) - dist * 4;
        *bomb = 1;
    }
    if (blocks) {
        score = 45 + blocks * 6 - dist * 4 + Rand(6);
        if (score > best) {
            best = score;
            *bomb = 1;
        }
    }
    if (best > -1000) return best;
    /* drift towards the nearest rival */
    score = (dist ? 20 : 0) - NearestRival(slot, col, row);
    return score + Rand(Level() ? 4 : 20);
}

static void StartPlan(int slot)
{
    Planner *p = &gC->plan;
    int cell = Cell(&gC->a[slot]);

    p->slot = (short)slot;
    BuildDanger(p->danger);
    memset(p->dist, NO_CELL, MAP_CELLS);
    p->dist[cell] = 0;
    p->prev[cell] = (unsigned char)cell;
    p->queue[0] = (unsigned char)cell;
    p->head = 0;
    p->tail = 1;
    p->best = -1;
    p->bestScore = -30000;
    p->bestBomb = 0;
    p->escaping = (unsigned char)(p->danger[cell] != 0);
    /* bots standing on one spot must not all walk off the same way */
    p->turn = (unsigned char)Rand(4);
    gC->bot[slot].seenBombs = gC->bombSeq;
    gC->bot[slot].fleeing = 0;
}

static void FinishPlan(void)
{
    Planner *p = &gC->plan;
    Bot *b = &gC->bot[p->slot];
    unsigned char back[MAP_CELLS];
    int n = 0, c = p->best, i;

    if (c < 0) {
        /* nowhere safe: run for the tile that burns last */
        int late = -1;
        for (i = 0; i < p->tail; i++) {
            int t = p->danger[p->queue[i]] ? p->danger[p->queue[i]] : 256;
            if (t > late) {
                late = t;
                c = p->queue[i];
            }
        }
    }
    while (c >= 0 && p->dist[c] > 0 && n < MAP_CELLS) {
        back[n++] = (unsigned char)c;
        c = p->prev[c];
    }
    b->len = (unsigned char)(n < BOT_PATH ? n : BOT_PATH);
    b->pos = 0;
    for (i = 0; i < b->len; i++) b->path[i] = back[n - 1 - i];
    b->wantBomb = (unsigned char)(p->bestBomb && n <= BOT_PATH);
    if (!b->len) {
        /* stand on (re-centre in) the tile I am on */
        b->path[0] = p->queue[0];
        b->len = 1;
    }
    b->think = (short)(6 + Rand(8));
    b->wait = 0;
    p->slot = -1;
}

/* Weigh a safe tile.  Fleeing, the first one found will do. */
static int Consider(Planner *p, int c)
{
    int score, bomb;

    if (p->escaping) {
        p->best = (short)c;
        return 1;
    }
    score = Score(p->slot, c % MAP_COLS, c / MAP_COLS, p->dist[c], &bomb);
    if (score > p->bestScore) {
        p->bestScore = (short)score;
        p->best = (short)c;
        p->bestBomb = (unsigned char)bomb;
    }
    return 0;
}

/* Queue the neighbours of `c` that can be walked to. */
static void Expand(Planner *p, int c, int speed)
{
    int i, dir, n, ticks, col = c % MAP_COLS, row = c / MAP_COLS;

    for (i = 0; i < 4; i++) {
        dir = (i + p->turn) & 3;
        if (!Walkable(col + kDC[dir], row + kDR[dir])) continue;
        n = c + kDR[dir] * MAP_COLS + kDC[dir];
        if (p->dist[n] != NO_CELL) continue;
        ticks = (p->dist[c] + 1) * speed;
        /* never walk into flames; cross a coming blast only in time */
        if (!Passable(p->danger, n, ticks, speed) &&
            !(p->escaping && p->danger[n] > 1 && ticks < p->danger[n] * 4))
            continue;
        p->dist[n] = (unsigned char)(p->dist[c] + 1);
        p->prev[n] = (unsigned char)c;
        p->queue[p->tail++] = (unsigned char)n;
    }
}

void Bot_Plan(void)
{
    Planner *p = &gC->plan;
    const Actor *a;
    int done, c, speed;

    if (p->slot < 0) return;
    a = &gC->a[p->slot];
    if (!a->alive) {
        p->slot = -1;
        return;
    }
    speed = Round_SpeedTicks(a->speed);
    for (done = 0; done < NODES_PER_SLICE && p->head < p->tail; done++) {
        c = p->queue[p->head++];
        if (!p->danger[c] && Consider(p, c)) {
            FinishPlan();
            return;
        }
        Expand(p, c, speed);
    }
    if (p->head >= p->tail ||
        (!p->escaping && p->head >= ENOUGH_NODES && p->bestScore >= 30))
        FinishPlan();
}

/* Start a new search when the old path is done with or in doubt. */
static void Replan(int slot, Bot *b, short dt)
{
    if (b->think > 0) b->think = (short)(b->think - dt);

    if (gC->bombSeq != b->seenBombs && !b->fleeing) {
        b->fleeing = 1;              /* the path may be stale */
        b->think = kReact[Level()];
    }
    if (gC->plan.slot < 0 && b->think <= 0 &&
        (b->fleeing || b->pos >= b->len))
        StartPlan(slot);
}

/* On the next tile of the path: go on, or drop the bomb planned here. */
static void Arrive(Bot *b, Actor *a, int cell, unsigned char *bomb)
{
    int col = cell % MAP_COLS, row = cell / MAP_COLS;

    if (Cell(a) != cell && !Walkable(col, row)) {
        b->len = b->pos = 0;
        return;
    }
    a->x = (short)(col * UNIT);
    a->y = (short)(row * UNIT);
    b->pos++;
    b->wait = 0;
    if (b->pos >= b->len && b->wantBomb) {
        b->wantBomb = 0;
        if (CanEscape(a, cell) || (Level() == 0 && Rand(12) == 0)) {
            *bomb = 1;
            b->think = 0;
        }
    }
}

void Bot_Think(int slot, short dt, signed char *dx, signed char *dy,
               unsigned char *bomb)
{
    Bot *b = &gC->bot[slot];
    Actor *a = &gC->a[slot];
    int cell, ex, ey, tol;

    *dx = *dy = 0;
    *bomb = 0;
    Replan(slot, b, dt);

    if (b->pos >= b->len) return;
    cell = b->path[b->pos];
    ex = cell % MAP_COLS * UNIT - a->x;
    ey = cell / MAP_COLS * UNIT - a->y;
    tol = UNIT * dt / Round_SpeedTicks(a->speed) / 2 + 16;
    if (ex >= -tol && ex <= tol && ey >= -tol && ey <= tol) {
        Arrive(b, a, cell, bomb);
        return;
    }
    if (ex > tol || ex < -tol) *dx = (signed char)(ex > 0 ? 1 : -1);
    else *dy = (signed char)(ey > 0 ? 1 : -1);
    /* stuck behind something: give the path up */
    b->wait = (short)(b->wait + dt);
    if (b->wait > 90) {
        b->len = b->pos = 0;
        b->wait = 0;
    }
}
