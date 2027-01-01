/*
 * test_keys.c -- The keys the players choose (keys.c): never one for two
 * things, never one the game needs, each with a name to show.
 */
#include "app.h"
#include "keys.h"
#include <gk_text.h>
#include "test_util.h"
#include <string.h>

/* The top row of letters of a French keyboard, or nothing known. */
static int french;
char App_KeyLetter(int code)
{
    if (!french) return 0;
    return (char)(code == KEY_W ? 'Z' : code == KEY_A ? 'Q' : code == 0x0C ? 'A'
                  : code == KEY_S ? 'S' : code == KEY_D ? 'D'
                  : code == KEY_1 ? '&' : code == KEY_SPACE ? '!' : 0);
}

int main(void)
{
    static const unsigned char kNeeded[] = {
#define OWN_KEY(name, code, what) code,
#include "ownkeys.def"
#undef OWN_KEY
        /* written out as well, so that none can leave the list unseen */
        0x35, 0x24, 0x2E, 0x1B, 0x18, 0x2F, 0x11, 0x0E, 0x12, 0x13, 0x14, 0x15,
        0x17, 0x1D, 0x03
    };
    unsigned char keys[KEYS_LEN], was[KEYS_LEN];
    char walk[KEYS_WALK_MAX];
    int i, k, named = 0;

    printf("keys:\n");
    Keys_Usual();
    memcpy(was, gKeys, KEYS_LEN);
    CHECK(!gKeysOwn && gKeys[ACT_BOMB] == KEY_SPACE, "the usual ones");
    Keys_Walk(0, GK_FIELD(walk));
    CHECK(strcmp(walk, "Arrows") == 0, "by one name");
    Keys_Walk(1, GK_FIELD(walk));
    CHECK(strcmp(walk, "W S A D") == 0, "by their letters");
    french = 1;
    Keys_Walk(1, GK_FIELD(walk));
    CHECK(strcmp(walk, "Z S Q D") == 0, "as they are on this keyboard");
    CHECK(strcmp(Keys_Name(KEY_1), "1") == 0, "a figure stays one");
    CHECK(strcmp(Keys_Name(KEY_SPACE), "Space") == 0, "and what has a name");
    CHECK(strcmp(Keys_Name(KEY_M), "M") == 0, "what it does not say");
    french = 0;

    for (i = 0; i < KEYS_LEN; i++) {
        for (k = 0; k < i; k++) {
            memcpy(keys, was, KEYS_LEN);
            keys[i] = keys[k];
            CHECK(!Keys_Take(keys), "one key, two things");
        }
    }
    for (i = 0; i < (int)sizeof(kNeeded); i++) {
        memcpy(keys, was, KEYS_LEN);
        keys[ACTS] = kNeeded[i];
        CHECK(!Keys_Free(kNeeded[i]) && !Keys_Take(keys), "the game's own");
    }
    CHECK(!Keys_Free(-1) && !Keys_Free(128) && !Keys_Free(0x37), "no such key");
    CHECK(memcmp(gKeys, was, KEYS_LEN) == 0 && !gKeysOwn, "nothing changed");

    memcpy(keys, was, KEYS_LEN);
    keys[ACTS + ACT_BOMB] = 0x07;               /* X */
    CHECK(Keys_Take(keys) && gKeysOwn, "his own");
    CHECK(strcmp(Keys_Name(gKeys[ACTS + ACT_BOMB]), "X") == 0, "by its name");
    Keys_Usual();
    CHECK(!gKeysOwn, "and back");

    for (i = 0; i < 128; i++) {
        const char *name = Keys_Name(i);

        named += name[0] != '?';
        for (k = 0; k < i; k++)
            CHECK(name[0] == '?' || strcmp(name, Keys_Name(k)) != 0,
                  "no two of a name");
        CHECK(strlen(name) <= 7, "short enough for its cap");
    }
    CHECK(named > 70 && strcmp(Keys_Name(200), "?") == 0, "all of them");
    return TEST_RESULT();
}
