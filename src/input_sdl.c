/*
 * input_sdl.c -- SDL2 keyboard backend (011-macosx-sdl2).
 *
 * The classic backend (input.c) polls GetKeys() into a 128-bit KeyMap indexed
 * by Mac hardware scan code, and the game asks about keys by those codes
 * (KEY_UP_ARROW = 0x7E, etc.). We keep that exact contract so the screens are
 * unchanged: this file samples SDL's keyboard state, maps each SDL
 * scancode back to its Mac scan code, and stores held bits + accumulated edges
 * in the same byte/bit layout Input_IsKeyDown/WasKeyPressed expect.
 *
 * Edge accumulation mirrors input.c: Input_Poll runs every loop iteration and
 * ORs new key-down transitions into an accumulator so brief taps between frames
 * are never dropped; Input_ConsumeFrame clears it once per frame.
 *
 * Game controllers are read through SDL_GameController (hot plug included).
 * A pad's stick or d-pad and A button feed a local player; for the menus they
 * also read as arrows, A as Return/Space, Start as Return, Back as Escape.
 */
#include "input.h"
#include "input_order.h"
#include "game.h"
#include "sdl_backend.h"
#include <clog.h>
#include <stdlib.h>

#define MAX_PADS    4
#define STICK_DEAD  12000

typedef struct {
    SDL_GameController *ctl;    /* NULL = free entry */
    SDL_JoystickID      id;
    short               dx, dy;
    int                 aDown;
    int                 bombEdge;
} Pad;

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
    { KEY_M,           SDL_SCANCODE_M },
    { KEY_MINUS,       SDL_SCANCODE_MINUS },
    { KEY_EQUAL,       SDL_SCANCODE_EQUALS }
};
#define KEYMAP_COUNT ((int)(sizeof(kKeyMap) / sizeof(kKeyMap[0])))

/* 128 bits, byte K/8 bit K%8 -- same layout as the classic KeyMap. */
static unsigned char gCurrentKeys[16];  /* keyboard */
static unsigned char gAccumEdges[16];
static unsigned char gPadKeys[16];      /* controllers, as key codes */
static unsigned char gPadEdges[16];

/* Keys held across a focus change or used in a window shortcut: ignored until
 * they are seen up. */
static unsigned char gBlocked[KEYMAP_COUNT];
static int   gFocused = 1;
static Pad   gPad[MAX_PADS];
static short gLocalPlayers = 1;

static void SetBit(unsigned char *map, unsigned char k)
{
    map[k >> 3] |= (unsigned char)(1 << (k & 7));
}

/* A plain joystick without a known mapping gets a usual layout. */
static void MapUnknownPad(int index)
{
    SDL_Joystick *joy = SDL_JoystickOpen(index);
    char guid[64], map[320];

    if (joy == NULL) return;
    if (SDL_JoystickNumAxes(joy) >= 2 && SDL_JoystickNumButtons(joy) >= 2) {
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joy), guid,
                                  (int)sizeof(guid));
        SDL_snprintf(map, sizeof(map),
                     "%s,Generic pad,a:b0,b:b1,back:b8,start:b9,leftx:a0,"
                     "lefty:a1,%s", guid,
                     SDL_JoystickNumHats(joy) > 0 ?
                     "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8," : "");
        SDL_GameControllerAddMapping(map);
    }
    SDL_JoystickClose(joy);
}

static void OpenPad(int index)
{
    SDL_GameController *ctl;
    SDL_JoystickID id;
    int i;

    if (!SDL_IsGameController(index)) MapUnknownPad(index);
    if (!SDL_IsGameController(index)) return;
    ctl = SDL_GameControllerOpen(index);
    if (ctl == NULL) return;
    id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(ctl));
    for (i = 0; i < MAX_PADS; i++) {
        if (gPad[i].ctl != NULL && gPad[i].id == id) {
            SDL_GameControllerClose(ctl);       /* already open */
            return;
        }
    }
    for (i = 0; i < MAX_PADS; i++) {
        if (gPad[i].ctl == NULL) {
            SDL_zero(gPad[i]);
            gPad[i].ctl = ctl;
            gPad[i].id = id;
            CLOG_INFO("Controller %d connected: %s", i,
                      SDL_GameControllerName(ctl));
            return;
        }
    }
    SDL_GameControllerClose(ctl);
}

static void ClosePad(SDL_JoystickID id)
{
    int i;
    for (i = 0; i < MAX_PADS; i++) {
        if (gPad[i].ctl != NULL && gPad[i].id == id) {
            SDL_GameControllerClose(gPad[i].ctl);
            SDL_zero(gPad[i]);
            CLOG_INFO("Controller %d disconnected", i);
        }
    }
}

void Input_Init(void)
{
    int i;

    SDL_zero(gCurrentKeys);
    SDL_zero(gAccumEdges);
    SDL_zero(gPadKeys);
    SDL_zero(gPadEdges);
    SDL_zero(gBlocked);
    SDL_zero(gPad);
    gFocused = 1;
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        CLOG_WARN("No game controllers: %s", SDL_GetError());
        return;
    }
    for (i = 0; i < SDL_NumJoysticks(); i++) OpenPad(i);
}

void Input_Shutdown(void)
{
    int i;
    for (i = 0; i < MAX_PADS; i++) {
        if (gPad[i].ctl != NULL) SDL_GameControllerClose(gPad[i].ctl);
    }
    SDL_zero(gPad);
}

static void ReleaseAll(void)
{
    int i;
    SDL_zero(gCurrentKeys);
    SDL_zero(gAccumEdges);
    SDL_zero(gPadKeys);
    SDL_zero(gPadEdges);
    for (i = 0; i < MAX_PADS; i++) {
        gPad[i].dx = gPad[i].dy = 0;
        gPad[i].aDown = gPad[i].bombEdge = 0;
    }
    for (i = 0; i < KEYMAP_COUNT; i++) gBlocked[i] = 1;
}

void Input_HandleEvent(const SDL_Event *e)
{
    int i;

    switch (e->type) {
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            gFocused = 0;
            ReleaseAll();
        } else if (e->window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
            gFocused = 1;
        }
        break;
    case SDL_KEYDOWN:
        /* Alt/Cmd-Return is the fullscreen shortcut, not "Return". */
        if (e->key.keysym.mod & (KMOD_ALT | KMOD_GUI)) {
            for (i = 0; i < KEYMAP_COUNT; i++) {
                if (kKeyMap[i].sdl == (int)e->key.keysym.scancode) {
                    gBlocked[i] = 1;
                }
            }
        }
        break;
    case SDL_CONTROLLERDEVICEADDED:
    case SDL_JOYDEVICEADDED:
        OpenPad(e->type == SDL_JOYDEVICEADDED ? e->jdevice.which
                                              : e->cdevice.which);
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        ClosePad(e->cdevice.which);
        break;
    default:
        break;
    }
}

static int Button(const Pad *p, SDL_GameControllerButton b)
{
    return SDL_GameControllerGetButton(p->ctl, b) != 0;
}

/* Over the complexity limit: one test per button and stick direction. */
static void PollPads(unsigned char *keys)
{
    int i;

    for (i = 0; i < MAX_PADS; i++) {
        Pad *p = &gPad[i];
        int x, y, a;
        if (p->ctl == NULL) continue;
        x = SDL_GameControllerGetAxis(p->ctl, SDL_CONTROLLER_AXIS_LEFTX);
        y = SDL_GameControllerGetAxis(p->ctl, SDL_CONTROLLER_AXIS_LEFTY);
        p->dx = p->dy = 0;
        if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_UP)) p->dy = -1;
        else if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) p->dy = 1;
        else if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) p->dx = -1;
        else if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) p->dx = 1;
        else if (abs(x) > STICK_DEAD && abs(x) >= abs(y)) p->dx = x < 0 ? -1 : 1;
        else if (abs(y) > STICK_DEAD) p->dy = y < 0 ? -1 : 1;

        a = Button(p, SDL_CONTROLLER_BUTTON_A);
        if (a && !p->aDown) p->bombEdge = 1;
        p->aDown = a;

        if (p->dy < 0) SetBit(keys, KEY_UP_ARROW);
        if (p->dy > 0) SetBit(keys, KEY_DOWN_ARROW);
        if (p->dx < 0) SetBit(keys, KEY_LEFT_ARROW);
        if (p->dx > 0) SetBit(keys, KEY_RIGHT_ARROW);
        if (a) {
            SetBit(keys, KEY_SPACE);
            SetBit(keys, KEY_RETURN);
        }
        if (Button(p, SDL_CONTROLLER_BUTTON_START)) SetBit(keys, KEY_RETURN);
        if (Button(p, SDL_CONTROLLER_BUTTON_BACK)) SetBit(keys, KEY_ESCAPE);
    }
}

void Input_Poll(void)
{
    unsigned char newKeys[16], padKeys[16];
    const Uint8 *state;
    int i;

    SDL_zero(newKeys);
    SDL_zero(padKeys);

    /* No SDL_PumpEvents here: the main loop has just emptied the queue. Keys
     * pumped now would count before Input_HandleEvent could see that they
     * belong to a shortcut (Cmd-Return pressed Play). */
    if (!gFocused) return;
    state = SDL_GetKeyboardState(NULL);

    for (i = 0; i < KEYMAP_COUNT; i++) {
        if (!state[kKeyMap[i].sdl]) {
            gBlocked[i] = 0;
        } else if (!gBlocked[i]) {
            SetBit(newKeys, kKeyMap[i].mac);
        }
    }
    PollPads(padKeys);

    for (i = 0; i < 16; i++) {
        gAccumEdges[i] |= (unsigned char)(newKeys[i] & ~gCurrentKeys[i]);
        gCurrentKeys[i] = newKeys[i];
        gPadEdges[i] |= (unsigned char)(padKeys[i] & ~gPadKeys[i]);
        gPadKeys[i] = padKeys[i];
    }
}

void Input_ConsumeFrame(void)
{
    int i;
    SDL_zero(gAccumEdges);
    SDL_zero(gPadEdges);
    for (i = 0; i < MAX_PADS; i++) gPad[i].bombEdge = 0;
}

int Input_IsKeyDown(unsigned char keyCode)
{
    return ((gCurrentKeys[keyCode >> 3] | gPadKeys[keyCode >> 3]) >>
            (keyCode & 7)) & 1;
}

int Input_WasKeyPressed(unsigned char keyCode)
{
    return ((gAccumEdges[keyCode >> 3] | gPadEdges[keyCode >> 3]) >>
            (keyCode & 7)) & 1;
}

/* ==== Local player intents ==== */

void Input_SetLocalPlayers(short count)
{
    gLocalPlayers = count;
}

/* Keyboard only: the edge catches a tap shorter than one frame. */
static int KeyActive(unsigned char keyCode)
{
    return ((gCurrentKeys[keyCode >> 3] | gAccumEdges[keyCode >> 3]) >>
            (keyCode & 7)) & 1;
}

static int KeyTapped(unsigned char keyCode)
{
    return (gAccumEdges[keyCode >> 3] >> (keyCode & 7)) & 1;
}

static void ReadKeys(InputIntent *out, unsigned char up, unsigned char down,
                     unsigned char left, unsigned char right,
                     KeyOrder *order)
{
    int held = 0, dir;

    if (KeyActive(up)) held |= HELD_UP;
    if (KeyActive(down)) held |= HELD_DOWN;
    if (KeyActive(left)) held |= HELD_LEFT;
    if (KeyActive(right)) held |= HELD_RIGHT;
    dir = NewestDir(order, held);
    if (out->dx != 0 || out->dy != 0) return;
    if (dir == HELD_UP) out->dy = -1;
    else if (dir == HELD_DOWN) out->dy = 1;
    else if (dir == HELD_LEFT) out->dx = -1;
    else if (dir == HELD_RIGHT) out->dx = 1;
}

/*
 * Which local player a pad drives. One human: every pad. Two humans: with a
 * single pad it is the second player's (the first has the keyboard), with more
 * the pads go in order.
 */
static short PadOwner(short padNumber, short padCount)
{
    if (gLocalPlayers < 2) return 0;
    if (padCount == 1) return 1;
    return padNumber < 2 ? padNumber : -1;
}

static KeyOrder gArrows, gLetters;

void Input_GetIntent(short localIdx, InputIntent *out)
{
    short i, n = 0, count = 0;

    out->dx = 0;
    out->dy = 0;
    out->bomb = 0;
    if (localIdx == 0) {
        ReadKeys(out, KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW,
                 KEY_RIGHT_ARROW, &gArrows);
        if (gLocalPlayers < 2)
            ReadKeys(out, KEY_W, KEY_S, KEY_A, KEY_D, &gLetters);
        out->bomb = KeyTapped(KEY_SPACE);
    } else if (localIdx == 1) {
        ReadKeys(out, KEY_W, KEY_S, KEY_A, KEY_D, &gLetters);
        out->bomb = KeyTapped(KEY_TAB);
    } else {
        return;
    }

    for (i = 0; i < MAX_PADS; i++) {
        if (gPad[i].ctl != NULL) count++;
    }
    for (i = 0; i < MAX_PADS; i++) {
        if (gPad[i].ctl == NULL) continue;
        if (PadOwner(n++, count) != localIdx) continue;
        if (out->dx == 0 && out->dy == 0) {
            out->dx = gPad[i].dx;
            out->dy = gPad[i].dy;
        }
        if (gPad[i].bombEdge) out->bomb = 1;
    }
}
