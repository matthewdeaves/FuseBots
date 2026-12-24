/* test_sounds.c -- Which take of a sound comes next, and the list of them
 * (sounds.c). */
#include "sound.h"
#include "test_util.h"

int main(void)
{
    short id, take, last, n;
    int i, files = 0;

    printf("test_sounds\n");
    for (id = 0; id < SND_COUNT; id++) {
        const SoundKind *k = &kSounds[id];
        int heard[8] = { 0 };

        files += k->takes;
        CHECK(k->few >= 1 && k->few <= k->takes && k->takes <= 8,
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
