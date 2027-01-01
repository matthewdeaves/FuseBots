/*
 * test_anim.c -- The animation layer on its own: frames stay in range, loops
 * wrap, the pool holds, and flame shows exactly while it can kill.
 */
#include <limits.h>
#include <string.h>
#include "anim.h"
#include "nearmiss.h"
#include "artdefs.h"
#include "renderer.h"
#include "test_util.h"

static Core c;

static void Setup(int tier)
{
    int i;

    memset(&c, 0, sizeof(c));
    c.myIp = 1;
    c.round = 1;
    c.phase = PHASE_PLAY;
    c.winner = WINNER_DRAW;
    for (i = 0; i < MAX_PLAYERS; i++) {
        Actor *a = &c.a[i];
        a->kind = KIND_HUMAN;
        a->ip = (unsigned long)(i + 1);
        a->alive = 1;
        a->facing = DIR_DOWN;
        a->range = 1;
        a->bombsMax = 1;
        a->x = (short)(UNIT + i * 2 * UNIT);
        a->y = UNIT;
    }
    Anim_Init(tier);
    Anim_Tick(&c, 1);
}

/* What a tile with so many ticks left shows; -1: no flame. */
static int FlameFrame(int left)
{
    return left > 0 ? Anim_FlameFrames()[left] : -1;
}

static int PoseOk(int pose)
{
    return pose >= -1 &&
           (pose < ART_POSES || (pose >= ART_POSE_MOOD &&
                              pose < ART_POSE_MOOD + ART_MOOD_COLS));
}

static void TestWalk(void)
{
    static const short kDt[] = { 1, 2, 3, 7, 30 };
    int k, n, seen, pose, first;

    Setup(ANIM_TIER_FULL);
    /* one frame per sixth of a stride, whatever the time between frames */
    for (k = 0; k < 5; k++) {
        seen = 0;
        for (n = 0; n < 200; n++) {
            c.a[0].x = (short)(c.a[0].x + (n < 100 ? 20 : -20));
            Anim_Tick(&c, kDt[k]);
            pose = Anim_PlayerPose(&c, 0);
            CHECK(PoseOk(pose), "walk pose in range");
            first = ART_POSE_WALK(DIR_DOWN, 0);
            CHECK(pose >= first && pose < first + ART_WALK_FRAMES,
                  "moving shows a walk frame");
            seen |= 1 << (pose - first);
        }
        CHECK_EQ(seen, (1 << ART_WALK_FRAMES) - 1, "walk loop wraps");
    }
    /* the frame does not change while the feet do not move */
    Anim_Tick(&c, 1);
    pose = Anim_PlayerPose(&c, 0);
    Anim_Tick(&c, 1);
    CHECK_EQ(Anim_PlayerPose(&c, 0), pose, "no sliding feet");
}

static void TestIdle(void)
{
    int n, i, pose, differ = 0, fidgets = 0, idle[MAX_PLAYERS];

    Setup(ANIM_TIER_FULL);
    for (n = 0; n < 60; n++) Anim_Tick(&c, 1);
    CHECK_EQ(Anim_PlayerPose(&c, 0), ART_POSE_STAND(DIR_DOWN), "stands first");
    for (n = 0; n < 200; n++) Anim_Tick(&c, 1);
    for (n = 0; n < 2000; n++) {
        Anim_Tick(&c, 7);
        for (i = 0; i < MAX_PLAYERS; i++) {
            pose = Anim_PlayerPose(&c, i);
            CHECK((pose >= ART_POSE_IDLE &&
                   pose < ART_POSE_IDLE + ART_IDLE_FRAMES) ||
                  (pose >= ART_POSE_MOOD &&
                   pose < ART_POSE_MOOD + ART_MOOD_FIDGET_FRAMES),
                  "idle frame");
            fidgets += pose >= ART_POSE_MOOD;
            idle[i] = pose;
        }
        if (idle[0] != idle[1] || idle[1] != idle[2]) differ = 1;
    }
    CHECK(differ, "players idle out of step");
    CHECK(fidgets > 0 && fidgets < 2000 * MAX_PLAYERS / 5,
          "a habit now and then");
}

/* Beside a lit bomb he looks worried, and only while he stands. */
static void TestWorried(void)
{
    static const struct { signed char dc, dr; int worried; } kAt[] = {
        { 1, 0, 1 }, { 0, 2, 1 }, { 0, 0, 1 }, { 3, 0, 0 }, { 1, 1, 0 }
    };
    int i, n, pose;

    for (i = 0; i < (int)(sizeof(kAt) / sizeof(kAt[0])); i++) {
        Setup(ANIM_TIER_FULL);
        for (n = 0; n < 60; n++) Anim_Tick(&c, 1);
        c.bombs[3].on = 1;
        c.bombs[3].fuse = 100;
        c.bombs[3].col = (unsigned char)(1 + kAt[i].dc);
        c.bombs[3].row = (unsigned char)(1 + kAt[i].dr);
        pose = Anim_PlayerPose(&c, 0);
        CHECK_EQ(pose >= ART_POSE_MOOD + ART_MOOD_WORRY, kAt[i].worried,
                 "worried within two tiles in line");
        c.a[0].x = (short)(c.a[0].x + 20);
        Anim_Tick(&c, 1);
        CHECK(Anim_PlayerPose(&c, 0) < ART_POSES, "not on the move");
        c.bombs[3].on = 0;
    }
}

static void TestEveryTick(void)
{
    static const short kDt[] = { 0, 1, 2, 5, 13, 61, 1000, 32000 };
    long n;
    int k, i, v;
    short x, y, step, lift;
    CBomb b;
    AnimFx fx;

    Setup(ANIM_TIER_FULL);
    c.now = LONG_MAX - 500;
    c.phaseStart = c.now;
    memset(&b, 0, sizeof(b));
    for (n = 0; n < 20000; n++) {
        k = (int)(n % 8);
        c.now = (long)((unsigned long)c.now + (unsigned long)kDt[k]);
        if (n % 400 == 0) c.round++;
        if (n % 90 == 0) c.phase = (unsigned char)(PHASE_WAIT + n / 90 % 4);
        if (n % 37 == 0) {
            c.a[1].alive = 0;
            c.a[1].deathT = DEATH_TICKS;
        }
        if (n % 111 == 0) c.a[1].alive = 1;
        if (c.a[1].deathT > 0) c.a[1].deathT--;
        c.a[2].x = (short)(UNIT + n % 900);
        c.winner = (unsigned char)(n % 5 == 4 ? WINNER_DRAW : n % 5);
        Anim_Tick(&c, kDt[k]);
        for (i = 0; i < MAX_PLAYERS; i++) {
            CHECK(PoseOk(Anim_PlayerPose(&c, i)), "pose in range");
            v = Anim_SeatPose(i, (int)((n / 50 + i) & 1), (int)(n / 300 & 1),
                              &lift);
            CHECK(PoseOk(v), "seat pose");
            CHECK(lift >= 0 && lift <= UNIT * 3, "seat lift");
        }
        v = Anim_PowerFrame((int)(n % MAP_COLS), (int)(n % MAP_ROWS));
        CHECK(v >= 0 && v < ART_POWER_FRAMES, "power-up frame");
        v = Anim_DancePose();
        CHECK(v >= ART_POSE_WIN && v < ART_POSE_WIN + ART_WIN_FRAMES, "dance");
        b.fuse = (short)(FUSE_TICKS - n % (FUSE_TICKS + 40));
        v = Anim_BombFrame(&b);
        CHECK(v >= 0 && v < ART_BOMB_FRAMES, "bomb frame");
        Anim_Iris(&x, &y, &step);
        CHECK(step >= 0 && step <= 16, "iris step");
        Anim_Banner(&lift);
        CHECK(lift >= 0 && lift <= UNIT * 2, "banner lift");
        Anim_Shake(&x, &y);
        CHECK(x >= -25 && x <= 25 && y >= -25 && y <= 25,
              "shake under a tenth of a tile");
        CHECK(Anim_TrophyLift() >= 0, "trophy");
        for (i = 0; i < ANIM_FX_MAX; i++) {
            if (!Anim_Effect(i, &fx)) continue;
            CHECK(fx.kind >= 0 && (fx.kind < ART_FX_KINDS ||
                                   fx.kind == ANIM_FX_BURN), "effect kind");
            CHECK(fx.frame >= 0 && fx.frame < ART_FX_FRAMES, "effect frame");
        }
    }
}

static int Effects(void)
{
    AnimFx fx;
    int i, n = 0;

    for (i = -2; i < ANIM_FX_MAX + 2; i++) n += Anim_Effect(i, &fx);
    CHECK(Anim_EffectSlots() > 0 && Anim_EffectSlots() <= ANIM_FX_MAX,
          "effect slots within the table");
    return n;
}

static void TestPool(void)
{
    static const int kMax[3] = { 4, 16, 48 };
    int tier, col, row, i, pickups;
    AnimFx fx;

    for (tier = 0; tier < 3; tier++) {
        Setup(tier);
        for (row = 0; row < MAP_ROWS; row++)
            for (col = 0; col < MAP_COLS; col++)
                c.crumbleT[row][col] = CRUMBLE_TICKS;
        c.lit = 0xFFFF;
        c.tileSeq++;            /* as round.c does for every block */
        Anim_Tick(&c, 1);
        CHECK_EQ(Effects(), kMax[tier], "a full pool stays its size");
        /* a pickup pushes chips out */
        MASK_SET(c.taken, 20);
        c.takenSeq++;
        Anim_Tick(&c, 1);
        pickups = 0;
        for (i = 0; i < ANIM_FX_MAX; i++)
            if (Anim_Effect(i, &fx) && fx.kind == ART_FX_PICKUP) pickups++;
        CHECK_EQ(pickups, 1, "pickup always shows");
        CHECK_EQ(Effects(), kMax[tier], "still full");
        for (i = 0; i < 100; i++) Anim_Tick(&c, 1);
        CHECK_EQ(Effects(), 0, "effects end");
    }
}

/* A pickup caught in a blast burns; one that is taken sparkles. */
static void TestBurn(void)
{
    int tier, i, burnt, taken;
    AnimFx fx;

    for (tier = 0; tier < 3; tier++) {
        Setup(tier);
        MASK_SET(c.taken, 20);
        c.takenSeq++;
        MASK_SET(c.taken, 40);
        c.takenSeq++;
        c.nBurnt = 1;
        c.burnCell[0] = 40;
        c.burnItem[0] = PW_SHIELD;
        Anim_Tick(&c, 1);
        burnt = taken = 0;
        for (i = 0; i < ANIM_FX_MAX; i++) {
            if (!Anim_Effect(i, &fx)) continue;
            if (fx.kind == ART_FX_PICKUP) taken++;
            if (fx.kind != ANIM_FX_BURN) continue;
            burnt++;
            CHECK_EQ(fx.item, ART_POWER_SHIELD, "the item that burnt");
            CHECK_EQ(fx.x, 40 % MAP_COLS * UNIT, "burns where it lay");
            CHECK_EQ(fx.y, 40 / MAP_COLS * UNIT, "burns where it lay");
        }
        CHECK_EQ(burnt, 1, "one burnt");
        CHECK_EQ(taken, 1, "one taken");
        for (i = 0; i < 100; i++) Anim_Tick(&c, 1);
        CHECK_EQ(Effects(), 0, "a burn ends");
    }
}

static void TestFlame(void)
{
    static const short kDt[] = { 1, 2, 3, 4, 7, 29, 30, 100 };
    int k, f, t, burn;

    Setup(ANIM_TIER_FULL);
    for (t = 0; t <= FLAME_TICKS; t++) {
        c.flameT[3][3] = (unsigned char)t;
        f = FlameFrame(c.flameT[3][3]);
        CHECK_EQ(f >= 0, t > 0, "flame shows exactly while it kills");
        CHECK(f <= ART_FLAME_DIE, "no frame past the dying one");
    }
    /* the Mac SE: burst then fire, each drawn once; its later frames are
     * pale enough to read as smoke */
    Setup(ANIM_TIER_SE);
    for (t = FLAME_TICKS, burn = 0, k = -1; t > 0; t--) {
        f = FlameFrame(t);
        CHECK(f >= 0 && f <= ART_FLAME_BURN, "SE shows fire while it kills");
        CHECK(f >= k, "SE flame never goes back a frame");
        if (f != k) burn++;
        k = f;
    }
    CHECK_EQ(burn, 2, "two pictures to a flame on the SE");
    CHECK_EQ(FlameFrame(0), -1, "dead flame is not drawn on the SE");
    Setup(ANIM_TIER_FULL);
    /* the same, counted down as round.c does it */
    for (k = 0; k < 8; k++) {
        c.flameT[3][3] = FLAME_TICKS;
        burn = 0;
        while (c.flameT[3][3]) {
            f = FlameFrame(c.flameT[3][3]);
            CHECK(f >= 0, "live flame is drawn");
            if (f >= ART_FLAME_BURN && f < ART_FLAME_DIE) burn = 1;
            c.flameT[3][3] = (unsigned char)
                (c.flameT[3][3] > kDt[k] ? c.flameT[3][3] - kDt[k] : 0);
        }
        CHECK_EQ(FlameFrame(c.flameT[3][3]), -1, "dead flame is not drawn");
        if (k < 4) CHECK(burn, "the burn frames are reached");
    }
    for (t = 0; t <= CRUMBLE_TICKS; t++) {
        c.crumbleT[3][3] = (unsigned char)t;
        f = Anim_CrumbleFrame(&c, 3, 3);
        CHECK_EQ(f >= 0, t > 0, "crumble shows while it lasts");
        CHECK(f < ART_CRUMBLE_FRAMES, "crumble frame in range");
    }
}

static void TestMoments(void)
{
    short x, y, step, lift;
    int n;

    Setup(ANIM_TIER_FULL);
    CHECK_EQ(Anim_Iris(&x, &y, &step), ANIM_IRIS_AT, "a round opens");
    CHECK_EQ(x, c.a[0].x + UNIT / 2, "on my own player");
    CHECK_EQ(step, 0, "from black");
    for (n = 0; n < 60; n++) Anim_Tick(&c, 1);
    CHECK_EQ(Anim_Iris(&x, &y, &step), ANIM_IRIS_NONE, "and is open");

    c.a[0].range = 2;
    for (n = 0; n < 8; n++) Anim_Tick(&c, 1);
    CHECK(Anim_HudLift(0, 1) > 0, "a count that went up bounces");
    CHECK_EQ(Anim_HudLift(0, 0), 0, "the others rest");
    CHECK(Anim_HudMoves(0), "the slot moves");
    CHECK(!Anim_HudMoves(1), "the next one does not");

    /* round over: close on the winner, then count up on the card */
    c.phase = PHASE_SCORE;
    c.winner = 2;
    c.scores[2] = 1;
    c.phaseStart = c.now = 1000;
    Anim_Tick(&c, 1);
    CHECK_EQ(Anim_Iris(&x, &y, &step), ANIM_IRIS_NONE, "winner dances first");
    CHECK(Anim_PlayerPose(&c, 2) >= ART_POSE_WIN, "on the field");
    c.now = 1000 + ROUND_SETTLE_TICKS - 1;
    Anim_Tick(&c, 1);
    CHECK_EQ(Anim_Iris(&x, &y, &step), ANIM_IRIS_AT, "closes");
    CHECK_EQ(x, c.a[2].x + UNIT / 2, "on the winner");
    c.now++;
    Anim_Tick(&c, 1);
    CHECK_EQ(Anim_Iris(&x, &y, &step), ANIM_IRIS_CENTRE, "card opens");
    CHECK_EQ(Anim_Score(&c, 2, &lift), 0, "old score first");
    for (n = 0; n < 50; n++) Anim_Tick(&c, 1);
    CHECK_EQ(Anim_Score(&c, 2, &lift), 1, "then the new one");
    CHECK(lift > 0, "with a bounce");

    /* two against two: the mate's cup comes with the winner's */
    c.mTeams = 1;
    c.scores[3] = 1;
    c.scores[0] = 1;
    CHECK_EQ(Anim_Score(&c, 3, &lift), 1, "the mate counts too");
    CHECK(lift > 0, "and hops");
    CHECK_EQ(Anim_Score(&c, 0, &lift), 1, "the other side as before");
    CHECK_EQ(lift, 0, "and stands");
    c.mTeams = 0;

    Anim_OpenScreen();
    Anim_Tick(NULL, 1);
    CHECK_EQ(Anim_Iris(&x, &y, &step), ANIM_IRIS_CENTRE, "a screen opens");
}

static void TestEasing(void)
{
    int t;

    for (t = -5; t <= 65; t++) {
        int a = Anim_EaseIn(t, 60, 1000);
        int h = Anim_Arc(t, 60, 1000), s = Anim_Settle(t, 60, 1000);
        CHECK(a >= 0 && a <= 1000, "ease range");
        CHECK(h >= 0 && h <= 1000 && s >= 0 && s <= 1000, "arc range");
    }
    CHECK_EQ(Anim_EaseIn(60, 60, 1000), 1000, "ease in ends");
    CHECK_EQ(Anim_Settle(0, 60, 1000), 1000, "settle starts high");
    CHECK_EQ(Anim_Settle(60, 60, 1000), 0, "and rests");
}

static void TestCount(void)
{
    short lift;
    int n, t;

    Setup(ANIM_TIER_FULL);
    c.phase = PHASE_WAIT;
    Anim_Tick(&c, 1);
    for (n = ANIM_COUNT_MAX; n > 0; n--) {
        Anim_Count(n);
        CHECK_EQ(Anim_Banner(&lift), ANIM_BANNER_ONE + n - 1,
                 "the number shows");
        CHECK_EQ(lift, UNIT, "it starts above its place");
        /* the shortest a number is up, in the later rounds */
        for (t = 0; t < 30; t++) {
            Anim_Tick(&c, 1);
            Anim_Count(n);
            CHECK(Anim_Banner(&lift) && lift >= 0 && lift <= UNIT,
                  "the drop stays in range");
        }
        CHECK_EQ(lift, 0, "it lands within its time");
    }
    c.phase = PHASE_PLAY;
    Anim_Tick(&c, 1);
    Anim_Count(0);
    CHECK_EQ(Anim_Banner(&lift), ANIM_BANNER_GO, "GO follows the count");
    Anim_Count(99);
    CHECK_EQ(Anim_Banner(&lift), ANIM_BANNER_GO, "a wild count is ignored");
    Anim_Tick(NULL, 1);
    Anim_Count(2);
    CHECK_EQ(Anim_Banner(&lift), ANIM_BANNER_NONE, "no count outside a round");
}

static void TestShieldMark(void)
{
    int n, biggest = 0, p;

    Setup(ANIM_TIER_FULL);
    CHECK_EQ(Anim_HudPop(0), 0, "the mark is at rest");
    c.a[0].shields = 1;
    for (n = 0; n < 20; n++) {
        Anim_Tick(&c, 3);
        p = Anim_HudPop(0);
        if (p > biggest) biggest = p;
    }
    CHECK(biggest > 0 && p == 0, "pops when won, then rests");
    c.a[0].broken = 1;
    for (biggest = n = 0; n < 20; n++) {
        Anim_Tick(&c, 3);
        p = Anim_HudPop(0);
        if (p > biggest) biggest = p;
    }
    CHECK(biggest > 0 && p == 0, "and when lost");
}

static void TestShield(void)
{
    static const short kDt[] = { 1, 3, 10 };
    int k, n, f, last, seen, hidden, shown;

    Setup(ANIM_TIER_FULL);
    CHECK_EQ(Anim_ShieldFrame(&c, 0), -1, "no shield, no bubble");
    CHECK_EQ(Anim_Blink(&c, 0), 0, "no blink unless safe");
    c.a[0].shields = 1;
    seen = 0;
    for (n = 0; n < 500; n++) {
        Anim_Tick(&c, 3);
        f = Anim_ShieldFrame(&c, 0) - ART_SHIELD_LOOP;
        CHECK(f >= 0 && f < ART_SHIELD_LOOP_FRAMES, "bubble loop frame");
        seen |= 1 << f;
    }
    CHECK_EQ(seen, (1 << ART_SHIELD_LOOP_FRAMES) - 1, "bubble loop wraps");

    for (k = 0; k < 3; k++) {
        Setup(ANIM_TIER_FULL);
        c.a[0].shields = c.a[0].broken = 1;
        c.round++;      /* broken before we were watching */
        Anim_Tick(&c, 1);
        CHECK_EQ(Anim_ShieldFrame(&c, 0), -1, "an old break is not replayed");
        c.a[0].shields = c.a[0].broken = 2;
        last = ART_SHIELD_BREAK;
        for (n = 0; n < 100; n++) {
            Anim_Tick(&c, kDt[k]);
            f = Anim_ShieldFrame(&c, 0);
            if (f < 0) break;
            CHECK(f >= last && f < ART_SHIELD_FRAMES, "break runs forward");
            last = f;
        }
        CHECK(n > 0 && n < 100, "break ends");
    }

    hidden = shown = 0;
    for (n = 90; n > 0; n--) {
        c.a[0].safeT = (short)n;
        if (Anim_Blink(&c, 0)) hidden++;
        else shown++;
    }
    CHECK(hidden >= 30 && shown >= 30, "blinks while safe");
    /* frames as long as a blink: never two dark ones running */
    last = hidden = 0;
    for (n = 200; n > 0; n -= 20) {
        c.a[0].safeT = (short)n;
        Anim_Tick(&c, 20);
        c.a[0].safeT = (short)n;
        f = Anim_Blink(&c, 0);
        CHECK(!(f && last), "slow frames never stay dark");
        hidden += f;
        last = f;
    }
    CHECK(hidden > 0, "slow frames still blink");
    c.a[0].alive = 0;
    CHECK_EQ(Anim_Blink(&c, 0), 0, "the dead do not blink");
    CHECK_EQ(Anim_ShieldFrame(&c, 0), -1, "or carry a shield");
}

static void TestPodium(void)
{
    int n, seat, k, seen[ART_BIG_LOSE_FRAMES] = { 0 }, differ = 0;
    short col;

    Setup(ANIM_TIER_FULL);
    for (n = 0; n < 600; n++) {
        int poses[MAX_PLAYERS];

        Anim_Tick(&c, 1);
        for (seat = 0; seat < MAX_PLAYERS; seat++) {
            poses[seat] = Anim_LoserPose(seat, 1);
            k = poses[seat] - ART_CARD_LOSE;
            CHECK(k >= 0 && k < ART_BIG_LOSE_FRAMES, "loser pose");
            seen[k & 3] = 1;
            col = Renderer_BigColumn((short)poses[seat]);
            CHECK_EQ(col, ART_BIG_LOSE + k, "loser column");
            CHECK(Anim_LoserPose(seat, 0) - ART_CARD_LOSE < 2,
                  "nothing to clap in a draw");
        }
        if (poses[0] != poses[1]) differ = 1;
    }
    CHECK(seen[0] && seen[1] && seen[2] && seen[3], "slump, sigh, clap");
    CHECK(differ, "losers move out of step");
    for (n = 0; n < ART_POSES; n++) {
        col = Renderer_BigColumn((short)n);
        CHECK(col < ART_BIG_COLS, "column on the sheet");
        CHECK_EQ(Renderer_SmallPose((short)n), n, "a real pose stays");
    }
    CHECK_EQ(Renderer_SmallPose(ART_CARD_LOSE), ART_POSE_DEATH + 1,
             "without the big art");
}

/* The rules store a flame's shape; drawing uses it as the art's column. */
static void TestFlameShapes(void)
{
    CHECK_EQ(FLAME_CENTRE, ART_FLAME_CENTRE, "centre");
    CHECK_EQ(FLAME_ACROSS, ART_FLAME_H, "across");
    CHECK_EQ(FLAME_UPDOWN, ART_FLAME_V, "up and down");
    CHECK_EQ(FLAME_END_UP, ART_FLAME_END_U, "end up");
    CHECK_EQ(FLAME_END_DOWN, ART_FLAME_END_D, "end down");
    CHECK_EQ(FLAME_END_LEFT, ART_FLAME_END_L, "end left");
    CHECK_EQ(FLAME_END_RIGHT, ART_FLAME_END_R, "end right");
}

/* The flame's tiles, as the round keeps them: fire (col, row) or put it out. */
static void Fire(int col, int row, int ticks)
{
    c.flameT[row][col] = (unsigned char)ticks;
    c.lit |= (unsigned short)(1 << row);
    c.bombSeq++;                        /* the bomb that lit it is gone */
}

static void Stand(int slot, int col, int row)
{
    c.a[slot].x = (short)(col * UNIT);
    c.a[slot].y = (short)(row * UNIT);
}

static void Ticks(int n)
{
    while (n-- > 0) Anim_Tick(&c, 1);
}

/* Robot 0 stands on (5, 1) for a while, leaves it for (col, 1) and only
 * `after` ticks later does the fire take (5, 1). */
static void Escape(int col, int after)
{
    Setup(ANIM_TIER_FULL);
    Stand(0, 5, 1);
    Ticks(30);
    Stand(0, col, 1);
    Ticks(after);
    Fire(5, 1, 20);
    Ticks(1);
}

static void TestNearMiss(void)
{
    short x, y;

    Escape(6, 3);
    CHECK(Anim_NearMiss(), "a blast just missed is told");
    CHECK(!Anim_NearMiss(), "and told once");
    CHECK(Anim_Puff(&x, &y), "with a puff");
    Ticks(5);
    CHECK(Anim_Hop(0) > 0 && Anim_Hop(0) <= UNIT / 4, "and a hop");
    CHECK_EQ(Anim_Hop(1), 0, "of that robot alone");
    Ticks(40);
    CHECK_EQ(Anim_Hop(0), 0, "the hop ends");
    CHECK(!Anim_Puff(&x, &y), "and the puff");

    Escape(9, 3);
    CHECK(!Anim_NearMiss(), "far from the fire is no near miss");
    Escape(6, 40);
    CHECK(!Anim_NearMiss(), "nor having left long ago");
}

/* The looks a bomb can have: three reaches, and each again with spikes. */
static void TestBombLook(void)
{
    static const unsigned char kRange[] = { 1, 2, 3, 4, 5, 8 };
    CBomb b;
    int i;

    memset(&b, 0, sizeof(b));
    for (i = 0; i < 6; i++) {
        b.range = kRange[i];
        b.pierce = 0;
        CHECK_EQ(Anim_BombLook(&b), i / 2, "look by reach");
        b.pierce = 1;
        CHECK_EQ(Anim_BombLook(&b), i / 2 + ART_MARK_SIZES, "spikes: pierces");
    }
}

/* The tiles of tools/art/mock.py's tile_for: the same place gives the same
 * picture there and here. */
static void TilesByPlace(void)
{
    static const char *const kMap[4] = {
        "#######",
        "#.#...#",
        "#..*..#",
        "#######"
    };
    static const unsigned char kWant[4][7] = {
        { ART_TILE_CORNER_TL, ART_TILE_BORDER_B, ART_TILE_BORDER,
          ART_TILE_BORDER, ART_TILE_BORDER_B, ART_TILE_BORDER,
          ART_TILE_CORNER_TR },
        { ART_TILE_SIDE_L_B, ART_TILE_SHADE_LR, ART_TILE_PILLAR,
          ART_TILE_SHADE_L, ART_TILE_FLOOR_SHADE, ART_TILE_SHADE_R,
          ART_TILE_SIDE_R },
        { ART_TILE_SIDE_L, ART_TILE_FLOOR_A, ART_TILE_SHADE_LR,
          ART_TILE_BLOCK, ART_TILE_FLOOR_A, ART_TILE_FLOOR_A,
          ART_TILE_SIDE_R },
        { ART_TILE_CORNER_BL, ART_TILE_BOTTOM, ART_TILE_BOTTOM_B,
          ART_TILE_BOTTOM, ART_TILE_BOTTOM, ART_TILE_BOTTOM,
          ART_TILE_CORNER_BR }
    };
    static TileMap map;
    short c, r;

    for (r = 0; r < 4; r++) {
        for (c = 0; c < 7; c++) {
            map.tiles[r][c] = (unsigned char)(kMap[r][c] == '#' ? TILE_WALL
                : kMap[r][c] == '*' ? TILE_BLOCK : TILE_FLOOR);
        }
    }
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 7; c++) {
            CHECK(Renderer_TileColumn(&map, c, r, 7, 4, 0) == kWant[r][c],
                  "a place shows its picture");
        }
    }
    CHECK(Renderer_TileColumn(&map, 2, 2, 7, 4, 1) == ART_TILE_FLOOR_SHADE,
          "plain: one shadow");
}

/* The border's life stands only on the tile it is drawn for, one at a time on
 * a Mac SE, and in any ten seconds enough of it stirs. */
static void TestLife(void)
{
    static const int kLeast[] = { 2, 4, 5 };
    TileMap map;
    LifeCell cell[LIFE_PLACES];
    long at[LIFE_PLACES * 2 * 6];
    int tier, theme, t, i, k, n, seen, right;

    memset(map.tiles, TILE_WALL, sizeof(map.tiles));
    for (tier = ANIM_TIER_SE; tier <= ANIM_TIER_FULL; tier++) {
        for (theme = 0; theme < ART_THEMES; theme++) {
            Setup(tier);
            seen = 0;
            right = 1;
            for (t = 0; t < 3072; t++) {
                Anim_Tick(&c, 1);
                n = Anim_Life((short)theme, cell);
                if (n > (tier == ANIM_TIER_SE ? 1 : LIFE_PLACES)) right = 0;
                for (i = 0; i < n; i++) {
                    if (cell[i].frame >= ART_LIFE_FRAMES ||
                        Renderer_TileColumn(&map, cell[i].c, cell[i].r,
                                            MAP_COLS, MAP_ROWS, 0)
                            != ART_TILE_BORDER_B) right = 0;
                    if (t >= 600) continue;     /* ten seconds */
                    for (k = 0; k < seen; k++)
                        if (at[k] == cell[i].c * 100L + cell[i].r) break;
                    if (k == seen) at[seen++] = cell[i].c * 100L + cell[i].r;
                }
            }
            CHECK(right, "life only where its picture belongs");
            CHECK(seen >= kLeast[tier], "enough of the border stirs");
        }
    }
}

/* The circle is for who can draw it: a picture of four ticks is too slow, and
 * three are not yet quick again, two are; one long wait is soon forgotten. */
static void TestCircle(void)
{
    static const struct { short dt, n, step; } kPace[] = {
        { 1, 40, 0 }, { 30, 1, 1 }, { 1, 9, 0 }, { 3, 60, 0 }, { 4, 60, 1 },
        { 3, 60, 1 }, { 2, 60, 0 }
    };
    short x, y, step;
    int i, n;

    Anim_Init(ANIM_TIER_COLOUR);
    for (i = 0; i < (int)(sizeof(kPace) / sizeof(kPace[0])); i++) {
        for (n = 0; n < kPace[i].n; n++) Anim_Tick(0, kPace[i].dt);
        Anim_OpenScreen();
        CHECK_EQ(Anim_Iris(&x, &y, &step) == ANIM_IRIS_NONE, kPace[i].step,
                 "a circle or none");
    }
}

int main(void)
{
    printf("test_anim\n");
    TestFlameShapes();
    TestNearMiss();
    TestBombLook();
    TestCount();
    TestWalk();
    TestIdle();
    TestWorried();
    TestEveryTick();
    TestPool();
    TestBurn();
    TestFlame();
    TestMoments();
    TestCircle();
    TestEasing();
    TestShield();
    TestShieldMark();
    TestPodium();
    TilesByPlace();
    TestLife();
    return TEST_RESULT();
}
