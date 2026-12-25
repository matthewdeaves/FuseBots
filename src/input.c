/*
 * input.c -- Keyboard polling via GetKeys()
 *
 * GetKeys() returns 128 bits, one for each key: key code K is bit K % 8 of
 * byte K / 8. A bit that was clear at the last poll is a key-down edge.
 * Accumulated edges catch brief taps between the frames of a slow Mac.
 * Source: Black Art (1996) Ch. 4, Mac Game Programming (2002) Ch. 7.
 */

#include "input.h"
#include "input_order.h"
#include "keys.h"
#include "game.h"
#include <clog.h>

/* KeyMap is 16 bytes on every target. It is compared as four words, which a
 * 68000 does four times as fast, and single keys are looked up in bytes.
 */
typedef unsigned int KeyWord;     /* 32 bits on every target */
static KeyWord gCurrentKeys[4];
static KeyWord gAccumEdges[4];  /* accumulated key-down edges between frames */

void Input_Init(void)
{
    short i;
    for (i = 0; i < 4; i++) {
        gCurrentKeys[i] = 0;
        gAccumEdges[i] = 0;
    }
}

/*
 * Input_Poll -- Sample keyboard and accumulate new key-down edges.
 *
 * Call this every main loop iteration (outside the frame gate).
 * Brief taps that happen between frames are OR'd into gAccumEdges
 * so they won't be missed at low frame rates.
 */
void Input_Poll(void)
{
    KeyMap newKeys;
    const KeyWord *nw;
    short i;
    static unsigned long sLogTick = 0;
    unsigned long now;

    GetKeys(newKeys);
    nw = (const KeyWord *)newKeys;

    /* OR new key-down edges into accumulator */
    for (i = 0; i < 4; i++) {
        gAccumEdges[i] |= (nw[i] & ~gCurrentKeys[i]);
        gCurrentKeys[i] = nw[i];
    }

    /* Log any non-zero keymap words every 2 seconds */
    now = TickCount();
    if (now - sLogTick >= 120) {
        if (gCurrentKeys[0] != 0 || gCurrentKeys[1] != 0 ||
            gCurrentKeys[2] != 0 || gCurrentKeys[3] != 0) {
            CLOG_DEBUG("Keys: [%08lX %08lX %08lX %08lX]",
                      (unsigned long)gCurrentKeys[0],
                      (unsigned long)gCurrentKeys[1],
                      (unsigned long)gCurrentKeys[2],
                      (unsigned long)gCurrentKeys[3]);
            sLogTick = now;
        }
    }
}

/*
 * Input_KeyDown -- A keyDown event.
 *
 * On a slow frame a tap can go down and up between two GetKeys() calls; the
 * event queue still has it. A key GetKeys() has already seen is left alone,
 * so one press is never counted twice.
 */
void Input_KeyDown(unsigned char keyCode)
{
    unsigned char *current = (unsigned char *)gCurrentKeys;
    unsigned char *accum = (unsigned char *)gAccumEdges;
    unsigned char bitMask = (unsigned char)(1 << (keyCode & 7));
    short byteIdx = (short)((keyCode >> 3) & 15);

    if (current[byteIdx] & bitMask) return;
    accum[byteIdx] |= bitMask;
    current[byteIdx] |= bitMask;    /* the next poll clears it if released */
}

/*
 * Input_ConsumeFrame -- Reset accumulated edges for next frame.
 *
 * Call this once per frame, after all Input_WasKeyPressed checks.
 */
void Input_ConsumeFrame(void)
{
    short i;
    for (i = 0; i < 4; i++) gAccumEdges[i] = 0;
}

/*
 * Input_WasKeyPressed -- Was this key pressed since last frame?
 *
 * Checks accumulated edges, not just current vs previous snapshot.
 * This catches brief taps that happened between frames.
 * Source: Mac Game Programming (2002) WasKeyPressed pattern.
 */
int Input_WasKeyPressed(unsigned char keyCode)
{
    const unsigned char *accum = (const unsigned char *)gAccumEdges;
    unsigned char byteIdx = keyCode >> 3;
    unsigned char bitMask = 1 << (keyCode & 7);

    return (accum[byteIdx] & bitMask) != 0;
}

/* ==== Local player intents ==== */

static short gLocalPlayers = 1;

void Input_SetLocalPlayers(short count)
{
    gLocalPlayers = count;
}

/* Held, or tapped: the edge catches a tap shorter than one frame on a slow
 * Mac.  A macro: an SE asks for eight keys a frame, and calls cost. */
#define KEY_ON(k) \
    (((((const unsigned char *)gCurrentKeys)[(k) >> 3] | \
       ((const unsigned char *)gAccumEdges)[(k) >> 3]) >> ((k) & 7)) & 1)

/* The HELD_ mask of four keys. With constant codes it is four bit tests, and
 * nearly none when none of the bytes they sit in shows one: the arrows share a
 * byte, WASD two. */
#define HELD(u, d, l, r) \
    ((KEY_ON(u) ? HELD_UP : 0) | (KEY_ON(d) ? HELD_DOWN : 0) | \
     (KEY_ON(l) ? HELD_LEFT : 0) | (KEY_ON(r) ? HELD_RIGHT : 0))
#define KEY_BYTE(k) (((const unsigned char *)gCurrentKeys)[(k) >> 3] | \
                     ((const unsigned char *)gAccumEdges)[(k) >> 3])
/* Those of b, which shares its byte with a, or b's own. */
#define KEY_BIT(k)  (1 << ((k) & 7))
#define WITH(a, b)  ((a) >> 3 == (b) >> 3 ? KEY_BIT(b) : 0)
#define ALONE(a, b) ((a) >> 3 != (b) >> 3 && (KEY_BYTE(b) & KEY_BIT(b)))
#define HELD_USUAL(u, d, l, r) \
    ((KEY_BYTE(l) & (KEY_BIT(l) | WITH(l, u) | WITH(l, d) | WITH(l, r))) \
         || ALONE(l, u) || ALONE(l, d) || ALONE(l, r) \
         ? HELD(u, d, l, r) : 0)
#define HELD_OF(four)   HELD_USUAL four         /* one name for four keys */
#define HELD_ARROWS     HELD_OF((USUAL_WALK1))
#define HELD_WASD       HELD_OF((USUAL_WALK2))

static KeyOrder gArrows, gLetters;

/* The keys as somebody has chosen them. */
static int HeldBy(int player)
{
    const unsigned char *k = gKeys + player * ACTS;

    return HELD(k[ACT_UP], k[ACT_DOWN], k[ACT_LEFT], k[ACT_RIGHT]);
}

static void OwnKeys(short localIdx, InputIntent *out)
{
    ReadDirs(out, HeldBy(localIdx), localIdx ? &gLetters : &gArrows);
    if (localIdx == 0 && gLocalPlayers < 2)
        ReadDirs(out, HeldBy(1), &gLetters);
    out->bomb = Input_WasKeyPressed(gKeys[localIdx * ACTS + ACT_BOMB]);
}

void Input_GetIntent(short localIdx, InputIntent *out)
{
    out->dx = 0;
    out->dy = 0;
    out->bomb = 0;
    if (gKeysOwn && localIdx < 2) {
        OwnKeys(localIdx, out);
        return;
    }
    if (localIdx == 0) {
        ReadDirs(out, HELD_ARROWS, &gArrows);
        if (gLocalPlayers < 2) ReadDirs(out, HELD_WASD, &gLetters);
        out->bomb = Input_WasKeyPressed(USUAL_BOMB1);
    } else if (localIdx == 1) {
        ReadDirs(out, HELD_WASD, &gLetters);
        out->bomb = Input_WasKeyPressed(USUAL_BOMB2);
    }
}
