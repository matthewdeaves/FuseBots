/* The choices' record, and that it is kept where GameKit keeps such things. */
#include "app.h"
#include "test_util.h"
#include <gk_file.h>
#include <string.h>

static unsigned char gNew[8];
static long gNewLen;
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

/* Every choice comes back as it was chosen. */
static void TestRecord(void)
{
    static const Choices kChosen = { 1, 5, 0, 2, 2, 1, 5, 3, 2, 1, 9, 1,
        { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 }, { 1, 0, 0, 7 }, 0x9ABCDEF0UL };
    Choices c, old = { 0, 0, 1, 0, 1, 0, 3, 0, 0, 0, 0, 1,
        { 0 }, { 0 }, 0 };
    unsigned char b[CHOICES_LEN], again[CHOICES_LEN];

    Choices_Pack(&kChosen, b);
    memset(&c, 0, sizeof(c));
    CHECK(Choices_Unpack(b, CHOICES_LEN, &c), "read");
    Choices_Pack(&c, again);
    CHECK(memcmp(b, again, CHOICES_LEN) == 0, "all of it");
    CHECK(c.teams == 1 && c.head == 9 && c.keys[9] == 10 && c.won[3] == 7 &&
          c.hour == kChosen.hour, "the new ones too");
    c = old;
    CHECK_EQ(Choices_Unpack(b, CHOICES_LEN - 1, &c), 0, "too short");
    b[2] = 2;
    CHECK_EQ(Choices_Unpack(b, CHOICES_LEN, &c), 0, "another version");
    CHECK(memcmp(&c, &old, sizeof(c)) == 0, "left alone");
}

char App_KeyLetter(int code)
{
    (void)code;
    return 0;
}

int main(void)
{
    unsigned char b[4];

    TestRecord();
    CHECK_EQ(App_ReadChoices(b, 4), 0, "nothing kept");
    gFull = 1;
    CHECK(!App_WriteChoices((const unsigned char *)"none", 4), "it says so");
    gFull = 0;
    CHECK(App_WriteChoices((const unsigned char *)"new!", 4), "written");
    CHECK_EQ(App_ReadChoices(b, 4), 4, "read");
    CHECK(memcmp(b, "new!", 4) == 0, "as they were");
    return TEST_RESULT();
}
