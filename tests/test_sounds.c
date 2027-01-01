/* test_sounds.c -- Which take of a sound comes next, and the list of them
 * (sounds.c). */
#include "core.h"
#include "sound.h"
#include "test_util.h"

/* What each thing that happens sounds like: said once more here, so that a
 * table that slips by one is seen. */
static void TestEvents(void)
{
    static const struct { short ev, snd; } kWant[] = {
        { EV_PLACE, SND_PLACE }, { EV_EXPLODE, SND_EXPLODE },
        { EV_DEATH, SND_DEATH }, { EV_PICKUP, SND_PICKUP },
        { EV_ROUND_START, SND_ROUND_START }, { EV_ROUND_WIN, SND_ROUND_WIN },
        { EV_DRAW, SND_DRAW }, { EV_HURRY, SND_HURRY },
        { EV_COUNTDOWN, SND_COUNTDOWN }, { EV_SHIELD_HIT, SND_SHIELD },
        { EV_BURN, SND_BURNT }, { EV_KICK, SND_KICK },
        { EV_SHOVE, SND_SHOVE }, { EV_LAND, SND_LAND },
        { EV_TAUNT, SND_TAUNT_PIP }, { EV_SAY, SND_MENU_MOVE }
    };
    short i;

    CHECK_EQ(sizeof(kWant) / sizeof(kWant[0]), EV_COUNT, "every event");
    for (i = 0; i < EV_COUNT; i++) {
        CHECK_EQ(kWant[i].ev, i, "in the events' order");
        CHECK_EQ(Sound_OfEvent(i), kWant[i].snd, "its own sound");
    }
    CHECK_EQ(Sound_OfEvent(-1), -1, "no such event");
    CHECK_EQ(Sound_OfEvent(EV_COUNT), -1, "nor such");
}

int main(void)
{
    short id, take, last, n;
    int i, files = 0;

    printf("test_sounds\n");
    TestEvents();
    for (id = 0; id < SND_COUNT; id++) {
        const SoundKind *k = &kSounds[id];
        int heard[8] = { 0 };

        files += k->takes;
        CHECK((k->few >= 1 || id == SND_BURNT) && k->few <= k->takes
                  && k->takes >= 1 && k->takes <= 8,
              "at least one take, and no more on a small Mac");
        CHECK(k->rank >= 1 && k->rank <= 9, "a rank");
        last = -1;
        for (i = 0; i < 400; i++) {
            take = Sound_NextTake(id, k->takes);
            CHECK(take >= 0 && take < k->takes, "one there is");
            CHECK(k->takes == 1 || take != last, "never the last one again");
            heard[take] = 1;
            last = take;
        }
        for (n = 0; n < k->takes; n++) CHECK(heard[n], "each is heard");
    }
    CHECK_EQ(files, SND_FILES, "the files counted");
    CHECK_EQ(Sound_NextTake(-1, 3), 0, "no such sound");
    CHECK_EQ(Sound_NextTake(SND_COUNT, 3), 0, "nor such");
    CHECK_EQ(Sound_NextTake(0, 0), 0, "no takes");
    return TEST_RESULT();
}
