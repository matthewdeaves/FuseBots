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
    CHECK(Choices_Unpack(b, 11, &c), "an old record");
    CHECK_EQ(c.marks, 1, "keeps the marks");
    CHECK_EQ(c.teams, 0, "and no teams");
    CHECK_EQ(c.words, 1, "and words are shown");
    c = old;
    CHECK_EQ(Choices_Unpack(b, 10, &c), 0, "too short");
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

    gFull = 1;
    CHECK(!App_WriteChoices((const unsigned char *)"none", 4), "it says so");
    gFull = 0;
    CHECK(App_WriteChoices((const unsigned char *)"new!", 4), "written");
    gOldLen = 4;                    /* the old version was started again */
    CHECK_EQ(App_ReadChoices(b, 4), 4, "read");
    CHECK(memcmp(b, "new!", 4) == 0, "from the new place");
    CHECK_EQ(gOldLen, 4, "the old one is not asked");
    return TEST_RESULT();
}
