/*
 * bot.c -- Computer players. Run on the machine that owns the actor (bots:
 * the referee) and produce the same intent a keyboard would.
 *
 * One breadth-first search is in progress at a time and Bot_Plan expands at
 * most NODES_PER_SLICE tiles of it per frame, so the cost per frame is flat
 * however many bots there are.
 *
 * A 68000 referee gets less: smaller slices, and in any frame only one of
 * the expensive things (a new search, a look for a bomb to drop, a slice).
 * Its robots think a little later; running from a bomb is not rationed.
 */
#include "core.h"
#include "tilemap.h"
#include <stddef.h>
#include <string.h>

#define NODES_PER_SLICE 40
#define ENOUGH_NODES    90
#define SLOW_NODES      12    /* a slice, on a 68000 ... */
#define SLOW_ENOUGH     36    /* ... where a search also settles sooner */
#define SLOW_MOST       96    /* ... and never looks further than this */
#define ESCAPE_DEPTH    8
#define MARGIN          20    /* ticks to spare when crossing a blast */
#define CLOSE_LOOK      8     /* walls of sudden death to beware of */
#define NO_CELL         0xFF
#define PRESS_TICKS     2700  /* this far into a round, or ... */
#define PRESS_CRATES    30    /* ... with this few crates left, bots press */
#define PRESS_REACH     2     /* a pressing bot bombs a rival this near */
#define PRESS_DIG       3     /* pressing: digging towards them */
#define PRESS_PULL      3     /* ... and walking to them */

/* A hard robot: what a bomb that shuts a rival in is worth to it, the ways out
 * it wants for itself beside one, and how near that is. */
#define TRAP_WORTH 20
#define TRAP_WAYS 2
#define TRAP_NEAR 4
#define HASTY 7          /* a Danger() mark: under 24 ticks to go */
#define RASH 12          /* a Danger() mark: under 44 ticks to go */
static const short kReact[3] = { 27, 18, 5 };

/* Column and row of a cell, looked up: a 68000 has no 32-bit divide, and
 * the searches ask for these all the time.  Filled by Bot_Reset. */
static unsigned char sCol[MAP_CELLS], sRow[MAP_CELLS];
static short sTile[MAP_CELLS];          /* its place in gC->map.tiles */
static const short kStep[4] = { -MAP_COLS, MAP_COLS, -1, 1 };  /* up, down, left, right */

static const short kTileStep[4] = { -MAX_GRID_COLS, MAX_GRID_COLS, -1, 1 };

static void CellTables(void)
{
    int c, r, n = 0;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++, n++) {
            sCol[n] = (unsigned char)c;
            sRow[n] = (unsigned char)r;
            sTile[n] = (short)(r * MAX_GRID_COLS + c);
        }
    }
}

static int Rand(int n)
{
    gC->rng = (gC->rng * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
    /* both fit 16 bits: one hardware divide */
    return (unsigned short)((unsigned short)(gC->rng >> 16) %
                            (unsigned short)n);
}

static int Level(void)
{
    return gC->mBotLevel > 2 ? 2 : gC->mBotLevel;
}

/* Is the machine playing these bots an SE or Plus (platform speed class)? */
static int Slow(void)
{
    return gC->myClass == 0;
}

static int Cell(const Actor *a)
{
    /* never negative, and 16 bits will do */
    unsigned short col = (unsigned short)(a->x + UNIT / 2) / UNIT;
    unsigned short row = (unsigned short)(a->y + UNIT / 2) / UNIT;

    return (short)(row * MAP_COLS + col);
}

void Bot_Reset(void)
{
    CellTables();
    memset(gC->bot, 0, sizeof(gC->bot));
    gC->pressing = gC->dangerOk = gC->dangerKind = 0;
    gC->farmSeq = (unsigned short)(gC->tileSeq - 1);
    gC->plan.slot = -1;
}

/* Ticks (as fuse/4 + 1) until flame reaches a tile: keep the soonest. */
static void Mark(unsigned char *d, int cell, int t)
{
    if (!d[cell] || t < d[cell]) d[cell] = (unsigned char)t;
}

static void Arms(const CBomb *b, unsigned char *arm)
{
    Round_Arms(b->col, b->row, b->range, b->pierce, arm);
}

/* Mark for the tiles a blast crosses: t is at least 1, so one compare of
 * bytes finds both a later mark and a tile without one, whose 0 wraps. */
#define SOONER(at, t) \
    do { \
        if ((unsigned char)(*(at) - 1) >= (t)) *(at) = (t); \
    } while (0)

/* arm: from Arms(). Four arms written out: it runs for every bomb.
 * NOLINTNEXTLINE(readability-function-cognitive-complexity) */
static void MarkBlast(unsigned char *d, int cell, const unsigned char *arm,
                      int t)
{
    unsigned char *at, *origin = d + (short)cell;
    unsigned char when = (unsigned char)t;
    short i;

    SOONER(origin, when);
    for (i = arm[0], at = origin; i > 0; i--) {
        at -= MAP_COLS;
        SOONER(at, when);
    }
    for (i = arm[1], at = origin; i > 0; i--) {
        at += MAP_COLS;
        SOONER(at, when);
    }
    for (i = arm[2], at = origin; i > 0; i--) {
        at--;
        SOONER(at, when);
    }
    for (i = arm[3], at = origin; i > 0; i--) {
        at++;
        SOONER(at, when);
    }
}

/* Where the blasts reach changes only with the bombs and the tiles, their
 * timing every frame: the first is kept. Returns how many bombs are live. */
static short KeepArms(void)
{
    short k, n = Round_LiveBombs();

    if (gC->armBombs == gC->bombSeq && gC->armTiles == gC->tileSeq) return n;
    for (k = 0; k < n; k++)
        Arms(&gC->bombs[gC->live[k]], gC->arm[gC->live[k]]);
    gC->armBombs = gC->bombSeq;
    gC->armTiles = gC->tileSeq;
    return n;
}

/* Flames already there. */
static void MarkFlames(unsigned char *d)
{
    const unsigned char *flame = &gC->flameT[0][0];
    unsigned short rows = gC->lit;
    short i;

    for (; rows; rows >>= 1) {
        if (!(rows & 1)) {
            flame += ROW_BYTES;
            d += MAP_COLS;
            continue;
        }
        for (i = 0; i < MAP_COLS; i++)
            if (flame[i]) d[i] = 1;
        flame += ROW_BYTES;
        d += MAP_COLS;
    }
}

/* A live bomb as Danger() needs it. */
typedef struct {
    const unsigned char *arm;
    short cell, t;              /* t: what to mark its blast with */
} Fused;

static unsigned char Due(short fuse)
{
    return (unsigned char)(fuse > 0 ? ((unsigned short)fuse >> 2) + 1 : 1);
}

/* Each of the n live bombs, with its f->t. */
static void MarkBombs(unsigned char *d, Fused *f, short n)
{
    const unsigned char *live = gC->live;
    short k;

    for (k = n; k > 0; k--, f++) {
        short i = *live++;
        const CBomb *b = &gC->bombs[i];

        f->arm = gC->arm[i];
        f->cell = (short)(b->row * MAP_COLS + b->col);
        MarkBlast(d, f->cell, f->arm, f->t);
    }
}

/* Chains: a bomb in a sooner blast goes off with it. */
static void MarkChains(unsigned char *d, const Fused *all, short n)
{
    const Fused *f;
    short k, pass, changed = 1;

    for (pass = 3; changed && pass > 0; pass--) {
        changed = 0;
        for (k = n, f = all; k > 0; k--, f++) {
            if (d[f->cell] >= f->t) continue;
            MarkBlast(d, f->cell, f->arm, d[f->cell]);
            changed = 1;
        }
    }
}

/* Sudden death: the next walls to fall. */
static void MarkClosing(unsigned char *d)
{
    short i, c, r;

    for (i = 0; i < CLOSE_LOOK; i++) {
        if (Round_ClosingAt(i, &c, &r))
            Mark(d, r * MAP_COLS + c, Round_ClosingIn(i) / 4 + 1);
    }
}

/* Every cell set to v, the array at an even address. The library's memset
 * loops for each long, which on a 68000 takes as long as the long does. */
static void FillCells(unsigned char *cells, int v)
{
#ifdef __GNUC__
    typedef unsigned int __attribute__((may_alias, aligned(2))) Four;
    Four four = (unsigned int)v * 0x01010101U, *to = (Four *)cells;
    short n;

    for (n = MAP_CELLS / 32; n > 0; n--) {
        *to++ = four; *to++ = four; *to++ = four; *to++ = four;
        *to++ = four; *to++ = four; *to++ = four; *to++ = four;
    }
    for (cells = (unsigned char *)to, n = MAP_CELLS % 32; n > 0; n--)
        *cells++ = (unsigned char)v;
#else
    memset(cells, v, MAP_CELLS);
#endif
}
/* does not compile when these would start at an odd address */
typedef char DistEven[offsetof(Planner, dist) % 2 == 0 ? 1 : -1];
typedef char DangerEven[offsetof(Core, danger) % 2 == 0 ? 1 : -1];
typedef char RowsEven[offsetof(Core, flameT) % 2 == 0 ? 1 : -1];   /* ANY4 */

/* The blasts to come. Which of them is the first to reach a tile stays as it
 * is from one bomb to the next, for all fuses burn alike; only how soon that
 * is changes every frame. So the bombs are numbered by their fuses, danger[]
 * says the number for each tile, and due[] the time for each number. */
enum { DANGER_NONE, DANGER_RANKED, DANGER_TIMED };
#define RANK_FLAME  1       /* burning now; the bombs' numbers follow */

static void MarkAllBlasts(Fused *fused, short n)
{
    unsigned char *all = gC->danger;

    FillCells(all, 0);
    MarkFlames(all);
    MarkBombs(all, fused, n);
    if (Level() > 0) MarkChains(all, fused, n);     /* easy bots forget */
}

/* In sudden death walls come too, by another clock: danger[] is the time. */
static void TimedDanger(Fused *fused, short n)
{
    short k;

    for (k = 0; k < 256; k++) gC->due[k] = (unsigned char)k;
    for (k = 0; k < n; k++) fused[k].t = Due(gC->bombs[gC->live[k]].fuse);
    MarkAllBlasts(fused, n);
    MarkClosing(gC->danger);
    gC->dangerKind = DANGER_TIMED;
}

static void RankedDanger(Fused *fused, short n)
{
    short k, j, fuse;

    gC->due[0] = 0;
    gC->due[RANK_FLAME] = 1;
    for (k = 0; k < n; k++) {
        gC->rank[k] = RANK_FLAME + 1;
        gC->ranFuse[k] = fuse = gC->bombs[gC->live[k]].fuse;
        for (j = 0; j < k; j++) {           /* any order for two alike */
            if (gC->ranFuse[j] <= fuse) gC->rank[k]++;
            else gC->rank[j]++;
        }
    }
    for (k = 0; k < n; k++) {
        fused[k].t = gC->rank[k];
        gC->due[gC->rank[k]] = Due(gC->ranFuse[k]);
    }
    MarkAllBlasts(fused, n);
    gC->dangerKind = DANGER_RANKED;
}

/* Is the numbering still good? Then due[] is brought up to date. */
static int SameRanks(short n)
{
    const unsigned char *live = gC->live;
    const short *was = gC->ranFuse;
    const unsigned char *rank = gC->rank;
    short k, fuse, gone = 0;

    if (gC->dangerKind != DANGER_RANKED || gC->dangerSeq != gC->bombSeq ||
        gC->dangerTiles != gC->tileSeq) return 0;
    for (k = n; k > 0; k--) {
        fuse = gC->bombs[*live++].fuse;
        if (k == n) gone = (short)(*was - fuse);
        else if ((short)(*was - fuse) != gone) return 0;
        was++;
        gC->due[*rank++] = Due(fuse);
    }
    return 1;
}

/* Brings danger[] and due[] up to date, once a frame for everyone who asks:
 * Round_Tick clears dangerOk. */
static void Danger(void)
{
    Fused fused[MAX_BOMBS];
    short n;

    if (gC->dangerOk && gC->dangerSeq == gC->bombSeq) return;
    n = KeepArms();
    if (gC->closeFrom != CLOSE_UNSET) TimedDanger(fused, n);
    else if (!SameRanks(n)) RankedDanger(fused, n);
    gC->dangerOk = 1;
    gC->dangerSeq = gC->bombSeq;
    gC->dangerTiles = gC->tileSeq;
}

/* When flame reaches a tile, as fuse / 4 + 1; 0: never. After Danger(). */
#define DUE(cell)   (gC->due[gC->danger[cell]])

/* The times of all tiles, to work in. */
static void BuildDanger(unsigned char *d)
{
    const unsigned char *all = gC->danger, *due = gC->due;
    short i;

    Danger();
    for (i = MAP_CELLS; i > 0; i--) *d++ = due[*all++];
}

/* Can a walker be in this tile `ticks` from now and get out again? */
static int Passable(const unsigned char *d, int cell, int ticks, int speed)
{
    if (!d[cell]) return 1;
    return ticks + speed + MARGIN < (d[cell] - 1) * 4;
}

/* No wall, crate or bomb there?  For a neighbour of a tile inside the border. */
static int Open(int cell)
{
    unsigned char t = (&gC->map.tiles[0][0])[sTile[cell]];

    return t != TILE_WALL && t != TILE_BLOCK &&
           !(&gC->bombGrid[0][0])[cell];
}

/* If `owner` drops a bomb at `bombAt`, has `a`, standing at `from`,
 * somewhere to run?  To `need` different tiles, for one who may find a way
 * shut. */
static int Escapes(const Actor *a, int from, const Actor *owner, int bombAt,
                   int need)
{
    static unsigned short even[2][MAP_CELLS / 2 + 1];
    static unsigned char queue[MAP_CELLS];
    unsigned char *d = (unsigned char *)even[0];
    unsigned char *dist = (unsigned char *)even[1];
    int head = 0, tail = 1, dir, c, n;
    int speed = Round_SpeedTicks(a->speed);
    unsigned char arm[4];
    CBomb mine;

    mine.col = sCol[bombAt];
    mine.row = sRow[bombAt];
    mine.range = owner->range;
    mine.pierce = owner->pierce;
    BuildDanger(d);
    /* dropped in the path of another blast, it goes off with that one */
    Arms(&mine, arm);
    MarkBlast(d, bombAt, arm, d[bombAt] ? d[bombAt] : FUSE_TICKS / 4 + 1);
    FillCells(dist, NO_CELL);
    dist[from] = 0;
    queue[0] = (unsigned char)from;
    while (head < tail) {
        c = queue[head++];
        if (!d[c] && --need <= 0) return 1;
        if (dist[c] >= ESCAPE_DEPTH) continue;
        for (dir = 0; dir < 4; dir++) {
            n = c + kStep[dir];
            if (!Open(n)) continue;
            if (n == bombAt || dist[n] != NO_CELL ||
                !Passable(d, n, (short)(dist[c] + 1) * (short)speed, speed))
                continue;
            dist[n] = (unsigned char)(dist[c] + 1);
            queue[tail++] = (unsigned char)n;
        }
    }
    return 0;
}

/* Who beside itself is no rival: its partner, else itself again. */
static int Partner(int slot)
{
    return gC->mTeams ? slot ^ 1 : slot;
}

static int EnemyAt(int slot, int cell)
{
    int i, pal = Partner(slot);

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (i != slot && i != pal && gC->a[i].kind != KIND_NONE && gC->a[i].alive &&
            Cell(&gC->a[i]) == cell)
            return 1;
    }
    return 0;
}

/* Is it time to stop farming and go for each other? */
static int TimeToPress(void)
{
    const unsigned char *t;
    int c, r, crates = 0;

    /* crates never come back: once true, true for the round */
    if (gC->pressing || gC->now - gC->playStart >= PRESS_TICKS) return 1;
    if (gC->farmSeq == gC->tileSeq) return 0;
    for (r = 0; r < MAP_ROWS; r++) {
        t = gC->map.tiles[r];
        for (c = 0; c < MAP_COLS; c++) {
            if (*t++ == TILE_BLOCK) crates++;
        }
        if (crates > PRESS_CRATES) {
            gC->farmSeq = gC->tileSeq;
            return 0;
        }
    }
    gC->pressing = 1;
    return 1;
}

/* Does this bot go after that actor?  Better bots go after anyone; easy
 * ones only after other bots, and only to finish a round off. */
static int Hunts(int slot, int i)
{
    const Actor *t = &gC->a[i];

    if (i == slot || i == Partner(slot) || t->kind == KIND_NONE || !t->alive)
        return 0;
    return Level() > 0 || (gC->plan.press && t->kind == KIND_BOT);
}

/* The rivals there are, or of them only those Hunts() is true of. Returns how
 * many. */
static short Foes(int slot, int hunted, const Actor **foe)
{
    const Actor *t = gC->a, *me = t + slot, *pal = t + Partner(slot);
    short i, n = 0, robots = (short)(hunted && Level() == 0);

    if (robots && !gC->plan.press) return 0;
    for (i = MAX_PLAYERS; i > 0; i--, t++) {
        if (!t->alive || t == me || t == pal || t->kind == KIND_NONE ||
            (robots && t->kind != KIND_BOT)) continue;
        *foe++ = t;
        n++;
    }
    return n;
}

static short Tile(short at) { return (short)((unsigned short)(at + UNIT / 2) / UNIT); }

/* Steps to the nearest actor worth walking to, as the crow flies (30 if
 * none).  Before pressing, every rival draws a bot. */
static int NearestRival(int slot, int col, int row, int hunted)
{
    const Actor *foe[MAX_PLAYERS], **f = foe;
    short n = Foes(slot, hunted, foe), c = (short)col, r = (short)row;
    short dc, dr, near = 30;

    for (; n > 0; n--, f++) {
        dc = (short)(c - Tile((*f)->x));
        if (dc < 0) dc = (short)-dc;
        dr = (short)(r - Tile((*f)->y));
        if (dr < 0) dr = (short)-dr;
        if (dc + dr < near) near = (short)(dc + dr);
    }
    return near;
}

/* A rival close by can shut the only way out. */
static int CanEscape(const Actor *a, int cell)
{
    int slot = (int)(a - gC->a), ways = 1;

    if (Level() == 2 &&
        NearestRival(slot, sCol[cell], sRow[cell], 0) <= TRAP_NEAR)
        ways = TRAP_WAYS;
    return Escapes(a, cell, a, cell, ways);
}

/* How much is this item worth walking to?  0: not at all. */
static int Wants(int slot, int item)
{
    const Actor *a = &gC->a[slot];

    switch (item) {
    case PW_FLAME:  return a->range < RANGE_MAX ? 120 : 0;
    case PW_BOMB:   return a->bombsMax < BOMBS_MAX ? 120 : 0;
    case PW_SPEED:  return a->speed < SPEED_MAX ? 120 : 0;
    case PW_SHIELD: return Round_HasShield(slot) ? 0 : 160;
    case PW_PIERCE: return Round_HasPierce(slot) ? 0 : 120;
    case PW_KICK:   return Round_HasKick(slot) ? 0 : 100;
    default:        return 0;
    }
}

/* An uncovered pickup on this cell that the bot wants?  drop[] is filled for
 * every crate broken, so this is a byte to look at on most tiles. */
static int Loot(int slot, int cell)
{
    if (gC->drop[cell] < 2 || MASK_GET(gC->taken, cell)) return 0;
    return Wants(slot, gC->drop[cell] - 1);
}

/* Do the arms of a blast reach the tile this far from it? */
static int Hit(const unsigned char *arm, short dc, short dr)
{
    if (!dc) return dr < 0 ? -dr <= arm[0] : dr > 0 && dr <= arm[1];
    if (dr) return 0;
    return dc < 0 ? -dc <= arm[2] : dc <= arm[3];
}

/* Would the blast reach its partner?  That one waits, then. */
static int HitsFriend(int slot, int col, int row, const unsigned char *arm)
{
    const Actor *a = &gC->a[slot ^ 1];
    int cell;

    if (!gC->mTeams || a->kind == KIND_NONE || !a->alive) return 0;
    cell = Cell(a);
    return Hit(arm, (short)(sCol[cell] - col), (short)(sRow[cell] - row));
}

/* What a bomb here would reach: blocks, and rivals the bot hunts.  Crates
 * can wait while the blast would burn a pickup it could take instead.  0 if it
 * would reach a partner. */
static int Aim(int slot, int col, int row, int *blocks, int *enemy)
{
    const Actor *a = &gC->a[slot], *foe[MAX_PLAYERS], **f = foe;
    short at = (short)((short)row * MAP_COLS + (short)col);
    const unsigned char *t, *tiles = &gC->map.tiles[row][col];
    unsigned char arm[4];
    short dir, i, n, spoil = 0, cell, step, reach, crates = 0;

    Round_Arms(col, row, a->range, a->pierce, arm);
    if (HitsFriend(slot, col, row, arm)) return 0;
    for (n = Foes(slot, 1, foe); n > 0; n--, f++) {
        if (Hit(arm, (short)(Tile((*f)->x) - (short)col),
                (short)(Tile((*f)->y) - (short)row))) *enemy = 1;
    }
    for (dir = 0; dir < 4; dir++) {
        reach = arm[dir];
        if (reach == 0) continue;           /* a wall: half of them */
        t = tiles;
        cell = at;
        step = kTileStep[dir];
        for (i = reach; i > 0; i--) {
            t += step;
            cell += kStep[dir];
            if (*t == TILE_BLOCK) crates++;
            else if (gC->drop[cell] > 1 && Loot(slot, cell)) spoil = 1;
        }
    }
    *blocks += crates;
    if (EnemyAt(slot, at)) *enemy = 1;
    if (spoil && !gC->plan.press) *blocks = 0;
    return 1;
}

/* NearestRival to hunt, worked out once a tile.  *near starts at -1. */
static int Prey(int slot, int col, int row, int *near)
{
    if (*near < 0) *near = NearestRival(slot, col, row, 1);
    return *near;
}

/* The hunted rival nearest to a bomb at `cell` that could reach them. */
static int Target(int slot, int cell)
{
    int i, d, e, at, best = -1, near = gC->a[slot].range + 2;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (!Hunts(slot, i)) continue;
        at = Cell(&gC->a[i]);
        d = sRow[at] - sRow[cell];
        e = sCol[at] - sCol[cell];
        d = (d < 0 ? -d : d) + (e < 0 ? -e : e);
        if (d < near) {
            near = d;
            best = i;
        }
    }
    return best;
}

/* A bomb that can hit a rival.  A hard robot would rather have one that leaves
 * it no way out. */
static int HitWorth(int slot, int cell)
{
    int t;

    if (Level() < 2) return 70;
    t = Target(slot, cell);
    if (t >= 0 && !Escapes(&gC->a[t], Cell(&gC->a[t]), &gC->a[slot], cell, 1))
        return 100 + TRAP_WORTH;
    return 100 - TRAP_WORTH;
}

/* How good is walking to this safe tile? *bomb: and dropping one there. */
static int Score(int slot, int col, int row, int dist, int *bomb)
{
    int score, best = -1000, blocks = 0, enemy = 0;
    int near = -1;                    /* the nearest hunted, once asked */
    int want = Wants(slot, Round_Powerup(col, row));

    *bomb = 0;
    if (want) return want - dist * 3;
    if (!gC->bombGrid[row][col]) {
        /* pressing: a bomb close by cuts off the way out */
        if (Aim(slot, col, row, &blocks, &enemy) && gC->plan.press &&
            Prey(slot, col, row, &near) <= PRESS_REACH)
            enemy = 1;
    }
    if (enemy) {
        best = HitWorth(slot, row * MAP_COLS + col) - dist * 4;
        *bomb = 1;
    }
    if (blocks) {
        score = 45 + blocks * 6 - dist * 4 + Rand(6);
        /* pressing: dig towards the rival */
        if (gC->plan.press)
            score -= Prey(slot, col, row, &near) * PRESS_DIG;
        if (score > best) {
            best = score;
            *bomb = 1;
        }
    }
    if (best > -1000) return best;
    /* drift towards the nearest rival */
    if (gC->plan.press)
        score = 20 - Prey(slot, col, row, &near) * PRESS_PULL;
    else
        score = (dist ? 20 : 0) - NearestRival(slot, col, row, 0);
    return score + Rand(Level() ? 4 : 20);
}

static void StartPlan(int slot)
{
    Planner *p = &gC->plan;
    int cell = Cell(&gC->a[slot]);

    p->slot = (short)slot;
    BuildDanger(p->danger);
    FillCells(p->dist, NO_CELL);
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
    p->press = (unsigned char)TimeToPress();
    p->began = gC->now;
    p->age = 0;
    if (Slow()) gC->botLooked = 1;      /* this frame's work */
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
    score = Score(p->slot, sCol[c], sRow[c], p->dist[c], &bomb);
    if (score > p->bestScore) {
        p->bestScore = (short)score;
        p->best = (short)c;
        p->bestBomb = (unsigned char)bomb;
    }
    return 0;
}

/* A wanted pickup that a blast will reach, but not before the bot could be
 * there and one step out again: worth the dash. */
static int Snatch(Planner *p, int c, int speed)
{
    int i, n, want, ticks = p->age + (short)p->dist[c] * (short)speed;

    want = Loot(p->slot, c);
    /* the spare 14 is the longest a bot pauses before planning again */
    if (!want || p->escaping || !Passable(p->danger, c, ticks + 14, speed))
        return 0;
    for (i = 0; i < 4; i++) {
        n = c + kStep[i];
        if (!p->danger[n] && Open(n)) break;
    }
    if (i == 4) return 0;
    want -= p->dist[c] * 3;
    if (want > p->bestScore) {
        p->bestScore = (short)want;
        p->best = (short)c;
        p->bestBomb = 0;
    }
    return 1;
}

/* Queue the neighbours of `c` that can be walked to. */
static void Expand(Planner *p, int c, int speed)
{
    int i, dir, n;
    int ticks = p->age + (short)(p->dist[c] + 1) * (short)speed;

    for (i = 0; i < 4; i++) {
        dir = (i + p->turn) & 3;
        n = c + kStep[dir];
        if (p->dist[n] != NO_CELL || !Open(n)) continue;
        /* never walk into flames; cross a coming blast only in time */
        if (!Passable(p->danger, n, ticks, speed) &&
            !(p->escaping && p->danger[n] > 1 && ticks < p->danger[n] * 4))
            continue;
        p->dist[n] = (unsigned char)(p->dist[c] + 1);
        p->prev[n] = (unsigned char)c;
        p->queue[p->tail++] = (unsigned char)n;
    }
}

/* Has the search seen enough to choose? */
static int Settled(const Planner *p)
{
    if (p->head >= p->tail) return 1;
    if (p->escaping) return 0;
    if (Slow() && p->head >= SLOW_MOST) return 1;
    return !p->press && p->head >= (Slow() ? SLOW_ENOUGH : ENOUGH_NODES) &&
           p->bestScore >= 30;
}

void Bot_Plan(void)
{
    Planner *p = &gC->plan;
    const Actor *a;
    int done, c, speed, nodes = NODES_PER_SLICE;

    if (p->slot < 0) return;
    a = &gC->a[p->slot];
    if (!a->alive) {
        p->slot = -1;
        return;
    }
    if (Slow() && !p->escaping) {
        if (gC->botLooked) return;      /* the frame has had its share */
        nodes = SLOW_NODES;
        p->age = (short)(gC->now - p->began);  /* fuses burn meanwhile */
    }
    speed = Round_SpeedTicks(a->speed);
    for (done = 0; done < nodes && p->head < p->tail; done++) {
        c = p->queue[p->head++];
        if (!p->danger[c] && Consider(p, c)) {
            FinishPlan();
            return;
        }
        if (gC->drop[c] > 1) Snatch(p, c, speed);
        Expand(p, c, speed);
    }
    if (Settled(p)) FinishPlan();
}

/* A slow machine's long search must not keep a bot standing in a blast:
 * drop it for that bot's escape. */
static int Urgent(const Actor *a)
{
    if (!Slow() || gC->plan.escaping) return 0;
    Danger();
    return gC->danger[Cell(a)] != 0;
}

/* Start a new search when the old path is done with or in doubt. */
static void Replan(int slot, Bot *b, short dt)
{
    if (b->think > 0) b->think = (short)(b->think - dt);

    if (gC->bombSeq != b->seenBombs && !b->fleeing) {
        b->fleeing = 1;              /* the path may be stale */
        b->think = kReact[Level()];
    }
    /* on a slow machine wait for a free frame, unless running away */
    if (b->think > 0) return;
    if (b->fleeing) {
        if (gC->plan.slot < 0 || Urgent(&gC->a[slot])) StartPlan(slot);
    } else if (gC->plan.slot < 0 && b->pos >= b->len &&
               !(Slow() && gC->botLooked)) {
        StartPlan(slot);
    }
}

/* Passing a tile: is a rival caught by a bomb dropped here and now?  The
 * searches behind the answer run at most once a frame, whoever asks. */
static int Opportunity(int slot, int cell)
{
    const Actor *a = &gC->a[slot];
    int blocks = 0, enemy = 0, col = sCol[cell], row = sRow[cell];
    int t;

    if (gC->botLooked || gC->bombGrid[row][col]) return 0;
    t = Target(slot, cell);
    if (!Aim(slot, col, row, &blocks, &enemy) || (t < 0 && !enemy)) return 0;
    gC->botLooked = 1;
    if (t >= 0 && !Escapes(&gC->a[t], Cell(&gC->a[t]), a, cell, 1))
        return CanEscape(a, cell);
    /* a bomb that may miss: a hard robot keeps it for a better place */
    return enemy && Level() < 2 && Rand(2) && CanEscape(a, cell);
}

/* Within less than half a tile of `cell`, so in it already: the last of the way
 * is no step that a wall or a bomb could stop.  Once a tile only: inside
 * Bot_Steer it makes the other calls slower. */
#ifdef __GNUC__
__attribute__((noinline))
#endif
static void Arrive(int slot, int cell, unsigned char *bomb)
{
    Bot *b = &gC->bot[slot];
    Actor *a = &gC->a[slot];
    int col = sCol[cell], row = sRow[cell];

    /* the bomb planned here needs a look too: wait a frame for the next one */
    if (b->pos + 1 >= b->len && b->wantBomb && gC->botLooked) return;
    a->x = (short)(col * UNIT);
    a->y = (short)(row * UNIT);
    b->pos++;
    b->wait = 0;
    if (b->pos >= b->len && b->wantBomb) {
        b->wantBomb = 0;
        gC->botLooked = 1;
        if (CanEscape(a, cell)) {
            *bomb = 1;
            b->think = 0;
            /* my own bomb is no surprise: no time needed to notice it
             * (easy bots are slow about it, as about everything) */
            if (Level() > 0) b->fleeing = 1;
        }
    } else if (b->pos < b->len && !b->fleeing && Opportunity(slot, cell)) {
        *bomb = 1;
        b->len = b->pos = 0;
        b->think = 0;
        b->fleeing = 1;
    }
}

void Bot_Replan(int slot, short dt)
{
    Replan(slot, &gC->bot[slot], dt);
}

void Bot_Think(int slot, short dt, signed char *dx, signed char *dy,
               unsigned char *bomb)
{
    Bot_Replan(slot, dt);
    Bot_Steer(slot, dt, dx, dy, bomb);
}

/* A slow Mac's path is old by the time it is walked.  Should the step from
 * where it stands to `cell` be refused: into a blast that is nearly due, or one due
 * sooner than the one stood in?  Not in sudden death, where standing still
 * is no safer. */
static int Rash(const Actor *a, int cell)
{
    short at, soon, here;

    if (gC->closed || (!Slow() && Level() == 0)) return 0;
    Danger();
    soon = DUE(cell);
    if (!soon || soon >= (Slow() ? RASH : HASTY)) return 0;  /* nearly always */
    at = (short)Cell(a);
    here = DUE(at);
    return at != cell && (!here || soon < here);
}

/* Left and right before up and down?  Off the line, into it first: what is
 * left to go is the longer of the two, and a robot a third of a tile off a
 * corridor would wait at its mouth. */
static int Across(int ex, int ey, int tol)
{
    if (ex >= -tol && ex <= tol) return 0;
    if (ey >= -tol && ey <= tol) return 1;
    return (ex < 0 ? -ex : ex) < (ey < 0 ? -ey : ey);
}

/* Follow the path: the cheap half of thinking. */
void Bot_Steer(int slot, short dt, signed char *dx, signed char *dy,
               unsigned char *bomb)
{
    Bot *b = &gC->bot[slot];
    const Actor *a = &gC->a[slot];
    int cell, ex, ey, tol;

    *dx = *dy = 0;
    *bomb = 0;

    if (b->pos >= b->len) return;
    cell = b->path[b->pos];
    if (Rash(a, cell)) {
        b->len = b->pos = 0;
        return;
    }
    ex = sCol[cell] * UNIT - a->x;
    ey = sRow[cell] * UNIT - a->y;
    /* a hardware divide will do: dt is a slice of a frame, 4 ticks at most */
    tol = (unsigned short)((unsigned short)(UNIT * dt) /
                           (unsigned short)Round_SpeedTicks(a->speed)) / 2 + 16;
    if (ex >= -tol && ex <= tol && ey >= -tol && ey <= tol) {
        Arrive(slot, cell, bomb);
        return;
    }
    if (Across(ex, ey, tol)) *dx = (signed char)(ex > 0 ? 1 : -1);
    else *dy = (signed char)(ey > 0 ? 1 : -1);
    /* stuck behind something: give the path up */
    b->wait = (short)(b->wait + dt);
    if (b->wait > 90) {
        b->len = b->pos = 0;
        b->wait = 0;
    }
}
