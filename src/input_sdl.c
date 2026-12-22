/*
 * input_sdl.c -- SDL2 keyboard backend (011-macosx-sdl2).
 *
 * The classic backend (input.c) polls GetKeys() into a 128-bit KeyMap indexed
 * by Mac hardware scan code, and the game asks about keys by those codes
 * (KEY_UP_ARROW = 0x7E, etc.). We keep that exact contract so screen_*.c and
 * player.c are unchanged: this file samples SDL's keyboard state, maps each SDL
 * scancode back to its Mac scan code, and stores held bits + accumulated edges
 * in the same byte/bit layout Input_IsKeyDown/WasKeyPressed expect.
 *
 * Edge accumulation mirrors input.c: Input_Poll runs every loop iteration and
 * ORs new key-down transitions into an accumulator so brief taps between frames
 * are never dropped; Input_ConsumeFrame clears it once per frame.
 */
#include "input.h"
#include "game.h"
#include <SDL2/SDL.h>

/* Mac scan code -> SDL scancode. */
typedef struct { unsigned char mac; int sdl; } KeyMapEntry;
static const KeyMapEntry kKeyMap[] = {
    { KEY_UP_ARROW,    SDL_SCANCODE_UP },
    { KEY_W,           SDL_SCANCODE_W },
    { KEY_DOWN_ARROW,  SDL_SCANCODE_DOWN },
    { KEY_S,           SDL_SCANCODE_S },
    { KEY_LEFT_ARROW,  SDL_SCANCODE_LEFT },
    { KEY_A,           SDL_SCANCODE_A },
    { KEY_RIGHT_ARROW, SDL_SCANCODE_RIGHT },
    { KEY_D,           SDL_SCANCODE_D },
    { KEY_SPACE,       SDL_SCANCODE_SPACE },
    { KEY_RETURN,      SDL_SCANCODE_RETURN },
    { KEY_RETURN,      SDL_SCANCODE_KP_ENTER },
    { KEY_ESCAPE,      SDL_SCANCODE_ESCAPE },
    { KEY_Q,           SDL_SCANCODE_Q },
    { KEY_F,           SDL_SCANCODE_F },
    { KEY_TAB,         SDL_SCANCODE_TAB },
    { KEY_M,           SDL_SCANCODE_M }
};
#define KEYMAP_COUNT ((int)(sizeof(kKeyMap) / sizeof(kKeyMap[0])))

/* 128 bits, byte K/8 bit K%8 -- same layout as the classic KeyMap. */
static unsigned char gCurrentKeys[16];
static unsigned char gAccumEdges[16];

void Input_Init(void)
{
    short i;
    for (i = 0; i < 16; i++) {
        gCurrentKeys[i] = 0;
        gAccumEdges[i] = 0;
    }
}

void Input_Poll(void)
{
    unsigned char newKeys[16];
    const Uint8 *state;
    short i;

    for (i = 0; i < 16; i++) newKeys[i] = 0;

    SDL_PumpEvents();
    state = SDL_GetKeyboardState(NULL);

    for (i = 0; i < KEYMAP_COUNT; i++) {
        if (state[kKeyMap[i].sdl]) {
            unsigned char k = kKeyMap[i].mac;
            newKeys[k >> 3] |= (unsigned char)(1 << (k & 7));
        }
    }

    for (i = 0; i < 16; i++) {
        gAccumEdges[i] |= (unsigned char)(newKeys[i] & ~gCurrentKeys[i]);
        gCurrentKeys[i] = newKeys[i];
    }
}

void Input_ConsumeFrame(void)
{
    short i;
    for (i = 0; i < 16; i++) gAccumEdges[i] = 0;
}

int Input_IsKeyDown(unsigned char keyCode)
{
    return (gCurrentKeys[keyCode >> 3] >> (keyCode & 7)) & 1;
}

int Input_WasKeyPressed(unsigned char keyCode)
{
    return (gAccumEdges[keyCode >> 3] & (1 << (keyCode & 7))) != 0;
}

/* ==== Local player intents ==== */

static short gLocalPlayers = 1;

void Input_SetLocalPlayers(short count)
{
    gLocalPlayers = count;
}

static int KeyActive(unsigned char keyCode)
{
    /* The edge catches a tap shorter than one frame on a slow Mac. */
    return Input_IsKeyDown(keyCode) || Input_WasKeyPressed(keyCode);
}

static void ReadPad(InputIntent *out, unsigned char up, unsigned char down,
                    unsigned char left, unsigned char right)
{
    if (out->dx != 0 || out->dy != 0) return;
    if (KeyActive(up)) out->dy = -1;
    else if (KeyActive(down)) out->dy = 1;
    else if (KeyActive(left)) out->dx = -1;
    else if (KeyActive(right)) out->dx = 1;
}

void Input_GetIntent(short localIdx, InputIntent *out)
{
    out->dx = 0;
    out->dy = 0;
    out->bomb = 0;
    if (localIdx == 0) {
        ReadPad(out, KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW,
                KEY_RIGHT_ARROW);
        if (gLocalPlayers < 2) ReadPad(out, KEY_W, KEY_S, KEY_A, KEY_D);
        out->bomb = Input_WasKeyPressed(KEY_SPACE);
    } else if (localIdx == 1) {
        ReadPad(out, KEY_W, KEY_S, KEY_A, KEY_D);
        out->bomb = Input_WasKeyPressed(KEY_TAB);
    }
}
