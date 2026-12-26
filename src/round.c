/*
 * round.c -- One round of play: movement, bombs, chains, flames, power-ups,
 * deaths and sudden death. Pure game logic on gC (see core.h).
 *
 * Who decides what:
 *   owner    its actors' movement, bomb placement and death
 *   referee  blasts (and chains), destroyed blocks, power-up grants,
 *            sudden death and the result
 */
#include "core.h"
#include "tilemap.h"
#include "raycast.h"
#include "movement.h"
#include "spark.h"
#include "net_wire.h"
#include "bt_profile.h"
#include <string.h>

#define STEP_MAX    64   /* largest single move: a quarter tile, no tunnelling */
#define LONG_STEP   10   /* a longer frame (a slow Mac) is walked in slices */
#define SLICE_TICKS 4
#define NUDGE       80   /* near enough in line to kick a bomb, units */
/* How far a blocked player is slid to reach a free corridor.  Past half a
 * tile, so nobody stops dead a third to two thirds off line; only one
 * squarely facing a wall stays put.  Robots keep the short reach: they steer
 * by a path (bots, autopilot), and a long slide takes them off it. */
#define SLIDE_REACH 176
#define INTERP      6    /* ticks to make good an error in where one is shown */
#define GUESS_TICKS 24

static const short kSpeedTicks[SPEED_MAX + 1] = { 12, 10, 9, 8 };

short Round_SpeedTicks(int speed)
{
    if (speed < 0) speed = 0;
    if (speed > SPEED_MAX) speed = SPEED_MAX;
    return kSpeedTicks[speed];
}

static int InMap(int col, int row)
{
    return col >= 0 && col < MAP_COLS && row >= 0 && row < MAP_ROWS;
}

int Round_Solid(int col, int row)
{
    unsigned char t;

    if (!InMap(col, row)) return 1;
    t = gC->map.tiles[row][col];
    return t == TILE_WALL || t == TILE_BLOCK;
}

/* ---- Actors on tiles ---- */

static int Overlaps(const Actor *a, int col, int row, int inset)
{
    int l = a->x + inset, t = a->y + inset;
    int r = a->x + UNIT - inset, b = a->y + UNIT - inset;

    return r > col * UNIT && l < (col + 1) * UNIT &&
           b > row * UNIT && t < (row + 1) * UNIT;
}

/* May not be stepped into. */
static int Blocked(int col, int row)
{
    return Round_Solid(col, row) || gC->bombGrid[row][col];
}

static int Apart(int a, int b)
{
    return a < b ? b - a : a - b;
}

/* Nobody walks through a bomb.  An actor whose middle is on a bomb's tile
 * may step off it any way; one that only overlaps the tile may back away
 * but not go further in.  Would a move to (x, y) break that? */
static int Deeper(const Actor *a, int x, int y)
{
    int col, row, cx, cy, mx, my;
    const unsigned char *g = &gC->bombGrid[(unsigned short)a->y / UNIT]
                                          [(unsigned short)a->x / UNIT];

    /* the four tiles it can touch: nearly always no bomb on any */
    if (!(g[0] | (a->x % UNIT ? g[1] : 0)) &&
        (a->y % UNIT == 0 ||
         !(g[MAP_COLS] | (a->x % UNIT ? g[MAP_COLS + 1] : 0))))
        return 0;
    mx = (a->x + UNIT / 2) / UNIT;
    my = (a->y + UNIT / 2) / UNIT;
    for (row = a->y / UNIT; row <= (a->y + UNIT - 1) / UNIT; row++) {
        for (col = a->x / UNIT; col <= (a->x + UNIT - 1) / UNIT; col++) {
            if (!gC->bombGrid[row][col] || (col == mx && row == my)) continue;
            cx = col * UNIT;
            cy = row * UNIT;
            if (Apart(x, cx) < Apart(a->x, cx) || Apart(y, cy) < Apart(a->y, cy))
                return 1;
        }
    }
    return 0;
}

/* ---- Movement ---- */

/* Move by (sx, sy), unless that pushes into a bomb.  Returns whether. */
static int Shift(Actor *a, int sx, int sy)
{
    if (Deeper(a, a->x + sx, a->y + sy)) return 0;
    a->x = (short)(a->x + sx);
    a->y = (short)(a->y + sy);
    return 1;
}

/* Move up to s units (s <= STEP_MAX) along one axis. Returns units moved. */
static int StepAxis(Actor *a, int dx, int dy, int s)
{
    int pos = dx ? a->x : a->y;
    int cross = dx ? a->y : a->x;
    int dir = dx ? dx : dy;
    int lead, newLead, npos, c, lo, hi;

    npos = dir > 0 ? pos + s : pos - s;     /* no long multiplies here */
    lead = dir > 0 ? (pos + UNIT - 1) / UNIT : pos / UNIT;
    newLead = dir > 0 ? (npos + UNIT - 1) / UNIT : npos / UNIT;
    if (newLead != lead) {
        lo = cross / UNIT;
        hi = (cross + UNIT - 1) / UNIT;
        for (c = lo; c <= hi; c++) {
            if (dx ? Blocked(newLead, c) : Blocked(c, newLead)) {
                npos = lead * UNIT;
                break;
            }
        }
    }
    s = Apart(npos, pos);
    if (dir < 0) s = -s;
    return Shift(a, dx ? s : 0, dx ? 0 : s) ? Apart(s, 0) : 0;
}

/* Is the corridor at cross position `lane` closed just ahead? */
static int ShutAhead(int next, int lane, int dx)
{
    return dx ? Blocked(next, lane / UNIT) : Blocked(lane / UNIT, next);
}

/* The first tile ahead that something at pos is not on yet. */
static int TileAhead(int pos, int dir)
{
    return dir > 0 ? pos / UNIT + 1 : (pos + UNIT - 1) / UNIT - 1;
}

/* How far off a corridor may be to be slid to. */
static int SlideReach(const Actor *a)
{
    return a->kind == KIND_BOT || gC->autopilot ? NUDGE : SLIDE_REACH;
}

/* Blocked straight ahead with a free corridor within reach: slide to it.  The
 * nearer of the two it overlaps if that one is free, so it never turns back. */
static void CornerSlide(Actor *a, int dx, int dy, int s)
{
    int cross = dx ? a->y : a->x;
    int pos = dx ? a->x : a->y;
    int off = cross % UNIT;
    int target, next, amount;

    if (off == 0) return;
    next = TileAhead(pos, dx ? dx : dy);
    target = off <= UNIT / 2 ? cross - off : cross + (UNIT - off);
    if (ShutAhead(next, target, dx)) {
        target = off <= UNIT / 2 ? target + UNIT : target - UNIT;
        if (ShutAhead(next, target, dx)) return;
    }
    if (Apart(target, cross) > SlideReach(a)) return;

    amount = target - cross;
    if (amount > s) amount = s;
    if (amount < -s) amount = -s;
    Shift(a, dx ? 0 : amount, dx ? amount : 0);
}

/* Pushing straight at a bomb: kick it.  Only the referee moves bombs, so
 * that every machine has it on the same tile. */
static void Kick(Actor *a, int dx, int dy)
{
    int cross = dx ? a->y : a->x;
    int pos = dx ? a->x : a->y;
    int line = (cross + UNIT / 2) / UNIT;
    int next, col, row, slot;
    unsigned char m[6];

    if (Apart(cross, line * UNIT) > NUDGE ||
        gC->now - a->kickAt < KICK_RETRY_TICKS)
        return;
    next = TileAhead(pos, dx ? dx : dy);
    col = dx ? next : line;
    row = dx ? line : next;
    if (!gC->bombGrid[row][col]) return;    /* the border keeps it inside */
    a->kickAt = gC->now;
    slot = (int)(a - gC->a);
    if (Session_IsReferee()) {
        Round_RefKick(slot, col, row, a->facing);
        return;
    }
    NetWire_PutU16(m, gC->round);
    m[2] = (unsigned char)slot;
    m[3] = (unsigned char)col;
    m[4] = (unsigned char)row;
    m[5] = a->facing;
    Session_Send(gC->order[gC->refIdx], MSG_KICK, m, 6);
}

static void Move(Actor *a, int dx, int dy, short dt)
{
    int step, s;

    if (dx) dy = 0;
    if (!dx && !dy) {
        a->accum = 0;
        a->moving = 0;
        return;
    }
    a->facing = (unsigned char)(dy < 0 ? DIR_UP : dy > 0 ? DIR_DOWN :
                                dx < 0 ? DIR_LEFT : DIR_RIGHT);
    step = Move_AccumStep(a->accum, UNIT, dt, Round_SpeedTicks(a->speed),
                          &a->accum);
    a->moving = 1;
    a->animT = (short)((a->animT + dt) & 0x3FFF);
    while (step > 0) {
        s = step > STEP_MAX ? STEP_MAX : step;
        if (StepAxis(a, dx, dy, s) == 0) {
            if (a->kick) Kick(a, dx, dy);
            CornerSlide(a, dx, dy, s);
        }
        step -= s;
    }
}

static void Interpolate(Actor *a, short dt, short pace)
{
    int dx = a->tx - a->x, dy = a->ty - a->y;
    int sx, sy;

    if (!dx && !dy) {
        a->moving = 0;
        return;
    }
    a->moving = 1;
    a->animT = (short)((a->animT + dt) & 0x3FFF);
    if (dx > 2 * UNIT || dx < -2 * UNIT || dy > 2 * UNIT || dy < -2 * UNIT ||
        dt >= pace) {
        a->x = a->tx;
        a->y = a->ty;
    } else {
        /* at most 2 * UNIT * 30: 16 bits, one hardware divide on a 68000 */
        sx = (short)(dx * dt) / pace;
        sy = (short)(dy * dt) / pace;
        if (!sx && dx) sx = dx > 0 ? 1 : -1;
        if (!sy && dy) sy = dy > 0 ? 1 : -1;
        a->x = (short)(a->x + sx);
        a->y = (short)(a->y + sy);
    }
}

/* ---- Shields ---- */

int Round_HasShield(int slot)
{
    const Actor *a = &gC->a[slot];

    return ACTOR_SHIELDED(a);
}

int Round_HasPierce(int slot)
{
    return gC->a[slot].pierce;
}

int Round_HasKick(int slot)
{
    return gC->a[slot].kick;
}

void Round_ShieldBroke(int slot, int broken, int tell)
{
    Actor *a = &gC->a[slot];

    if (broken <= a->broken) return;
    a->broken = (unsigned char)broken;
    a->safeT = SHIELD_SAFE_TICKS;
    if (tell && a->alive) EVENT(EV_SHIELD_HIT);
}

/* ---- Deaths ---- */

void Round_Kill(int slot)
{
    Actor *a = &gC->a[slot];

    if (a->kind == KIND_NONE || !a->alive) return;
    a->alive = 0;
    a->moving = 0;
    a->deathT = DEATH_TICKS;
    Spark_Begin(slot);
    EVENT(EV_DEATH);
}

void Round_SlotGone(int slot)
{
    Actor *a = &gC->a[slot];

    a->left = 1;
    a->alive = 0;
    a->deathT = 0;
    /* its last HIT may have reached only some of us: spend any shield, so
     * every machine counts the same */
    a->broken = a->shields;
}

int Round_Team(int slot)
{
    return slot >> gC->mTeams;
}

/* How many are left that are not on one side, and one of the last. */
static int SidesIn(int *one)
{
    const Actor *a = gC->a;
    int i, n = 0, last = -1;

    for (i = 0; i < MAX_PLAYERS; i++, a++) {
        if (a->kind == KIND_NONE || !a->alive) continue;
        *one = i;
        if (gC->mTeams && last == i >> 1) continue;
        last = i >> 1;
        n++;
    }
    return n;
}

/* A slot, a wall or nobody, whatever a message says. */
int Round_Caught(int by)
{
    return by < MAX_PLAYERS || by == CAUGHT_WALL ? by : CAUGHT_NONE;
}

/* Every machine counts from the same reports, so all agree who knocked out
 * how many, whatever else told it of a death first. */
void Round_Knock(int slot, int by, int chain)
{
    if (!(gC->counted & (1 << slot))) {
        gC->counted |= (unsigned char)(1 << slot);
        gC->by[slot] = (unsigned char)Round_Caught(by);
        gC->chain[slot] = (unsigned char)Round_Caught(chain);
        if (by < MAX_PLAYERS && Round_Team(by) != Round_Team(slot)) {
            gC->knocks[by]++;
            if (!gC->tally.first) gC->tally.first = (unsigned char)(by + 1);
        }
    }
    Round_Kill(slot);
}

static void Die(int slot, int by, int chain)
{
    Round_Knock(slot, by, chain);
    Session_Tell(0, MSG_KILLED, slot, by, chain);
}

/* The flame that has my actor, as its cell: another's if any reaches it, else
 * its own. */
static int Lighter(int slot)
{
    const Actor *a = &gC->a[slot];
    int col = a->x / UNIT, row = a->y / UNIT, c, r, at = 0;

    for (r = row; r <= row + 1 && r < MAP_ROWS; r++) {
        for (c = col; c <= col + 1 && c < MAP_COLS; c++) {
            if (!gC->flameT[r][c] || !Overlaps(a, c, r, HIT_INSET)) continue;
            at = r * MAP_COLS + c;
            if (gC->flameBy[r][c] != slot) return at;
        }
    }
    return at;
}

/* Flame has reached one of my actors: the shield takes it, or it dies. */
static void Burn(int slot)
{
    const Actor *a = &gC->a[slot];
    unsigned char m[4];
    int at;

    if (a->safeT > 0) return;
    if (a->shields <= a->broken) {
        at = Lighter(slot);
        Die(slot, (&gC->flameBy[0][0])[at], (&gC->flameFrom[0][0])[at]);
        return;
    }
    Round_ShieldBroke(slot, a->shields, 1);
    NetWire_PutU16(m, gC->round);
    m[2] = (unsigned char)slot;
    m[3] = a->broken;
    Session_Send(0, MSG_HIT, m, 4);
}

/* In a flame that will still be burning `after` ticks from now. */
static int InFlame(const Actor *a, int after)
{
    int c, r, col, row;

    if (!gC->lit) return 0;
    col = a->x / UNIT;
    row = a->y / UNIT;
    for (r = row; r <= row + 1 && r < MAP_ROWS; r++) {
        for (c = col; c <= col + 1 && c < MAP_COLS; c++) {
            if (gC->flameT[r][c] > after && Overlaps(a, c, r, HIT_INSET)) return 1;
        }
    }
    return 0;
}

static void CheckDeath(int slot)
{
    const Actor *a = &gC->a[slot];
    int col, row;

    if (!a->alive) return;
    if (InFlame(a, 0)) Burn(slot);
    /* sudden death: crushed when a wall lands on the actor's tile */
    col = (a->x + UNIT / 2) / UNIT;
    row = (a->y + UNIT / 2) / UNIT;
    if (gC->closed && gC->map.tiles[row][col] == TILE_WALL)
        Die(slot, CAUGHT_WALL, CAUGHT_WALL);
}

/* ---- Bombs ---- */

void Round_RemoveBomb(int id)
{
    CBomb *b = &gC->bombs[id];

    b->ahead = 0;
    if (!b->on) return;
    b->on = 0;
    if (gC->bombGrid[b->row][b->col]) gC->bombGrid[b->row][b->col]--;
    gC->bombSeq++;
}

void Round_AddBomb(int id, int col, int row, int range, int pierce)
{
    CBomb *b;
    int ahead;

    if (!InMap(col, row)) return;
    if (range < 1) range = 1;
    if (range > RANGE_MAX) range = RANGE_MAX;
    b = &gC->bombs[id];
    ahead = b->ahead;
    Round_RemoveBomb(id);
    b->on = 1;
    b->col = (unsigned char)col;
    b->row = (unsigned char)row;
    b->range = (unsigned char)range;
    b->pierce = (unsigned char)(pierce != 0);
    b->fuse = FUSE_TICKS;
    b->late = 0;
    b->slideT = 0;
    gC->bombGrid[row][col]++;
    gC->bombSeq++;
    EVENT(EV_PLACE);
    if (ahead) Round_SlideBomb(id, (ahead - 1) % MAP_COLS,
                               (ahead - 1) / MAP_COLS);
}

/* The referee has a bomb on another tile now.  Its owner's BOMB comes by
 * another road and may still be on its way: remember the news until then. */
void Round_SlideBomb(int id, int col, int row)
{
    CBomb *b;
    int dc, dr;

    if (id < 0 || id >= MAX_BOMBS || !InMap(col, row)) return;
    b = &gC->bombs[id];
    if (!b->on) {
        b->ahead = (short)(row * MAP_COLS + col + 1);
        return;
    }
    dc = col - b->col;
    dr = row - b->row;
    if (!dc && !dr) return;
    if (gC->bombGrid[b->row][b->col]) gC->bombGrid[b->row][b->col]--;
    gC->bombGrid[row][col]++;
    b->col = (unsigned char)col;
    b->row = (unsigned char)row;
    b->slideC = (signed char)((dc > 0) - (dc < 0));
    b->slideR = (signed char)((dr > 0) - (dr < 0));
    /* never slantwise: that is a correction, not a kick */
    b->slideT = (short)(dc && dr ? 0 : (Apart(dc, 0) + Apart(dr, 0)) *
                                       SLIDE_TICKS);
    gC->bombSeq++;
    EVENT(EV_KICK);
}

int Round_Occupied(int col, int row, int but)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (i != but && gC->a[i].alive &&
            Overlaps(&gC->a[i], col, row, UNIT / 8))
            return 1;
    }
    return 0;
}

/* The bomb on this tile, or -1. */
static int BombAt(int col, int row)
{
    int id;

    if (!InMap(col, row) || !gC->bombGrid[row][col]) return -1;
    for (id = 0; id < MAX_BOMBS; id++) {
        if (gC->bombs[id].on && gC->bombs[id].col == col &&
            gC->bombs[id].row == row)
            return id;
    }
    return -1;
}

static const short kDC[4] = { 0, 0, -1, 1 };    /* up down left right */
static const short kDR[4] = { -1, 1, 0, 0 };

static int MayKick(int slot, int dir)
{
    return gC->a[slot].alive && gC->a[slot].kick && dir >= DIR_UP && dir <= DIR_RIGHT;
}

/* Referee: the bomb on this tile slides until something stops it, or as far
 * as it gets before it blows up. */
void Round_RefKick(int slot, int col, int row, int dir)
{
    int id = BombAt(col, row), dc, dr, c = col, r = row, far;

    if (id < 0 || !MayKick(slot, dir)) return;
    if (gC->bombs[id].fuse < KICK_FUSE_TICKS) return;
    dc = kDC[dir - DIR_UP];
    dr = kDR[dir - DIR_UP];
    for (far = gC->bombs[id].fuse / SLIDE_TICKS; far > 0; far--) {
        if (Blocked(c + dc, r + dr) || Round_Occupied(c + dc, r + dr, slot)) break;
        c += dc;
        r += dr;
    }
    if (c == col && r == row) return;
    Round_SlideBomb(id, c, r);
    Session_Tell(0, MSG_SLIDE, id, c, r);
}

static void TryPlaceBomb(int slot)
{
    Actor *a = &gC->a[slot];
    int col = (a->x + UNIT / 2) / UNIT;
    int row = (a->y + UNIT / 2) / UNIT;
    int i, id = -1, live = 0;
    unsigned char m[8];

    if (Blocked(col, row)) return;
    for (i = 0; i < BOMBS_PER_SLOT; i++)
        live += gC->bombs[slot * BOMBS_PER_SLOT + i].on;
    if (live >= a->bombsMax) return;
    for (i = 0; i < BOMBS_PER_SLOT; i++) {
        int n = (a->nextBomb + i) % BOMBS_PER_SLOT;
        if (!gC->bombs[slot * BOMBS_PER_SLOT + n].on) {
            id = slot * BOMBS_PER_SLOT + n;
            a->nextBomb = (unsigned char)((n + 1) % BOMBS_PER_SLOT);
            break;
        }
    }
    if (id < 0) return;
    Round_AddBomb(id, col, row, a->range, a->pierce);
    NetWire_PutU16(m, gC->round);
    m[2] = (unsigned char)id;
    m[3] = (unsigned char)slot;
    m[4] = (unsigned char)col;
    m[5] = (unsigned char)row;
    m[6] = a->range;
    m[7] = a->pierce;
    Session_Send(0, MSG_BOMB, m, 8);
}

/* ---- Blasts ---- */

/* Is `end` the cap of the straight piece `arm`? */
static int CapOf(int arm, int end)
{
    if (arm == FLAME_ACROSS)
        return end == FLAME_END_LEFT || end == FLAME_END_RIGHT;
    if (arm == FLAME_UPDOWN)
        return end == FLAME_END_UP || end == FLAME_END_DOWN;
    return 0;
}

static void SetFlame(int col, int row, int piece, int by, int from)
{
    int old = gC->flameT[row][col] ? gC->flamePiece[row][col] : -1;

    /* crossing flames read as a centre; a longer arm beats an end cap */
    if (old >= 0 && old != piece) {
        if (CapOf(old, piece)) piece = old;
        else if (!CapOf(piece, old)) piece = FLAME_CENTRE;
    }
    gC->flameT[row][col] = FLAME_TICKS;
    gC->flameBy[row][col] = (unsigned char)by;
    gC->flameFrom[row][col] = (unsigned char)from;
    gC->lit |= (unsigned short)(1 << row);
    gC->flamePiece[row][col] = (unsigned char)piece;
}

static int PowerupAt(int col, int row);

int Round_Destroy(int col, int row)
{
    if (gC->map.tiles[row][col] != TILE_BLOCK) return 0;
    gC->map.tiles[row][col] = TILE_FLOOR;
    gC->tileSeq++;
    gC->crumbleT[row][col] = CRUMBLE_TICKS;
    gC->lit |= (unsigned short)(1 << row);
    gC->bombSeq++;
    PowerupAt(col, row);    /* so that drop[] knows every uncovered tile */
    return 1;
}

void Round_Lay(int col, int row)
{
    if (gC->map.tiles[row][col] != TILE_FLOOR) return;
    if (!Map_HasBlock(col, row)) {
        /* new: what it hides is drawn now */
        gC->laid[row] |= (TileBits)(1 << col);
        gC->drop[row * MAP_COLS + col] = 0;
        gC->roll[row * MAP_COLS + col] = 0;
    }
    gC->map.tiles[row][col] = TILE_BLOCK;
    gC->tileSeq++;
    gC->crumbleT[row][col] = 0;
    gC->bombSeq++;
}

void Round_Unlay(int col, int row)
{
    gC->laid[row] &= (TileBits)~(1 << col);
    if (gC->map.tiles[row][col] != TILE_BLOCK) return;
    gC->map.tiles[row][col] = TILE_FLOOR;
    gC->tileSeq++;
    gC->bombSeq++;
}

int Round_LiveBombs(void)
{
    const CBomb *b = gC->bombs;
    short i, n = 0;

    if (gC->liveOk && gC->liveSeq == gC->bombSeq) return gC->nLive;
    for (i = 0; i < MAX_BOMBS; i++, b++) {
        if (b->on) gC->live[n++] = (unsigned char)i;
    }
    gC->nLive = (unsigned char)n;
    gC->liveSeq = gC->bombSeq;
    gC->liveOk = 1;
    return n;
}

void Round_Arms(int col, int row, int range, int pierce, unsigned char *arm)
{
    const unsigned char *at = &gC->map.tiles[row][col];
    short most = (short)range;

    arm[0] = (unsigned char)Ray_Reach(at, -MAX_GRID_COLS,
        (short)(most < row ? most : row), pierce);
    arm[1] = (unsigned char)Ray_Reach(at, MAX_GRID_COLS,
        (short)(most < MAP_ROWS - 1 - row ? most : MAP_ROWS - 1 - row), pierce);
    arm[2] = (unsigned char)Ray_Reach(at, -1,
        (short)(most < col ? most : col), pierce);
    arm[3] = (unsigned char)Ray_Reach(at, 1,
        (short)(most < MAP_COLS - 1 - col ? most : MAP_COLS - 1 - col), pierce);
}

/* One bomb of Round_Danger: its arms' ends, and the tiles they burn. */
static void Burns(const CBomb *b, TileBits *fire, TileBits *ends)
{
    unsigned char arm[4];
    int r, col = b->col, row = b->row;

    Round_Arms(col, row, b->range, b->pierce, arm);
    if (arm[0]) ends[row - arm[0]] |= (TileBits)(1 << col);
    if (arm[1]) ends[row + arm[1]] |= (TileBits)(1 << col);
    if (arm[2]) ends[row] |= (TileBits)(1 << (col - arm[2]));
    if (arm[3]) ends[row] |= (TileBits)(1 << (col + arm[3]));
    fire[row] |= (TileBits)((2u << (col + arm[3])) - (1u << (col - arm[2])));
    for (r = row - arm[0]; r <= row + arm[1]; r++)
        fire[r] |= (TileBits)(1 << col);
}

void Round_Danger(TileBits *ends, TileBits *fire)
{
    unsigned char done[MAX_BOMBS];
    int k, more, n = Round_LiveBombs();

    memset(ends, 0, MAP_ROWS * sizeof(*ends));
    memset(fire, 0, MAP_ROWS * sizeof(*fire));
    memset(done, 0, (size_t)n);
    do {                            /* a chain may run against the list */
        more = 0;
        for (k = 0; k < n; k++) {
            const CBomb *b = &gC->bombs[gC->live[k]];

            if (done[k] || (b->fuse > DANGER_TICKS &&
                            !(fire[b->row] & (1 << b->col)))) continue;
            done[k] = 1;
            more = 1;
            Burns(b, fire, ends);
        }
    } while (more);
}

int Round_Reach(int col, int row, int d, int range, int pierce)
{
    static const short kStep[4] = { -MAX_GRID_COLS, MAX_GRID_COLS, -1, 1 };
    int room = d == 0 ? row : d == 1 ? MAP_ROWS - 1 - row :
               d == 2 ? col : MAP_COLS - 1 - col;

    return Ray_Reach(&gC->map.tiles[row][col], kStep[d],
                     (short)(range < room ? range : room), pierce);
}

/* One of the four arms of a blast, `len` tiles long: flame on each tile, and
 * any block there is broken (that is all a receiver needs to know). */
static void FlameArm(int col, int row, int d, int len, int by, int from)
{
    static const unsigned char kEnd[4] = { FLAME_END_UP, FLAME_END_DOWN,
                                           FLAME_END_LEFT, FLAME_END_RIGHT };
    int i, c, r;

    for (i = 1; i <= len && i <= RANGE_MAX; i++) {
        c = col + kDC[d] * i;
        r = row + kDR[d] * i;
        if (!InMap(c, r)) break;
        SetFlame(c, r, i == len ? kEnd[d] : d < 2 ? FLAME_UPDOWN : FLAME_ACROSS,
                 by, from);
        if (Round_Destroy(c, r)) gC->crates[by]++;
    }
}

/* The middle of a blast: in a corridor two of its arms meet walls, and it is
 * a straight piece like the rest. */
static int CentreOf(const unsigned char *len)
{
    int tall = len[0] || len[1], wide = len[2] || len[3];

    return tall == wide ? FLAME_CENTRE : tall ? FLAME_UPDOWN : FLAME_ACROSS;
}

void Round_Blast(int id, int col, int row, int from,
                 const unsigned char *len)
{
    int d, by = id / BOMBS_PER_SLOT;

    if (gC->bombs[id].on && gC->bombs[id].col == col &&
        gC->bombs[id].row == row)
        Round_RemoveBomb(id);
    SetFlame(col, row, CentreOf(len), by, from);
    for (d = 0; d < 4; d++) FlameArm(col, row, d, len[d], by, from);
    EVENT(EV_EXPLODE);
}

/* Add to the queue every bomb lying on this tile. */
static void QueueAt(int col, int row, int from, unsigned char *queue,
                    unsigned char *queued, int *tail)
{
    int i;

    if (!gC->bombGrid[row][col]) return;
    for (i = 0; i < MAX_BOMBS; i++) {
        if (gC->bombs[i].on && !queued[i] && gC->bombs[i].col == col &&
            gC->bombs[i].row == row) {
            queue[(*tail)++] = (unsigned char)i;
            queued[i] = (unsigned char)from;
        }
    }
}

/* List the pickup on a tile in a BLAST, if the blast destroys it: one lying
 * uncovered that the flames of its own crate have left.  A crate this chain
 * breaks is still standing while the chain is planned. */
static void PlanBurn(unsigned char *m, int col, int row)
{
    if (Round_Powerup(col, row) == PW_NONE || gC->flameT[row][col] ||
        gC->crumbleT[row][col])
        return;
    m[BLAST_HEAD + m[10]++] = (unsigned char)(row * MAP_COLS + col);
}

/* The BLAST for bomb `id`, adding the bombs it reaches to the queue: what
 * queued[] holds is the slot, from 1, whose bomb began it. */
static void PlanBlast(int id, unsigned char *m, unsigned char *queue,
                      unsigned char *queued, int *tail)
{
    const CBomb *b = &gC->bombs[id];
    int d, i, len;

    NetWire_PutU16(m, gC->round);
    m[2] = (unsigned char)id;
    m[3] = b->col;
    m[4] = b->row;
    m[5] = (unsigned char)(queued[id] - 1);
    m[10] = 0;
    PlanBurn(m, b->col, b->row);
    QueueAt(b->col, b->row, queued[id], queue, queued, tail);
    for (d = 0; d < 4; d++) {
        len = Round_Reach(b->col, b->row, d, b->range, b->pierce);
        m[6 + d] = (unsigned char)len;
        for (i = 1; i <= len; i++) {
            int c = b->col + kDC[d] * i, r = b->row + kDR[d] * i;

            PlanBurn(m, c, r);
            QueueAt(c, r, queued[id], queue, queued, tail);
        }
    }
}

/* Referee: blow up every bomb whose fuse ran out, and every bomb those
 * blasts reach. All rays are measured against the map as it was before the
 * chain, so a block stops every ray of the chain that hits it (unless the
 * bomb pierces). */
static void RefereeBlasts(void)
{
    unsigned char queue[MAX_BOMBS], queued[MAX_BOMBS];
    static unsigned char msg[MAX_BOMBS][BLAST_MAX];
    int head, tail = 0, i, n = Round_LiveBombs();

    for (i = 0; i < n; i++) {
        if (gC->bombs[gC->live[i]].fuse <= 0) queue[tail++] = gC->live[i];
    }
    if (!tail) return;
    memset(queued, 0, sizeof(queued));
    for (i = 0; i < tail; i++)
        queued[queue[i]] = (unsigned char)(queue[i] / BOMBS_PER_SLOT + 1);
    for (head = 0; head < tail; head++)
        PlanBlast(queue[head], msg[head], queue, queued, &tail);
    for (head = 0; head < tail; head++) {
        const unsigned char *m = msg[head];
        Round_Blast(m[2], m[3], m[4], m[5], m + 6);
        for (i = 0; i < m[10]; i++)
            Round_Burn(m[BLAST_HEAD + i] % MAP_COLS,
                       m[BLAST_HEAD + i] / MAP_COLS);
        Session_Send(0, MSG_BLAST, m, BLAST_HEAD + m[10]);
    }
}

/* ---- Power-ups ---- */

/* Of 100 crates: flame, bomb, speed, shield, pierce, kick.  Shields are
 * not rolled: every round hides the same small number (below). */
static const unsigned char kDrop[PW_KICK] = { 12, 12, 8, 0, 3, 4 };

/* Which crates hold this round's shields: one for a duel, two for more.
 * From the seed, the map and the roster, so every machine agrees. */
static void PlaceShields(void)
{
    static unsigned char crate[MAP_CELLS];  /* cells, in reading order */
    int i, c, r, players = 0, crates = 0, first, second;
    unsigned long h = (gC->seed * 2246822519UL) & 0xFFFFFFFFUL;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind != KIND_NONE) players++;
    }
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (Map_HasBlock(c, r))
                crate[crates++] = (unsigned char)(r * MAP_COLS + c);
        }
    }
    gC->shieldAt[0] = gC->shieldAt[1] = -1;
    if (!crates) return;
    first = (int)((h >> 16) % (unsigned long)crates);
    gC->shieldAt[0] = crate[first];
    if (players <= 2 || crates < 2) return;
    second = (first + 1 +
              (int)((h & 0xFFFF) % (unsigned long)(crates - 1))) % crates;
    gC->shieldAt[1] = crate[second];
}

/* Every machine works this out for itself, so keep to 32 bits throughout:
 * a long has 64 on some of them. */
static int RollPowerup(int col, int row)
{
    unsigned long h;
    int r, i;

    r = row * MAP_COLS + col;
    if (r == gC->shieldAt[0] || r == gC->shieldAt[1]) return PW_SHIELD;
    h = (gC->seed ^ ((unsigned long)(row * MAP_COLS + col + 1) *
                     2654435761UL)) & 0xFFFFFFFFUL;
    h = ((h ^ (h >> 15)) * 2246822519UL) & 0xFFFFFFFFUL;
    h = (h ^ (h >> 13)) & 0xFFFFFFFFUL;
    r = (int)((h >> 8) % 100);
    for (i = 0; i < (int)(sizeof(kDrop) / sizeof(kDrop[0])); i++) {
        r -= kDrop[i];
        if (r < 0) return PW_FLAME + i;
    }
    return PW_NONE;
}

/* What a crate hides, rolled once: 190 us on a Mac SE. */
static unsigned char Rolled(int col, int row)
{
    unsigned char *roll = &gC->roll[row * MAP_COLS + col];

    if (!*roll) *roll = (unsigned char)(RollPowerup(col, row) + 1);
    return *roll;
}

void Round_HidePowerups(void)
{
    int c, r;

    PlaceShields();
    memset(gC->drop, 0, sizeof(gC->drop));
    memset(gC->roll, 0, sizeof(gC->roll));
    /* all of them now: a chain opens a dozen crates in one frame */
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (Map_HasBlock(c, r)) Rolled(c, r);
        }
    }
}

/* What lies under a tile.  Every robot asks about every tile it searches.
 * drop[] knows only of tiles that were asked about, so of no crate's. */
static int PowerupAt(int col, int row)
{
    int cell = row * MAP_COLS + col;

    if (!gC->drop[cell])
        gC->drop[cell] = (unsigned char)(Map_HasBlock(col, row)
                                         ? Rolled(col, row) : PW_NONE + 1);
    return gC->drop[cell] - 1;
}

int Round_Powerup(int col, int row)
{
    if (!InMap(col, row) || gC->map.tiles[row][col] != TILE_FLOOR ||
        MASK_GET(gC->taken, row * MAP_COLS + col))
        return PW_NONE;
    return PowerupAt(col, row);
}

void Round_Burn(int col, int row)
{
    int type;

    if (MASK_GET(gC->taken, row * MAP_COLS + col)) return;
    type = PowerupAt(col, row);
    MASK_SET(gC->taken, row * MAP_COLS + col);
    gC->takenSeq++;
    if (type == PW_NONE) return;
    if (!(gC->events & (1 << EV_BURN))) gC->nBurnt = 0;
    if (gC->nBurnt < BURN_MAX) {
        gC->burnCell[gC->nBurnt] = (unsigned char)(row * MAP_COLS + col);
        gC->burnItem[gC->nBurnt++] = (unsigned char)type;
        EVENT(EV_BURN);
    }
}

/* One more of a counted power, up to its limit. */
static void Raise(unsigned char *v, int max)
{
    if (*v < max) (*v)++;
}

void Round_Grant(int slot, int col, int row, int shields)
{
    Actor *a = &gC->a[slot];
    int type = PowerupAt(col, row);

    /* a SYNC may have told me of this pickup already: count it once */
    if (MASK_GET(gC->taken, row * MAP_COLS + col)) type = PW_NONE;
    MASK_SET(gC->taken, row * MAP_COLS + col);
    gC->takenSeq++;
    if (type == PW_FLAME) Raise(&a->range, RANGE_MAX);
    else if (type == PW_BOMB) Raise(&a->bombsMax, BOMBS_MAX);
    else if (type == PW_SPEED) Raise(&a->speed, SPEED_MAX);
    else if (type == PW_PIERCE) a->pierce = 1;
    else if (type == PW_KICK) a->kick = 1;
    if (shields > a->shields) a->shields = (unsigned char)shields;
    if (type != PW_NONE) EVENT(EV_PICKUP);
}

int Round_RefGrant(int slot, int col, int row)
{
    unsigned char m[6];
    int shields;

    if (!gC->a[slot].alive || Round_Powerup(col, row) == PW_NONE) return 0;
    /* only the referee gives a shield: at most one unbroken one */
    shields = gC->a[slot].shields;
    if (PowerupAt(col, row) == PW_SHIELD && shields <= gC->a[slot].broken)
        shields = gC->a[slot].broken + 1;
    NetWire_PutU16(m, gC->round);
    m[2] = (unsigned char)slot;
    m[3] = (unsigned char)col;
    m[4] = (unsigned char)row;
    m[5] = (unsigned char)shields;
    Round_Grant(slot, col, row, shields);
    Session_Send(0, MSG_GRANT, m, 6);
    return 1;
}

static void Claim(int slot)
{
    Actor *a = &gC->a[slot];
    /* never negative, and 16 bits will do */
    short col = (short)((unsigned short)(a->x + UNIT / 2) / UNIT);
    short row = (short)((unsigned short)(a->y + UNIT / 2) / UNIT);
    short cell = (short)(row * MAP_COLS + col);

    if (gC->drop[cell] == PW_NONE + 1) return;      /* bare: nearly always */
    if (Round_Powerup(col, row) == PW_NONE) return;
    if (Session_IsReferee()) {
        Round_RefGrant(slot, col, row);
        return;
    }
    if (a->claimCell == cell && gC->now - a->claimAt < CLAIM_RETRY_TICKS)
        return;
    a->claimCell = cell;
    a->claimAt = gC->now;
    Session_Tell(gC->order[gC->refIdx], MSG_CLAIM, slot, col, row);
}

/* The last two or more in, a bit a slot: taken as each wall falls, which is
 * all it is read for, not each frame. */
static void NoteWhoIsIn(void)
{
    unsigned char in = 0;
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind != KIND_NONE && gC->a[i].alive)
            in |= (unsigned char)(1 << i);
    }
    if (in & (in - 1)) gC->lastIn = in;
}

/* ---- Sudden death ---- */

void Round_SetClosed(int n)
{
    int col, row, i;

    if (n > Map_CloseCount()) n = Map_CloseCount();
    if (gC->closed >= n) return;
    if (gC->closeFrom == CLOSE_UNSET) gC->closeFrom = 0;
    /* the alarm, for everyone who plays the round: a late joiner did not */
    if (!gC->closed && !gC->watching) EVENT(EV_HURRY);
    NoteWhoIsIn();
    gC->closeAt = gC->now;
    while (gC->closed < n) {
        Map_CloseCell(gC->closeFrom, gC->closed, &col, &row);
        gC->closed++;
        gC->map.tiles[row][col] = TILE_WALL;
        gC->tileSeq++;
        for (i = 0; i < MAX_BOMBS; i++) {
            if (gC->bombs[i].on && gC->bombs[i].col == col &&
                gC->bombs[i].row == row)
                Round_RemoveBomb(i);
        }
        gC->bombSeq++;
    }
}

static int NobodyPlaying(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_HUMAN && gC->a[i].alive) return 0;
    }
    return 1;
}

/* The most that may still be left before sudden death.  A person out of the
 * round brings it nearer, so that nobody sits long: a bot or one who has
 * left is not waiting.  With no person left to play it comes at once. */
static long ClockCap(void)
{
    int i;

    if (NobodyPlaying()) return CLOSE_WARN;
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        if (a->kind == KIND_HUMAN && !a->alive && !a->left) return OUT_TICKS;
    }
    return SUDDEN_DEATH_TICKS;
}

/* The middle field is left standing for a while, for those in it to settle the
 * round; so long on each map that the walls end less than a third of them. */
static int Rest(void)
{
    static const short kRest[MAP_COUNT] = CLOSE_RESTS;

    return kRest[gC->mMap % MAP_COUNT];
}

/* From the last wall to the next. */
static int ClosePause(void)
{
    if (!gC->closed) return CLOSE_WARN;
    return gC->closed == Map_CloseField() ? Rest() : CLOSE_TICKS;
}

/* With only bots in it the rest is cut to what marks the next wall. */
static void CutRest(void)
{
    long cut;

    if (gC->closed != Map_CloseField() || !NobodyPlaying()) return;
    cut = gC->now - (Rest() - CLOSE_WARN);
    if (gC->closeAt - cut > 0) gC->closeAt = cut;
}

int Round_ClosingIn(int n)
{
    int left = ClosePause() - (int)(gC->now - gC->closeAt);

    return (left > 0 ? left : 0) + n * CLOSE_TICKS;
}

/* Round_ClosingAt goes by the walls this machine knows of, so a machine that
 * lags marks a tile already gone, never one beyond the next few. */
int Round_ClosingAt(int n, short *col, short *row)
{
    int c, r, i = gC->closed + n, field = Map_CloseField();

    if (gC->closeFrom == CLOSE_UNSET || gC->phase != PHASE_PLAY ||
        i >= Map_CloseCount())
        return 0;
    if (gC->closed <= field && i >= field &&
        (gC->closed < field || Round_ClosingIn(0) > CLOSE_WARN))
        return 0;
    Map_CloseCell(gC->closeFrom, i, &c, &r);
    if (gC->map.tiles[r][c] == TILE_WALL) return 0;    /* a pillar */
    *col = (short)c;
    *row = (short)r;
    return 1;
}

/* Which corner the walls start from and which way round, drawn from the seed:
 * never one that as many stand near as near any other, unless all are alike. */
static int DrawCorner(void)
{
    unsigned long h = (((gC->seed ^ (gC->round * 2654435761UL)) *
                        2246822519UL) & 0xFFFFFFFFUL) >> 16;
    int in[4] = { 0, 0, 0, 0 }, fit[4], i, most = 0, n = 0;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        int corner = (a->x >= MAP_COLS / 2 * UNIT) +
                     2 * (a->y >= MAP_ROWS / 2 * UNIT);

        if (a->kind != KIND_NONE && a->alive && ++in[corner] > most)
            most = in[corner];
    }
    for (i = 0; i < 4; i++) {
        if (in[i] < most) fit[n++] = i;
    }
    if (!n) return (int)(h % CLOSE_WAYS);
    return fit[(h >> 1) % (unsigned long)n] + (h & 1 ? 4 : 0);
}

/* ---- Round ---- */

/* Three leave a corner empty, and who sits where beside it matters: all
 * the places are drawn each round, the same on every machine. */
int Round_Place(int slot)
{
    unsigned long h = (((gC->seed ^ (gC->round * 2246822519UL)) *
                        2654435761UL) & 0xFFFFFFFFUL) >> 16;
    int left[MAX_PLAYERS] = { 0, 1, 2, 3 };
    int i, j, k, n = 0;

    for (i = 0; i < MAX_PLAYERS; i++) n += gC->a[i].kind != KIND_NONE;
    if (n != 3) return slot;
    for (i = 0; ; i++, h /= (unsigned long)(MAX_PLAYERS + 1 - i)) {
        k = (int)(h % (unsigned long)(MAX_PLAYERS - i));
        if (i == slot) return left[k];
        for (j = k; j < MAX_PLAYERS - 1; j++) left[j] = left[j + 1];
    }
}

void Round_Setup(void)
{
    int i;

    TileMap_Load(gC->mMap, gC->seed);
    memset(gC->bombs, 0, sizeof(gC->bombs));
    memset(gC->told, 0, sizeof(gC->told));
    memset(gC->blownAt, 0, sizeof(gC->blownAt));
    memset(gC->bombGrid, 0, sizeof(gC->bombGrid));
    memset(gC->flameT, 0, sizeof(gC->flameT));
    memset(gC->crumbleT, 0, sizeof(gC->crumbleT));
    gC->lit = 0;
    gC->nBurnt = 0;
    memset(gC->taken, 0, sizeof(gC->taken));
    gC->takenSeq++;
    memset(gC->spark, 0, sizeof(gC->spark));
    memset(gC->shove, 0, sizeof(gC->shove));
    gC->closed = 0;
    gC->closeFrom = CLOSE_UNSET;
    gC->lastIn = 0;
    gC->counted = 0;
    memset(gC->knocks, 0, sizeof(gC->knocks));
    memset(gC->crates, 0, sizeof(gC->crates));
    memset(gC->by, CAUGHT_NONE, sizeof(gC->by));
    memset(gC->chain, CAUGHT_NONE, sizeof(gC->chain));
    gC->bombSeq = 0;
    gC->liveOk = 0;
    Round_HidePowerups();
    for (i = 0; i < MAX_PLAYERS; i++) {
        Actor *a = &gC->a[i];
        short place = (short)Round_Place(i);

        a->alive = (unsigned char)(a->kind != KIND_NONE);
        a->left = 0;
        a->facing = DIR_DOWN;
        a->moving = 0;
        a->range = (unsigned char)(1 + (gC->ahead[i] > 0));
        a->bombsMax = (unsigned char)(1 + (gC->ahead[i] > 1));
        a->speed = 0;
        a->nextBomb = 0;
        a->pierce = a->kick = 0;
        a->shields = a->broken = 0;
        a->safeT = 0;
        a->x = a->tx = (short)(TileMap_GetSpawnCol(place) * UNIT);
        a->y = a->ty = (short)(TileMap_GetSpawnRow(place) * UNIT);
        a->accum = 0;
        a->deathT = 0;
        a->animT = 0;
        a->claimCell = -1;
        a->kickAt = gC->now - KICK_RETRY_TICKS;
        a->sentX = -1;
        a->sentY = -1;
        a->sentFacing = 0;
        a->walks = 0;
        a->tauntAt = 0;
    }
    Bot_Reset();
}

/* The next wall, and not at all once the round is decided. */
static void RefereeClose(void)
{
    if (gC->settleAt != 0 ||
        gC->now - gC->playStart < SUDDEN_DEATH_TICKS - CLOSE_WARN)
        return;
    if (gC->closeFrom == CLOSE_UNSET) {
        gC->closeFrom = (unsigned char)DrawCorner();
        gC->closeAt = gC->now;
    } else {
        if (gC->closed >= Map_CloseCount() ||
            gC->now - gC->closeAt < ClosePause())
            return;
        Round_SetClosed(gC->closed + 1);
    }
    Session_SendSync(0);
}

/* A wall takes a whole tile, so it can take the last ones together, and
 * neither was first.  Who knocked out more goes ahead, then who broke more
 * crates, then lots, which only the referee draws. */
static unsigned char Walled(void)
{
    unsigned char in = 0;
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        if ((gC->lastIn & (1 << i)) && !a->alive && !a->left &&
            gC->map.tiles[(a->y + UNIT / 2) / UNIT]
                         [(a->x + UNIT / 2) / UNIT] == TILE_WALL)
            in |= (unsigned char)(1 << i);
    }
    return in;
}

static unsigned short Merit(int slot)
{
    return (unsigned short)((gC->knocks[slot] << 8) | gC->crates[slot]);
}

/* A draw stands if the last ones did not go under walls. */
static int WalledTogether(void)
{
    unsigned char walled = Walled(), best[MAX_PLAYERS];
    unsigned short top = 0;
    int i, n = 0;

    if (!(walled & (walled - 1))) return WINNER_DRAW;
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (!(walled & (1 << i)) || (n && Merit(i) < top)) continue;
        if (Merit(i) > top) n = 0;
        top = Merit(i);
        best[n++] = (unsigned char)i;
    }
    i = (int)((((gC->seed ^ (gC->round * 2654435761UL)) & 0xFFFFFFFFUL)
               >> 16) % (unsigned long)n);
    return best[i];
}

unsigned short Round_Rival(int winner)
{
    unsigned char others;
    unsigned short top = 0;
    int i;

    if (winner < 0 || winner >= MAX_PLAYERS) return 0;
    others = (unsigned char)(Walled() & ~(1 << winner));
    for (i = 0; i < MAX_PLAYERS; i++) {
        if ((others & (1 << i)) && Merit(i) > top) top = Merit(i);
    }
    return top;
}

/* The slot the figure above is of, or -1. */
int Round_RivalSlot(int winner)
{
    unsigned short top = Round_Rival(winner);
    int i;

    for (i = 0; top && i < MAX_PLAYERS; i++) {
        if (i != winner && (Walled() & (1 << i)) && Merit(i) == top) return i;
    }
    return -1;
}

/* What put the winner of a round ahead of those walled in with it, for any
 * machine to say: the winner is told, the counts it has itself. */
int Round_Why(int winner)
{
    unsigned short top;

    if (winner < 0 || winner >= MAX_PLAYERS || gC->a[winner].alive ||
        !(Walled() & ~(1 << winner)))
        return WHY_NONE;
    top = Round_Rival(winner);
    if (gC->knocks[winner] > top >> 8) return WHY_KNOCKS;
    return Merit(winner) > top ? WHY_CRATES : WHY_LOT;
}

int Round_Decided(void)
{
    int last;

    return gC->settleAt != 0 || SidesIn(&last) < 2;
}

static void RefereeResult(void)
{
    int last = WINNER_DRAW;
    int n = SidesIn(&last);
    long from;

    if (n > 1) {
        gC->settleAt = 0;
        /* Each one out brings sudden death nearer, so nobody sits long.
         * With no person left to play it comes at once and runs fast.  The
         * others take the referee's clock. */
        /* looked at twice a second: an SE has no time for every frame */
        if (gC->now - gC->rushLook < 0) return;
        gC->rushLook = gC->now + 30;
        /* never back: a clock already further on is left alone */
        from = gC->now - (SUDDEN_DEATH_TICKS - ClockCap());
        if (from - gC->playStart < 0) {
            gC->playStart = from;
            Session_SendSync(0);
        }
        return;
    }
    /* wait for reports from everyone a last blast may have caught */
    if (gC->settleAt == 0) gC->settleAt = gC->now + ROUND_SETTLE_TICKS;
    else if (gC->now - gC->settleAt >= 0)
        Session_EndRound(n == 1 ? last : WalledTogether());
}

/* Whether any of the row still burns or crumbles. */
static int FadeRow(unsigned char *flame, unsigned char *crumble, short dt)
{
    unsigned char left = 0;
    short four, i;

    for (four = ROW_BYTES / 4; four > 0; four--, flame += 4, crumble += 4) {
        if (!ANY4(flame) && !ANY4(crumble)) continue;   /* nearly always */
        for (i = 0; i < 4; i++) {
            /* one lit since the last frame is seen at least once */
            if (flame[i]) {
                flame[i] = (unsigned char)(flame[i] > dt ? flame[i] - dt :
                                           flame[i] == FLAME_TICKS);
                if (!flame[i]) gC->dangerKind = 0;      /* bots look again */
            }
            if (crumble[i])
                crumble[i] = (unsigned char)(crumble[i] > dt ? crumble[i] - dt :
                                             crumble[i] == CRUMBLE_TICKS);
            left |= (unsigned char)(flame[i] | crumble[i]);
        }
    }
    return left != 0;
}

/* Flames and crumbling blocks: only shown, and only counted down. */
static void FadeTimers(short dt)
{
    unsigned short rows = gC->lit, bit = 1, still = 0;
    int r;

    for (r = 0; rows; r++, rows >>= 1, bit <<= 1) {
        if ((rows & 1) && FadeRow(gC->flameT[r], gC->crumbleT[r], dt)) still |= bit;
    }
    gC->lit = still;
}

#define BOT_STEP_TICKS 2
#define BOT_STEPS_MAX  3   /* however long the frame was */

/* One step of an actor's own intent. */
static void Act(int slot, short dt, int dx, int dy, int bomb)
{
    Move(&gC->a[slot], dx, dy, dt);
    if (bomb) TryPlaceBomb(slot);
}

/* A bot decides where to go more than once in a long frame: a slow machine
 * would otherwise lose a frame at every tile and walk into its own bombs.
 * The number of steps is capped, so a long frame costs no more than a
 * middling one; all bots share one look for a bomb to drop (bot.c). */
static void BotControl(int slot, short dt)
{
    signed char dx, dy;
    unsigned char bomb;
    short s;
    int n = (dt + BOT_STEP_TICKS - 1) / BOT_STEP_TICKS;

    if (n > BOT_STEPS_MAX) n = BOT_STEPS_MAX;
    for (; n > 0; n--) {
        /* dt / n, rounded up: n is 3 at most, and a divide is slow */
        s = n == 1 ? dt : n == 2 ? (short)((dt + 1) >> 1) :
            (short)((unsigned short)(dt + 2) / 3);
        dt = (short)(dt - s);
        PROF_BEGIN(PROF_BOTS);
        Bot_Think(slot, s, &dx, &dy, &bomb);
        PROF_END(PROF_BOTS);
        Act(slot, s, dx, dy, bomb);
    }
}

/* An actor of this machine during play: ask its brain, then act. */
static void Control(int slot, short dt)
{
    const Actor *a = &gC->a[slot];

    if (a->kind == KIND_BOT || gC->autopilot) {
        BotControl(slot, dt);
    } else {
        Act(slot, dt, gC->inDx[a->localIdx & 1], gC->inDy[a->localIdx & 1],
            gC->inBomb[a->localIdx & 1]);
    }
    Claim(slot);
}

/* A long frame, walked in slices: nothing is stepped over, a flame crossed
 * burns, a pickup passed is taken and a bot can turn where it meant to.  The
 * flames are still as the frame found them (FadeTimers comes after).  A bot
 * thinks once, however long the frame; the slices only follow its path. */
static void LongControl(int slot, short dt)
{
    Actor *a = &gC->a[slot];
    int bot = a->kind == KIND_BOT || gC->autopilot;
    signed char dx = 0, dy = 0;
    unsigned char bomb = 0;
    short done = 0, s;

    if (InFlame(a, 0)) Burn(slot); /* one that came over the network */
    if (bot) {
        PROF_BEGIN(PROF_BOTS);
        Bot_Replan(slot, dt);
        PROF_END(PROF_BOTS);
    }
    while (a->alive && done < dt) {
        s = (short)(dt - done > SLICE_TICKS ? SLICE_TICKS : dt - done);
        if (bot) {
            PROF_BEGIN(PROF_BOTS);
            Bot_Steer(slot, s, &dx, &dy, &bomb);
            PROF_END(PROF_BOTS);
        } else {
            dx = gC->inDx[a->localIdx & 1];
            dy = gC->inDy[a->localIdx & 1];
            /* dropped where the player last saw themselves */
            bomb = (unsigned char)(done == 0 && gC->inBomb[a->localIdx & 1]);
        }
        done = (short)(done + s);
        a->safeT = (short)(a->safeT > s ? a->safeT - s : 0);
        Act(slot, s, dx, dy, bomb);
        /* start looking for the way out now, not a long frame later */
        if (bot && bomb) Bot_Replan(slot, 0);
        if (InFlame(a, done)) Burn(slot);
        if (a->alive) Claim(slot);
    }
}

/* A place along the field, kept on it. */
static short OnField(int at, int tiles)
{
    int last = (tiles - 1) * UNIT;

    return (short)(at < 0 ? 0 : at > last ? last : at);
}

/* Another machine's player walks on the way it was going, by the rules of
 * its own machine, until the next news of it or for GUESS_TICKS. */
static void WalkOn(Actor *a, short dt)
{
    static Actor ghost;         /* what Move needs, at the target */
    short x = a->tx, y = a->ty;

    if (!a->walks || a->unheard >= GUESS_TICKS) return;
    a->unheard = (short)(a->unheard + dt);
    ghost.x = x;
    ghost.y = y;
    ghost.speed = a->speed;
    ghost.accum = a->accum;
    Move(&ghost, a->facing == DIR_LEFT ? -1 : a->facing == DIR_RIGHT,
         a->facing == DIR_UP ? -1 : a->facing == DIR_DOWN, dt);
    a->accum = ghost.accum;
    /* nobody walks off the field, but a machine may say that its player stands
     * in the rim */
    a->tx = OnField(ghost.x, MAP_COLS);
    a->ty = OnField(ghost.y, MAP_ROWS);
    /* what is shown goes along: only the error is left to make good */
    a->x = OnField(a->x + a->tx - x, MAP_COLS);
    a->y = OnField(a->y + a->ty - y, MAP_ROWS);
}

/* A player of another machine.  One shown too far ahead waits for the truth
 * to catch up: a step back would look wrong. */
static void Show(Actor *a, short dt, int playing)
{
    short x = a->x, y = a->y;
    int apart;

    if (playing) WalkOn(a, dt);
    Interpolate(a, dt, INTERP);
    if (!a->walks) return;
    a->moving = 1;
    apart = Apart(a->x, x) + Apart(a->y, y);
    if (apart > UNIT / 2) return;
    if (a->facing == DIR_LEFT ? a->x > x : a->facing == DIR_RIGHT && a->x < x)
        a->x = x;
    if (a->facing == DIR_UP ? a->y > y : a->facing == DIR_DOWN && a->y < y)
        a->y = y;
}

static void SparkTick(int slot, short dt, int mine)
{
    int k = gC->a[slot].localIdx & 1;

    if (!mine) Spark_Follow(slot, dt);
    else Spark_Tick(slot, dt, gC->inDx[k], gC->inDy[k], gC->inBomb[k]);
}

static void ActorTick(int slot, short dt, int playing, int mine)
{
    Actor *a = &gC->a[slot];
    int sliced;

    if (a->kind == KIND_NONE) return;
    if (a->deathT > 0) a->deathT = (short)(a->deathT > dt ? a->deathT - dt : 0);
    sliced = mine && playing && a->alive && dt > LONG_STEP;
    /* a sliced walk counts the shield's safe time down as it goes */
    if (!sliced && a->safeT > 0)
        a->safeT = (short)(a->safeT > dt ? a->safeT - dt : 0);
    if (!a->alive) {
        if (Spark_On(slot)) SparkTick(slot, dt, mine);
        return;
    }
    if (!mine) {
        Show(a, dt, playing);
        return;
    }
    if (sliced) LongControl(slot, dt);
    else if (playing) Control(slot, dt);
}

static void BurnFuses(short dt, int playing)
{
    int i, k, n = Round_LiveBombs();

    for (k = 0; k < n; k++) {
        CBomb *b;

        i = gC->live[k];
        b = &gC->bombs[i];
        b->slideT = (short)(b->slideT > dt ? b->slideT - dt : 0);
        if (b->fuse > 0) b->fuse = (short)(b->fuse - dt);
        else if (playing) {
            b->late = (short)(b->late + dt);
            /* its BLAST is never coming: drop it */
            if (b->late > GHOST_BOMB_TICKS) Round_RemoveBomb(i);
        }
    }
}

static void CheckDeaths(const unsigned char *mine)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind != KIND_NONE && mine[i]) CheckDeath(i);
    }
}

/* Does a bomb go off in this tick?  Then a slow Mac has enough to do, and its
 * robots think in the next. */
static int BlastDue(short dt)
{
    int k;

    for (k = Round_LiveBombs() - 1; k >= 0; k--)
        if (gC->bombs[gC->live[k]].fuse <= dt) return 1;
    return 0;
}

void Round_Tick(short dt)
{
    int i;
    int playing = gC->phase == PHASE_PLAY;
    int referee = Session_IsReferee();
    int longStep = dt > LONG_STEP;
    unsigned char mine[MAX_PLAYERS];    /* nobody changes hands in a tick */

    if (!longStep) FadeTimers(dt);
    gC->botLooked = gC->dangerOk = 0;
    Session_Mine(mine);
    /* who moves first has the better of a tie: each tick another seat, and
     * half the time the other way round, so that any two are even */
    gC->turns++;
    for (i = 0; i < MAX_PLAYERS; i++) {
        int slot = (gC->turns + (gC->turns & 4 ? -i : i)) & (MAX_PLAYERS - 1);

        ActorTick(slot, dt, playing, mine[slot]);
    }
    Session_SendPositions(mine);
    if (longStep) FadeTimers(dt);
    PROF_BEGIN(PROF_BOTS);
    if (playing && !(gC->myClass == 0 && BlastDue(dt))) Bot_Plan();
    PROF_END(PROF_BOTS);
    if (playing || gC->phase == PHASE_SCORE) BurnFuses(dt, playing);
    if (!playing) return;

    CutRest();
    if (referee) {
        RefereeClose();
        RefereeBlasts();
        Spark_RefTick(dt);
    }
    CheckDeaths(mine);
    if (referee) RefereeResult();
}
