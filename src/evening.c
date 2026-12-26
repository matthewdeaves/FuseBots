/*
 * evening.c -- The evening's tally, and how a match was won.  See evening.h.
 */
#include "evening.h"
#include "core.h"
#include "screens.h"
#include <gk_text.h>
#include <string.h>

static unsigned char gWon[MAX_PLAYERS];
static unsigned long gHour;

void Evening_Set(const unsigned char *won, unsigned long hour)
{
    memcpy(gWon, won, sizeof(gWon));
    gHour = hour;
}

void Evening_Get(unsigned char *won, unsigned long *hour)
{
    memcpy(won, gWon, sizeof(gWon));
    *hour = gHour;
}

void Evening_Won(int colours, unsigned long now)
{
    int i;

    /* a clock put back starts anew as well */
    if (now - gHour >= EVENING_HOURS) memset(gWon, 0, sizeof(gWon));
    gHour = now;
    for (i = 0; i < MAX_PLAYERS; i++)
        if ((colours & (1 << i)) && gWon[i] < 99) gWon[i]++;
}

void Evening_Say(char *out, long size)
{
    char one[16];
    int i, all = 0, first = 1;
    const int hour = (int)(gHour % 24);

    for (i = 0; i < MAX_PLAYERS; i++) all += gWon[i];
    out[0] = '\0';
    if (all < 2) return;
    GkText_Copy(out, size, hour >= 17 || hour < 5 ? "Tonight:" : "Today:");
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (!gWon[i]) continue;
        GkText_Form(GK_FIELD(one), "%s %s %d", first ? "" : ",",
                  Screens_RobotName((short)i), gWon[i]);
        GkText_Add(out, size, one);
        first = 0;
    }
}

int Match_Winners(void)
{
    int i, top = 0, who = 0, first = -1;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE || gC->scores[i] < top) continue;
        if (gC->scores[i] > top) who = 0;
        top = gC->scores[i];
        who |= 1 << i;
    }
    if (!top) return 0;
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (!(who & (1 << i))) continue;
        if (first >= 0 && Round_Team(i) != Round_Team(first)) return 0;
        first = i;
    }
    return who;
}

/* Clean: the others won nothing.  Close: one more would have been theirs. */
int Match_How(void)
{
    int who = Match_Winners(), need = Match_WinsNeeded(gC->mBestOf);
    int i, top = 0, second = 0;

    if (!who || need < 2) return WON_PLAIN;
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE) continue;
        if (who & (1 << i)) top = gC->scores[i];
        else if (gC->scores[i] > second) second = gC->scores[i];
    }
    if (top < need) return WON_PLAIN;       /* the others left */
    return second == need - 1 ? WON_CLOSE : second ? WON_PLAIN : WON_CLEAN;
}
