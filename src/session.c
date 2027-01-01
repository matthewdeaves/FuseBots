/*
 * session.c -- Lobby, roster, referee, rounds and every message handler
 * (protocol 11). See notes/v2-plan.md and core.h.
 *
 * A sender is identified by its address; it may speak only for the roster
 * slots that machine owns. Referee messages are taken only from the referee
 * (or from the next in line once the referee has gone quiet here too).
 *
 * Layouts (u16/u32 big-endian; every in-round message starts with round):
 *   LOBBY  ver, ready (2: a server has no room for you), colour, nlocal + head starts
 *          (<<2 the first player's, <<4 the second's; from a server without room: how
 *          many wait before you), class (255: a
 *          server), phase|0x80 watching, map (3: all in turn), bestOf, bots (a server:
 *          the seats it fills), level, yourIp32, round16, teams,
 *          the last word said (SAY_*) + how many so far << 3           18
 *   START  ver, round16, matchRound, bestOf, map, mapCrc16, seed32, level,
 *          referee (order index among those with a seat; 0x80: the sender, a server
 *          without one), scores[4], 4 x {ip32, localIdx + head start << 1, kind, colour, class},
 *          map chosen (3: all in turn), teams                           52
 *   READY  round16                 LEAVE  round16                        2
 *   POS    round16, then for each actor told of {slot, facing (+ 8: walks, 32: taunts), x16, y16} 2+6n
 *          (a machine tells of its own; the referee of anyone's; of one who is
 *          out {slot, 16, where its spark is on the rim, 0})
 *   BOMB   round16, id, slot, col, row, range, pierce                    8
 *   BLAST  round16, id, col, row, whose bomb began the chain, len[4]  (blocks under it break),
 *          n, n x cell whose pickup it destroys (row * MAP_COLS + col) 11+n
 *   CLAIM  round16, slot, col, row                                       5
 *   GRANT  round16, slot, col, row, shields taken                        6
 *   HIT    round16, slot, shields broken                                 4
 *   KILLED round16, slot, whose flame, who began its chain (CAUGHT_*)    5
 *   KICK   round16, slot, col, row, facing (to the referee)              6
 *   SLIDE  round16, bomb id, col, row it ends on                         5
 *   SHOVE  round16, slot, cell, SHOVE_* (spark.h; ASK to the referee)     5
 *   END    round16, refIdx, winner, scores[4], matchOver, destroyed[25],
 *          out: a bit a slot, and << 4 who has left, then the tally (tally.h)    70
 *   SYNC   round16, destroyed[25], taken[25], crates ever in the
 *          field, a word of bits for each row but the rim's[22], out (as END), walls closed, where
 *          they began (0xFF: not drawn yet),
 *          elapsed16 (ticks of play so far, 0xFFFF if the sender is not playing),
 *          4 x {range, bombs, speed, pierce|kick<<1, shields, broken}, n,
 *          n x {id,col,row,range|pierce<<7,fuse}                 up to 264
 */
#include "core.h"
#include "tilemap.h"
#include "net_wire.h"
#include "tally.h"
#include "spark.h"
#include <string.h>

#define POS_ENTRY   6
#define END_BASE    35              /* then the tally (tally.h) */
#define END_LEN     (END_BASE + TALLY_LEN)
#define SYNC_ACTOR  6
#define LAID_BYTES  (2 * (MAP_ROWS - 2))
#define SYNC_LAID   (2 + MASK_BYTES * 2)
#define SYNC_HEAD   \
    (SYNC_LAID + LAID_BYTES + 1 + 4 + MAX_PLAYERS * SYNC_ACTOR + 1)
#define NO_ELAPSED  0xFFFF
#define CLOCK_SLACK 30      /* ticks: half a second */
#define WATCH_FLAG  0x80

#ifdef BT_HOST_TEST
static Core sCore;
Core *gC = &sCore;
#else
Core gCore;
#endif

/* match state that needs no screen access */
#define SYNC_BOMB_AGE 120
#define NEAR_TILES  5
#define gone (gC->goneMask)

/* ---- Small helpers ---- */

static int InMatch(void)
{
    return gC->phase >= PHASE_WAIT;
}

static unsigned long Random(void)
{
    gC->rng = RANDOM_STEP(gC->rng);
    return gC->rng >> 8;
}

static void CopyName(char *dst, const char *src)
{
    short i;

    for (i = 0; i < NAME_LEN - 1 && src && src[i]; i++) dst[i] = src[i];
    dst[i] = '\0';
}

static Peer *FindPeer(unsigned long ip)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used && gC->peers[i].ip == ip) return &gC->peers[i];
    }
    return 0;
}

/* Most leave the game's own name, which tells nothing. */
const char *Peer_OwnName(const Peer *p)
{
    return p && p->name[0] && strcmp(p->name, GAME_NAME) != 0 ? p->name : 0;
}

const char *Peer_NameAt(unsigned long ip)
{
    return Peer_OwnName(FindPeer(ip));
}

#ifdef __m68k__
/* does not compile when it is no longer found with a shift */
typedef char PeerIs64Bytes[sizeof(Peer) == 64 ? 1 : -1];
#endif

static Peer *AddPeer(unsigned long ip)
{
    Peer *p = FindPeer(ip);
    int i;

    if (p || ip == 0 || ip == gC->myIp) return p;
    for (i = 0; i < MAX_PEERS; i++) {
        if (!gC->peers[i].used) {
            p = &gC->peers[i];
            memset(p, 0, sizeof(*p));
            memset(&gC->talk[i], 0, sizeof(gC->talk[i]));
            p->used = 1;
            if (i >= gC->peerEnd) gC->peerEnd = (short)(i + 1);
            p->ip = ip;
            p->waitFrom = p->sentAt = p->lastHeard = gC->now;
            /* long ago, and not at 0: that is ahead of a clock past 2^31 */
            p->posAt = gC->now - POS_BEAT_TICKS;
            p->lobbySentAt = gC->now - LOBBY_SEND_TICKS;
            return p;
        }
    }
    return 0;
}

static int OrderIndex(unsigned long ip)
{
    int i;

    for (i = 0; i < gC->nOrder; i++) {
        if (gC->order[i] == ip) return i;
    }
    return -1;
}

int Session_IsReferee(void)
{
    return InMatch() && !gC->watching && gC->refIdx < gC->nOrder &&
           gC->order[gC->refIdx] == gC->myIp;
}

static unsigned long SlotOwner(int slot)
{
    if (gC->a[slot].kind == KIND_BOT)
        return gC->refIdx < gC->nOrder ? gC->order[gC->refIdx] : 0;
    return gC->a[slot].kind == KIND_HUMAN ? gC->a[slot].ip : 0;
}

void Session_Mine(unsigned char *mine)
{
    const Actor *a = gC->a;
    int i, on = InMatch() && !gC->watching;
    int bots = on && gC->refIdx < gC->nOrder &&
               gC->order[gC->refIdx] == gC->myIp;

    for (i = 0; i < MAX_PLAYERS; i++, a++)
        mine[i] = (unsigned char)(a->kind == KIND_BOT ? bots :
                  on && a->kind == KIND_HUMAN && a->ip == gC->myIp);
}

int Session_SlotLeft(int slot)
{
    const Actor *a = &gC->a[slot];
    int idx;

    if (a->kind != KIND_HUMAN) return 0;
    if (a->left) return 1;
    /* gone after the round: only the membership knows */
    idx = OrderIndex(a->ip);
    return idx >= 0 && (gone & (1 << idx)) != 0;
}

int Session_SeatFree(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE || Session_SlotLeft(i)) return 1;
    }
    return 0;
}

int Session_Awaited(void)
{
    int i, idx;

    if (gC->phase != PHASE_WAIT || gC->countAt) return -1;
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Peer *p;

        if (gC->a[i].kind != KIND_HUMAN || gC->a[i].ip == gC->myIp) continue;
        idx = OrderIndex(gC->a[i].ip);
        if (idx < 0 || (gone & (1 << idx))) continue;
        p = FindPeer(gC->a[i].ip);
        if (!p || p->readyRound != gC->round) return i;
    }
    return -1;
}

void Session_Send(unsigned long ip, unsigned char type,
                  const unsigned char *data, int len)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used && (!ip || gC->peers[i].ip == ip))
            gC->peers[i].sentAt = gC->now;
    }
    Net_Out(ip, type, data, len);
}

/* The round and three bytes: what most of its messages are. */
void Session_Tell(unsigned long ip, unsigned char type, int a, int b, int c)
{
    unsigned char m[5];

    NetWire_PutU16(m, gC->round);
    m[2] = (unsigned char)a;
    m[3] = (unsigned char)b;
    m[4] = (unsigned char)c;
    Session_Send(ip, type, m, 5);
}

static void SendRound(unsigned char type, unsigned short round)
{
    unsigned char m[2];

    NetWire_PutU16(m, round);
    Session_Send(0, type, m, 2);
}

/* ---- Masks ---- */

static void DestroyedMask(unsigned char *mask)
{
    int c, r, cell = 0;

    memset(mask, 0, MASK_BYTES);
    for (r = 0; r < MAP_ROWS; r++) {
        TileBits was = gC->laid[r];
        const unsigned char *is = gC->map.tiles[r];

        for (c = 0; c < MAP_COLS; c++, cell++, was >>= 1) {
            if ((was & 1) && is[c] != TILE_BLOCK)
                MASK_SET(mask, cell);
        }
    }
}

/* The referee's word on the blocks, both ways: a referee that crashed may
 * have told some of us about a blast its successor never heard of. Safe
 * because the mask arrives on the same stream as its blasts, in order.
 * Anyone else's mask (sent when the referee changes) only adds. */
static void ApplyDestroyed(const unsigned char *mask, int authority)
{
    int c, r;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (MASK_GET(mask, r * MAP_COLS + c)) {
                Round_Destroy(c, r);
            } else if (authority && Map_HasBlock(c, r)) {
                Round_Lay(c, r);
            }
        }
    }
}

/* The tiles that have a crate or had one, a bit a tile, a word a row between
 * the rims: sparks add some the round did not begin with. */
static void PutLaid(unsigned char *p)
{
    int r;

    for (r = 1; r <= MAP_ROWS - 2; r++, p += 2) NetWire_PutU16(p, gC->laid[r]);
}

/* The referee's word on them, both ways: two that each began a match may have
 * told me of different crates under one round's number. */
static void ApplyLaid(const unsigned char *p)
{
    int c, r;
    unsigned short differ, theirs;

    for (r = 1; r <= MAP_ROWS - 2; r++, p += 2) {
        theirs = NetWire_GetU16(p);
        differ = (unsigned short)(theirs ^ gC->laid[r]);
        for (c = 0; differ; c++, differ >>= 1) {
            if (!(differ & 1) || !Spark_Lands(c, r)) continue;
            if (theirs >> c & 1) Round_Lay(c, r);
            else Round_Unlay(c, r);
        }
    }
}

/* Who is out, a bit a slot, and four bits higher who has left. */
#define LEFT_BIT(i) (1 << (MAX_PLAYERS + (i)))

static unsigned char OutMask(void)
{
    const Actor *a = gC->a;
    unsigned char m = 0;
    int i;

    for (i = 0; i < MAX_PLAYERS; i++, a++) {
        if (a->kind != KIND_NONE && !a->alive)
            m |= (unsigned char)(1 << i);
        if (a->left) m |= (unsigned char)LEFT_BIT(i);
    }
    return m;
}

static void MemberGone(int idx);

/* Only the referee notices a crash: from here the others know that the player
 * left, show neither a death nor a spark, and wait for him no longer. */
static void ApplyOut(unsigned char mask, int authority)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];

        if (mask & LEFT_BIT(i)) {
            if (a->kind != KIND_HUMAN) continue;
            if (!a->left) Round_SlotGone(i);
            if (authority && a->ip != gC->myIp) MemberGone(OrderIndex(a->ip));
        } else if (mask & (1 << i)) {
            Round_Kill(i);
        }
    }
}

/* ---- Outgoing ---- */

static unsigned short HighRound(void)
{
    return (short)(gC->highRound - gC->round) > 0 ? gC->highRound : gC->round;
}

static unsigned char PhaseByte(void)
{
    return (unsigned char)(gC->phase | (gC->watching ? WATCH_FLAG : 0));
}

/* Of my own count. */
static int IdleLeft(void)
{
    if (!gC->idleAt || gC->phase != PHASE_LOBBY) return 0;
    return (int)((START_IDLE_TICKS - (gC->now - gC->idleAt) + 59) / 60);
}

/* Two players' head starts as they may be, whatever came. */
int Head_Allowed(int head)
{
    int first = head & HEAD_MASK, second = head >> 2 & HEAD_MASK;

    return (first > HEAD_MOST ? 0 : first) |
           (second > HEAD_MOST ? 0 : second) << 2;
}

static void PutLobby(unsigned char *m, unsigned long yourIp)
{
    m[0] = BT_PROTOCOL_VERSION;
    m[1] = (unsigned char)(gC->ready | IdleLeft() << LOBBY_SECS_SHIFT);
    m[2] = gC->colour;
    m[3] = (unsigned char)(gC->nlocal | gC->head << 2);
    m[4] = gC->myClass;
    m[5] = PhaseByte();
    m[6] = gC->mapId;
    m[7] = gC->bestOf;
    m[8] = gC->bots;
    m[9] = gC->botLevel;
    NetWire_PutU32(m + 10, yourIp);
    NetWire_PutU16(m + 14, HighRound());
    m[16] = gC->teams;
    m[17] = gC->said;
}

static void SendLobbyTo(Peer *p)
{
    unsigned char m[LOBBY_LEN];

    PutLobby(m, p->ip);
    Session_Send(p->ip, MSG_LOBBY, m, LOBBY_LEN);
    p->lobbySentAt = gC->now;
    p->toldPhase = m[5];
}

static void SendLobby(void)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used) SendLobbyTo(&gC->peers[i]);
    }
}

/* ---- Who tells whom ---- */

/* Is the player in this slot moved by a slow Mac? Bots are the referee's. */
static int SlotSlow(int slot)
{
    unsigned long ip = SlotOwner(slot);
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_HUMAN && gC->a[i].ip == ip)
            return gC->a[i].cls == 0;
    }
    return 0;
}

static int RefereeLive(void)
{
    const Peer *r = FindPeer(gC->order[gC->refIdx]);

    return r && gC->now - r->lastHeard < SUSPECT_TICKS;
}

/* Where a slow Mac is at one end, the referee passes my news on to `p` and I
 * send it none myself: one datagram there instead of one from each of us.
 * Only while the referee is heard from, which it never is by itself. */
static int LeftToReferee(const Peer *p)
{
    return p->ip != gC->order[gC->refIdx] &&
           (gC->myClass == 0 || p->cls == 0) && RefereeLive();
}

/* Do I tell `p` where the player in this slot is? */
static int Reports(int slot, const Peer *p)
{
    unsigned long owner;

    if (!gC->a[slot].alive && !Spark_On(slot)) return 0;
    owner = SlotOwner(slot);
    if (owner == gC->myIp) return !LeftToReferee(p);
    return Session_IsReferee() && owner != p->ip &&
           (p->cls == 0 || SlotSlow(slot));
}

int Session_Taunting(int slot)
{
    const Actor *a = &gC->a[slot];

    return a->tauntAt && gC->now - a->tauntAt < TAUNT_TICKS;
}

static void Taunt(int slot)
{
    Actor *a = &gC->a[slot];

    if ((!a->alive && !Spark_On(slot)) ||
        (a->tauntAt && gC->now - a->tauntAt < TAUNT_WAIT))
        return;
    a->tauntAt = gC->now ? gC->now : 1;
    EVENT(EV_TAUNT);
}

void Session_Taunt(int k)
{
    int i;

    if (gC->watching || gC->phase < PHASE_PLAY || gC->phase > PHASE_SCORE) return;
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];

        if (a->kind == KIND_HUMAN && a->ip == gC->myIp && a->localIdx == k)
            Taunt(i);
    }
}

/* What goes beside the place: the facing and the POS_* flags. */
static unsigned char Told(const Actor *a)
{
    unsigned char told = a->facing;

    if (!a->alive) told = POS_SPARK;
    else if (a->walks) told |= POS_WALKS;
    if (a->tauntAt && gC->now - a->tauntAt < TAUNT_TICKS) told |= POS_TAUNT;
    return told;
}

/* Notes when what I would tell of each player last changed.  Every frame, for
 * all four: `mine` is Round_Tick's. */
static void NoteMoves(const unsigned char *mine)
{
    const Actor *end = gC->a + MAX_PLAYERS;
    Actor *a = gC->a;
    short x, y;
    unsigned char told;

    for (; a < end; a++, mine++) {
        x = *mine ? a->x : a->tx;
        y = *mine ? a->y : a->ty;
        if (!a->alive && Spark_On((int)(a - gC->a))) {
            const Spark *s = &gC->spark[a - gC->a];

            x = *mine ? s->at : s->to;
            y = 0;
        }
        if (x != a->sentX || y != a->sentY) {
            a->movedAt = gC->now;
            a->sentX = x;
            a->sentY = y;
        }
        /* a robot stands still for a moment on every tile */
        if (*mine) a->walks = (unsigned char)(a->moving ||
                                   gC->now - a->movedAt < STAND_TICKS);
        told = Told(a);
        if (told != a->sentFacing) {
            a->turnedAt = gC->now;
            a->sentFacing = told;
        }
    }
}

/* One datagram to `p` with all it is to hear from me, when due. */
static void PositionsTo(Peer *p)
{
    unsigned char m[2 + MAX_PLAYERS * POS_ENTRY], *e = m + 2;
    long since = gC->now - p->posAt;
    int i, moved = 0, turned = 0;
    int slow = gC->myClass == 0 || p->cls == 0;
    int soon = !slow ? POS_TURN_TICKS :
               OrderIndex(p->ip) < 0 ? POS_SLOW_WATCH : POS_SLOW_TURN;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];

        if (!Reports(i, p)) continue;
        if (a->movedAt - p->posAt > 0) moved = 1;
        if (a->turnedAt - p->posAt > 0) turned = 1;
        e[0] = (unsigned char)i;
        e[1] = a->sentFacing;
        NetWire_PutU16(e + 2, (unsigned short)a->sentX);
        NetWire_PutU16(e + 4, (unsigned short)a->sentY);
        e += POS_ENTRY;
    }
    if (e == m + 2) return;
    if (!(turned && since >= soon) &&
        !(moved && since >= (slow ? POS_SLOW_TICKS : POS_SEND_TICKS)) &&
        since < POS_BEAT_TICKS)
        return;
    NetWire_PutU16(m, gC->round);
    Session_Send(p->ip, MSG_POS, m, (int)(e - m));
    p->posAt = gC->now;
}

/* In the match or watching it: it wants to know where everyone is. */
static int Follows(const Peer *p)
{
    int idx = OrderIndex(p->ip);

    return (idx >= 0 && !(gone & (1 << idx))) ||
           (p->phase & ~WATCH_FLAG) >= PHASE_WAIT;
}

void Session_SendPositions(const unsigned char *mine)
{
    int i;

    if (gC->watching) return;
    NoteMoves(mine);
    for (i = 0; i < gC->peerEnd; i++) {
        if (gC->peers[i].used && Follows(&gC->peers[i]))
            PositionsTo(&gC->peers[i]);
    }
}

/* LOBBY is how a silent machine stays known: often to those outside my
 * match, and within it only where nothing else has gone for a while. */
static int LobbyDue(const Peer *p)
{
    long since = gC->now - p->lobbySentAt;

    if (!InMatch()) return since >= LOBBY_SEND_TICKS;
    if ((gC->watching || OrderIndex(p->ip) < 0) &&
        (gC->myClass == 0 || p->cls == 0) && p->toldPhase == PhaseByte())
        return since >= IDLE_LOBBY_TICKS;
    if (OrderIndex(p->ip) < 0 || (p->phase & ~WATCH_FLAG) < PHASE_WAIT)
        return since >= MATCH_BEAT_TICKS;
    if (p->toldPhase != PhaseByte() || since >= MATE_LOBBY_TICKS) return 1;
    return gC->now - p->sentAt >= MATCH_BEAT_TICKS && !LeftToReferee(p);
}

static void Heartbeat(void)
{
    int i;

    for (i = 0; i < gC->peerEnd; i++) {
        if (gC->peers[i].used && LobbyDue(&gC->peers[i]))
            SendLobbyTo(&gC->peers[i]);
    }
}

void Session_Changed(void)
{
    SendLobby();
}

/* What a START says besides the seats and the scores. */
typedef struct {
    unsigned short round;
    int matchRound, bestOf, mapSet, mapId, level, teams;
    unsigned long seed;
} RoundInfo;

static int Serving(void)
{
    return gC->myClass == CLASS_SERVER;
}

/* START's referee: an index into the members who have a seat, or the mark
 * that the sender referees without one.  Who joins late is not told of a
 * server that has gone. */
static unsigned char RefereeByte(unsigned short round)
{
    /* a new round: its sender */
    if (round != gC->round) return (unsigned char)(Serving() ? START_NOSEAT : 0);
    if (!gC->noSeatRef) return gC->refIdx;
    return (unsigned char)(gC->refIdx ? gC->refIdx - 1 : START_NOSEAT);
}

static void PutStart(unsigned char *m, const Seat *s, const RoundInfo *r)
{
    int i;

    m[0] = BT_PROTOCOL_VERSION;
    NetWire_PutU16(m + 1, r->round);
    m[3] = (unsigned char)r->matchRound;
    m[4] = (unsigned char)r->bestOf;
    m[5] = (unsigned char)r->mapId;
    NetWire_PutU16(m + 6, Map_Crc(r->mapId));
    NetWire_PutU32(m + 8, r->seed);
    m[12] = (unsigned char)r->level;
    m[13] = RefereeByte(r->round);
    memcpy(m + 14, gC->scores, MAX_PLAYERS);
    for (i = 0; i < MAX_PLAYERS; i++) {
        unsigned char *p = m + 18 + i * 8;
        NetWire_PutU32(p, s[i].ip);
        p[4] = (unsigned char)(s[i].localIdx | s[i].head << 1);
        p[5] = s[i].kind;
        p[6] = s[i].colour;
        p[7] = s[i].cls;
    }
    m[50] = (unsigned char)r->mapSet;
    m[51] = (unsigned char)r->teams;
}

/* The map of a match's round, from what was chosen for the match. */
static int MapFor(int mapSet, int matchRound)
{
    return mapSet == MAP_ALL ? (matchRound - 1) % MAP_COUNT : mapSet;
}

/* The seats of the round in progress. */
static void CurrentSeats(Seat *s)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        s[i].ip = gC->a[i].ip;
        s[i].localIdx = gC->a[i].localIdx;
        s[i].kind = gC->a[i].kind;
        s[i].colour = gC->a[i].colour;
        s[i].cls = gC->a[i].cls;
        s[i].head = gC->ahead[i];
    }
}

static unsigned char *PutPowers(unsigned char *p, const Actor *a)
{
    *p++ = a->range;
    *p++ = a->bombsMax;
    *p++ = a->speed;
    *p++ = (unsigned char)(a->pierce | (a->kick << 1));
    *p++ = a->shields;
    *p++ = a->broken;
    return p;
}

/* How long the round has been played, as SYNC carries it. */
static unsigned short Elapsed(void)
{
    long e = gC->now - gC->playStart;

    if (gC->phase != PHASE_PLAY || gC->watching) return NO_ELAPSED;
    return (unsigned short)(e < NO_ELAPSED ? e : NO_ELAPSED - 1);
}

/* A watcher cannot know when the round began: until the referee says, its
 * clock is off (it reads as run out, and a watcher never closes the map). */
static void SetClock(unsigned short elapsed)
{
    gC->playStart = gC->now -
        (elapsed == NO_ELAPSED ? SUDDEN_DEATH_TICKS : (long)elapsed);
}

void Session_SendSync(unsigned long ip)
{
    unsigned char m[SYNC_HEAD + MAX_BOMBS * 5];
    unsigned char *p;
    int i, n = 0;

    NetWire_PutU16(m, gC->round);
    DestroyedMask(m + 2);
    memcpy(m + 2 + MASK_BYTES, gC->taken, MASK_BYTES);
    PutLaid(m + SYNC_LAID);
    p = m + SYNC_LAID + LAID_BYTES;
    *p++ = OutMask();
    *p++ = (unsigned char)gC->closed;
    *p++ = gC->closeFrom;
    NetWire_PutU16(p, Elapsed());
    p += 2;
    for (i = 0; i < MAX_PLAYERS; i++) p = PutPowers(p, &gC->a[i]);
    p++;
    for (i = 0; i < MAX_BOMBS; i++) {
        const CBomb *b = &gC->bombs[i];
        if (!b->on) continue;
        *p++ = (unsigned char)i;
        *p++ = b->col;
        *p++ = b->row;
        *p++ = (unsigned char)(b->range | b->pierce << 7);
        *p++ = (unsigned char)(b->fuse > 0 ? b->fuse : 0);
        n++;
    }
    m[SYNC_HEAD - 1] = (unsigned char)n;
    Session_Send(ip, MSG_SYNC, m, (int)(p - m));
    gC->lastSync = gC->now;
}

static void SendEnd(unsigned long ip)
{
    unsigned char m[END_LEN];

    NetWire_PutU16(m, gC->round);
    m[2] = gC->resultRef;
    m[3] = gC->winner;
    memcpy(m + 4, gC->scores, MAX_PLAYERS);
    m[8] = gC->matchOver;
    DestroyedMask(m + 9);
    m[9 + MASK_BYTES] = OutMask();
    Tally_Put(m + END_BASE);
    Session_Send(ip, MSG_END, m, END_LEN);
}

/* ---- Rounds ---- */

static void EnterResult(void)
{
    gC->haveResult = 1;
    gC->seenAt = 0;
    gC->heldBy = 0;
    gC->phase = PHASE_SCORE;
    gC->phaseStart = gC->now;
    EVENT(gC->winner == WINNER_DRAW ? EV_DRAW : EV_ROUND_WIN);
}

/* Are there two to play against each other in a next round? */
static int SidesStaying(void)
{
    int i, seen = 0;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind != KIND_NONE && !gC->a[i].left)
            seen |= 1 << Round_Team(i);
    }
    return (seen & (seen - 1)) != 0;
}

/* A point for the winner, and for whoever is on its side. */
static void Score(int winner)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind != KIND_NONE && Round_Team(i) == Round_Team(winner))
            gC->scores[i]++;
    }
}

int Match_WinsNeeded(int bestOf)
{
    return bestOf / 2 + 1;
}

/* Drawn rounds count for nobody: four more than agreed, and it ends. */
int Match_RoundsMost(int bestOf)
{
    return bestOf + 4;
}

void Session_EndRound(int winner)
{
    if (gC->phase != PHASE_PLAY) return;
    gC->winner = (unsigned char)winner;
    if (winner >= 0 && winner < MAX_PLAYERS) Score(winner);
    else gC->winner = WINNER_DRAW;
    gC->matchOver = (unsigned char)
        ((gC->winner != WINNER_DRAW &&
          gC->scores[gC->winner] >= Match_WinsNeeded(gC->mBestOf)) ||
         gC->matchRound >= Match_RoundsMost(gC->mBestOf) || !SidesStaying());
    gC->resultRef = gC->refIdx;
    Tally_Close(gC->winner);
    EnterResult();
    /* A machine that had not yet seen the last referee go ignored what I
     * gave since: settle the powers before the round closes. */
    Session_SendSync(0);
    SendEnd(0);
}

/* A new round: five seconds of silence count from here, as for the referee.
 * Otherwise a run of lost LOBBYs before START drops a live member at once. */
static void FreshenMembers(void)
{
    int i;

    for (i = 0; i < gC->nOrder; i++) {
        Peer *p = FindPeer(gC->order[i]);
        if (p) p->lastHeard = gC->now;
    }
}

/* The members, referee order: the machines in the seats, fastest class
 * first, ties in roster order; a server before them all. */
static void Members(const unsigned char *m, unsigned long from)
{
    int i, j, members = 0;
    unsigned char seatClass[MAX_PLAYERS + 1];

    gC->nOrder = 0;
    gC->noSeatRef = (unsigned char)((m[13] & START_NOSEAT) != 0);
    if (gC->noSeatRef) {
        gC->order[0] = from;
        seatClass[0] = CLASS_SERVER;
        gC->nOrder = (unsigned char)++members;
    }
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];

        if (a->kind != KIND_HUMAN || OrderIndex(a->ip) >= 0) continue;
        for (j = members; j > 0 && seatClass[j - 1] < a->cls; j--) {
            gC->order[j] = gC->order[j - 1];
            seatClass[j] = seatClass[j - 1];
        }
        gC->order[j] = a->ip;
        seatClass[j] = a->cls;
        gC->nOrder = (unsigned char)++members;     /* OrderIndex looks */
    }
}

/* The server: those who now have a seat have waited no longer. */
static void Seated_Now(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        Peer *p = gC->a[i].kind == KIND_HUMAN ? FindPeer(gC->a[i].ip) : 0;
        if (p) p->waitFrom = gC->now;
    }
}

/* Take over a round: from a START, mine or the referee's. */
static void ApplyStart(const unsigned char *m, unsigned long from)
{
    int i, mine = 0, ref = m[13] & ~START_NOSEAT;

    gC->round = NetWire_GetU16(m + 1);
    gC->matchRound = m[3];
    if (gC->matchRound == 1) Tally_New();
    gC->mBestOf = m[4];
    gC->mMap = m[5];
    gC->mMapSet = m[50];
    gC->seed = NetWire_GetU32(m + 8);
    gC->mBotLevel = m[12];
    gC->mTeams = m[51];
    memcpy(gC->scores, m + 14, MAX_PLAYERS);
    for (i = 0; i < MAX_PLAYERS; i++) {
        const unsigned char *p = m + 18 + i * 8;
        Actor *a = &gC->a[i];

        a->ip = NetWire_GetU32(p);
        a->localIdx = (unsigned char)(p[4] & 1);
        gC->ahead[i] = (unsigned char)(p[4] >> 1);
        a->kind = p[5];
        a->colour = (unsigned char)(p[6] & 3);
        a->cls = p[7];
        if (a->kind == KIND_HUMAN && a->ip == gC->myIp) mine = 1;
    }
    Members(m, from);
    /* a server is a member without a seat */
    if (gC->noSeatRef && from == gC->myIp) mine = 1;
    if (Serving()) Seated_Now();
    gC->refIdx = (unsigned char)(ref < gC->nOrder ? ref : 0);
    gone = (unsigned char)((1 << gC->refIdx) - 1);
    gC->haveResult = 0;
    gC->matchOver = 0;
    gC->dropped = 0;
    gC->winner = WINNER_DRAW;
    gC->settleAt = 0;
    gC->rushLook = gC->now;
    gC->startAt = gC->idleAt = 0;
    gC->watching = (unsigned char)!mine;
    gC->phaseStart = gC->now;
    gC->lastSync = gC->now;
    gC->refHeard = gC->refSince = gC->now;
    FreshenMembers();
    gC->countAt = 0;
    gC->countShown = 0;
    Round_Setup();
    if (mine) {
        gC->phase = PHASE_WAIT;
        SendRound(MSG_READY, gC->round);
    } else {
        gC->phase = PHASE_PLAY;
        gC->closeAt = gC->now;
        SetClock(NO_ELAPSED);
    }
    SendLobby();
}

static int ColourUsed(const Seat *s, int colour, int self)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (i != self && s[i].kind != KIND_NONE && s[i].colour == colour)
            return 1;
    }
    return 0;
}

static void PickColour(Seat *s, int slot, int want)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (!ColourUsed(s, (want + i) & 3, slot)) break;
    }
    s[slot].colour = (unsigned char)((want + i) & 3);
}

/* Seat a machine's local players in empty (or bot) slots. */
static void SeatMachine(Seat *s, unsigned long ip, int nlocal, int colour,
                        int cls, int head)
{
    int k, i, slot;

    for (k = 0; k < nlocal && k < 2; k++) {
        slot = -1;
        for (i = 0; i < MAX_PLAYERS && slot < 0; i++) {
            if (s[i].kind == KIND_NONE) slot = i;
        }
        for (i = MAX_PLAYERS - 1; i >= 0 && slot < 0; i--) {
            if (s[i].kind == KIND_BOT) slot = i;
        }
        if (slot < 0) return;
        s[slot].kind = KIND_HUMAN;
        s[slot].ip = ip;
        s[slot].localIdx = (unsigned char)k;
        s[slot].cls = (unsigned char)cls;
        s[slot].head = (unsigned char)(head >> 2 * k & HEAD_MASK);
        PickColour(s, slot, (colour + k) & 3);
    }
}

static int Seated(const Seat *s, int kindMask)
{
    int i, n = 0;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (s[i].kind != KIND_NONE && (kindMask & (1 << s[i].kind))) n++;
    }
    return n;
}

static int HasSeat(const Seat *s, unsigned long ip)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (s[i].kind == KIND_HUMAN && s[i].ip == ip) return 1;
    }
    return 0;
}

static unsigned short NextRound(void)
{
    unsigned short r = HighRound();
    r++;    /* 65535 wraps to 0, which means "no round" */
    /* cppcheck-suppress knownConditionTrueFalse */
    return (unsigned short)(r ? r : 1);
}

/* Tell everyone about a new round, then take it over myself. */
static void SendStart(const Seat *s, int matchRound, int bestOf, int mapSet,
                      int level, int teams)
{
    unsigned char m[START_LEN];
    RoundInfo r;

    r.round = NextRound();
    r.matchRound = matchRound;
    r.bestOf = bestOf;
    r.mapSet = mapSet;
    r.mapId = MapFor(mapSet, matchRound);
    r.level = level;
    r.teams = teams;
    r.seed = Random() ^ ((unsigned long)gC->now << 12);
    PutStart(m, s, &r);
    Session_Send(0, MSG_START, m, START_LEN);
    gC->startedBy = gC->myIp;
    ApplyStart(m, gC->myIp);
}

int Session_Alone(void)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) if (gC->peers[i].used) return 0;
    return 1;
}

static int LobbyPeer(const Peer *p)
{
    return p->used && p->lobbyAt && p->version == BT_PROTOCOL_VERSION &&
           p->phase == PHASE_LOBBY;
}

/* Still on the winner's card: not to be left out of a rematch.  The card
 * times out (MATCH_TICKS) and a machine that stops talking is not waited
 * for, so neither is this. */
static int OnCard(const Peer *p, long now)
{
    return p->used && p->lobbyAt && p->version == BT_PROTOCOL_VERSION &&
           (p->phase & ~WATCH_FLAG) == PHASE_MATCH &&
           now - p->lastHeard < LIVENESS_TICKS;
}

int Session_AtCard(void)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        if (OnCard(&gC->peers[i], gC->now)) return 1;
    }
    return 0;
}

/* The machines in the lobby, me included, in address order: all of them,
 * or only those that are ready. */
static void SeatLobby(Seat *s, int readyOnly)
{
    unsigned long last = 0, best;
    const Peer *p;
    int i;

    for (;;) {
        best = 0;
        p = 0;
        if (gC->myIp > last) best = gC->myIp;
        for (i = 0; i < MAX_PEERS; i++) {
            const Peer *q = &gC->peers[i];
            if (LobbyPeer(q) && (q->ready || !readyOnly) && q->ip > last &&
                (best == 0 || q->ip < best)) {
                best = q->ip;
                p = q;
            }
        }
        if (best == 0) break;
        if (best == gC->myIp)
            SeatMachine(s, gC->myIp, gC->nlocal, gC->colour, gC->myClass,
                        gC->head);
        else
            SeatMachine(s, best, p->nlocal, p->colour, p->cls, p->head);
        last = best;
    }
}

/* The server: the ready one who has waited longest and has no seat yet; the
 * lower address of two who came together. */
static const Peer *NextWaiting(const unsigned char *taken)
{
    const Peer *best = 0;
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];

        if (!LobbyPeer(p) || !p->ready || taken[i]) continue;
        if (!best || p->waitFrom - best->waitFrom < 0 ||
            (p->waitFrom == best->waitFrom && p->ip < best->ip))
            best = p;
    }
    return best;
}

static void SeatWaiting(Seat *s)
{
    unsigned char taken[MAX_PEERS];
    const Peer *p;

    memset(taken, 0, sizeof(taken));
    while ((p = NextWaiting(taken)) != 0) {
        taken[p - gC->peers] = 1;
        SeatMachine(s, p->ip, p->nlocal, p->colour, p->cls, p->head);
    }
}

/* The bots asked for, and enough for a match of two. */
static void SeatBots(Seat *s, int bots)
{
    int i, humans;

    humans = Seated(s, 1 << KIND_HUMAN);
    if (humans + bots < 2) bots = 2 - humans;
    for (i = 0; i < MAX_PLAYERS && bots > 0; i++) {
        if (s[i].kind == KIND_NONE) {
            s[i].kind = KIND_BOT;
            PickColour(s, i, i);
            bots--;
        }
    }
}

/* How many robots to add: the leader's choice, or what brings the seats
 * taken up to the server's number. */
static int BotsWanted(const Seat *s, int teams, int fill)
{
    if (teams) return MAX_PLAYERS;
    return fill - Seated(s, (1 << KIND_HUMAN) | (1 << KIND_BOT));
}

/* A new match from the lobby: the leader's to start, or the server's, or,
 * when the leader is idle, the next one's.  Always by the leader's choices. */
static void StartMatch(void)
{
    const Peer *lead = Session_LeaderPeer();
    int teams = lead ? lead->teams : gC->teams;
    int bots = teams ? MAX_PLAYERS : lead ? lead->bots : gC->bots;
    Seat s[MAX_PLAYERS];

    memset(s, 0, sizeof(s));
    if (Serving()) {
        SeatWaiting(s);
        bots = BotsWanted(s, teams, gC->bots);
    } else {
        SeatLobby(s, 1);
    }
    SeatBots(s, bots);
    memset(gC->scores, 0, sizeof(gC->scores));
    if (lead)
        SendStart(s, 1, lead->bestOf, lead->mapId, lead->botLevel, teams);
    else
        SendStart(s, 1, gC->bestOf, gC->mapId, gC->botLevel, teams);
}

/* Those who watched or came during the round take the free seats. */
static void SeatNewcomers(Seat *s)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];
        if (p->used && p->ready && p->version == BT_PROTOCOL_VERSION &&
            (p->phase == PHASE_LOBBY || (p->phase & WATCH_FLAG)) &&
            !HasSeat(s, p->ip))
            SeatMachine(s, p->ip, p->nlocal, p->colour, p->cls, p->head);
    }
}

/* Referee: the next round of this match. */
static void StartNextRound(void)
{
    Seat s[MAX_PLAYERS];
    int i, idx;

    CurrentSeats(s);
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (s[i].kind != KIND_HUMAN) continue;
        idx = OrderIndex(s[i].ip);
        if (idx < 0 || (gone & (1 << idx))) memset(&s[i], 0, sizeof(s[i]));
    }
    SeatNewcomers(s);
    /* two against two, whoever has gone */
    if (gC->mTeams && Seated(s, 1 << KIND_HUMAN)) SeatBots(s, MAX_PLAYERS);
    else if (Serving()) SeatBots(s, BotsWanted(s, 0, gC->bots));
    if (Seated(s, (1 << KIND_HUMAN) | (1 << KIND_BOT)) < 2) {
        gC->matchOver = 1;
        SendEnd(0);
        return;
    }
    SendStart(s, gC->matchRound + 1, gC->mBestOf, gC->mMapSet, gC->mBotLevel,
              gC->mTeams);
}

/* ---- Members and the referee ---- */

static void ToLobby(void)
{
    gC->phase = PHASE_LOBBY;
    gC->watching = 0;
    gC->ready = 0;
    gC->startAt = gC->idleAt = 0;
    SendLobby();
}

static void Advance(int to)
{
    gC->refIdx = (unsigned char)to;
    gC->refHeard = gC->now;
    gC->refSince = gC->now;
    gC->settleAt = 0;
    gC->closeAt = gC->now;
    if (gC->watching) return;
    /* make everyone's picture the union of what each machine saw */
    Session_SendSync(0);
    if (gC->haveResult) SendEnd(0);
}

static void MemberGone(int idx)
{
    int i, next;

    if (idx < 0 || (gone & (1 << idx))) return;
    gone |= (unsigned char)(1 << idx);
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_HUMAN && gC->a[i].ip == gC->order[idx] &&
            gC->phase <= PHASE_PLAY)
            Round_SlotGone(i);
    }
    if (idx != gC->refIdx) {
        /* the others wait for him still, or show his death */
        if (Session_IsReferee() && gC->phase <= PHASE_PLAY) Session_SendSync(0);
        return;
    }
    for (next = gC->refIdx; next < gC->nOrder && (gone & (1 << next)); next++)
        ;
    if (next >= gC->nOrder) {
        ToLobby();        /* watching a match that no longer exists */
        return;
    }
    Advance(next);
}

/* Only the referee says who has dropped out (its SYNC tells the rest), so
 * that all agree.  Anyone may give up on the referee itself. */
static int MayDrop(int idx)
{
    return idx == gC->refIdx || Session_IsReferee();
}

/* A member whose own LOBBY, sent `after` ticks into the round, says it is
 * not playing: it never got START (the leader can vanish half way through
 * sending it) or it has dropped out without our hearing. */
static int Absent(const Peer *p, long after)
{
    return (p->phase == PHASE_LOBBY || p->phase == PHASE_OFF) &&
           p->lobbyAt && p->lobbyAt - gC->phaseStart >= after &&
           gC->phase >= PHASE_WAIT && gC->phase <= PHASE_PLAY;
}

/* May `ip` speak as the referee? Moves the referee on if it may. */
static int FromReferee(unsigned long ip)
{
    int idx = OrderIndex(ip);
    const Peer *cur;

    if (idx < 0 || (gone & (1 << idx)) || idx < gC->refIdx) return 0;
    if (idx == gC->refIdx) return 1;
    if (gC->order[gC->refIdx] == gC->myIp) return 0;
    cur = FindPeer(gC->order[gC->refIdx]);
    if (cur && gC->now - cur->lastHeard < SUSPECT_TICKS &&
        !Absent(cur, LIVENESS_TICKS - LOBBY_SEND_TICKS))
        return 0;
    Advance(idx);
    return 1;
}

/* ---- Incoming ---- */

/* The others know me by the address they see, which need not be the one I
 * found for myself (no default route, a second network, a VPN).  Take
 * theirs, unless somebody still knows me by the one I have. */
static void LearnMyIp(Peer *p, unsigned long mine)
{
    int i;

    if (!mine || mine == p->ip) return;
    p->seesMe = mine;
    /* nor does a server take a player's word: it has no seat, and by a false
     * address one would keep out whoever has that one */
    if (Serving() || mine == gC->myIp || InMatch() || FindPeer(mine)) return;
    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used && gC->peers[i].seesMe == gC->myIp) return;
    }
    gC->myIp = mine;
}

/* ---- Words said ---- */

int Session_Say(int word)
{
    if (word < 1 || word > SAY_WORDS ||
        (gC->said && gC->now - gC->saidAt < SAY_WAIT))
        return 0;
    gC->said = (unsigned char)(((gC->said & ~7) + 8) | word);
    gC->saidAt = gC->now;
    EVENT(EV_SAY);
    SendLobby();
    return 1;
}

/* Every LOBBY repeats the last word: the count tells a new one, so none is
 * lost with a datagram.  One who has just come is not heard on what he said
 * before; one who says more than he may is heard as often as he may. */
static void HearWord(const Peer *p, int said, int known)
{
    Talk *t = &gC->talk[p - gC->peers];
    int word = said & 7;

    if (said == t->said) return;
    t->said = (unsigned char)said;
    if (!known || word < 1 || word > SAY_WORDS ||
        (t->at && gC->now - t->at < SAY_WAIT - 60))
        return;
    t->at = gC->now ? gC->now : 1;
    t->word = (unsigned char)word;
    EVENT(EV_SAY);
}

int Session_Said(unsigned long ip)
{
    const Peer *p;
    const Talk *t;

    if (ip == gC->myIp)
        return gC->said && gC->now - gC->saidAt < SAY_SHOWN ? gC->said & 7 : 0;
    p = FindPeer(ip);
    if (!p) return 0;
    t = &gC->talk[p - gC->peers];
    return t->at && gC->now - t->at < SAY_SHOWN ? t->word : 0;
}

static void OnLobby(Peer *p, const unsigned char *m)
{
    int known = p->lobbyAt && p->version == BT_PROTOCOL_VERSION;

    p->version = m[0];
    p->lobbyAt = gC->now;
    if (p->version != BT_PROTOCOL_VERSION) return;
    p->cls = m[4];
    p->ready = (unsigned char)(m[1] & 1);
    p->full = (unsigned char)(m[1] != LOBBY_FULL || p->cls != CLASS_SERVER ? 0
                              : m[3] < 255 ? m[3] + 1 : 255);
    p->startsIn = (unsigned char)(m[1] >> LOBBY_SECS_SHIFT);
    p->colour = (unsigned char)(m[2] & 3);
    /* a server has no players, and fills up to all four seats */
    p->nlocal = (unsigned char)(p->cls == CLASS_SERVER ? 0
                                : (m[3] & 3) == 2 ? 2 : 1);
    p->head = (unsigned char)Head_Allowed(m[3] >> 2);
    p->phase = m[5];
    p->mapId = (unsigned char)(m[6] % (MAP_ALL + 1));
    p->bestOf = (unsigned char)(m[7] == 1 || m[7] == 5 ? m[7] : 3);
    p->bots = (unsigned char)(m[8] > 3 + (p->cls == CLASS_SERVER)
                              ? 3 : m[8]);
    p->botLevel = (unsigned char)(m[9] > 2 ? 2 : m[9]);
    p->teams = (unsigned char)(m[16] != 0);
    HearWord(p, m[17], known);
    LearnMyIp(p, NetWire_GetU32(m + 10));
    /* Remember the highest round number heard, so new rounds are new. Not
     * in gC->round: this datagram can overtake the START of that very round,
     * which would then look old. */
    if ((short)(NetWire_GetU16(m + 14) - HighRound()) > 0)
        gC->highRound = NetWire_GetU16(m + 14);
}

/* Its numbers count from 1, its map is the one here, and the choice is one
 * that exists. */
static int ValidRound(const unsigned char *m)
{
    return NetWire_GetU16(m + 1) && m[3] && m[5] < MAP_COUNT && m[50] <= MAP_ALL &&
           NetWire_GetU16(m + 6) == Map_Crc(m[5]);
}

static int ValidSeat(const unsigned char *p)
{
    return p[5] <= KIND_BOT && p[4] >> 1 <= HEAD_MOST &&
           (p[5] != KIND_HUMAN || NetWire_GetU32(p) != 0);
}

static int ValidStart(const unsigned char *m)
{
    int i, humans = 0, seated = 0;

    if (m[0] != BT_PROTOCOL_VERSION || !ValidRound(m) || m[12] > 2 ||
        (m[13] & ~START_NOSEAT) >= MAX_PLAYERS || m[51] > 1 ||
        (m[4] != 1 && m[4] != 3 && m[4] != 5))
        return 0;
    for (i = 0; i < MAX_PLAYERS; i++) {
        const unsigned char *p = m + 18 + i * 8;

        if (!ValidSeat(p)) return 0;
        if (p[5] == KIND_HUMAN) humans++;
        if (p[5] != KIND_NONE) seated++;
    }
    return humans >= 1 && seated >= 2;
}

/* Does this START give me a seat? */
static int SeatsMe(const unsigned char *m)
{
    int i, mine = 0;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const unsigned char *p = m + 18 + i * 8;
        if (p[5] == KIND_HUMAN && NetWire_GetU32(p) == gC->myIp) mine = 1;
    }
    return mine;
}

/* A START while I am in no match: is it one I take? */
static int JoinStart(unsigned short round, int mine)
{
    /* the referee may not have heard that I walked out; but if I have
     * readied up again since, its START is one I want */
    if (gC->leftRound && !gC->ready &&
        round == (unsigned short)(gC->leftRound + 1)) {
        SendRound(MSG_LEAVE, round);
        return 0;
    }
    if (gC->phase == PHASE_OFF) {
        if (mine) SendRound(MSG_LEAVE, round);
        return 0;
    }
    return mine || gC->ready;
}

/* Two machines, each believing it led, started a match at once (one had
 * missed the other's LOBBYs): everyone takes the lower address's, whatever
 * its round's number, for each counts on from what it has heard of. */
static int Rival(const unsigned char *m, int mine)
{
    return mine && gC->phase == PHASE_WAIT && gC->matchRound == 1 && m[3] == 1;
}

static void OnStart(unsigned long ip, const unsigned char *m)
{
    unsigned short round;
    int mine;

    if (Serving() || !ValidStart(m)) return;
    round = NetWire_GetU16(m + 1);
    mine = SeatsMe(m);
    if (!InMatch()) {
        if (!JoinStart(round, mine)) return;
    } else if (Rival(m, mine) && ip != gC->startedBy) {
        if (ip > gC->startedBy) return;
    } else {
        if ((short)(round - gC->round) <= 0 || !FromReferee(ip)) return;
        /* FromReferee may have dropped a stale watch */
        if (!InMatch()) return;
    }
    gC->startedBy = ip;
    ApplyStart(m, ip);
}

void Session_CardSeen(long at)
{
    if (!gC->seenAt || gC->seenAt - at > 0) gC->seenAt = at ? at : 1;
}

/* A slow machine had the card up late, or not yet: is it still to be read, so
 * many ticks after the round at most? */
static int Reading(long most)
{
    return gC->seenAt && gC->now - gC->seenAt < READ_TICKS &&
           gC->now - gC->phaseStart < most;
}

/* The next round, which waited for the card to be read. */
static void TakeStart(void)
{
    unsigned long ip = gC->heldBy;

    gC->heldBy = 0;
    if (ip && gC->phase == PHASE_SCORE) OnStart(ip, gC->held);
}

/* The next round comes by the referee's clock.  While my card is being read
 * its START waits here: nobody plays before my READY, so all begin together.
 * One that comes early is somebody's Return, and is taken at once. */
static void StartCame(unsigned long ip, const unsigned char *m)
{
    TakeStart();
    if (gC->phase == PHASE_SCORE && Reading(READ_BY_TICKS) &&
        gC->now - gC->phaseStart >= SCORE_TICKS - 60) {
        gC->heldBy = ip;
        memcpy(gC->held, m, START_LEN);
    } else {
        OnStart(ip, m);
    }
}

static int ValidSync(const unsigned char *m, long len)
{
    int n;

    if (len < SYNC_HEAD) return 0;
    n = m[SYNC_HEAD - 1];
    return n <= MAX_BOMBS && len >= SYNC_HEAD + n * 5;
}

/* Power-ups held.  Only the referee grants them, so its SYNC is the truth: a
 * grant from a referee since lost, which the new one never heard of, is taken
 * back.  Breaks are the owner's to report and only ever go up: a SYNC made
 * before the referee heard of one may arrive after it. */
static void SyncPowers(const unsigned char *p, int mirror)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++, p += SYNC_ACTOR) {
        Actor *a = &gC->a[i];
        if (mirror) {
            a->range = a->bombsMax = 1;
            a->speed = a->pierce = a->kick = a->shields = 0;
        }
        if (p[0] > a->range && p[0] <= RANGE_MAX) a->range = p[0];
        if (p[1] > a->bombsMax && p[1] <= BOMBS_MAX) a->bombsMax = p[1];
        if (p[2] > a->speed && p[2] <= SPEED_MAX) a->speed = p[2];
        a->pierce |= (unsigned char)(p[3] & 1);
        a->kick |= (unsigned char)((p[3] >> 1) & 1);
        if (p[4] > a->shields) a->shields = p[4];
        /* a watcher is only catching up: no noise */
        Round_ShieldBroke(i, p[5], !gC->watching);
    }
}

/* The bombs the SYNC lists and I lack.  A bomb has reached everyone long
 * before it is SYNC_BOMB_AGE old, so the referee drops one it does not list:
 * it has blown up, or its owner was dropped before the referee heard. */
static void SyncBombs(const unsigned char *p, int n, int authority)
{
    unsigned char listed[MAX_BOMBS];
    int i;

    memset(listed, 0, sizeof(listed));
    for (i = 0; i < n; i++, p += 5) {
        if (p[0] >= MAX_BOMBS) continue;
        listed[p[0]] = 1;
        if (gC->bombs[p[0]].on) {
            /* a kick decided by a referee since lost may be news to me */
            if (authority && !Round_Solid(p[1], p[2]))
                Round_SlideBomb(p[0], p[1], p[2]);
            continue;
        }
        Round_AddBomb(p[0], p[1], p[2], p[3] & 0x7F, p[3] >> 7);
        gC->told[p[0]] = 0;
        if (gC->bombs[p[0]].on)     /* it is, unless there is no such tile */
            gC->bombs[p[0]].fuse = p[4];
    }
    for (i = 0; authority && i < MAX_BOMBS; i++) {
        if (!listed[i] && gC->bombs[i].on &&
            gC->bombs[i].fuse <= FUSE_TICKS - SYNC_BOMB_AGE)
            Round_RemoveBomb(i);
    }
}

/* The referee's clock is the round's.  A member takes it when the two are
 * more than CLOCK_SLACK apart, which the wire's delay alone never makes
 * them, so that the clock shown does not twitch. */
static void FollowClock(unsigned short elapsed)
{
    long off = gC->now - gC->playStart - (long)elapsed;

    if (elapsed == NO_ELAPSED) return;
    if (gC->watching ||
        (gC->phase == PHASE_PLAY && (off > CLOCK_SLACK || off < -CLOCK_SLACK)))
        SetClock(elapsed);
}

/* Is this only what somebody says who has lost my referee?  I hear it still,
 * so nothing is taken from him: he would have it dead.  One who hears it no
 * more, or is the referee, wants to know what the others saw. */
static int Overruled(int fromRef)
{
    return !fromRef && !Session_IsReferee() && RefereeLive();
}

static void OnSync(const unsigned char *m, long len, int authority)
{
    const unsigned char *p;
    int i;
    unsigned char out, closed;

    if (!ValidSync(m, len) || Overruled(authority)) return;
    if (authority) ApplyLaid(m + SYNC_LAID);
    ApplyDestroyed(m + 2, authority);
    for (i = 0; i < MASK_BYTES; i++) {
        unsigned char t = m[2 + MASK_BYTES + i];

        if (!authority) t |= gC->taken[i];
        if (t == gC->taken[i]) continue;
        /* one I had as taken lies there still: the floor is looked at anew */
        if (gC->taken[i] & (unsigned char)~t) gC->tileSeq++;
        gC->taken[i] = t;
        gC->takenSeq++;
    }
    p = m + SYNC_LAID + LAID_BYTES;
    out = *p++;
    closed = *p++;
    if (!gC->closed && *p < CLOSE_WAYS) {
        if (*p != gC->closeFrom) gC->closeAt = gC->now;
        gC->closeFrom = *p;
    }
    p++;
    if (authority) FollowClock(NetWire_GetU16(p));
    p += 2;
    SyncPowers(p, authority);
    p += MAX_PLAYERS * SYNC_ACTOR + 1;
    Round_SetClosed(closed);
    ApplyOut(out, authority);
    /* otherwise members hear of bombs from their owners */
    if (authority || gC->watching) SyncBombs(p, m[SYNC_HEAD - 1], authority);
}

/* A result from another than my referee: what one before it decided, or it
 * itself, may be passed on.  A referee decides for itself. */
static int PassedOn(int ref)
{
    if (Session_IsReferee()) return ref < gC->refIdx;
    return ref <= gC->refIdx || !RefereeLive();
}

static void OnEnd(const unsigned char *m, int authority)
{
    int fresh = !gC->haveResult;
    unsigned char ref = m[2];

    if (ref > MAX_PLAYERS) return;      /* a server and four Macs */
    if (!authority && !PassedOn(ref)) return;
    if (!fresh && ref >= gC->resultRef) {
        /* the same referee may still call the match off */
        if (ref == gC->resultRef && m[8]) gC->matchOver = 1;
        return;
    }
    gC->resultRef = ref;
    gC->winner = (unsigned char)(m[3] < MAX_PLAYERS ? m[3] : WINNER_DRAW);
    memcpy(gC->scores, m + 4, MAX_PLAYERS);
    gC->matchOver = (unsigned char)(m[8] != 0);
    ApplyDestroyed(m + 9, authority);
    ApplyOut(m[9 + MASK_BYTES], authority);
    Tally_Get(m + END_BASE);
    if (fresh) EnterResult();
}

/*
 * Messages of the round in progress.  OnRound has checked the length; each
 * handler checks that the fields are in range and that the sender may say it,
 * and only then applies it.
 */
/* Can a player be there?  Nobody stands on the rim: WalkOn would lead off the
 * field from it. */
static int Inside(int x, int y)
{
    return x >= UNIT && x <= (MAP_COLS - 2) * UNIT &&
           y >= UNIT && y <= (MAP_ROWS - 2) * UNIT;
}

/* One actor of a POS: its own machine tells of it, or the referee. */
static void OnActorPos(unsigned long ip, const unsigned char *m)
{
    int slot = m[0], x, y, dir;
    unsigned long owner;
    Actor *a;

    if (slot >= MAX_PLAYERS) return;
    owner = SlotOwner(slot);
    if (owner != ip &&
        (owner == gC->myIp || OrderIndex(ip) != gC->refIdx))
        return;
    x = NetWire_GetU16(m + 2);
    y = NetWire_GetU16(m + 4);
    if (m[1] & POS_TAUNT) Taunt(slot);
    if (m[1] & POS_SPARK) {
        if (Spark_On(slot) && x < RIM_CELLS * UNIT) gC->spark[slot].to = (short)x;
        return;
    }
    if (!gC->a[slot].alive || !Inside(x, y)) return;
    a = &gC->a[slot];
    a->tx = (short)x;
    a->ty = (short)y;
    dir = m[1] & ~(POS_WALKS | POS_TAUNT);
    if (dir >= DIR_UP && dir <= DIR_RIGHT) a->facing = (unsigned char)dir;
    a->walks = (unsigned char)((m[1] & POS_WALKS) != 0);
    a->unheard = 0;
}

static void OnPos(unsigned long ip, const unsigned char *m, long len)
{
    long at;

    if (gC->phase > PHASE_SCORE) return;
    for (at = 2; at + POS_ENTRY <= len && at < 2 + MAX_PLAYERS * POS_ENTRY;
         at += POS_ENTRY)
        OnActorPos(ip, m + at);
}

/* Is this tile where a player can be by now, whose last place I know?  A slow
 * Mac's may be a good way back. */
static int Near(const Actor *a, int col, int row)
{
    int dx = a->tx / UNIT - col, dy = a->ty / UNIT - row;

    return dx <= NEAR_TILES && dx >= -NEAR_TILES &&
           dy <= NEAR_TILES && dy >= -NEAR_TILES;
}

/* The referee, of a bomb laid: has the player one to lay, and there?  Right
 * after a change of referee I may not know yet that his last one blew up. */
static int MayLay(int slot, int col, int row)
{
    const CBomb *b = &gC->bombs[slot * BOMBS_PER_SLOT];
    int i, live = 0;

    for (i = 0; i < BOMBS_PER_SLOT; i++) live += b[i].on;
    return Near(&gC->a[slot], col, row) &&
           (live < gC->a[slot].bombsMax ||
            (gC->refIdx && gC->now - gC->refSince < LIVENESS_TICKS));
}

/* The bomb this tells of has blown up already: the referee's word of that
 * came first.  Only this once, and not long after. */
static int Blown(int id)
{
    unsigned short at = gC->blownAt[id];

    gC->blownAt[id] = 0;
    return at && (unsigned short)(gC->now - at) < SYNC_BOMB_AGE;
}

static int ValidBomb(unsigned long ip, const unsigned char *m)
{
    return m[2] < MAX_BOMBS && m[3] == m[2] / BOMBS_PER_SLOT &&
           gC->phase <= PHASE_PLAY && SlotOwner(m[3]) == ip &&
           gC->a[m[3]].alive && !Round_Solid(m[4], m[5]) &&
           (gC->phase == PHASE_PLAY ||
            gC->now - gC->phaseStart >= 2 * COUNT_STEP);   /* nobody walks */
}

static void OnBomb(unsigned long ip, const unsigned char *m)
{
    const Actor *a;
    int range = m[6], pierce = m[7];

    if (!ValidBomb(ip, m) || Blown(m[2])) return;
    a = &gC->a[m[3]];
    if (!gC->bombs[m[2]].on) {      /* else the referee's SYNC told me first */
        if (Session_IsReferee()) {
            if (!MayLay(m[3], m[4], m[5])) return;
            if (range > a->range) range = a->range;
            pierce = pierce && a->pierce;
        }
        Round_AddBomb(m[2], m[4], m[5], range, pierce);
    }
    gC->told[m[2]] = 1;
}

static int ValidBlast(const unsigned char *m)
{
    return m[2] < MAX_BOMBS && m[3] < MAP_COLS && m[4] < MAP_ROWS &&
           m[5] < MAX_PLAYERS;
}

/* A bomb goes whose owner has not told me of it, and it is young or new to me:
 * his word is on its way, and must not lay it again. */
static void NoteBlown(unsigned long ip, int id)
{
    const CBomb *b = &gC->bombs[id];
    unsigned long owner = SlotOwner(id / BOMBS_PER_SLOT);

    if (!gC->told[id] && owner != ip && owner != gC->myIp &&
        (!b->on || b->fuse > FUSE_TICKS - SYNC_BOMB_AGE)) {
        gC->blownAt[id] = (unsigned short)gC->now;
        if (!gC->blownAt[id]) gC->blownAt[id]--;    /* 0: it did not */
    }
    gC->told[id] = 0;
}

static void OnBlast(unsigned long ip, const unsigned char *m, long len)
{
    int i, cell;

    if (!ValidBlast(m) || len < BLAST_HEAD + m[10] || !FromReferee(ip))
        return;
    NoteBlown(ip, m[2]);
    Round_Blast(m[2], m[3], m[4], m[5], m + 6);
    for (i = 0; i < m[10]; i++) {
        cell = m[BLAST_HEAD + i];
        if (cell < MAP_CELLS) Round_Burn(cell % MAP_COLS, cell / MAP_COLS);
    }
}

/* A player's own machine asks me, the referee, for something. */
static int MayAsk(unsigned long ip, const unsigned char *m)
{
    return m[2] < MAX_PLAYERS && Session_IsReferee() &&
           gC->phase == PHASE_PLAY && SlotOwner(m[2]) == ip;
}

static void OnClaim(unsigned long ip, const unsigned char *m)
{
    if (MayAsk(ip, m) && Near(&gC->a[m[2]], m[3], m[4]))
        Round_RefGrant(m[2], m[3], m[4]);
}

static void OnKick(unsigned long ip, const unsigned char *m)
{
    if (MayAsk(ip, m) && Near(&gC->a[m[2]], m[3], m[4]))
        Round_RefKick(m[2], m[3], m[4], m[5]);
}

static void OnSlide(unsigned long ip, const unsigned char *m)
{
    if (!FromReferee(ip) || gC->phase > PHASE_PLAY) return;
    Round_SlideBomb(m[2], m[3], m[4]);
}

static void OnShove(unsigned long ip, const unsigned char *m)
{
    if (m[4] == SHOVE_ASK) {
        if (MayAsk(ip, m)) Spark_RefShove(m[2], m[3]);
    } else if (FromReferee(ip) && m[2] < MAX_PLAYERS && m[4] <= SHOVE_LOST &&
               gC->phase <= PHASE_PLAY) {
        Spark_Shove(m[2], m[3], m[4]);
    }
}

static void OnGrant(unsigned long ip, const unsigned char *m)
{
    if (m[2] >= MAX_PLAYERS || m[3] >= MAP_COLS || m[4] >= MAP_ROWS ||
        !FromReferee(ip))
        return;
    Round_Grant(m[2], m[3], m[4], m[5]);
}

static void OnHit(unsigned long ip, const unsigned char *m)
{
    if (m[2] >= MAX_PLAYERS || gC->phase > PHASE_SCORE ||
        SlotOwner(m[2]) != ip)
        return;
    Round_ShieldBroke(m[2], m[3], 1);
}

static void OnKilled(unsigned long ip, const unsigned char *m)
{
    if (m[2] >= MAX_PLAYERS || SlotOwner(m[2]) != ip) return;
    Round_Knock(m[2], m[3], m[4]);
}

/* Shortest body of each type, from MSG_FIRST (SYNC checks itself). */
static const unsigned char kMinLen[MSG_LAST - MSG_FIRST + 1] = {
    LOBBY_LEN, START_LEN, 2, 8, 8, BLAST_HEAD, 5, 6, 5, END_LEN, 2, 2, 4,
    6, 5, 5
};

/* What a player or a bomb does. */
static void OnDeed(unsigned long ip, unsigned char type,
                   const unsigned char *m, long len)
{
    switch (type) {
    case MSG_POS:    OnPos(ip, m, len);       break;
    case MSG_BOMB:   OnBomb(ip, m);           break;
    case MSG_BLAST:  OnBlast(ip, m, len);     break;
    case MSG_CLAIM:  OnClaim(ip, m);          break;
    case MSG_GRANT:  OnGrant(ip, m);          break;
    case MSG_KILLED: OnKilled(ip, m);         break;
    case MSG_HIT:    OnHit(ip, m);            break;
    case MSG_KICK:   OnKick(ip, m);           break;
    case MSG_SLIDE:  OnSlide(ip, m);          break;
    case MSG_SHOVE:  OnShove(ip, m);          break;
    default:         break;
    }
}

/* A message of the round in progress, from a machine in the match. */
static void OnRound(unsigned long ip, unsigned char type,
                    const unsigned char *m, long len)
{
    int fromRef = OrderIndex(ip) == gC->refIdx;

    if (fromRef) gC->refHeard = gC->now;
    if (len < kMinLen[type - MSG_FIRST]) return;

    if (type == MSG_END) {
        OnEnd(m, fromRef);
    } else if (type == MSG_SYNC) {
        OnSync(m, len, fromRef);
        /* he follows me now, and may have refused the result before */
        if (!fromRef && Session_IsReferee() && gC->haveResult) SendEnd(ip);
    } else {
        OnDeed(ip, type, m, len);
    }
}

/* Types outside this protocol: 1..8 are protocol 6 and older. */
static void OtherType(Peer *p, unsigned char type)
{
    if (p && type < MSG_FIRST) {
        p->version = 0;
        p->lobbyAt = gC->now;
    }
}

/* The rest only counts from a machine that is in my match. */
static void OnMember(unsigned long ip, unsigned char type,
                     const unsigned char *m, long len)
{
    int idx;

    if (!InMatch()) return;
    idx = OrderIndex(ip);
    if (idx < 0) return;
    if (type == MSG_LEAVE) {
        /* one of an earlier round is old news: they are back since */
        if ((short)(NetWire_GetU16(m) - gC->round) >= 0) MemberGone(idx);
        return;
    }
    if (NetWire_GetU16(m) != gC->round || (gone & (1 << idx))) return;
    OnRound(ip, type, m, len);
}

static int FromOther(unsigned long ip, const unsigned char *m, long len)
{
    return ip != 0 && ip != gC->myIp && len >= 0 && (len == 0 || m != 0);
}

void Session_Message(unsigned long ip, unsigned char type, const void *data,
                     long len, long now)
{
    const unsigned char *m = (const unsigned char *)data;
    Peer *p;

    gC->now = now;
    if (!FromOther(ip, m, len)) return;
    p = AddPeer(ip);
    if (p) p->lastHeard = now;

    if (type == MSG_LOBBY) {
        if (p && len >= LOBBY_LEN) OnLobby(p, m);
    } else if (type < MSG_FIRST || type > MSG_LAST) {
        OtherType(p, type);
    } else if (len < 2) {
        return;
    } else if (type == MSG_START) {
        if (len >= START_LEN) StartCame(ip, m);
    } else if (type == MSG_READY) {
        if (p) p->readyRound = NetWire_GetU16(m);
    } else {
        /* it may be of that round: where somebody is can wait */
        if (type != MSG_POS) TakeStart();
        OnMember(ip, type, m, len);
    }
}

void Session_PeerUp(unsigned long ip, const char *name, long now)
{
    Peer *p;

    gC->now = now;
    p = AddPeer(ip);
    if (!p) return;
    p->lastHeard = now;
    CopyName(p->name, name);
    SendLobby();
}

void Session_PeerDown(unsigned long ip)
{
    Peer *p = FindPeer(ip);
    int idx;

    TakeStart();
    if (InMatch()) {
        idx = OrderIndex(ip);
        if (idx >= 0 && MayDrop(idx)) MemberGone(idx);
    }
    if (p) p->used = 0;
}

/* ---- Lobby ---- */

/* Never a server.  A server itself leads nobody: it asks who does. */
const Peer *Session_LeaderPeer(void)
{
    const Peer *lead = 0;
    unsigned long below = Serving() ? 0xFFFFFFFFUL : gC->myIp;
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];
        if (LobbyPeer(p) && p->cls != CLASS_SERVER && p->ip < below) {
            lead = p;
            below = p->ip;
        }
    }
    return lead;
}

/* A server that is up, in its lobby or in a match. */
static const Peer *ServerPeer(void)
{
    int i;

    for (i = 0; i < gC->peerEnd; i++) {
        const Peer *p = &gC->peers[i];
        if (p->used && p->lobbyAt && p->version == BT_PROTOCOL_VERSION &&
            p->cls == CLASS_SERVER && p->phase != PHASE_OFF)
            return p;
    }
    return 0;
}

int Session_Leader(void)
{
    return Session_LeaderPeer() == 0;
}

void Session_LobbySeats(Seat *seats)
{
    const Peer *lead = Session_LeaderPeer();
    const Peer *server = ServerPeer();
    int bots = lead ? lead->bots : gC->bots;

    memset(seats, 0, MAX_PLAYERS * sizeof(*seats));
    SeatLobby(seats, 0);
    if (server)
        bots = BotsWanted(seats, lead ? lead->teams : gC->teams, server->bots);
    /* waiting to join a running match: no bots are coming to this lobby */
    if (!Session_MatchElsewhere()) SeatBots(seats, bots);
}

/* Whether that is true of a machine that has told of itself. */
static int AnyPeer(int (*is)(const Peer *))
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];
        if (p->used && p->lobbyAt && is(p)) return 1;
    }
    return 0;
}

static int OldOrNew(const Peer *p)
{
    return p->version != BT_PROTOCOL_VERSION;
}

static int InRound(const Peer *p)
{
    int phase = p->phase & ~WATCH_FLAG;

    return !OldOrNew(p) && phase >= PHASE_WAIT && phase != PHASE_MATCH;
}

int Session_MatchElsewhere(void)
{
    return AnyPeer(InRound);
}

void Session_NetStarted(int ok, long now)
{
    gC->netPending = (unsigned char)!ok;
    gC->netRetryAt = now + NET_RETRY_TICKS;
}

/* Trying again drops every stream, so never under a match, nor while some
 * machine is connected to us. */
int Session_NetRetryDue(long now)
{
    int i;

    if (!gC->netPending || gC->phase >= PHASE_WAIT ||
        now - gC->netRetryAt < 0)
        return 0;
    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used) return 0;
    }
    return 1;
}

int Session_OtherVersion(void)
{
    return AnyPeer(OldOrNew);
}

static int AllReady(void);

static short CountStep(void)
{
    return gC->matchRound <= 1 ? COUNT_STEP_FIRST : COUNT_STEP;
}

short Session_Countdown(void)
{
    long left;

    if (gC->phase != PHASE_WAIT || !gC->countAt) return 0;
    left = 3 - (gC->now - gC->countAt) / CountStep();
    return (short)(left < 1 ? 1 : left);
}

/* Everyone has the round (or has had long enough): 3, 2, 1, play.  The
 * count does not stop for a machine that leaves. */
static void WaitTick(void)
{
    short n;

    if (!gC->countAt) {
        if (!AllReady() && gC->now - gC->phaseStart < READY_TIMEOUT_TICKS)
            return;
        gC->countAt = gC->now ? gC->now : 1;
    }
    if (gC->now - gC->countAt >= 3L * CountStep()) {
        gC->phase = PHASE_PLAY;
        gC->playStart = gC->closeAt = gC->now;
        EVENT(EV_ROUND_START);
        return;
    }
    n = Session_Countdown();
    if (n != gC->countShown) {
        gC->countShown = (unsigned char)n;
        EVENT(EV_COUNTDOWN);
    }
}

/* Who is in the lobby besides me. */
typedef struct {
    int unknown;        /* connected and not heard from, or at the card */
    int idle, ready;
    int readyBelow;     /* ... at a lower address than mine */
} Company;

static void CountCompany(Company *n)
{
    int i;

    memset(n, 0, sizeof(*n));
    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];
        /* connected and not heard from yet: not alone after all.  LOBBY is
         * UDP, so give it as long as a silent machine gets. */
        if (p->used && !p->lobbyAt &&
            gC->now - p->lastHeard < LIVENESS_TICKS)
            n->unknown++;
        n->unknown += OnCard(p, gC->now);
        if (!LobbyPeer(p)) continue;
        if (!p->ready) n->idle++;
        else n->ready++;
        if (p->ready && p->ip < gC->myIp) n->readyBelow++;
    }
}

/* Is the start mine?  A server's, where there is one; else the leader's, or
 * with an idle leader that of the first who is ready. */
static int MayStart(const Company *n)
{
    if (Session_MatchElsewhere()) return 0;
    if (Serving()) return 1;
    return gC->ready && !ServerPeer() && !n->readyBelow;
}

/* Some are not ready.  Once enough are, a time runs; is it up? */
static int IdleUp(int enough)
{
    if (!enough) {
        gC->idleAt = 0;
        return 0;
    }
    if (!gC->idleAt) {
        gC->idleAt = gC->now ? gC->now : 1;
        SendLobby();                    /* everybody sees the count at once */
    }
    return gC->now - gC->idleAt >= START_IDLE_TICKS;
}

int Session_StartsIn(void)
{
    int i, left = IdleLeft();

    for (i = 0; i < MAX_PEERS && gC->phase == PHASE_LOBBY; i++) {
        const Peer *p = &gC->peers[i];
        int his = p->startsIn - (int)((gC->now - p->lobbyAt) / 60);

        if (LobbyPeer(p) && his > left) left = his;
    }
    return left;
}

static void LobbyTick(void)
{
    Company n;
    int alone;

    CountCompany(&n);
    alone = !n.ready && !n.idle;
    /* a server with nobody there has nobody to play with */
    if (!MayStart(&n) || n.unknown || (Serving() && alone)) {
        gC->startAt = gC->idleAt = 0;
        return;
    }
    if (n.idle) {
        gC->startAt = 0;
        if (IdleUp(n.ready > 0)) StartMatch();
        return;
    }
    gC->idleAt = 0;
    if (!gC->startAt) gC->startAt = gC->now ? gC->now : 1;
    if (alone || gC->now - gC->startAt >= START_SETTLE_TICKS) StartMatch();
}

/* ---- Public ---- */

void Session_Init(unsigned long myIp, const char *name, int speedClass,
                  unsigned long seed)
{
    memset(gC, 0, sizeof(*gC));
    gC->myIp = myIp ? myIp : 0x7F000001UL;
    gC->noNet = (unsigned char)!myIp;
    gC->myClass = (unsigned char)speedClass;
    CopyName(gC->myName, name);
    gC->nlocal = 1;
    gC->bestOf = 3;
    gC->bots = 0;
    if (Serving()) {            /* no players; robots for all four seats */
        gC->nlocal = 0;
        gC->bots = MAX_PLAYERS;
    }
    gC->botLevel = 1;
    gC->colour = (unsigned char)(myIp & 3);
    gC->rng = seed ^ myIp ^ 0x5A5A5A5AUL;
    gC->winner = WINNER_DRAW;
    gC->plan.slot = -1;
    TileMap_Load(0, 0);
}

void Session_EnterLobby(void)
{
    if (gC->phase == PHASE_OFF) ToLobby();
}

void Session_LeaveMatch(void)
{
    TakeStart();
    if (!InMatch()) return;
    if (!gC->watching) {
        SendRound(MSG_LEAVE, gC->round);
        gC->leftRound = gC->round;
    }
    ToLobby();
}

void Session_Quit(void)
{
    Session_LeaveMatch();
    gC->phase = PHASE_OFF;
    gC->ready = 0;
    SendLobby();
}

/* The winner's card, after the last round's.  Each machine goes there on its
 * own, by the clock or by Return: the result is already everyone's. */
static void ShowMatch(void)
{
    gC->phase = PHASE_MATCH;
    gC->phaseStart = gC->now;
}

void Session_Continue(void)
{
    TakeStart();
    if (gC->phase == PHASE_SCORE && gC->matchOver &&
        gC->now - gC->phaseStart >= ROUND_SETTLE_TICKS)
        ShowMatch();
    else if (gC->phase == PHASE_SCORE && Session_IsReferee() && !gC->matchOver &&
        gC->now - gC->phaseStart >= ROUND_SETTLE_TICKS)
        StartNextRound();
    else if (gC->phase == PHASE_MATCH)
        ToLobby();
}

/* Cut off from the referee while others still follow it, nobody would ever
 * tell me how the round went: give it up and wait in the lobby. */
static int Stalled(void)
{
    if (!InMatch() || Session_IsReferee()) return 0;
    if (gC->phase <= PHASE_PLAY)
        return gC->now - gC->refHeard >= STALL_TICKS;
    return gC->phase == PHASE_SCORE && !gC->matchOver &&
           gC->now - gC->phaseStart >= SCORE_TICKS + STALL_TICKS;
}

/* How long nothing from a member. Some of us may have heard little of each
 * other while a referee passed the news on, so each gets the full five
 * seconds when the referee changes. */
static long Silence(const Peer *p)
{
    long a = gC->now - p->lastHeard, b = gC->now - gC->refSince;

    return a < b ? a : b;
}

static void Liveness(void)
{
    int i;

    for (i = 0; i < gC->nOrder && InMatch(); i++) {
        const Peer *p;
        if (gC->order[i] == gC->myIp || (gone & (1 << i)) || !MayDrop(i))
            continue;
        p = FindPeer(gC->order[i]);
        /* a member not heard of yet gets the same five seconds */
        if (p ? Silence(p) >= LIVENESS_TICKS ||
                    Absent(p, LIVENESS_TICKS)
              : gC->now - gC->phaseStart >= LIVENESS_TICKS)
            MemberGone(i);
    }
    for (i = 0; i < gC->peerEnd; i++) {
        if (gC->peers[i].used &&
            gC->now - gC->peers[i].lastHeard >= LOBBY_FORGET_TICKS &&
            gC->peers[i].lobbyAt) {
            gC->peers[i].lobbyAt = 0;
            gC->peers[i].ready = 0;
            gC->peers[i].phase = PHASE_OFF;
        }
    }
}

static void AdmitLateJoiners(void)
{
    unsigned char m[START_LEN];
    Seat s[MAX_PLAYERS];
    RoundInfo r;
    int i;

    for (i = 0; i < gC->peerEnd; i++) {
        Peer *p = &gC->peers[i];
        if (!LobbyPeer(p) || !p->ready || p->joinSent == gC->round)
            continue;
        /* A member still in its lobby two seconds on never got START.  Once
         * play has begun it is too late: a machine that restarted would
         * come back with a fresh board; Liveness drops it instead. */
        if (OrderIndex(p->ip) >= 0 &&
            (gC->phase != PHASE_WAIT ||
             gC->now - gC->phaseStart < 2 * LOBBY_SEND_TICKS ||
             p->readyRound == gC->round ||
             (gone & (1 << OrderIndex(p->ip)))))
            continue;
        p->joinSent = gC->round;
        CurrentSeats(s);
        r.round = gC->round;
        r.matchRound = gC->matchRound;
        r.bestOf = gC->mBestOf;
        r.mapId = gC->mMap;
        r.mapSet = gC->mMapSet;
        r.level = gC->mBotLevel;
        r.teams = gC->mTeams;
        r.seed = gC->seed;
        PutStart(m, s, &r);
        Session_Send(p->ip, MSG_START, m, START_LEN);
        Session_SendSync(p->ip);
        if (gC->haveResult) SendEnd(p->ip);
    }
}

static int AllReady(void)
{
    int i;

    for (i = 0; i < gC->nOrder; i++) {
        const Peer *p;
        if (gC->order[i] == gC->myIp || (gone & (1 << i))) continue;
        p = FindPeer(gC->order[i]);
        if (!p || p->readyRound != gC->round) return 0;
    }
    return 1;
}

/* The results stay up a while, then the next round or the winner. */
static void ScoreTick(void)
{
    if (Reading(gC->heldBy ? READ_BY_TICKS : STALL_TICKS) ||
        gC->now - gC->phaseStart < SCORE_TICKS) return;
    TakeStart();
    if (gC->phase != PHASE_SCORE) return;
    if (gC->matchOver) {
        ShowMatch();
    } else if (Session_IsReferee()) {
        StartNextRound();
    }
}

/* What the referee does for machines that are behind. */
static void RefereeUpkeep(void)
{
    if (gC->phase != PHASE_MATCH) AdmitLateJoiners();
    if (gC->phase == PHASE_PLAY && gC->now - gC->lastSync >= SYNC_TICKS)
        Session_SendSync(0);
}

/* A match with no person left in it is not played out. */
static int AnyPerson(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_HUMAN && !Session_SlotLeft(i)) return 1;
    }
    return 0;
}

/* The server reads no card, and plays no match by itself. */
static void ServerTick(void)
{
    if (gC->phase == PHASE_MATCH) ToLobby();
    else if (InMatch() && !AnyPerson()) Session_LeaveMatch();
}

/* For the lobby screen. */
static void NoteServer(void)
{
    const Peer *p = ServerPeer();
    int i;

    gC->serverHere = (unsigned char)(p != 0);
    gC->serverFull = 0;
    for (i = 0; i < gC->peerEnd; i++) {
        if (gC->peers[i].used && gC->peers[i].full)
            gC->serverFull = gC->peers[i].full;
    }
}

/* cppcheck-suppress unusedFunction ; server/server.c calls it */
void Session_PutFull(unsigned char *m, int before)
{
    PutLobby(m, 0);
    m[1] = LOBBY_FULL;
    m[3] = (unsigned char)(before < 255 ? before : 255);
}

void Session_Tick(long now, short dt)
{
    gC->now = now;
    Liveness();
    if (Serving()) ServerTick();
    else NoteServer();
    if (Stalled()) {
        Session_LeaveMatch();
        gC->dropped = 1;
    }

    switch (gC->phase) {
    case PHASE_LOBBY:
        LobbyTick();
        break;
    case PHASE_WAIT:
        WaitTick();
        Round_Tick(dt);
        break;
    case PHASE_PLAY:
        Round_Tick(dt);
        break;
    case PHASE_SCORE:
        Round_Tick(dt);
        ScoreTick();
        break;
    case PHASE_MATCH:
        if (now - gC->phaseStart >= MATCH_TICKS) ToLobby();
        break;
    default:
        break;
    }

    if (InMatch() && Session_IsReferee()) RefereeUpkeep();
    Heartbeat();
}
