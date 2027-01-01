/*
 * The server with peertalk-hub and players on the real PeerTalk library, on a
 * network of their own (the hub's tests/lan.h).  Run with server/test.sh.
 */
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lan.h"

#define ROUND_PATIENCE 240      /* a round ends by its walls well inside */

static Proc *server(const char *tag, const char *options)
{
    Proc *s = lan_run(LAN_HUB, tag, 1,
                      BIN "/fusebots-server -s hub.sock -f status.json -v %s",
                      options);

    proc_wait(s, 0, LAN_PATIENCE, "attached to the hub");
    return s;
}

static Proc *player(int box, const char *name)
{
    Proc *p = lan_run(box, name, 0, BIN "/player %s", name);

    proc_wait(p, 0, LAN_PATIENCE, "^up");
    return p;
}

static const char *status(void)
{
    lan_sleep(2.5);
    return lan_file("status.json");
}

/* How often a process has slept and been woken */
static long wakes(const Proc *p)
{
    char name[64], line[128];
    long n = -1;
    FILE *f;

    snprintf(name, sizeof(name), "/proc/%d/status", proc_pid(p));
    f = fopen(name, "r");
    CHECK(f);
    while (fgets(line, sizeof(line), f))
        sscanf(line, "voluntary_ctxt_switches: %ld", &n);
    fclose(f);
    CHECK(n >= 0);
    return n;
}

/* The same result line at both */
static void same_result(Proc *a, Proc *b, size_t since_a, size_t since_b)
{
    const char *line = proc_wait(a, since_a, ROUND_PATIENCE, "^result ");
    char one[128];

    snprintf(one, sizeof(one), "%s", line);
    one[strcspn(one, "\n")] = 0;
    proc_wait(b, since_b, ROUND_PATIENCE, "^%s", one);
}

/* J2 with a server: alone, the match starts at once with three robots; a
 * friend who arrives watches and then has a robot's seat. */
static void alone_then_two(Proc **ann, Proc **bob)
{
    size_t since;

    *ann = player(0, "ann");
    proc_wait(*ann, 0, LAN_PATIENCE, "^server 1");
    proc_wait(*ann, 0, LAN_PATIENCE,
              "^round [0-9]+ of 1 watching 0 people 1 robots 3");
    proc_wait(*ann, 0, LAN_PATIENCE, "^referee Server");
    CHECK(strstr(status(), "\"state\": \"playing\""));
    printf("alone: the server's match began with three robots\n");

    *bob = player(1, "bob");
    proc_wait(*bob, 0, LAN_PATIENCE, "^round [0-9]+ of 1 watching 1");
    since = proc_mark(*ann);
    proc_wait(*bob, 0, ROUND_PATIENCE,
              "^round [0-9]+ of [0-9]+ watching 0 people 2 robots 2");
    proc_wait(*ann, since, LAN_PATIENCE, "people 2 robots 2");
    printf("a friend watched, then had a robot's seat\n");
}

/* The server stopped mid-round: a Mac referees at once and both agree; the
 * server back waits for that match to end and starts the next. */
static void server_goes_and_comes(Proc *s, Proc *ann, Proc *bob)
{
    size_t a = proc_mark(ann), b = proc_mark(bob), back;

    proc_stop(s, SIGTERM);
    proc_wait(ann, a, LAN_PATIENCE, "^referee (me|bob)");
    proc_wait(bob, b, LAN_PATIENCE, "^referee (me|ann)");
    proc_wait(ann, a, LAN_PATIENCE, "^server 0");
    same_result(ann, bob, a, b);
    printf("server stopped: a Mac took over, and both have one result\n");

    back = proc_mark(ann);
    s = server("server-back", "");
    proc_wait(ann, back, LAN_PATIENCE, "^server 1");
    proc_wait(ann, back, 900, "^match over");
    CHECK(proc_count(ann, back, "^referee Server") == 0);
    proc_wait(ann, back, LAN_PATIENCE, "^referee Server");
    printf("server back: it waited, and runs the next match\n");

    /* without a goodbye: the game's five seconds of silence */
    a = proc_mark(ann);
    b = proc_mark(bob);
    proc_stop(s, SIGKILL);
    proc_wait(ann, a, LAN_PATIENCE, "^referee (me|bob)");
    proc_wait(bob, b, LAN_PATIENCE, "^referee (me|ann)");
    same_result(ann, bob, a, b);
    printf("server killed: the same, after a silence\n");
}

/* Empty, the server's match ends and it sleeps. */
static void emptied(const Proc *s, Proc *ann, Proc *bob)
{
    long before;

    proc_say(ann, "quit");
    proc_say(bob, "quit");
    lan_sleep(3);
    CHECK(strstr(status(), "\"state\": \"lobby\""));
    CHECK(strstr(lan_file("status.json"), "\"count\": 0"));
    before = wakes(s);
    lan_sleep(5);
    CHECK(wakes(s) - before < 40);
    printf("empty: back in the lobby, asleep, %ld wakes in 5 s\n",
           wakes(s) - before);
}

/* One more than there is room for is told, and has the place of the first who
 * leaves without doing anything. */
static void full(void)
{
    Proc *s = server("small", "-m 2"), *p[3];
    size_t since;

    p[0] = player(2, "cat");
    proc_wait(p[0], 0, LAN_PATIENCE, "^referee Server");
    p[1] = player(3, "dan");
    proc_wait(p[1], 0, LAN_PATIENCE, "^referee Server");
    p[2] = player(4, "eve");
    proc_wait(p[2], 0, LAN_PATIENCE, "^full");
    CHECK(proc_count(p[0], 0, "^full") == 0);
    CHECK(proc_count(p[2], 0, "^referee Server") == 0);
    since = proc_mark(p[2]);
    proc_say(p[1], "quit");
    proc_wait(p[2], since, LAN_PATIENCE, "^place");
    proc_wait(p[2], since, ROUND_PATIENCE, "^referee Server");
    printf("full: told so, and in the match when a place opened\n");
    proc_say(p[0], "quit");
    proc_say(p[2], "quit");
    lan_sleep(2);
    proc_stop(s, SIGTERM);
}

/* One who never presses Return holds nobody up for long, and knows it. */
static void idle(void)
{
    Proc *s = server("idle", ""), *kim, *leo;

    kim = lan_run(2, "kim", 0, BIN "/player kim idle");
    proc_wait(kim, 0, LAN_PATIENCE, "^server 1");
    leo = player(3, "leo");
    proc_wait(kim, 0, LAN_PATIENCE, "^starts in (19|20)");
    proc_wait(leo, 0, LAN_PATIENCE, "^starts in (19|20)");
    proc_wait(leo, 0, LAN_PATIENCE,
              "^round [0-9]+ of 1 watching 0 people 1 robots 3");
    CHECK(proc_count(kim, 0, "^round") == 0);
    printf("idle: the other played without waiting for ever\n");
    proc_say(kim, "quit");
    proc_say(leo, "quit");
    lan_sleep(2);
    proc_stop(s, SIGTERM);
}

/* Five people, four seats: the one who sat out has a seat next match. */
static void five(void)
{
    static const char *kName[5] = { "fay", "gus", "hal", "ivy", "jon" };
    Proc *s = server("five", ""), *p[5];
    size_t mark[5];
    int i, out = -1;

    for (i = 0; i < 5; i++) p[i] = player(i + 2, kName[i]);
    /* the first match has who was there; the second all five waiting */
    for (i = 0; i < 5; i++) {
        proc_wait(p[i], 0, 1200, "^match over");
        mark[i] = proc_mark(p[i]);
    }
    for (i = 0; i < 5; i++) {
        proc_wait(p[i], mark[i], 120, "^round [0-9]+ of 1 ");
        if (proc_count(p[i], mark[i], "watching 1")) out = i;
    }
    CHECK(out >= 0);
    if (out < 0) out = 0;
    for (i = 0; i < 5; i++) mark[i] = proc_mark(p[i]);
    proc_wait(p[out], mark[out], 1200, "^match over");
    mark[out] = proc_mark(p[out]);
    proc_wait(p[out], mark[out], 120, "^round [0-9]+ of 1 watching 0");
    printf("five: %s sat out one match and had a seat in the next\n",
           kName[out]);
    for (i = 0; i < 5; i++) proc_say(p[i], "quit");
    lan_sleep(2);
    proc_stop(s, SIGTERM);
}

int main(void)
{
    Proc *h, *s, *ann, *bob;

    lan_start();
    h = lan_run(LAN_HUB, "hub", 1,
                BIN "/hub/peertalk-hub -i eth0 -s hub.sock");
    proc_wait(h, 0, LAN_PATIENCE, "Game servers attach");

    s = server("server", "");
    alone_then_two(&ann, &bob);
    server_goes_and_comes(s, ann, bob);
    s = server("server-again", "");
    emptied(s, ann, bob);
    proc_stop(s, SIGTERM);

    full();
    idle();
    five();
    return 0;
}
