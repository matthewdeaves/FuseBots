/*
 * player.c -- A Mac's part of the game without the screen, for the server's
 * test: the game's net.c and rules on the real PeerTalk library, its robot
 * steered by the computer, always ready, Return on every card.  It tells on
 * stdout what happens to it.
 *
 *   player NAME                 "quit" on stdin leaves
 */
#define _DEFAULT_SOURCE 1

#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "core.h"
#include "net.h"

long App_Ticks(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 60 + t.tv_nsec / (1000000000L / 60);
}

long Game_Clock(void)
{
    return App_Ticks();     /* it never stands still here */
}

const char *App_Autoplay(void)
{
    return NULL;
}

static const char *NameOf(unsigned long ip)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++)
        if (gC->peers[i].used && gC->peers[i].ip == ip)
            return gC->peers[i].name;
    return "me";
}

static void TellServer(void)
{
    static int here, full, counting;

    if (gC->serverHere != here) {
        here = gC->serverHere;
        printf("server %d\n", here);
    }
    if ((Session_StartsIn() > 0) != counting) {
        counting = !counting;
        if (counting) printf("starts in %d\n", Session_StartsIn());
    }
    if (!gC->serverFull == full) {
        full = !full;
        printf("%s\n", full ? "full" : "place");
    }
}

static int Count(int kind)
{
    int i, n = 0;

    for (i = 0; i < MAX_PLAYERS; i++)
        if (gC->a[i].kind == kind && !Session_SlotLeft(i)) n++;
    return n;
}

static void TellRound(void)
{
    static unsigned short round, referee_of, result;
    static unsigned long referee;
    unsigned long now = gC->refIdx < gC->nOrder ? gC->order[gC->refIdx] : 0;

    if (gC->phase < PHASE_WAIT) return;
    if (gC->round != round) {
        round = gC->round;
        printf("round %u of %d watching %d people %d robots %d\n", round,
               gC->matchRound, gC->watching, Count(KIND_HUMAN),
               Count(KIND_BOT));
    }
    if (now != referee || round != referee_of) {
        referee = now;
        referee_of = round;
        printf("referee %s\n", NameOf(now));
    }
    if (gC->haveResult && result != round) {
        result = round;
        printf("result %u winner %d scores %d %d %d %d\n", round, gC->winner,
               gC->scores[0], gC->scores[1], gC->scores[2], gC->scores[3]);
    }
}

static void Tell(void)
{
    static int phase = -1;

    TellServer();
    TellRound();
    if (gC->phase == PHASE_LOBBY && phase != PHASE_LOBBY) printf("lobby\n");
    if (gC->phase == PHASE_MATCH && phase != PHASE_MATCH) printf("match over\n");
    phase = gC->phase;
}

int main(int argc, char **argv)
{
    long last, started;

    int idle = argc == 3;       /* one who never presses Return */

    if (argc != 2 && argc != 3) return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    Net_Init(argv[1]);
    gC->autopilot = 1;
    gC->bestOf = 1;                             /* short matches */
    Session_EnterLobby();
    printf("up\n");
    last = started = App_Ticks();
    for (;;) {
        struct pollfd in = { 0, POLLIN, 0 };

        Net_Poll();
        long now = App_Ticks();
        if (now != last) {
            /* a person takes a moment to press Return the first time, and
             * the others are found meanwhile */
            if (gC->phase == PHASE_LOBBY && !gC->ready && !idle &&
                now - started >= 3 * 60) {
                gC->ready = 1;
                Session_Changed();
            }
            if (gC->phase == PHASE_MATCH) Session_Continue();
            Session_Tick(now, (short)(now - last > 4 ? 4 : now - last));
            gC->events = 0;
            gC->nBurnt = 0;
            last = now;
            Tell();
        }
        if (poll(&in, 1, 10) > 0) break;        /* quit, or gone */
    }
    Net_Shutdown();
    return 0;
}
