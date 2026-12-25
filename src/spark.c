/*
 * spark.c -- The sparks of those who are out, and their crates: see spark.h.
 */
#include "core.h"
#include "spark.h"

#define RIM_LONG  (RIM_CELLS * UNIT)
#define RIM_RIGHT (MAP_COLS - 1)                /* place of each corner */
#define RIM_BELOW (RIM_RIGHT + MAP_ROWS - 1)
#define RIM_LEFT  (RIM_BELOW + MAP_COLS - 1)

int Spark_On(int slot)
{
    const Actor *a = &gC->a[slot];

    return a->kind == KIND_HUMAN && !a->alive && !a->left &&
           gC->phase == PHASE_PLAY;
}

void Spark_RimCell(int pos, short *col, short *row)
{
    int c = 0, r = 0;

    if (pos < RIM_RIGHT) {
        c = pos;
    } else if (pos < RIM_BELOW) {
        c = MAP_COLS - 1;
        r = pos - RIM_RIGHT;
    } else if (pos < RIM_LEFT) {
        c = RIM_LEFT - pos;
        r = MAP_ROWS - 1;
    } else {
        r = RIM_CELLS - pos;
    }
    *col = (short)c;
    *row = (short)r;
}

int Spark_Nearest(int col, int row)
{
    int right = MAP_COLS - 1 - col, below = MAP_ROWS - 1 - row;

    if (row <= below && row <= col && row <= right) return col;
    if (right <= col && right <= below) return RIM_RIGHT + row;
    if (below <= col) return RIM_LEFT - col;
    return (RIM_CELLS - row) % RIM_CELLS;
}

void Spark_Begin(int slot)
{
    const Actor *a = &gC->a[slot];
    Spark *s = &gC->spark[slot];

    s->at = s->to = (short)(Spark_Nearest((a->x + UNIT / 2) / UNIT,
                                          (a->y + UNIT / 2) / UNIT) * UNIT);
    s->cool = SHOVE_FIRST;
}

/* The place it is nearest to. */
static int Place(const Spark *s)
{
    return (s->at + UNIT / 2) / UNIT % RIM_CELLS;
}

/* Clockwise (1), back (-1), or neither: the keys mean what they say on the
 * side the spark is on, and at a corner those of both sides count. */
static int Way(int place, int dx, int dy)
{
    short c, r;

    Spark_RimCell(place, &c, &r);
    if (dx && (r == 0 || r == MAP_ROWS - 1)) return r == 0 ? dx : -dx;
    if (dy && (c == 0 || c == MAP_COLS - 1)) return c == 0 ? -dy : dy;
    return 0;
}

/* The tile a crate from this place comes to rest on: the first, going in,
 * that is no wall.  At first that is on the lane beside the rim; as the walls
 * come in it is ever further, so that a spark has something to do till the
 * end.  -1 from a corner, or if all are walls. */
static int Beside(int place)
{
    short c, r, dc, dr, in;

    Spark_RimCell(place, &c, &r);
    dc = (short)((c == 0) - (c == MAP_COLS - 1));
    dr = (short)((r == 0) - (r == MAP_ROWS - 1));
    if (dc && dr) return -1;
    for (in = 0; in < SPARK_RINGS; in++) {
        c = (short)(c + dc);
        r = (short)(r + dr);
        if (gC->map.tiles[r][c] != TILE_WALL) return r * MAP_COLS + c;
    }
    return -1;
}

int Spark_Lands(int c, int r)
{
    int in = SPARK_RINGS;

    return c >= 1 && r >= 1 && c <= MAP_COLS - 2 && r <= MAP_ROWS - 2 &&
           (c <= in || r <= in || c >= MAP_COLS - 1 - in ||
            r >= MAP_ROWS - 1 - in);
}

int Spark_Reaches(int cell)
{
    int c = cell % MAP_COLS, r = cell / MAP_COLS;

    /* from above, the right, below, the left */
    return cell >= 0 && cell < MAP_COLS * MAP_ROWS &&
           (Beside(c) == cell || Beside(RIM_RIGHT + r) == cell ||
            Beside(RIM_LEFT - c) == cell ||
            Beside((RIM_CELLS - r) % RIM_CELLS) == cell);
}

/* Is there room on this tile for a crate, and none on its way there? */
static int Free(int cell)
{
    int c = cell % MAP_COLS, r = cell / MAP_COLS, i;

    if (gC->map.tiles[r][c] != TILE_FLOOR || gC->bombGrid[r][c] ||
        gC->flameT[r][c] || Round_Powerup(c, r) != PW_NONE)
        return 0;
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->shove[i].mark > 0 && gC->shove[i].cell == cell) return 0;
    }
    return 1;
}

static void Push(int slot)
{
    Spark *s = &gC->spark[slot];
    int cell = Beside(Place(s));

    if (s->cool > 0 || cell < 0 || !Free(cell)) return;
    if (Session_IsReferee()) {
        Spark_RefShove(slot, cell);
        return;
    }
    s->cool = SHOVE_ASK_TICKS;
    Session_Tell(gC->order[gC->refIdx], MSG_SHOVE, slot, cell, SHOVE_ASK);
}

static short Less(short v, short dt)
{
    return (short)(v > dt ? v - dt : 0);
}

/* `by` units along the rim, clockwise if above 0. */
static void Along(Spark *s, int by)
{
    s->at = (short)((s->at + by + RIM_LONG) % RIM_LONG);
}

/* From one place to another, the shorter way. */
static int Short(int from, int to)
{
    int d = (to - from + RIM_LONG) % RIM_LONG;

    return d > RIM_LONG / 2 ? d - RIM_LONG : d;
}

static int Within(int v, int most)
{
    return v > most ? most : v < -most ? -most : v;
}

void Spark_Tick(int slot, short dt, int dx, int dy, int push)
{
    Spark *s = &gC->spark[slot];
    int step = dt * (UNIT / SPARK_TICKS), way = Way(Place(s), dx, dy);

    s->cool = Less(s->cool, dt);
    if (step > UNIT) step = UNIT;
    /* let go, it comes to rest on a tile */
    if (way) Along(s, way * step);
    else Along(s, Within(Short(s->at, Place(s) * UNIT), step));
    if (push) Push(slot);
}

/* Another machine's: towards where that says it is, a little faster than it
 * runs, or there at once if it is far. */
void Spark_Follow(int slot, short dt)
{
    Spark *s = &gC->spark[slot];
    int d = Short(s->at, s->to), step = dt * (UNIT / SPARK_TICKS) * 5 / 4;

    s->cool = Less(s->cool, dt);
    Along(s, d > 3 * UNIT || d < -3 * UNIT ? d : Within(d, step));
}

/* ---- Crates ---- */

static void Tell(int slot, int cell, int what)
{
    Spark_Shove(slot, cell, what);
    Session_Tell(0, MSG_SHOVE, slot, cell, what);
}

void Spark_RefShove(int slot, int cell)
{
    if (!Spark_On(slot) || gC->spark[slot].cool > 0 || gC->settleAt ||
        !Spark_Reaches(cell) || !Free(cell))
        return;
    Tell(slot, cell, SHOVE_COMES);
}

void Spark_RefTick(short dt)
{
    int i, cell;

    for (i = 0; i < MAX_PLAYERS; i++) {
        Shove *v = &gC->shove[i];

        if (v->mark <= 0) continue;
        v->mark = (short)(v->mark - dt);
        if (v->mark > 0) continue;
        v->mark = 0;                    /* not in the way of itself */
        cell = v->cell;
        Tell(i, cell, Free(cell) && !Round_Occupied(cell % MAP_COLS,
                                                    cell / MAP_COLS, -1)
                          ? SHOVE_LANDS : SHOVE_LOST);
    }
}

void Spark_Shove(int slot, int cell, int what)
{
    Shove *v = &gC->shove[slot];

    /* the referee's walls may be ahead of ours, or behind: inside will do */
    if (!Spark_Lands(cell % MAP_COLS, cell / MAP_COLS)) return;
    v->cell = (short)cell;
    v->mark = (short)(what == SHOVE_COMES ? SHOVE_MARK : 0);
    if (what == SHOVE_COMES) {
        gC->spark[slot].cool = SHOVE_WAIT;
        EVENT(EV_SHOVE);
    } else if (what == SHOVE_LANDS) {
        Round_Lay(cell % MAP_COLS, cell / MAP_COLS);
        EVENT(EV_LAND);
    } else {
        gC->spark[slot].cool = SHOVE_AGAIN;
    }
}
