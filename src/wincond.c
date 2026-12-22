/*
 * wincond.c -- See wincond.h.
 */
#include "wincond.h"

void Win_RoundEndClear(RoundEnd *re)
{
    re->pending = 0;
}
