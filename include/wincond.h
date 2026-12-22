/*
 * wincond.h -- Legacy round-end struct, kept only because the platform main
 * files still clear it. The round result is decided in session.c.
 */
#ifndef WINCOND_H
#define WINCOND_H

typedef struct {
    int pending;
} RoundEnd;

void Win_RoundEndClear(RoundEnd *re);

#endif /* WINCOND_H */
