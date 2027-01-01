/*
 * test_evening.c -- Who won a match and how, and the evening's tally
 * (evening.c).
 */
#include "core.h"
#include "evening.h"
#include <gk_text.h>
#include "test_util.h"
#include <string.h>

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    (void)ip; (void)type; (void)data; (void)len;
}

const char *Screens_RobotName(short colour)
{
    static const char *const kName[4] = { "Pip", "Rusty", "Bolt", "Zig" };

    return kName[colour & 3];
}

static void Scores(int bestOf, int a, int b, int c, int d)
{
    int i, n[4];

    n[0] = a; n[1] = b; n[2] = c; n[3] = d;
    gC->mBestOf = (unsigned char)bestOf;
    for (i = 0; i < 4; i++) {
        gC->a[i].kind = (unsigned char)(n[i] < 0 ? KIND_NONE : KIND_HUMAN);
        gC->scores[i] = (unsigned char)(n[i] < 0 ? 0 : n[i]);
    }
}

static void TestHow(void)
{
    Scores(3, 2, 0, 0, -1);
    CHECK_EQ(Match_Winners(), 1, "the first");
    CHECK_EQ(Match_How(), WON_CLEAN, "the others won nothing");
    Scores(3, 1, 2, 0, 0);
    CHECK_EQ(Match_Winners(), 2, "the second");
    CHECK_EQ(Match_How(), WON_CLOSE, "one more was the first's");
    Scores(5, 1, 3, 0, 0);
    CHECK_EQ(Match_How(), WON_PLAIN, "neither");
    Scores(1, 1, 0, 0, 0);
    CHECK_EQ(Match_How(), WON_PLAIN, "one round is no sweep");
    Scores(3, 1, 0, 0, 0);
    CHECK_EQ(Match_How(), WON_PLAIN, "nor if the others left");
    Scores(3, 1, 1, 0, 0);
    CHECK_EQ(Match_Winners(), 0, "drawn");
    CHECK_EQ(Match_How(), WON_PLAIN, "nobody's");
    Scores(3, 0, 0, 0, 0);
    CHECK_EQ(Match_Winners(), 0, "nobody won a round");
    gC->mTeams = 1;
    Scores(3, 2, 2, 1, 1);
    CHECK_EQ(Match_Winners(), 3, "both of a side");
    CHECK_EQ(Match_How(), WON_CLOSE, "against the other");
    gC->mTeams = 0;
}

static void TestTally(void)
{
    static const unsigned char kNone[MAX_PLAYERS] = { 0, 0, 0, 0 };
    unsigned char won[MAX_PLAYERS];
    unsigned long hour;
    char line[EVENING_MAX];
    int i;

    Evening_Set(kNone, 0);
    Evening_Say(GK_FIELD(line));
    CHECK(line[0] == '\0', "nothing yet");
    Evening_Won(1, 1000000UL);
    Evening_Say(GK_FIELD(line));
    CHECK(line[0] == '\0', "one match is no evening");
    Evening_Won(1 << 3, 1000001UL);
    Evening_Won(1, 1000008UL);
    Evening_Say(GK_FIELD(line));
    CHECK(strcmp(line, "Tonight: Pip 2, Zig 1") == 0, line);
    for (i = 0; i < 24; i++) {
        Evening_Get(won, &hour);
        Evening_Set(won, hour - hour % 24 + (unsigned long)i);
        Evening_Say(GK_FIELD(line));
        CHECK(strcmp(line, i < 5 || i >= 17 ? "Tonight: Pip 2, Zig 1"
                     : "Today: Pip 2, Zig 1") == 0, line);
    }
    Evening_Set(won, 1000008UL);
    Evening_Won(0, 1000015UL);
    Evening_Get(won, &hour);
    CHECK(won[0] == 2 && won[3] == 1 && hour == 1000015UL, "a draw, kept");
    Evening_Set(won, hour);
    Evening_Won(2, 1000023UL);
    Evening_Get(won, &hour);
    CHECK(won[0] == 0 && won[1] == 1 && won[3] == 0, "the next evening");
    Evening_Won(2, 5);
    Evening_Get(won, &hour);
    CHECK(won[1] == 1 && hour == 5, "or a clock put back");
    for (i = 0; i < 300; i++) Evening_Won(15, 5);
    Evening_Say(GK_FIELD(line));
    CHECK(strlen(line) < EVENING_MAX, "however many");
    Evening_Get(won, &hour);
    CHECK_EQ(won[2], 99, "two figures");
}

int main(void)
{
    printf("evening:\n");
    TestHow();
    TestTally();
    return TEST_RESULT();
}
