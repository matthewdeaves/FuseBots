/*
 * test_input.c -- The classic keyboard code (src/input.c) over a faked
 * GetKeys(): held keys, taps, two players and the newest direction.
 */
#include "app.h"
#include "game.h"
#include "input.h"
#include <stdio.h>
#include <string.h>

static unsigned char gDown[16];     /* the keyboard, as GetKeys() gives it */
static long gChecks, gFails;

#define CHECK_EQ(got, want, what) \
    do { \
        long g_ = (got), w_ = (want); \
        gChecks++; \
        if (g_ != w_) { \
            gFails++; \
            printf("  FAIL: %s: got %ld want %ld (line %d)\n", what, g_, w_, \
                   __LINE__); \
        } \
    } while (0)

void GetKeys(KeyMap keys)
{
    memcpy(keys, gDown, sizeof(gDown));
}

unsigned long TickCount(void)
{
    static long now;

    return now += 7;
}

static void Press(int key)
{
    gDown[key >> 3] |= (unsigned char)(1 << (key & 7));
}

static void Release(int key)
{
    gDown[key >> 3] &= (unsigned char)~(1 << (key & 7));
}

static void Start(short players)
{
    memset(gDown, 0, sizeof(gDown));
    Input_Init();
    Input_SetLocalPlayers(players);
    Input_Poll();
    Input_ConsumeFrame();
}

/* What a player wants: "." nothing, U D L R, and the bomb apart. */
static int Way(short player)
{
    InputIntent in;

    Input_GetIntent(player, &in);
    if (in.dx && in.dy) return '?';
    return in.dy < 0 ? 'U' : in.dy > 0 ? 'D' : in.dx < 0 ? 'L'
         : in.dx > 0 ? 'R' : '.';
}

static int Bomb(short player)
{
    InputIntent in;

    Input_GetIntent(player, &in);
    return in.bomb != 0;
}

/* The next frame, with the keyboard looked at once. */
static void Frame(void)
{
    Input_ConsumeFrame();
    Input_Poll();
}

static void TestEveryKey(void)
{
    int key, other;

    for (key = 0; key < 128; key++) {
        Start(1);
        Press(key);
        Input_Poll();
        for (other = 0; other < 128; other++)
            CHECK_EQ(Input_WasKeyPressed((unsigned char)other), other == key,
                     "its own key and no other");
    }
}

static void TestHeldAndTapped(void)
{
    Start(1);
    Press(KEY_SPACE);
    Press(KEY_RIGHT_ARROW);
    Input_Poll();
    CHECK_EQ(Bomb(0), 1, "a press lays a bomb");
    CHECK_EQ(Way(0), 'R', "and walks");
    Frame();
    CHECK_EQ(Bomb(0), 0, "once, however long the key is held");
    CHECK_EQ(Way(0), 'R', "a held key walks on");
    Release(KEY_SPACE);
    Release(KEY_RIGHT_ARROW);
    Frame();
    CHECK_EQ(Way(0), '.', "until it is let go");

    Press(KEY_LEFT_ARROW);          /* down and up between two frames */
    Input_Poll();
    Release(KEY_LEFT_ARROW);
    Input_Poll();
    CHECK_EQ(Way(0), 'L', "a tap counts for the frame");
    Frame();
    CHECK_EQ(Way(0), '.', "and not for the next");
}

static void TestKeyDownEvent(void)
{
    Start(1);
    Input_KeyDown(KEY_SPACE);       /* a tap GetKeys() never saw */
    CHECK_EQ(Bomb(0), 1, "a tap from the event queue counts");
    Frame();
    CHECK_EQ(Bomb(0), 0, "once");

    Press(KEY_SPACE);
    Input_Poll();
    Input_ConsumeFrame();
    Input_KeyDown(KEY_SPACE);       /* the event of a press already seen */
    CHECK_EQ(Bomb(0), 0, "a press is not counted twice");
}

static void TestTwoPlayers(void)
{
    Start(1);
    Press(KEY_W);
    Input_Poll();
    CHECK_EQ(Way(0), 'U', "alone, the letters are the first player's too");

    Start(2);
    Press(KEY_W);
    Press(KEY_TAB);
    Input_Poll();
    CHECK_EQ(Way(0), '.', "with two, they are not");
    CHECK_EQ(Bomb(0), 0, "nor is Tab");
    CHECK_EQ(Way(1), 'U', "but the second's");
    CHECK_EQ(Bomb(1), 1, "as Tab is");
    Press(KEY_DOWN_ARROW);
    Press(KEY_SPACE);
    Frame();
    CHECK_EQ(Way(0), 'D', "both at once: the first");
    CHECK_EQ(Way(1), 'U', "and the second");
    CHECK_EQ(Bomb(0), 1, "Space is the first's");
    CHECK_EQ(Bomb(1), 0, "and not the second's");
}

static void TestEachWay(void)
{
    static const int kKey[2][4] = {
        { KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW, KEY_RIGHT_ARROW },
        { KEY_W, KEY_S, KEY_A, KEY_D }
    };
    int player, i, first, second;

    for (player = 0; player < 2; player++) {
        for (i = 0; i < 4; i++) {
            Start(2);
            Press(kKey[player][i]);
            Input_Poll();
            CHECK_EQ(Way((short)player), "UDLR"[i], "each key its way");
        }
        for (first = 0; first < 4; first++) {
            for (second = 0; second < 4; second++) {
                if (first == second) continue;
                Start(2);
                Press(kKey[player][first]);
                Frame();
                Way((short)player);
                Press(kKey[player][second]);
                Frame();
                CHECK_EQ(Way((short)player), "UDLR"[second],
                         "the newest key counts");
                Frame();
                CHECK_EQ(Way((short)player), "UDLR"[second], "and stays so");
                Release(kKey[player][second]);
                Frame();
                CHECK_EQ(Way((short)player), "UDLR"[first],
                         "then the one still held");
            }
        }
    }
}

char App_KeyLetter(int code)
{
    (void)code;
    return 0;
}

int main(void)
{
    TestEveryKey();
    TestHeldAndTapped();
    TestKeyDownEvent();
    TestTwoPlayers();
    TestEachWay();
    printf("test_input: %ld checks, %ld failures\n", gChecks, gFails);
    return gFails ? 1 : 0;
}
