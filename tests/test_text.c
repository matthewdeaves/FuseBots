/*
 * test_text.c -- Bounded strings (text.c): what fits is whole, what does not
 * is cut, and the byte behind the buffer stays as it was.
 */
#include "text.h"
#include "test_util.h"
#include <string.h>

/* As a struct lays them out: a string too long would reach `behind`. */
static struct { char to[8]; char behind; } box;

static void Fresh(void)
{
    memset(&box, 'x', sizeof(box));
    gTextCut = 0;
}

static void Is(const char *want, int cut)
{
    CHECK(strcmp(box.to, want) == 0, want);
    CHECK_EQ(gTextCut, cut, "how often it was cut");
    CHECK(box.behind == 'x', "nothing behind it is touched");
}

int main(void)
{
    printf("text:\n");
    Fresh();
    Text_Put(ROOM(box.to), "1234567");
    Is("1234567", 0);
    Text_Put(ROOM(box.to), "12345678");
    Is("1234567", 1);
    Fresh();
    Text_Put(ROOM(box.to), "");
    Text_Add(ROOM(box.to), "123");
    Text_Add(ROOM(box.to), "4567");
    Is("1234567", 0);
    Text_Add(ROOM(box.to), "");
    Is("1234567", 0);
    Text_Add(ROOM(box.to), "8");
    Is("1234567", 1);
    Fresh();
    Text_Form(ROOM(box.to), "%s %d", "ab", 4321);
    Is("ab 4321", 0);
    Text_Form(ROOM(box.to), "%s %d", "abc", 4321);
    Is("abc 432", 1);
    return TEST_RESULT();
}
