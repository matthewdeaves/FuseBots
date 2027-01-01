/*
 * choices.c -- The player's choices between two launches, where GameKit keeps
 * such things: on a Mac in the Preferences folder, from System 7 on. Version
 * 2.0.0 kept them elsewhere; from there they are moved once.
 */
#include "app.h"
#include "core.h"
#include <gk_file.h>
#include <string.h>

#define FILE_NAME "FuseBots Prefs"
#define CREATOR   0x46555342UL      /* 'FUSB' */

int App_ReadChoices(unsigned char *bytes, int len)
{
    long got;

    GkFile_Open("FuseBots", CREATOR);
    got = GkFile_Read(FILE_NAME, bytes, len);
    if (got > 0) return (int)got;
    got = App_ReadOldChoices(bytes, len);
    if (got > 0 && GkFile_Write(FILE_NAME, bytes, got)) App_DropOldChoices();
    return (int)got;
}

int App_WriteChoices(const unsigned char *bytes, int len)
{
    return GkFile_Write(FILE_NAME, bytes, len);
}

#define CHOICES_OLD 11          /* as kept before there were blast marks */
#define KEYS_AT     15
#define WON_AT      (KEYS_AT + KEYS_LEN)
#define HOUR_AT     (WON_AT + MAX_PLAYERS)

void Choices_Pack(const Choices *c, unsigned char *b)
{
    int i;

    b[0] = 'F';
    b[1] = 'B';
    b[2] = 1;
    b[3] = c->sound;
    b[4] = c->volume;
    b[5] = c->colour;
    b[6] = c->nlocal;
    b[7] = c->map;
    b[8] = c->bestOf;
    b[9] = c->bots;
    b[10] = c->level;
    b[11] = c->marks;
    b[12] = c->teams;
    b[13] = c->head;
    b[14] = c->words;
    memcpy(b + KEYS_AT, c->keys, KEYS_LEN);
    memcpy(b + WON_AT, c->won, MAX_PLAYERS);
    for (i = 0; i < 4; i++) b[HOUR_AT + i] = (unsigned char)(c->hour >> 8 * i);
}

int Choices_Unpack(const unsigned char *b, int n, Choices *c)
{
    if (n < CHOICES_OLD || b[0] != 'F' || b[1] != 'B' || b[2] != 1)
        return 0;
    c->sound = (unsigned char)(b[3] != 0);
    c->volume = b[4];
    c->colour = (unsigned char)(b[5] & 3);
    c->nlocal = (unsigned char)(b[6] == 2 ? 2 : 1);
    c->map = (unsigned char)(b[7] % (MAP_ALL + 1));
    c->bestOf = (unsigned char)(b[8] == 1 || b[8] == 5 ? b[8] : 3);
    c->bots = (unsigned char)(b[9] & 3);
    c->level = (unsigned char)(b[10] > 2 ? 2 : b[10]);
    if (n > 11) c->marks = (unsigned char)(b[11] != 0);
    if (n > 12) c->teams = (unsigned char)(b[12] != 0);
    if (n > 14) {
        c->head = b[13];
        c->words = (unsigned char)(b[14] != 0);
    }
    if (n >= CHOICES_LEN) {
        memcpy(c->keys, b + KEYS_AT, KEYS_LEN);
        memcpy(c->won, b + WON_AT, MAX_PLAYERS);
        c->hour = b[HOUR_AT] | (unsigned long)b[HOUR_AT + 1] << 8 |
                  (unsigned long)b[HOUR_AT + 2] << 16 |
                  (unsigned long)b[HOUR_AT + 3] << 24;
    }
    if (c->teams) c->bots = 3;      /* two against two fills the seats */
    return 1;
}
