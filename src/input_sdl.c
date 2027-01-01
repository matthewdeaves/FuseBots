/*
 * input_sdl.c -- SDL2 keyboard backend (011-macosx-sdl2).
 *
 * The classic backend (input.c) polls GetKeys() into a 128-bit KeyMap indexed
 * by Mac hardware scan code, and the game asks about keys by those codes
 * (KEY_UP_ARROW = 0x7E, etc.). We keep that exact contract so the screens are
 * unchanged: this file samples SDL's keyboard state, maps each SDL
 * scancode back to its Mac scan code, and stores held bits + accumulated edges
 * in the byte and bit layout of GetKeys(), as input.c has them.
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
#include "app.h"
#include "input_order.h"
#include "keys.h"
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
/* jscpd:ignore-start  a table is no clone of itself */
static const KeyMapEntry kKeyMap[] = {      /* by the codes, as app.h has them */
    { 0x00, SDL_SCANCODE_A },
    { 0x01, SDL_SCANCODE_S },
    { 0x02, SDL_SCANCODE_D },
    { 0x03, SDL_SCANCODE_F },
    { 0x04, SDL_SCANCODE_H },
    { 0x05, SDL_SCANCODE_G },
    { 0x06, SDL_SCANCODE_Z },
    { 0x07, SDL_SCANCODE_X },
    { 0x08, SDL_SCANCODE_C },
    { 0x09, SDL_SCANCODE_V },
    { 0x0B, SDL_SCANCODE_B },
    { 0x0C, SDL_SCANCODE_Q },
    { 0x0D, SDL_SCANCODE_W },
    { 0x0E, SDL_SCANCODE_E },
    { 0x0F, SDL_SCANCODE_R },
    { 0x10, SDL_SCANCODE_Y },
    { 0x11, SDL_SCANCODE_T },
    { 0x12, SDL_SCANCODE_1 },
    { 0x13, SDL_SCANCODE_2 },
    { 0x14, SDL_SCANCODE_3 },
    { 0x15, SDL_SCANCODE_4 },
    { 0x16, SDL_SCANCODE_6 },
    { 0x17, SDL_SCANCODE_5 },
    { 0x18, SDL_SCANCODE_EQUALS },
    { 0x19, SDL_SCANCODE_9 },
    { 0x1A, SDL_SCANCODE_7 },
    { 0x1B, SDL_SCANCODE_MINUS },
    { 0x1C, SDL_SCANCODE_8 },
    { 0x1D, SDL_SCANCODE_0 },
    { 0x1E, SDL_SCANCODE_RIGHTBRACKET },
    { 0x1F, SDL_SCANCODE_O },
    { 0x20, SDL_SCANCODE_U },
    { 0x21, SDL_SCANCODE_LEFTBRACKET },
    { 0x22, SDL_SCANCODE_I },
    { 0x23, SDL_SCANCODE_P },
    { 0x24, SDL_SCANCODE_RETURN },
    { 0x25, SDL_SCANCODE_L },
    { 0x26, SDL_SCANCODE_J },
    { 0x27, SDL_SCANCODE_APOSTROPHE },
    { 0x28, SDL_SCANCODE_K },
    { 0x29, SDL_SCANCODE_SEMICOLON },
    { 0x2A, SDL_SCANCODE_BACKSLASH },
    { 0x2B, SDL_SCANCODE_COMMA },
    { 0x2C, SDL_SCANCODE_SLASH },
    { 0x2D, SDL_SCANCODE_N },
    { 0x2E, SDL_SCANCODE_M },
    { 0x2F, SDL_SCANCODE_PERIOD },
    { 0x30, SDL_SCANCODE_TAB },
    { 0x31, SDL_SCANCODE_SPACE },
    { 0x32, SDL_SCANCODE_GRAVE },
    { 0x33, SDL_SCANCODE_BACKSPACE },
    { 0x35, SDL_SCANCODE_ESCAPE },
    { 0x38, SDL_SCANCODE_LSHIFT },
    { 0x38, SDL_SCANCODE_RSHIFT },
    { 0x3A, SDL_SCANCODE_LALT },
    { 0x3A, SDL_SCANCODE_RALT },
    { 0x3B, SDL_SCANCODE_LCTRL },
    { 0x3B, SDL_SCANCODE_RCTRL },
    { 0x41, SDL_SCANCODE_KP_PERIOD },
    { 0x43, SDL_SCANCODE_KP_MULTIPLY },
    { 0x45, SDL_SCANCODE_KP_PLUS },
    { 0x4B, SDL_SCANCODE_KP_DIVIDE },
    { 0x24, SDL_SCANCODE_KP_ENTER },
    { 0x4E, SDL_SCANCODE_KP_MINUS },
    { 0x51, SDL_SCANCODE_KP_EQUALS },
    { 0x52, SDL_SCANCODE_KP_0 },
    { 0x53, SDL_SCANCODE_KP_1 },
    { 0x54, SDL_SCANCODE_KP_2 },
    { 0x55, SDL_SCANCODE_KP_3 },
    { 0x56, SDL_SCANCODE_KP_4 },
    { 0x57, SDL_SCANCODE_KP_5 },
    { 0x58, SDL_SCANCODE_KP_6 },
    { 0x59, SDL_SCANCODE_KP_7 },
    { 0x5B, SDL_SCANCODE_KP_8 },
    { 0x5C, SDL_SCANCODE_KP_9 },
    { 0x7B, SDL_SCANCODE_LEFT },
    { 0x7C, SDL_SCANCODE_RIGHT },
    { 0x7D, SDL_SCANCODE_DOWN },
    { 0x7E, SDL_SCANCODE_UP }
};
/* jscpd:ignore-end */
#define KEYMAP_COUNT ((int)(sizeof(kKeyMap) / sizeof(kKeyMap[0])))

/* Asked anew each time: the keyboard may be changed. */
char App_KeyLetter(int code)
{
    int i, k;

    for (i = 0; i < KEYMAP_COUNT; i++) {
        if (kKeyMap[i].mac != code) continue;
        k = (int)SDL_GetKeyFromScancode((SDL_Scancode)kKeyMap[i].sdl);
        /* what is no ASCII the letters of the game do not have */
        return (char)(k > ' ' && k < 127 ? SDL_toupper(k) : 0);
    }
    return 0;
}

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

/* The d-pad, else the stick along its longer way. */
static void Steer(Pad *p)
{
    int x = SDL_GameControllerGetAxis(p->ctl, SDL_CONTROLLER_AXIS_LEFTX);
    int y = SDL_GameControllerGetAxis(p->ctl, SDL_CONTROLLER_AXIS_LEFTY);

    p->dx = p->dy = 0;
    if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_UP)) p->dy = -1;
    else if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) p->dy = 1;
    else if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) p->dx = -1;
    else if (Button(p, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) p->dx = 1;
    else if (abs(x) > STICK_DEAD && abs(x) >= abs(y)) p->dx = x < 0 ? -1 : 1;
    else if (abs(y) > STICK_DEAD) p->dy = y < 0 ? -1 : 1;
}

/* What the menus see of a pad: arrows, Return, Space and Escape. */
static void PadAsKeys(const Pad *p, unsigned char *keys)
{
    if (p->dy < 0) SetBit(keys, KEY_UP_ARROW);
    if (p->dy > 0) SetBit(keys, KEY_DOWN_ARROW);
    if (p->dx < 0) SetBit(keys, KEY_LEFT_ARROW);
    if (p->dx > 0) SetBit(keys, KEY_RIGHT_ARROW);
    if (p->aDown) SetBit(keys, KEY_SPACE);
    if (p->aDown || Button(p, SDL_CONTROLLER_BUTTON_START))
        SetBit(keys, KEY_RETURN);
    if (Button(p, SDL_CONTROLLER_BUTTON_BACK)) SetBit(keys, KEY_ESCAPE);
}

static void PollPads(unsigned char *keys)
{
    int i;

    for (i = 0; i < MAX_PADS; i++) {
        Pad *p = &gPad[i];
        int was = p->aDown;

        if (p->ctl == NULL) continue;
        Steer(p);
        p->aDown = Button(p, SDL_CONTROLLER_BUTTON_A);
        if (p->aDown && !was) p->bombEdge = 1;
        PadAsKeys(p, keys);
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

static void ReadKeys(InputIntent *out, int player, KeyOrder *order)
{
    const unsigned char *k = gKeys + player * ACTS;
    int held = 0;

    if (KeyActive(k[ACT_UP])) held |= HELD_UP;
    if (KeyActive(k[ACT_DOWN])) held |= HELD_DOWN;
    if (KeyActive(k[ACT_LEFT])) held |= HELD_LEFT;
    if (KeyActive(k[ACT_RIGHT])) held |= HELD_RIGHT;
    ReadDirs(out, held, order);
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
    if (localIdx < 0 || localIdx > 1) return;
    ReadKeys(out, localIdx, localIdx ? &gLetters : &gArrows);
    if (localIdx == 0 && gLocalPlayers < 2) ReadKeys(out, 1, &gLetters);
    out->bomb = KeyTapped(gKeys[localIdx * ACTS + ACT_BOMB]);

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
