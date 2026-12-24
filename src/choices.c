/*
 * choices.c -- The player's choices between two launches, where GameKit keeps
 * such things: on a Mac in the Preferences folder, from System 7 on. Version
 * 2.0.0 kept them elsewhere; from there they are moved once.
 */
#include "app.h"
#include <gk_file.h>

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

void App_WriteChoices(const unsigned char *bytes, int len)
{
    (void)GkFile_Write(FILE_NAME, bytes, len);
}
