/*
 * lag.c -- How late each machine shows the players of the others, in rounds
 * between robots on the simulator's network, and how long a key takes to its
 * bomb. ctest holds the lines that begin "lag:" against tests/budget.txt.
 *
 *   make lag && ./lag
 *
 * "off" is the mean distance between where a player is shown and where its
 * own machine has it; "late" is how old the truth is that fits best.
 * "back" is how often a player is shown stepping against the way it was
 * going, and "truly" how often it did, looked at once a frame.
 */
#define main sim_main
#include "test_sim.c"
#undef main

#define HIST  64
#define PLAYS 12
#define SHOWN 32        /* a move this small (2 pixels of an SE) is no step back */

typedef struct { short x, y, alive; } Spot;

static Spot was[MAXM][MAX_PLAYERS][HIST];       /* as machine m shows it */
static double off[MAXM], late[MAXM][HIST];
static long looks[MAXM], turned[MAXM], steps[MAXM], far[MAXM],
            heard[MAXM];
static long really[MAXM];

typedef struct { short x, y, dx, dy; } Went;
static Went went[MAXM][MAX_PLAYERS], truly[MAXM][MAX_PLAYERS];

static int Dist(const Spot *a, const Spot *b)
{
    return abs(a->x - b->x) + abs(a->y - b->y);
}

static int Owner(int slot)
{
    int own;

    for (own = 0; own < nm && Ip(own) != cores[0].a[slot].ip; own++) {}
    return own;
}

/* Did it step against the way it last went? */
static int Back(Went *w, const Spot *p)
{
    int dx = p->x - w->x, dy = p->y - w->y, back;

    if (!dx && !dy) return 0;
    back = dx * w->dx + dy * w->dy < -SHOWN * SHOWN;
    w->x = p->x;
    w->y = p->y;
    w->dx = (short)dx;
    w->dy = (short)dy;
    return back;
}

static void Note(void)
{
    int m, s, k, own, d;

    for (m = 0; m < nm; m++) {
        for (s = 0; s < MAX_PLAYERS; s++) {
            Spot *p = &was[m][s][t_now % HIST];

            p->x = cores[m].a[s].x;
            p->y = cores[m].a[s].y;
            p->alive = cores[m].a[s].alive;
        }
    }
    for (m = 0; m < nm; m++) {
        if (t_now % period[m]) continue;            /* once a frame of it */
        for (s = 0; s < MAX_PLAYERS; s++) {
            own = Owner(s);
            if (own == m || own == nm) continue;
            if (Back(&went[m][s], &was[m][s][t_now % HIST])) turned[m]++;
            if (Back(&truly[m][s], &was[own][s][t_now % HIST])) really[m]++;
            steps[m]++;
        }
    }
    for (m = 0; m < nm; m++) {
        for (s = 0; s < MAX_PLAYERS; s++) {
            const Spot *p = &was[m][s][t_now % HIST];

            own = Owner(s);
            if (own == m || own == nm || !p->alive ||
                !was[own][s][t_now % HIST].alive ||
                !was[own][s][(t_now + 1) % HIST].alive) continue;
            looks[m]++;
            d = Dist(p, &was[own][s][t_now % HIST]);
            off[m] += d;
            if (d > UNIT) far[m]++;
            for (k = 0; k < HIST - 1; k++)
                late[m][k] += Dist(p, &was[own][s][(t_now - k) % HIST]);
        }
    }
}

/* Nobody dies, or there would soon be nobody to look at. */
static void Shield(void)
{
    int m, s;

    for (m = 0; m < nm; m++) {
        for (s = 0; s < MAX_PLAYERS; s++) {
            if (cores[m].a[s].alive)
                cores[m].a[s].shields = (unsigned char)(cores[m].a[s].broken + 1);
        }
    }
}

/* `frame`: ticks a frame takes on each machine, the slow one first. */
static void Run(const char *what, const int *frame, int machines, int trip)
{
    int i, s, n, k, best;
    long end;

    memset(off, 0, sizeof(off));
    memset(late, 0, sizeof(late));
    memset(looks, 0, sizeof(looks));
    memset(turned, 0, sizeof(turned));
    memset(really, 0, sizeof(really));
    memset(steps, 0, sizeof(steps));
    memset(far, 0, sizeof(far));
    memset(heard, 0, sizeof(heard));
    end = 0;
    for (n = 0; n < PLAYS; n++) {
        StartRound(machines, 0);
        latency = trip;
        jitter = 1;
        lossPct = 1;
        for (i = 0; i < nm; i++) {
            Use(i);
            gC->autopilot = 1;
            gC->rng = (unsigned long)(n * 7919 + i * 104729 + 1);
        }
        /* the slow one, by its class, comes last in StartRound */
        for (i = 0; i < nm; i++) period[i] = frame[nm - 1 - i];
        memset(was, 0, sizeof(was));
        for (s = 0; s < 1500; s++) {
            Shield();
            counting = 1;
            Frames(t_now + 1, 0);
            Note();
            end++;
            if (cores[0].phase != PHASE_PLAY) break;
        }
        counting = 0;
        for (i = 0; i < nm; i++) {
            for (k = 0; k < nm; k++) heard[i] += nMsg[k][i][MSG_POS];
        }
        nq = 0;
    }
    printf("%s\n", what);
    for (i = nm - 1; i >= 0; i--) {
        if (!looks[i]) continue;
        for (k = 0, best = 0; k < HIST - 1; k++) {
            if (late[i][k] < late[i][best]) best = k;
        }
        printf("  %-4s at %4.1f fps: off by %.2f tiles, over a tile %4.1f%% of "
               "the time, %2d ticks late, back %.1f%% of steps (truly %.1f%%), %.1f POS/s in\n",
               i == nm - 1 ? "SE" : "fast", 60.0 / period[i],
               off[i] / looks[i] / UNIT, 100.0 * far[i] / looks[i], best,
               steps[i] ? 100.0 * turned[i] / steps[i] : 0.0,
               steps[i] ? 100.0 * really[i] / steps[i] : 0.0,
               heard[i] * 60.0 / end);
    }
}

static int Laid(int m)
{
    int i, n = 0;

    for (i = 0; i < MAX_BOMBS; i++) n += cores[m].bombs[i].on;
    return n;
}

#define KEYS 60

/* From the key on machine `at`, pressed at any moment of its frame, to the
 * picture with the bomb on `seen`: the mean and the longest, in ticks. */
static void Key(const char *who, const int *frame, int at, int seen)
{
    long press, all = 0, worst = 0;
    int i, n;

    StartRound(3, 0);
    latency = 1;
    jitter = 1;
    lossPct = 0;
    for (i = 0; i < nm; i++) period[i] = frame[nm - 1 - i];
    for (n = 0; n < KEYS; n++) {
        for (press = t_now + n; t_now < press;) {
            Shield();
            Frames(t_now + 1, 0);
        }
        cores[at].inBomb[0] = 1;
        while (!Laid(seen) && t_now < press + 300) Frames(t_now + 1, 0);
        cores[at].inBomb[0] = 0;
        all += t_now - press;
        if (t_now - press > worst) worst = t_now - press;
        while (Laid(at) || Laid(seen)) {
            Shield();
            Frames(t_now + 1, 0);
        }
        for (i = 0; i < nm; i++) cores[i].playStart = t_now;    /* no walls */
    }
    nq = 0;
    printf("lag: ticks from a key on %s to its bomb elsewhere, mean: %ld\n"
           "lag: ticks from a key on %s to its bomb elsewhere, most: %ld\n",
           who, (all + KEYS - 1) / KEYS, who, worst);
}

int main(void)
{
    static const int kQuiet[4] = { 5, 1, 1, 2 };
    static const int kBusy[4] = { 9, 1, 1, 2 };

    Run("SE and one fast Mac", kQuiet, 2, 1);
    Run("SE and three others", kQuiet, 4, 1);
    Run("SE and three others, busy", kBusy, 4, 2);
    Key("a fast Mac", kQuiet, 0, 1);
    Key("an SE", kQuiet, 2, 1);
    Key("a busy SE", kBusy, 2, 1);
    return 0;
}
