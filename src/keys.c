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

/* By key code: a US keyboard's letters, the number pad with "Pad". */
static const char *const kName[128] = {
    "A", "S", "D", "F", "H", "G", "Z", "X", "C", "V", 0, "B", "Q", "W", "E",
    "R", "Y", "T", "1", "2", "3", "4", "6", "5", "=", "9", "7", "-", "8",
    "0", "]", "O", "U", "[", "I", "P", "Return", "L", "J", "'", "K", ";",
    "\\", ",", "/", "N", "M", "Period", "Tab", "Space", "`", "Delete", 0,
    "Esc", 0, 0, "Shift", 0, "Option", "Control", 0, 0, 0, 0,
    /* 0x40 */
    0, "Pad .", 0, "Pad *", 0, "Pad +", 0, 0, 0, 0, 0, "Pad /", "Enter", 0,
    "Pad -", 0,
    0, "Pad =", "Pad 0", "Pad 1", "Pad 2", "Pad 3", "Pad 4", "Pad 5",
    "Pad 6", "Pad 7", 0, "Pad 8", "Pad 9", 0, 0, 0,
    /* 0x60 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "Left", "Right", "Down", "Up", 0
};

const char *Keys_Name(int code)
{
    return code >= 0 && code < 128 && kName[code] ? kName[code] : "?";
}

int Keys_Free(int code)
{
    static const unsigned char kGame[] = {
        KEY_ESCAPE, KEY_RETURN, KEY_M, KEY_MINUS, KEY_EQUAL, KEY_PERIOD,
        KEY_T, KEY_E
    };

    return code >= 0 && code < 128 && kName[code] != 0 &&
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
