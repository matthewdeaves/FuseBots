/*
 * server.c -- fusebots-server: the referee a Mac would be, with no seat, built
 * from the game's own rules and reaching the Macs through peertalk-hub.
 *
 *   fusebots-server [-s SOCKET] [-f FILE] [-n NAME] [-v] [-V] [-b ROBOTS] [-m MACS]
 */
#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "pts.h"
#include "core.h"
#include "net.h"

#define TICKS_SEC 60            /* a Mac's TickCount */
#define TICK_NS   (1000000000L / TICKS_SEC)

/* A machine the hub has told of; id 0: none */
typedef struct {
    int           id;
    unsigned long ip;
    unsigned long came;     /* the waiting: the lower, the longer it waits */
} Mac;

static pts sHub;
static Mac sMacs[MAX_PEERS];            /* the joined */
static Mac sWaiting[PTS_MAX_PLAYERS];   /* told that there is no room */
static int sVerbose;
static volatile sig_atomic_t sStop;

static void Log(const char *text)
{
    fprintf(stderr, "fusebots-server: %s\n", text);
}

/* Who comes and goes: only with -v, for the hub's log has it too. */
static void Log_Player(const char *name, const char *what)
{
    char clean[4 * PTS_NAME_MAX];

    if (!sVerbose) return;
    pts_utf8(name, clean, sizeof(clean));
    fprintf(stderr, "fusebots-server: %s %s\n", clean, what);
}

static Mac *Find(Mac *list, int n, int id)
{
    int i;

    for (i = 0; i < n; i++)
        if (list[i].id == id) return &list[i];
    return NULL;
}

/* Sixtieths of a second since some fixed time. */
static long Ticks(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * TICKS_SEC + t.tv_nsec / TICK_NS;
}

static void Join(void *ctx, int id, unsigned long ip, const char *name)
{
    Mac *m = Find(sMacs, MAX_PEERS, 0);
    Mac *w = Find(sWaiting, PTS_MAX_PLAYERS, id);

    (void)ctx;
    if (w) w->id = 0;
    if (!m) return;             /* the library seats no more than there are */
    Log_Player(name, "is here");
    m->id = id;
    m->ip = ip;
    Session_PeerUp(ip, name, Ticks());
}

/* One Mac more than there is room for: told so, again and again (LOBBY may be
 * lost), until a place frees and it is joined. */
static void Full(void *ctx, int id, unsigned long ip, const char *name)
{
    static unsigned long sCame;
    Mac *w = Find(sWaiting, PTS_MAX_PLAYERS, 0);

    (void)ctx;
    Log_Player(name, "waits: the server is full");
    if (!w) return;
    w->id = id;
    w->ip = ip;
    w->came = ++sCame;
}

/* How many are seated before this one: who has waited longest is next. */
static int Before(const Mac *w)
{
    int i, n = 0;

    for (i = 0; i < PTS_MAX_PLAYERS; i++)
        n += sWaiting[i].id && sWaiting[i].came < w->came;
    return n;
}

static void TellWaiting(void)
{
    unsigned char m[LOBBY_LEN];
    int i;

    for (i = 0; i < PTS_MAX_PLAYERS; i++) {
        Session_PutFull(m, Before(&sWaiting[i]));
        /* one that cannot be sent to has gone */
        if (sWaiting[i].id &&
            pts_send(&sHub, sWaiting[i].id, MSG_LOBBY, m, LOBBY_LEN) != 0)
            sWaiting[i].id = 0;
    }
}

static void Leave(void *ctx, int id, int reason)
{
    Mac *m = Find(sMacs, MAX_PEERS, id);

    (void)ctx;
    (void)reason;
    if (!m) return;
    Session_PeerDown(m->ip);
    m->id = 0;
}

static void Message(void *ctx, int id, int type, const unsigned char *data,
                    int len)
{
    const Mac *m = Find(sMacs, MAX_PEERS, id);

    (void)ctx;
    if (m) Session_Message(m->ip, (unsigned char)type, data, len, Ticks());
}

static void Hub_Note(void *ctx, const char *text)
{
    (void)ctx;
    Log(text);
}

/* The core's way out (core.h).  ip 0: everyone. */
void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        /* one that cannot be sent to is a player who has just gone */
        if (sMacs[i].id && (!ip || sMacs[i].ip == ip))
            pts_send(&sHub, sMacs[i].id, type, data, len);
    }
}

/* Maps and crates must not be the same after every start. */
static unsigned long Seed(void)
{
    unsigned long seed = (unsigned long)time(NULL) ^ (unsigned long)getpid();
    FILE *f = fopen("/dev/urandom", "rb");

    if (f) {
        if (fread(&seed, sizeof(seed), 1, f) != 1) seed ^= (unsigned long)Ticks();
        fclose(f);
    }
    return seed & 0xFFFFFFFFUL;
}

static const char *State(void)
{
    return gC->phase >= PHASE_WAIT ? "playing" : "lobby";
}

/* A tick of the game, or several after a pause. */
static void Step(long now, long passed)
{
    unsigned char was = gC->phase;
    unsigned short round = gC->round;

    Session_Tick(now, (short)(passed > 4 ? 4 : passed));
    gC->events = 0;             /* no screen and no sound to tell */
    gC->nBurnt = 0;
    if (gC->round != round && gC->phase >= PHASE_WAIT) Log("a round begins");
    else if (gC->phase == PHASE_LOBBY && was != PHASE_LOBBY)
        Log("the match is over");
}

static void On_Signal(int sig)
{
    (void)sig;
    sStop = 1;
}

/* In the lobby with nobody there: nothing happens until somebody comes. */
static int Empty(void)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++)
        if (sMacs[i].id) return 0;
    return gC->phase == PHASE_LOBBY;
}

static void Run(const char *status)
{
    long last = Ticks(), told = last, written = last - TICKS_SEC;

    while (!sStop) {
        long now;

        /* to the next tick; a second where nobody is there */
        pts_poll(&sHub, Empty() ? 1000 : 1000 / TICKS_SEC);
        now = Ticks();
        if (now != last) {
            Step(now, now - last);
            last = now;
        }
        if (now - told >= TICKS_SEC) {
            TellWaiting();
            told = now;
        }
        if (now - written >= TICKS_SEC) {
            pts_status(&sHub, status, State());     /* says itself what is wrong */
            written = now;
        }
    }
}

static int Usage(void)
{
    fputs("usage: fusebots-server [-s SOCKET] [-f FILE] [-n NAME] [-v] [-V] [-b ROBOTS] [-m MACS]\n"
          PTS_USAGE
          "  -b ROBOTS  robots fill the seats up to this many, 0 to 4 (default 4)\n"
          "  -m MACS    Macs it takes at most, 1 to 8 (default 8)\n", stderr);
    return 2;
}

/* A whole number from low to high, or -1 */
static int Number(const char *text, int low, int high)
{
    char *end;
    long n = strtol(text, &end, 10);

    return *text && !*end && n >= low && n <= high ? (int)n : -1;
}

typedef struct {
    pts_options hub;
    int         robots, macs;
} Options;

/* 0: go on; 1: stop, all is well; 2: a command line that cannot be. */
static int ReadOptions(Options *o, int argc, char **argv)
{
    int c;

    while ((c = getopt(argc, argv, PTS_OPTIONS "b:m:")) != -1) {
        int took = pts_option(&o->hub, c, optarg,
                              "fusebots-server " GAME_VERSION);

        if (took == 2) return 1;
        if (took) continue;
        if (c == 'b') o->robots = Number(optarg, 0, MAX_PLAYERS);
        else if (c == 'm') o->macs = Number(optarg, 1, MAX_PEERS);
        else return 2;
    }
    return optind == argc && o->robots >= 0 && o->macs >= 0 ? 0 : 2;
}

int main(int argc, char **argv)
{
    static const unsigned char kFast[] = { MSG_LOBBY, MSG_POS };
    static const pts_hooks kHooks = { NULL, Join, Leave, Message, Hub_Note };
    Options o = { PTS_OPTIONS_INIT, MAX_PLAYERS, MAX_PEERS };
    int how = ReadOptions(&o, argc, argv);

    if (how) return how == 1 ? 0 : Usage();
    sVerbose = o.hub.verbose;

    Session_Init(0, o.hub.name, CLASS_SERVER, Seed());
    gC->bots = (unsigned char)o.robots;
    Session_EnterLobby();
    if (pts_init(&sHub, o.hub.socket, NET_APP_ID, o.hub.name, kFast, 2,
                 &kHooks) != 0)
        return 1;
    pts_seats(&sHub, o.macs, Full);
    signal(SIGINT, On_Signal);
    signal(SIGTERM, On_Signal);
    Run(o.hub.status);
    Session_Quit();             /* the next Mac referees at once */
    pts_poll(&sHub, 100);       /* for what that said to leave */
    pts_close(&sHub);
    return 0;
}
