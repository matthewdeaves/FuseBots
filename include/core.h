/*
 * core.h -- FuseBots 2.0 game core: lobby, roster, referee, rounds.
 *
 * No Toolbox, no drawing, no sockets: all state is in one Core struct so the
 * host simulator (tests/test_sim.c) can run several complete machines in one
 * process. The platform supplies Net_Out(); the screens read the state.
 *
 * Positions are in units of 256 per tile on every machine, whatever its tile
 * size. Gameplay timers count deltaTicks; network timers compare `now`
 * (TickCount) values.
 */
#ifndef CORE_H
#define CORE_H

#include "coredefs.h"

#define BT_PROTOCOL_VERSION 11

#define MAP_CELLS       (MAP_COLS * MAP_ROWS)
#define MASK_BYTES      ((MAP_CELLS + 7) / 8)
#define MAP_COUNT       3
#define MAP_ALL         MAP_COUNT   /* as a choice: all of them in turn */
#define UNIT            256
#define BOMBS_PER_SLOT  8
#define MAX_PEERS       8
#define NAME_LEN        12

#define RANGE_MAX       8
#define BOMBS_MAX       6
#define SPEED_MAX       3
#define HIT_INSET           32    /* a flame kills this far into a tile */
#define SHIELD_SAFE_TICKS 90  /* no flame hurts just after a shield breaks */

/* ticks */
#define FUSE_TICKS          180
#define FLAME_TICKS         30
#define CRUMBLE_TICKS       24
#define DEATH_TICKS         60
#define ROUND_SETTLE_TICKS  90
#define SCORE_TICKS         300
#define READ_TICKS          170  /* a card is seen whole at least so long */
#define READ_BY_TICKS       540  /* ... but the others wait no longer */
#define MATCH_TICKS         900
#define READY_TIMEOUT_TICKS 300
#define COUNT_STEP_FIRST    45   /* per number, first round of a match */
#define COUNT_STEP          30   /* per number, later rounds */
#define LIVENESS_TICKS      300
#define SUSPECT_TICKS       120
#define STALL_TICKS         900  /* in a match, nothing from the referee */
#define LOBBY_SEND_TICKS    60
#define MATCH_BEAT_TICKS    30  /* oftener in a match: a run of lost UDP LOBBYs
                                 * must not look like a dead machine */
#define LOBBY_FORGET_TICKS  600  /* ten lost datagrams in a row */
#define START_SETTLE_TICKS  60
/* enough are ready and some are not: so long, then it starts without them */
#define START_IDLE_TICKS    1200
#define DANGER_TICKS        60   /* the last second of a fuse: marked */
#define SUDDEN_DEATH_TICKS  4800
#define CLOSE_TICKS         15
#define CLOSE_WARN          60   /* the first walls are marked, then fall */
#define CLOSE_RESTS         { 600, 1500, 1200 }  /* the middle field: Garden, Factory, Ice */
#define CLOSE_AHEAD         4    /* walls to mark: half a second and more
                                  * whatever the time between them */
#define CLOSE_UNSET         0xFF
/* with a person out: the most left before sudden death.  The walls themselves keep their pace: at ten ticks they, not the
 * players, ended more than a third of the rounds */
#define OUT_TICKS           600
/* Positions, and which way a player walks: news of a turn, a start or a stop
 * goes soon, of a straight walk less often (Round: WalkOn). */
#define POS_SEND_TICKS      12
#define POS_TURN_TICKS      2
#define POS_BEAT_TICKS      30
#define POS_WALKS           8       /* flag beside the facing */
#define POS_SPARK           16      /* ... it is a spark's place on the rim */
#define POS_TAUNT           32      /* ... it taunts */
#define TAUNT_TICKS         45      /* so long, and */
#define TAUNT_WAIT          120     /* so long from one to the next */
#define STAND_TICKS         3       /* this long on a spot is standing */
/* A slow Mac pays milliseconds for every datagram, in or out, whatever its
 * size. To or from one, positions go this often, and only by way of the
 * referee: see Session_SendPositions. */
#define POS_SLOW_TICKS      24
#define POS_SLOW_TURN       6
#define POS_SLOW_WATCH      12      /* to one that only watches */
/* Between machines of one match LOBBY only fills silences of MATCH_BEAT_TICKS
 * and tells of a new phase; this often it goes all the same. */
#define MATE_LOBBY_TICKS    180
/* To or from a slow Mac when one of the two does not play: nobody counts on
 * hearing it, and LOBBY_FORGET_TICKS is far off. */
#define IDLE_LOBBY_TICKS    90
#define SYNC_TICKS          120
#define CLAIM_RETRY_TICKS   60
#define KICK_RETRY_TICKS    20
#define SLIDE_TICKS         4      /* a kicked bomb takes for each tile */
#define KICK_FUSE_TICKS     30     /* with less left a bomb stays where it is:
                                    * half a second to see where it will blast */
#define GHOST_BOMB_TICKS    300

/* The shape of the flame on a tile (flamePiece): the centre of a blast, a
 * straight piece across or down, or the far end of an arm. */
enum { FLAME_CENTRE = 0, FLAME_ACROSS, FLAME_UPDOWN, FLAME_END_UP,
       FLAME_END_DOWN, FLAME_END_LEFT, FLAME_END_RIGHT };

enum { KIND_NONE = 0, KIND_HUMAN, KIND_BOT };
enum { PHASE_OFF = 0, PHASE_LOBBY, PHASE_WAIT, PHASE_PLAY, PHASE_SCORE,
       PHASE_MATCH };
/* notes/powerups.md */
enum { PW_NONE = 0, PW_FLAME, PW_BOMB, PW_SPEED, PW_SHIELD, PW_PIERCE,
       PW_KICK, PW_COUNT };

#define WINNER_DRAW 0xFF
/* The speed class of fusebots-server: it referees with no seat */
#define CLASS_SERVER 255
/* START, beside the referee's index: the sender referees with no seat */
#define START_NOSEAT 0x80
#define LOBBY_LEN    18
#define START_LEN    52
/* LOBBY's ready byte: 0 or 1; LOBBY_FULL from a server to one Mac more than
 * it has room for; and above those the seconds until it starts all the same */
#define LOBBY_FULL   2
#define LOBBY_SECS_SHIFT 2
/* Tally.by and Tally.chain, where it is no slot */
#define CAUGHT_WALL 0xFE    /* crushed by sudden death */
#define CAUGHT_NONE 0xFF    /* still in, or gone with its machine */

/* What happened, for the screens to turn into sound and animation. */
enum { EV_PLACE = 0, EV_EXPLODE, EV_DEATH, EV_PICKUP, EV_ROUND_START,
       EV_ROUND_WIN, EV_DRAW, EV_HURRY,
       EV_COUNTDOWN,    /* each number of the 3-2-1 */
       EV_SHIELD_HIT,   /* a shield broke */
       EV_BURN,         /* a blast destroyed pickups: see burnCell */
       EV_KICK,         /* a bomb was sent sliding */
       EV_SHOVE,        /* a spark pushes a crate: gC->shove, marked */
       EV_LAND,         /* ... and it stands */
       EV_TAUNT,        /* somebody taunts: Session_Taunting */
       EV_SAY,          /* somebody says a word: Session_Said */
       EV_COUNT };      /* how many there are */

/* Protocol 11 message types. LOBBY and POS are fast (UDP), the rest
 * reliable (TCP). Layouts are in session.c. */
#define MSG_LOBBY   0x10
#define MSG_START   0x11
#define MSG_READY   0x12
#define MSG_POS     0x13
#define MSG_BOMB    0x14
#define MSG_BLAST   0x15
#define MSG_CLAIM   0x16
#define MSG_GRANT   0x17
#define MSG_KILLED  0x18
#define MSG_END     0x19
#define MSG_SYNC    0x1A   /* map state: late joiner, takeover, sudden death */
#define MSG_LEAVE   0x1B
#define MSG_HIT     0x1C   /* my actor's shield took a hit */
#define MSG_FIRST   MSG_LOBBY
#define MSG_KICK    0x1D   /* to the referee: my actor kicks this bomb */
#define MSG_SLIDE   0x1E   /* from the referee: where a bomb slid to */
#define MSG_SHOVE   0x1F   /* a crate from the rim: spark.h */
#define MSG_LAST    MSG_SHOVE
#define MSG_MAXLEN  264
/* BLAST: 11 bytes, then a byte for each tile whose pickup it destroys */
#define BLAST_HEAD  11
#define BLAST_MAX   (BLAST_HEAD + 1 + 4 * RANGE_MAX)
#define BURN_MAX    8      /* pickups burnt that the screens can be told of */

/* A place in a round, as START hands them out. */
typedef struct {
    unsigned long ip;
    unsigned char localIdx, kind, colour, cls, head;
} Seat;

/* 64 bytes on a 68000, which finds one of them with a shift and no multiply. */
typedef struct {
    unsigned long ip;
    long          lastHeard;
    long          lobbyAt;       /* last LOBBY, 0 = none yet */
    unsigned long seesMe;        /* the address it knows me by, 0 = not told */
    long          sentAt, lobbySentAt, posAt;  /* to it: anything, LOBBY, POS */
    unsigned char toldPhase;     /* the phase my last LOBBY to it said */
    unsigned char used, version, ready, colour, nlocal, cls, phase;
    unsigned char mapId, bestOf, bots, botLevel;
    unsigned char teams, head;
    unsigned char full;          /* a server that has no room for me: 1, and
                                  * how many wait before me */
    unsigned char startsIn;      /* seconds, as of lobbyAt; 0 = not counting */
    long          waitFrom;      /* the server seats who has waited longest */
    unsigned short joinSent;     /* round number a late join was sent for */
    unsigned short readyRound;   /* last MSG_READY */
    char          name[NAME_LEN];
} Peer;

/* The words a peer says, beside it: see Peer's size. */
typedef struct {
    long          at;            /* 0: nothing yet */
    unsigned char said, word;    /* as LOBBY has it; the last taken from it */
} Talk;

/* 68 bytes on a 68000, which finds one of them with shifts and no multiply:
 * NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding) */
typedef struct {
    /* roster (from GAME_START) */
    unsigned long ip;            /* owner machine; bots: the referee */
    unsigned char kind, colour, localIdx;
    /* round state */
    unsigned char alive, left;
    unsigned char range, bombsMax, speed, pierce, kick;
    /* a shield is held while more were taken than have broken: both only
     * ever go up, so news of them can arrive in any order */
    unsigned char shields, broken;
    /* up to here is what the side panel shows (screen_game.c) */
    unsigned char cls, facing, moving, nextBomb;
    short         safeT;         /* ticks no flame can hurt it */
    short         x, y;          /* units */
    short         tx, ty;        /* remote target */
    short         accum;
    short         deathT;        /* death animation ticks left */
    short         animT;
    short         claimCell;
    long          claimAt;
    long          kickAt;       /* last kick asked for */
    short         sentX, sentY;
    unsigned char sentFacing;
    long          movedAt;      /* when it last moved, and when it last */
    long          turnedAt;     /* turned, set off or stopped: sent sooner */
    /* a player of another machine: tx, ty walk on as it did until the next
     * news of it, so that it is shown where it is and not where it was */
    unsigned char walks;
    short         unheard;      /* ticks since that news */
    long          tauntAt;      /* when it last taunted, 0: never */
} Actor;

typedef struct {
    unsigned char on, col, row, range, pierce;
    short         fuse;
    short         late;          /* ticks since the fuse ran out */
    /* a kicked bomb is on its last tile at once, for every rule; only the
     * picture slides there, for slideT more ticks */
    signed char   slideC, slideR;
    short         slideT;
    short         ahead;         /* slid before its BOMB came: cell + 1 */
} CBomb;

/* Of one who is out: spark.h. */
typedef struct {
    short         at, to;        /* along the rim, UNIT a tile; to: another
                                  * machine's, where that says it is */
    short         cool;          /* ticks until it may push a crate */
} Spark;

/* A crate of a slot's spark: marked on this tile (row * MAP_COLS + col) while
 * mark is above 0, and once it stands a crate like any other. */
typedef struct {
    short         cell, mark;
} Shove;

#define BOT_PATH 24

typedef struct {
    unsigned char path[BOT_PATH];
    unsigned char len, pos, wantBomb, fleeing;
    short         think;         /* ticks until it may plan again */
    short         wait;          /* stuck timer */
    unsigned short seenBombs;    /* bombSeq the path was planned with */
} Bot;

typedef struct {
    short         slot;          /* bot being planned, -1 = idle */
    short         head, tail;
    short         best, bestScore;
    unsigned char bestBomb, escaping;
    unsigned char turn;          /* which way this search looks first */
    unsigned char press;         /* this search is out to finish a rival */
    long          began;         /* gC->now when the search started */
    short         age;           /* ticks since, counted on slow machines */
    unsigned char danger[MAP_CELLS];  /* 0 safe, else its place in due[]: */
    unsigned char due[256];           /* Core's two, as the search began */
    unsigned char prev[MAP_CELLS];
    unsigned char dist[MAP_CELLS];
    unsigned char queue[MAP_CELLS];
} Planner;

/* What a round and the match have counted, as the referee's END tells it
 * (tally.h).  why is WHY_*, than the best rival's figure for it. */
typedef struct {
    unsigned char knocks[MAX_PLAYERS], crates[MAX_PLAYERS];
    unsigned char matchKnocks[MAX_PLAYERS];
    /* who put each one out: whose bomb, and whose set that bomb off (the same
     * where nobody's did); its own slot where it was its own.  CAUGHT_* */
    unsigned char by[MAX_PLAYERS], chain[MAX_PLAYERS];
    unsigned short matchCrates[MAX_PLAYERS];
    unsigned char why, than, rival;     /* rival: the slot of `than` */
    unsigned char matchOwn[MAX_PLAYERS];    /* out by his own bomb */
    unsigned char first;                /* slot + 1: first to knock one out */
} Tally;

typedef struct {
    /* identity */
    unsigned char netPending;    /* discovery not up yet */
    unsigned char noNet;         /* there is no network on this computer */
    long          netRetryAt;
    unsigned long myIp;
    unsigned char myClass;
    char          myName[NAME_LEN];
    /* a server is on the network, and it says it has no room for me: 1, and
     * how many wait before me */
    unsigned char serverHere, serverFull;
    Peer          peers[MAX_PEERS];
    Talk          talk[MAX_PEERS];
    short         peerEnd;      /* none from here on has been used */

    /* my lobby choices */
    unsigned char ready, colour, nlocal, mapId, bestOf, bots, botLevel;
    unsigned char teams;         /* 1: two against two */
    unsigned char head;          /* head starts: Head_Allowed */
    unsigned char said;          /* my last word, and a count << 3; 0: none */
    long          saidAt;
    unsigned char autopilot;     /* local humans are played by the bot brain */

    /* match */
    unsigned char phase, watching, matchRound, mBestOf, mMap, mMapSet, mBotLevel;
    unsigned char mTeams;
    unsigned short round;        /* unique per round, on every message */
    unsigned short highRound;    /* highest heard of; new rounds go above */
    unsigned long seed;
    /* member machines, referee order; a server is one more than the seats */
    unsigned long order[MAX_PLAYERS + 1];
    unsigned char nOrder, refIdx;
    unsigned char noSeatRef;     /* order[0] is a server */
    unsigned char scores[MAX_PLAYERS];
    unsigned char winner, matchOver, haveResult, resultRef;
    unsigned char goneMask;    /* members (order index) lost this round */
    unsigned short leftRound;  /* round I walked out of */
    unsigned char dropped;     /* lost touch with a match: the lobby says */

    /* round */
    Actor         a[MAX_PLAYERS];
    CBomb         bombs[MAX_BOMBS];
    Spark         spark[MAX_PLAYERS];
    unsigned char ahead[MAX_PLAYERS];   /* the head start of each seat */
    Shove         shove[MAX_PLAYERS];
    TileMap       map;
    TileBits      laid[MAP_ROWS];  /* a crate stands here, or did */
    unsigned short tileSeq;      /* bumps whenever a tile of map changes */
    unsigned char flameT[MAP_ROWS][ROW_BYTES];      /* for ANY4 */
    unsigned char crumbleT[MAP_ROWS][ROW_BYTES];
    unsigned char bombGrid[MAP_ROWS][MAP_COLS];
    unsigned char flameBy[MAP_ROWS][MAP_COLS];  /* whose bomb lit it */
    unsigned char flameFrom[MAP_ROWS][MAP_COLS]; /* whose began the chain */
    unsigned char flamePiece[MAP_ROWS][MAP_COLS];
    unsigned char taken[MASK_BYTES];
    unsigned short takenSeq;     /* bumps whenever that changes */
    unsigned short lit;          /* bit r: row r of flameT or crumbleT may be
                                  * nonzero, so the rest need no look */
    /* For EV_BURN: the tile (row * MAP_COLS + col) and PW_* of each pickup
     * burnt since the screens last drained the events. */
    unsigned char nBurnt, burnCell[BURN_MAX], burnItem[BURN_MAX];
    short         closed;        /* sudden death tiles closed */
    unsigned char closeFrom;     /* where they began (Map_CloseCell), as the
                                  * referee drew it, or CLOSE_UNSET */
    unsigned short bombSeq;      /* bumps when the bomb set changes */
    /* The bombs there are, lowest first (Round_LiveBombs): few of the 32 */
    unsigned char live[MAX_BOMBS], nLive, liveOk;
    unsigned short liveSeq;      /* the bombSeq that list is for */

    long          now;
    long          phaseStart, playStart, lastSync, refSince, settleAt;
    long          seenAt;        /* the card's first whole picture, later
                                  * than now: it is to come, 0: none drawn */
    unsigned long heldBy;        /* whose START waits for the card, 0 = none */
    unsigned char held[START_LEN];
    long          startAt;       /* lobby: everyone ready since, 0 = not */
    long          idleAt;        /* ... enough, but not everyone, since */
    unsigned long startedBy;     /* whose START the round in progress is */
    long          refHeard;      /* last round message from the referee */
    long          countAt;       /* PHASE_WAIT: countdown began, 0 = not */
    unsigned char countShown;    /* the number last announced */
    long          closeAt;
    long          rushLook;     /* when to next look for a player alive */
    unsigned char lastIn;       /* a bit a slot: the last two or more in */
    unsigned char counted;      /* a bit a slot: its knockout is counted */
    unsigned char knocks[MAX_PLAYERS], crates[MAX_PLAYERS]; /* this round */
    unsigned char by[MAX_PLAYERS], chain[MAX_PLAYERS];  /* as in Tally */
    Tally         tally;        /* of the last round finished */

    /* local input for this tick */
    signed char   inDx[2], inDy[2];
    unsigned char inBomb[2];

    short         shieldAt[2];   /* crates hiding this round's shields */
    unsigned char roll[MAP_CELLS];  /* RollPowerup + 1 of a crate; 0 not yet */
    unsigned char drop[MAP_CELLS];  /* PowerupAt + 1, worked out once; 0 not */
    unsigned char botLooked;     /* a bot weighed a bomb this frame */
    unsigned char turns;         /* whose turn it is to move first (round.c) */
    unsigned char pressing;      /* this round's bots have turned hunters */
    unsigned short farmSeq;      /* tileSeq at which crates were still plenty */
    unsigned char dangerOk;      /* danger is this frame's ... */
    unsigned short dangerSeq;    /* ... for the bombs of this bombSeq */
    unsigned short dangerTiles;  /* ... and the tiles of this tileSeq */
    unsigned char arm[MAX_BOMBS][4];    /* how far each bomb's blast goes, */
    unsigned short armBombs, armTiles;  /* at this bombSeq and tileSeq */
    unsigned char danger[MAP_CELLS];  /* blasts to come: which is first there,
                                       * as its place in due[] (bot.c) */
    unsigned char due[256];           /* fuse / 4 + 1 of each; 0: none */
    short         dues;               /* how many places are taken */
    short         ranFuse[MAX_BOMBS]; /* the live bombs', when danger was made */
    unsigned char rank[MAX_BOMBS];    /* and their places in due[] */
    unsigned char dangerKind;         /* how danger was made: DANGER_* */
    unsigned short events;       /* bit per EV_*, drained by the screens */
    unsigned long rng;

    Bot           bot[MAX_PLAYERS];
    Planner       plan;

    /* session.c: has a bomb's owner told of it, and when did the referee's
     * word that it blew up come before his (0: it did not) */
    unsigned char told[MAX_BOMBS];
    unsigned short blownAt[MAX_BOMBS];
} Core;

/* The tests have one for each machine. In the game it is a fixed address: a
 * pointer variable was read again after nearly every write. */
#ifdef BT_HOST_TEST
extern Core *gC;
#else
extern Core gCore;
#define gC (&gCore)
#endif

/* A head start: none, a blast one tile longer, and one more bomb as well.
 * Everybody chooses his own; the two of one computer stand in four bits. */
#define HEAD_MASK 3
#define HEAD_MOST 2
int  Head_Allowed(int head);

/* Supplied by the platform (net.c) or the test harness. ip 0 = everyone. */
void Net_Out(unsigned long ip, unsigned char type, const void *data, int len);

#define GAME_NAME "FuseBots"

/* ---- session.c ---- */
/* A match of best of 1, 3 or 5: the wins that take it, and the rounds after
 * which it ends, drawn ones being nobody's. */
int  Match_WinsNeeded(int bestOf);
int  Match_RoundsMost(int bestOf);
/* What someone called this computer, or NULL if only the game named it, or
 * nothing is known of it. */
const char *Peer_OwnName(const Peer *p);
const char *Peer_NameAt(unsigned long ip);
void Session_Init(unsigned long myIp, const char *name, int speedClass,
                  unsigned long seed);
void Session_Tick(long now, short dt);
void Session_Message(unsigned long ip, unsigned char type, const void *data,
                     long len, long now);
void Session_PeerUp(unsigned long ip, const char *name, long now);
void Session_PeerDown(unsigned long ip);
void Session_EnterLobby(void);
void Session_LeaveMatch(void);   /* in a match: leave it, back to lobby */
void Session_Quit(void);         /* to the menu */
void Session_CardSeen(long at); /* the card after a round is there whole */
void Session_Continue(void);     /* Enter on the score / match screens */
void Session_Changed(void);      /* my lobby choices changed: resend soon */
int  Session_IsReferee(void);
short Session_Countdown(void);   /* 3, 2, 1 before a round, else 0 */
void Session_Mine(unsigned char *mine);     /* for each slot: do I play it? */
int  Session_SlotLeft(int slot);  /* its machine has gone, not died */
int  Session_Awaited(void);       /* before the count: a slot not ready, or -1 */
int  Session_SeatFree(void);      /* a watcher can sit down next round */
/* Local player k's taunt, in play or as a spark: everyone sees it, and it does
 * nothing else.  Nothing happens while the last one is fresh. */
void Session_Taunt(int k);
int  Session_Taunting(int slot);
void Session_SendPositions(const unsigned char *mine);
int  Session_Leader(void);       /* lobby settings are mine */
/* MAX_PLAYERS seats as the leader's START will fill them. */
void Session_LobbySeats(Seat *seats);
const Peer *Session_LeaderPeer(void);  /* NULL if I lead */
int  Session_MatchElsewhere(void);
int  Session_AtCard(void);     /* a machine is still on the winner's card */
int  Session_OtherVersion(void);
/* Seconds until the match starts without those who are not ready, or 0. */
int  Session_StartsIn(void);
/* A word for the others, 1 to SAY_WORDS: at most one in three seconds, 0 if
 * it was too soon.  And what a computer says now, 0 for nothing. */
#define SAY_WORDS 5
#define SAY_WAIT  180
#define SAY_SHOWN 210
int  Session_Say(int word);
int  Session_Said(unsigned long ip);
/* A server only: the LOBBY that tells a Mac there is no room, and that
 * `before` others get a seat before it, LOBBY_LEN bytes into m. */
void Session_PutFull(unsigned char *m, int before);
/* Discovery may fail for a moment (MacTCP): the transport says how it went,
 * and asks when to try again.  netPending is for the lobby to show. */
#define NET_RETRY_TICKS     120
void Session_NetStarted(int ok, long now);
int  Session_NetRetryDue(long now);
void Session_Send(unsigned long ip, unsigned char type,
                  const unsigned char *data, int len);
void Session_Tell(unsigned long ip, unsigned char type, int a, int b, int c);
void Session_SendSync(unsigned long ip);
void Session_EndRound(int winner);

/* ---- round.c ---- */
void Round_Setup(void);
void Round_HidePowerups(void);   /* from the seed, map and roster */
void Round_Tick(short dt);
void Round_AddBomb(int id, int col, int row, int range, int pierce);
void Round_RemoveBomb(int id);   /* gone without a blast */
/* from: the slot whose bomb began the chain.  len: how far each arm goes. */
void Round_Blast(int id, int col, int row, int from,
                 const unsigned char *len);
/* Tiles a blast covers going `dir` (0 up, 1 down, 2 left, 3 right). */
int  Round_Reach(int col, int row, int d, int range, int pierce);
void Round_Grant(int slot, int col, int row, int shields);
/* `broken` shields of this slot have broken; `tell`: show and sound it. */
void Round_ShieldBroke(int slot, int broken, int tell);
/* for the screens */
int  Round_HasShield(int slot);
/* Round_HasShield for a caller that has the actor and is asked each frame. */
#define ACTOR_SHIELDED(a) ((a)->alive && (a)->shields > (a)->broken)
int  Round_HasPierce(int slot);
int  Round_HasKick(int slot);
void Round_SlideBomb(int id, int col, int row);
void Round_RefKick(int slot, int col, int row, int dir);
int  Round_RefGrant(int slot, int col, int row);
void Round_SetClosed(int n);
int  Round_Decided(void);       /* one side is left, or none */
/* Sudden death's n-th wall from now, 0 the next: 1 if it is to be marked. A
 * pillar on its way is not, though one after it may be. */
int  Round_ClosingAt(int n, short *col, short *row);
#define Round_Closing(col, row) Round_ClosingAt(0, col, row)
int  Round_ClosingIn(int n);            /* and in how many ticks it falls */
int Round_Destroy(int col, int row);      /* 1: a crate broke */
void Round_Lay(int col, int row);        /* a crate, there again or new */
void Round_Unlay(int col, int row);      /* there never was one */
/* Is a robot, other than this slot's, on any part of the tile? */
int  Round_Occupied(int col, int row, int but);
void Round_Burn(int col, int row);      /* the pickup there is destroyed */
void Round_Kill(int slot);
int  Round_Caught(int by);              /* as Tally.by holds it */
/* Killed, by whose flame, from a chain that whose bomb began. */
void Round_Knock(int slot, int by, int chain);

/* How a round that a wall tied was decided. */
enum { WHY_NONE, WHY_KNOCKS, WHY_CRATES, WHY_LOT };
int  Round_Why(int winner);
/* The slots that win and lose together: the slot itself, or its team. */
int  Round_Team(int slot);
/* No other machine is connected: nobody minds how the time goes. */
int  Session_Alone(void);
/* The best of the others walled in with the winner: knocks << 8 | crates. */
unsigned short Round_Rival(int winner);
int Round_RivalSlot(int winner);
int  Round_Place(int slot);     /* which corner the slot starts from */
void Round_SlotGone(int slot);
int  Round_Powerup(int col, int row);   /* visible item on a tile, or PW_* */
short Round_SpeedTicks(int speed);
int  Round_Solid(int col, int row);     /* wall or block */
/* How many bombs there are; their ids are in gC->live. */
int  Round_LiveBombs(void);
/* Round_Reach in all four directions. */
void Round_Arms(int col, int row, int range, int pierce, unsigned char *arm);
/* Where the fire about to come will end, a bit a tile: of every bomb in its
 * last DANGER_TICKS, anybody's, and of each that one of those sets off. */
void Round_Danger(TileBits *ends, TileBits *fire);

/* ---- bot.c ---- */
void Bot_Reset(void);
void Bot_Replan(int slot, short dt);
void Bot_Steer(int slot, short dt, signed char *dx, signed char *dy,
               unsigned char *bomb);
void Bot_Think(int slot, short dt, signed char *dx, signed char *dy,
               unsigned char *bomb);
void Bot_Plan(void);             /* one slice of the current search */

#define MASK_GET(m, i) (((m)[(i) >> 3] >> ((i) & 7)) & 1)
#define MASK_SET(m, i) ((m)[(i) >> 3] |= (unsigned char)(1 << ((i) & 7)))
#define EVENT(e)       (gC->events |= (unsigned short)(1 << (e)))

#endif /* CORE_H */
