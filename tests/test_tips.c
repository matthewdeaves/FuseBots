/*
 * test_tips.c -- What a player is told in play (tips.c): nothing that is not
 * so, each power-up once, and the bomb's key while nobody has laid one.
 */
#include <string.h>
#include "core.h"
#include "tips.h"
#include "test_util.h"

#define HERE 0x7F000001UL

#define core (*gC)

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    (void)ip; (void)type; (void)data; (void)len;
}

/* A program just started, its clock at `at`, in a round's wait. */
static void Begin(long at)
{
    int i;

    memset(&core, 0, sizeof(core));
    Tips_Forget();
    core.now = at;
    core.myIp = HERE;
    core.nlocal = 1;
    core.phase = PHASE_WAIT;
    for (i = 0; i < 2; i++) {
        core.a[i].kind = (unsigned char)(i ? KIND_BOT : KIND_HUMAN);
        core.a[i].ip = HERE;
        core.a[i].alive = 1;
        core.a[i].range = core.a[i].bombsMax = 1;
    }
}

static void Play(void)
{
    core.phase = PHASE_PLAY;
    core.playStart = core.now;
}

/* The line after n ticks, seen every 4. */
static const char *After(long n)
{
    const char *tip = Tips_Step(4);

    for (; n > 0; n -= 4) {
        core.now += 4;
        tip = Tips_Step(4);
    }
    return tip;
}

/* Whose key is named after n ticks. */
static int KeyAfter(long n)
{
    After(n);
    return Tips_Key();
}

static int Says(const char *tip, const char *word)
{
    return tip != NULL && strncmp(tip, word, strlen(word)) == 0;
}

static void TestStart(long at)
{
    Begin(at);
    CHECK(After(200) == NULL, "nothing while the machines get together");
    Play();
    CHECK(After(100) == NULL, "a round's start is no power-up");
    core.inBomb[0] = 1;
    After(4);
    core.inBomb[0] = 0;
    core.a[1].range = 2;
    CHECK(After(4) == NULL, "a robot's power-up is not ours");
    core.a[0].range = 2;
    CHECK(Says(After(4), "Flame"), "the first Flame is named");
    CHECK(Says(After(TIP_TICKS - 16), "Flame"), "for a while");
    CHECK(After(8) == NULL, "and no longer");
    core.a[0].range = 3;
    CHECK(After(4) == NULL, "the second is not");
    core.a[0].bombsMax = 2;
    CHECK(Says(After(4), "Bomb"), "the first Bomb is");
    core.phase = PHASE_WAIT;
    core.a[0].range = core.a[0].bombsMax = 1;
    CHECK(After(4) == NULL, "not between rounds");
    After(200);
    Play();
    core.a[0].speed = 1;
    CHECK(Says(After(4), "Speed"), "at once, if it comes at once");
}

/* Nothing works for him: eight seconds without a bomb. */
static void TestKey(long at)
{
    Begin(at);
    Play();
    CHECK_EQ(KeyAfter(TIP_IDLE - 8), 0, "time to find it");
    CHECK_EQ(KeyAfter(8), 1, "then the key is named");
    CHECK_EQ(KeyAfter(2000), 1, "for as long as it takes");
    core.inBomb[0] = 1;
    CHECK_EQ(KeyAfter(4), 0, "gone with the first bomb");
    core.inBomb[0] = 0;
    CHECK_EQ(KeyAfter(2000), 0, "for good");

    Begin(at);
    core.nlocal = 2;
    core.a[1].kind = KIND_HUMAN;
    core.a[1].localIdx = 1;
    Play();
    core.inBomb[0] = 1;
    After(4);
    core.inBomb[0] = 0;
    CHECK_EQ(KeyAfter(TIP_IDLE), 2, "the second player has his own");
    core.inBomb[1] = 1;
    CHECK_EQ(KeyAfter(4), 0, "which he has found");

    Begin(at);
    core.watching = 1;
    core.a[0].ip = 5;
    core.a[1].ip = 5;
    Play();
    CHECK_EQ(KeyAfter(2000), 0, "who watches has no bomb to lay");
    Begin(at);
    core.autopilot = 1;
    Play();
    CHECK_EQ(KeyAfter(2000), 0, "nor has an unattended game a reader");
    Begin(at);
    Play();
    core.a[0].alive = 0;
    CHECK_EQ(KeyAfter(2000), 0, "nor who is out");
}

int main(void)
{
    printf("tips:\n");
    TestStart(1000);
    TestKey(1000);
    TestKey(-2147000000L);      /* a Mac that has run for 414 days */
    return TEST_RESULT();
}
