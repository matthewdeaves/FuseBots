/*
 * keys.c -- The keys each player has chosen.  See keys.h.
 */
#include <string.h>
#include "app.h"
#include "keys.h"

static const unsigned char kUsual[KEYS_LEN] = {
    KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW, KEY_RIGHT_ARROW, KEY_SPACE,
    KEY_W, KEY_S, KEY_A, KEY_D, KEY_TAB
};

unsigned char gKeys[KEYS_LEN] = {
    KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW, KEY_RIGHT_ARROW, KEY_SPACE,
    KEY_W, KEY_S, KEY_A, KEY_D, KEY_TAB
};
int gKeysOwn;

/* By key code, each name ended by a zero: a US keyboard's letters, the number
 * pad with "Pad", nothing for a key there is no name for. */
static const char kNames[] =
    "A\000S\000D\000F\000H\000G\000Z\000X\000C\000V\000\000B\000Q\000W\000"
    "E\000R\000Y\000T\0001\0002\0003\0004\0006\0005\000=\0009\0007\000-\000"
    "8\0000\000]\000O\000U\000[\000I\000P\000Return\000L\000J\000'\000K\000"
    ";\000\\\000,\000/\000N\000M\000Period\000Tab\000Space\000`\000"
    "Delete\000\000Esc\000\000\000Shift\000\000Option\000Control\000\000"
    "\000\000\000\000Pad .\000\000Pad *\000\000Pad +\000\000\000\000\000"
    "\000Pad /\000Enter\000\000Pad -\000\000\000Pad =\000Pad 0\000Pad 1\000"
    "Pad 2\000Pad 3\000Pad 4\000Pad 5\000Pad 6\000Pad 7\000\000Pad 8\000"
    "Pad 9\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
    "\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000Left\000"
    "Right\000Down\000Up\000\000";

const char *Keys_Name(int code)
{
    const char *p = kNames;

    if (code < 0 || code > 127) return "?";
    while (code-- > 0) p += strlen(p) + 1;
    return *p ? p : "?";
}

int Keys_Free(int code)
{
    static const unsigned char kGame[] = {
        KEY_ESCAPE, KEY_RETURN, KEY_M, KEY_MINUS, KEY_EQUAL, KEY_PERIOD,
        KEY_T, KEY_E
    };

    return Keys_Name(code)[0] != '?' &&
           memchr(kGame, code, sizeof(kGame)) == 0;
}

int Keys_Take(const unsigned char *keys)
{
    int i;

    for (i = 0; i < KEYS_LEN; i++) {
        if (!Keys_Free(keys[i]) ||
            memchr(keys + i + 1, keys[i], (size_t)(KEYS_LEN - 1 - i)) != 0)
            return 0;
    }
    memcpy(gKeys, keys, KEYS_LEN);
    gKeysOwn = memcmp(gKeys, kUsual, KEYS_LEN) != 0;
    return 1;
}

void Keys_Usual(void)
{
    (void)Keys_Take(kUsual);
}

void Keys_Walk(int player, char *out)
{
    const unsigned char *k = gKeys + player * ACTS;
    int i;

    out[0] = '\0';
    if (memcmp(k, kUsual, ACT_BOMB) == 0) {
        strcpy(out, "Arrows");
        return;
    }
    for (i = 0; i < ACT_BOMB; i++) {
        if (i) strcat(out, " ");
        strcat(out, Keys_Name(k[i]));
    }
}
