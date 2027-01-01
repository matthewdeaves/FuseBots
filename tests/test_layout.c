/*
 * test_layout.c -- The menus' places hold nothing that cannot be shown: each
 * is in its window once put where the screens put it, and no click has two
 * answers.
 */
#include "layout.h"
#include "test_util.h"

static const short kW[LAY_SIZES] = { LAY_SE_W, LAY_COLOUR_W };
static const short kH[LAY_SIZES] = { LAY_SE_H, LAY_COLOUR_H };

static void Inside(const LayPlace *p, short size, const char *what)
{
    short left = p->x, right = (short)(p->x + p->w);

    if (p->align == UI_CENTRE && !p->h) {      /* words about x */
        left = (short)(p->x - p->w / 2);
        right = (short)(p->x + p->w / 2);
    } else if (p->align == UI_RIGHT && !p->h) {
        left = (short)(p->x - p->w);
        right = p->x;
    }
    CHECK(left >= 0 && p->y >= 0 && right <= kW[size] &&
          p->y + p->h <= kH[size], what);
}

static void Fixed(short size)
{
    static const short kId[] = {
        UI_TITLE_PLAY, UI_TITLE_VOLUME, UI_TITLE_MARKS, UI_TITLE_QUIT,
        UI_TITLE_SIGN,
        UI_TITLE_PLAY_T, UI_TITLE_VOLUME_T, UI_TITLE_MARKS_T,
        UI_TITLE_QUIT_T, UI_TITLE_HINT,
        UI_LOBBY_SIGN, UI_LOBBY_SIGN_T, UI_LOBBY_MAP, UI_MAP_SIGN,
        UI_MAP_LABEL, UI_MAP_VALUE_T, UI_MAP_FRAME, UI_MAP_PICTURE,
        UI_LOBBY_READY, UI_LOBBY_READY_T, UI_LOBBY_NOTE, UI_LOBBY_STATUS,
        UI_LOBBY_NOTE_T, UI_LOBBY_HINT, UI_CARD_SIGN_T, UI_MATCH_SIGN_T,
        UI_CARD_REASON, UI_CARD_REASON_T, UI_CARD_GO, UI_CARD_GO_CAP,
        UI_CARD_GO_T, UI_CARD_WAIT, UI_CARD_LEAVE, UI_CARD_LEAVE_CAP,
        UI_CARD_LEAVE_T, UI_CARD_ASK, UI_CARD_ASK_T, UI_CARD_ASK_T2,
        UI_ASK_LEAVE, UI_ASK_LEAVE_CAP, UI_ASK_LEAVE_T, UI_ASK_STAY,
        UI_ASK_STAY_T };
    LayPlace p;
    short i;

    for (i = 0; i < (short)(sizeof(kId) / sizeof(kId[0])); i++) {
        Layout_Get(size, kId[i], &p);
        Inside(&p, size, "a place inside the window");
    }
}

/* The four seats, the drawers and the four players' columns. */
static void Moved(short size)
{
    static const short kSeat[] = { UI_LOBBY_CRATE, UI_LOBBY_PLATE,
        UI_LOBBY_NAME, UI_LOBBY_WHO, UI_LOBBY_FREE, UI_LOBBY_MARK };
    static const short kCard[] = { UI_CARD_WON, UI_CARD_LOST };
    LayPlace p, step;
    short i, k;

    Layout_Get(size, UI_LOBBY_STEP, &step);
    for (i = 0; i < 4; i++) {
        for (k = 0; k < (short)(sizeof(kSeat) / sizeof(kSeat[0])); k++) {
            Layout_At(size, kSeat[k], (short)(i * step.x), 0, &p);
            Inside(&p, size, "a seat inside the window");
        }
        for (k = 0; k < 2; k++) {
            Layout_At(size, kCard[k], Layout_Column(size, i, 4), 0, &p);
            Inside(&p, size, "a player's crate inside the window");
        }
    }
    for (i = 0; i < ROWS; i++) {
        Layout_Row(size, i, &p);
        Inside(&p, size, "a lobby choice inside the window");
    }
}

static int Apart(const LayPlace *a, const LayPlace *b)
{
    return a->x + a->w <= b->x || b->x + b->w <= a->x ||
           a->y + a->h <= b->y || b->y + b->h <= a->y;
}

static void Pair(short size, short one, short two)
{
    LayPlace a, b;

    Layout_Get(size, one, &a);
    Layout_Get(size, two, &b);
    CHECK(Apart(&a, &b), "two places that are clicked do not overlap");
}

/* What is clicked together on one screen. */
static void Clicks(short size)
{
    LayPlace a, b;
    short i, j;

    for (i = 0; i < ROWS; i++) {
        for (j = (short)(i + 1); j < ROWS; j++) {
            Layout_Row(size, i, &a);
            Layout_Row(size, j, &b);
            CHECK(Apart(&a, &b), "two lobby choices do not overlap");
        }
    }
    Pair(size, UI_TITLE_PLAY, UI_TITLE_VOLUME);
    Pair(size, UI_TITLE_VOLUME, UI_TITLE_MARKS);
    Pair(size, UI_TITLE_MARKS, UI_TITLE_QUIT);
    Pair(size, UI_CARD_GO, UI_CARD_LEAVE);
    Pair(size, UI_ASK_LEAVE, UI_ASK_STAY);
}

int main(void)
{
    short size;

    for (size = 0; size < LAY_SIZES; size++) {
        Fixed(size);
        Moved(size);
        Clicks(size);
    }
    return TEST_RESULT();
}
