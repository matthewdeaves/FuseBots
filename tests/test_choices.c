/* The choices' way from where version 2.0.0 kept them to GameKit's place. */
#include "app.h"
#include "test_util.h"
#include <gk_file.h>
#include <string.h>

static unsigned char gNew[8], gOld[8];
static long gNewLen, gOldLen;
static int gOpened, gFull;          /* a full disk */

void GkFile_Open(const char *program, unsigned long creator)
{
    gOpened = strcmp(program, "FuseBots") == 0 && creator == 0x46555342UL;
}

long GkFile_Read(const char *name, void *bytes, long size)
{
    long n = gNewLen < size ? gNewLen : size;

    if (!gOpened || strcmp(name, "FuseBots Prefs") != 0) return 0;
    memcpy(bytes, gNew, (size_t)n);
    return n;
}

int GkFile_Write(const char *name, const void *bytes, long size)
{
    if (gFull || !gOpened || strcmp(name, "FuseBots Prefs") != 0) return 0;
    memcpy(gNew, bytes, (size_t)size);
    gNewLen = size;
    return 1;
}

int App_ReadOldChoices(unsigned char *bytes, int len)
{
    long n = gOldLen < len ? gOldLen : len;

    memcpy(bytes, gOld, (size_t)n);
    return (int)n;
}

void App_DropOldChoices(void)
{
    gOldLen = 0;
}

int main(void)
{
    unsigned char b[4];

    CHECK_EQ(App_ReadChoices(b, 4), 0, "nothing kept");
    CHECK_EQ(gNewLen, 0, "and nothing written");

    memcpy(gOld, "old!", 4);
    gOldLen = 4;
    gFull = 1;
    CHECK_EQ(App_ReadChoices(b, 4), 4, "found on a full disk");
    CHECK_EQ(gOldLen, 4, "and left there");
    gFull = 0;
    CHECK_EQ(App_ReadChoices(b, 4), 4, "found");
    CHECK(memcmp(b, "old!", 4) == 0, "as they were");
    CHECK_EQ(gOldLen, 0, "gone from the old place");
    CHECK(gNewLen == 4 && memcmp(gNew, "old!", 4) == 0, "in the new one");

    App_WriteChoices((const unsigned char *)"new!", 4);
    gOldLen = 4;                    /* the old version was started again */
    CHECK_EQ(App_ReadChoices(b, 4), 4, "read");
    CHECK(memcmp(b, "new!", 4) == 0, "from the new place");
    CHECK_EQ(gOldLen, 4, "the old one is not asked");
    return TEST_RESULT();
}
