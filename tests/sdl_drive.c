/*
 * sdl_drive.c -- drive the SDL build's window and input paths under a real X
 * server: fullscreen, resizing, controllers coming and going, two players on
 * one keyboard, focus loss. Keys are sent as X events, pads are SDL virtual
 * joysticks. Built and run by tools/test-sdl.sh (needs SDL 2.0.14 or later
 * and libX11; not part of the game).
 */
#define main Game_Main
#include "../src/main_posix.c"
#undef main

#include "artdefs.h"
#include "core.h"
#include <SDL2/SDL_syswm.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <string.h>

static SDL_Window *gWin;
static Display    *gDpy;
static Window      gXWin;
static int         gChecks, gFailed;
static const char *gOut;

#define CHECK(cond, what) Check((cond) != 0, what, __LINE__)

static void Check(int ok, const char *what, int line)
{
    gChecks++;
    if (!ok) {
        gFailed++;
        printf("FAIL line %d: %s\n", line, what);
    }
}

/* One frame of the main loop. */
static void Frame(void)
{
    SDL_Delay(1000 / 30);
    PumpEvents();
    Net_Poll();
    Input_Poll();
    gGame.deltaTicks = 2;
    Screens_SoundKeys();
    Screens_Update();
    Screens_Draw();
    Input_ConsumeFrame();
}

static void Frames(int n)
{
    while (n-- > 0) Frame();
}

static void SendKey(KeySym sym, int down)
{
    XEvent e;

    memset(&e, 0, sizeof(e));
    e.xkey.type = down ? KeyPress : KeyRelease;
    e.xkey.display = gDpy;
    e.xkey.window = gXWin;
    e.xkey.root = DefaultRootWindow(gDpy);
    e.xkey.same_screen = True;
    e.xkey.time = SDL_GetTicks();
    e.xkey.keycode = XKeysymToKeycode(gDpy, sym);
    XSendEvent(gDpy, gXWin, True, down ? KeyPressMask : KeyReleaseMask, &e);
    XSync(gDpy, False);
}

static void Tap(KeySym sym)
{
    SendKey(sym, 1);
    Frames(2);
    SendKey(sym, 0);
    Frames(2);
}

static void Focus(int mine)
{
    XSetInputFocus(gDpy, mine ? gXWin : PointerRoot,
                   mine ? RevertToParent : RevertToNone, CurrentTime);
    XSync(gDpy, False);
    Frames(4);
}

/* Read the intents as the game would, with the keys as they are now. */
static void Intents(InputIntent *a, InputIntent *b)
{
    SDL_Delay(20);
    PumpEvents();
    Input_Poll();
    Input_GetIntent(0, a);
    Input_GetIntent(1, b);
    Input_ConsumeFrame();
}

/* A capture of the next frame that the game draws by itself. */
static int Capture(const char *name)
{
    char path[512];
    FILE *f;

    SDL_snprintf(path, sizeof(path), "%s/%s.bmp", gOut, name);
    remove(path);
    Renderer_SaveScreenshot(path);
    Screens_Draw();
    f = fopen(path, "rb");
    if (f != NULL) fclose(f);
    return f != NULL;
}

/* Is the capture drawn at (x, y), given in hundredths of its size? */
static int Lit(const char *name, int x, int y)
{
    char path[512];
    SDL_Surface *s;
    const Uint8 *p;
    int lit = 0;

    SDL_snprintf(path, sizeof(path), "%s/%s.bmp", gOut, name);
    s = SDL_LoadBMP(path);
    if (s == NULL) return 0;
    p = (const Uint8 *)s->pixels + (s->h * y / 100) * s->pitch +
        (s->w * x / 100) * s->format->BytesPerPixel;
    lit = p[0] + p[1] + p[2] > 30;
    SDL_FreeSurface(s);
    return lit;
}

/* Is the top of the side panel, where the clock is, the same in both? */
static int SameClock(const char *one, const char *two)
{
    char path[512];
    SDL_Surface *a, *b;
    int x, y, width, same = 1;

    SDL_snprintf(path, sizeof(path), "%s/%s.bmp", gOut, one);
    a = SDL_LoadBMP(path);
    SDL_snprintf(path, sizeof(path), "%s/%s.bmp", gOut, two);
    b = SDL_LoadBMP(path);
    if (a == NULL || b == NULL || a->w != b->w || a->h != b->h) return 0;
    /* the game is centred, its height filling the window or less */
    width = a->h * gGame.winWidth / gGame.winHeight;
    if (width > a->w) width = a->w;
    x = (a->w - width) / 2 + width * gGame.playWidth / gGame.winWidth;
    for (y = a->h * 5 / 100; y < a->h * 13 / 100; y++) {
        const Uint8 *p = (const Uint8 *)a->pixels + y * a->pitch;
        const Uint8 *q = (const Uint8 *)b->pixels + y * b->pitch;
        int off = x * a->format->BytesPerPixel;

        if (memcmp(p + off, q + off,
                   (size_t)((a->w - x) * a->format->BytesPerPixel)) != 0) {
            same = 0;
        }
    }
    SDL_FreeSurface(a);
    SDL_FreeSurface(b);
    return same;
}

static void Windows(void)
{
    int w, h, fw, fh;
    Uint32 full = SDL_WINDOW_FULLSCREEN_DESKTOP;

    SDL_GetWindowSize(gWin, &w, &h);
    printf("window %dx%d\n", w, h);

    /* a still menu draws nothing until something happens */
    CHECK(!Capture("still"), "a still menu is not redrawn");
    Renderer_SaveScreenshot("/dev/null");
    for (w = 0; w < 4; w++) Screens_Update();   /* 8 ticks, no key */
    CHECK(Capture("spark"), "the fuses on the title spark");

    SDL_SetWindowSize(gWin, 900, 700);
    XSync(gDpy, False);
    SDL_Delay(50);
    PumpEvents();
    CHECK(Capture("narrow"), "a resize redraws the menu");

    SDL_SetWindowSize(gWin, 1500, 600);
    XSync(gDpy, False);
    SDL_Delay(50);
    PumpEvents();
    CHECK(Capture("wide"), "a second resize redraws the menu");
    CHECK(Lit("wide", 50, 5) && Lit("wide", 50, 95) && !Lit("wide", 3, 50),
          "a wide window: full height, bars at the sides");

    Tap(XK_f);
    SDL_GetWindowSize(gWin, &fw, &fh);
    CHECK((SDL_GetWindowFlags(gWin) & full) == full, "F goes fullscreen");
    printf("fullscreen %dx%d\n", fw, fh);
    CHECK(fw == DisplayWidth(gDpy, 0) && fh == DisplayHeight(gDpy, 0),
          "fullscreen covers the screen");
    /* Xvfb has no window manager to grant the request: do its part, or the
     * X window keeps its old size under a fullscreen SDL */
    XMoveResizeWindow(gDpy, gXWin, 0, 0, fw, fh);
    XSync(gDpy, False);
    Frames(4);
    Screens_Redraw();
    CHECK(Capture("full"), "fullscreen picture");
    CHECK(Lit("full", 50, 5) && Lit("full", 50, 95) && Lit("full", 6, 50) &&
          Lit("full", 94, 50), "fullscreen: the picture fills the screen");
    Tap(XK_f);
    CHECK((SDL_GetWindowFlags(gWin) & full) == 0, "F comes back");
    XMoveResizeWindow(gDpy, gXWin, 0, 0, 1500, 600);    /* as a WM would */
    XSync(gDpy, False);
    Frames(4);
    SDL_GetWindowSize(gWin, &w, &h);
    CHECK(w == 1500 && h == 600, "the old size is taken up again");
    Screens_Redraw();
    CHECK(Capture("back") && !Lit("back", 3, 50) && Lit("back", 50, 95),
          "windowed picture after fullscreen");

    SendKey(XK_Alt_L, 1);
    Tap(XK_Return);
    SendKey(XK_Alt_L, 0);
    Frames(2);
    CHECK((SDL_GetWindowFlags(gWin) & full) == full, "Alt-Return fullscreen");
    CHECK(gGame.currentScreen == SCREEN_MENU, "Alt-Return is not Return");
    SendKey(XK_Super_L, 1);
    Tap(XK_Return);
    SendKey(XK_Super_L, 0);
    Frames(2);
    CHECK((SDL_GetWindowFlags(gWin) & full) == 0, "Cmd-Return comes back");
    CHECK(gGame.currentScreen == SCREEN_MENU, "Cmd-Return is not Return");
}

static SDL_Joystick *Plug(void)
{
    int i = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                      SDL_CONTROLLER_AXIS_MAX,
                                      SDL_CONTROLLER_BUTTON_MAX, 0);

    if (i < 0) {
        printf("no virtual pad: %s\n", SDL_GetError());
        return NULL;
    }
    return SDL_JoystickOpen(i);
}

static void Unplug(SDL_Joystick *j)
{
    SDL_JoystickID id = SDL_JoystickInstanceID(j);
    int i;

    SDL_JoystickClose(j);
    for (i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_JoystickGetDeviceInstanceID(i) == id) {
            SDL_JoystickDetachVirtual(i);
            return;
        }
    }
}

static void Stick(SDL_Joystick *j, int x, int y)
{
    SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_LEFTX, (Sint16)x);
    SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_LEFTY, (Sint16)y);
}

static void Pads(void)
{
    SDL_Joystick *one, *two;
    InputIntent a, b;
    int round;

    Input_SetLocalPlayers(1);
    for (round = 0; round < 3; round++) {
        one = Plug();
        if (one == NULL) { CHECK(0, "virtual pad"); return; }
        Frames(3);
        Stick(one, -32000, 0);
        Intents(&a, &b);
        CHECK(a.dx == -1 && a.dy == 0, "a plugged pad moves player 1");
        Unplug(one);
        Intents(&a, &b);
        CHECK(a.dx == 0 && a.dy == 0, "a pulled pad lets go");
        Frames(3);
    }

    one = Plug();
    Frames(3);
    Input_SetLocalPlayers(2);
    Stick(one, 32000, 0);
    Intents(&a, &b);
    CHECK(a.dx == 0 && b.dx == 1, "with two players one pad is player 2's");
    two = Plug();
    Frames(3);
    Stick(two, 0, 32000);
    Intents(&a, &b);
    CHECK(a.dx == 1 && b.dy == 1, "two pads go in order");
    SDL_JoystickSetVirtualButton(two, SDL_CONTROLLER_BUTTON_A, 1);
    Intents(&a, &b);
    CHECK(!a.bomb && b.bomb, "a pad's A drops its player's bomb");
    SDL_JoystickSetVirtualButton(two, SDL_CONTROLLER_BUTTON_A, 0);
    Unplug(one);
    Frames(3);
    Intents(&a, &b);
    CHECK(a.dx == 0 && b.dy == 1, "the pad left over is player 2's");
    Unplug(two);
    Frames(3);
    Input_SetLocalPlayers(1);

    /* the menu from a pad */
    one = Plug();
    Frames(3);
    SDL_JoystickSetVirtualButton(one, SDL_CONTROLLER_BUTTON_A, 1);
    Frames(2);
    SDL_JoystickSetVirtualButton(one, SDL_CONTROLLER_BUTTON_A, 0);
    Frames(20);
    CHECK(gGame.currentScreen == SCREEN_LOBBY, "A chooses Play");
    SDL_JoystickSetVirtualButton(one, SDL_CONTROLLER_BUTTON_BACK, 1);
    Frames(2);
    SDL_JoystickSetVirtualButton(one, SDL_CONTROLLER_BUTTON_BACK, 0);
    Frames(20);
    CHECK(gGame.currentScreen == SCREEN_MENU, "Back leaves the lobby");
    Unplug(one);
    Frames(3);
}

static void Keyboard(void)
{
    InputIntent a, b;
    short x0, y0, x1, y1;
    long now;
    int i;

    Input_SetLocalPlayers(2);
    SendKey(XK_Right, 1);
    SendKey(XK_a, 1);
    Intents(&a, &b);
    CHECK(a.dx == 1 && b.dx == -1, "arrows and WASD at once, apart");
    SendKey(XK_space, 1);
    Intents(&a, &b);
    CHECK(a.bomb && !b.bomb, "Space is player 1's bomb");
    SendKey(XK_space, 0);
    SendKey(XK_Tab, 1);
    Intents(&a, &b);
    CHECK(!a.bomb && b.bomb, "Tab is player 2's bomb");
    SendKey(XK_Tab, 0);

    Focus(0);
    Intents(&a, &b);
    CHECK(a.dx == 0 && b.dx == 0, "losing focus lets go of the keys");
    Focus(1);
    Intents(&a, &b);
    CHECK(a.dx == 0 && b.dx == 0, "a key held across focus stays let go");
    SendKey(XK_Right, 0);
    SendKey(XK_a, 0);
    Intents(&a, &b);
    SendKey(XK_a, 1);
    Intents(&a, &b);
    CHECK(b.dx == -1, "pressed again, it works");
    SendKey(XK_a, 0);
    Intents(&a, &b);

    /* a real round with both at this keyboard */
    Tap(XK_Return);
    Frames(20);
    CHECK(gGame.currentScreen == SCREEN_LOBBY, "Return chooses Play");

    /* alone, one bot is seated whatever was chosen: the row says one, and
     * steps from there */
    gC->bots = 0;
    Tap(XK_Down);
    Tap(XK_Right);
    CHECK(gC->bots == 2, "Right from the one seated bot gives two");
    Tap(XK_Left); Tap(XK_Left);
    CHECK(gC->bots == 3, "fewer than one goes round to three");
    Tap(XK_Up);
    gC->nlocal = 2;
    gC->bots = 0;
    gC->ready = 1;
    Session_Changed();
    for (i = 0; i < 600 && gC->phase != PHASE_PLAY; i++) Frame();
    CHECK(gC->phase == PHASE_PLAY, "the round starts");
    if (gC->phase != PHASE_PLAY) return;
    Screens_Redraw();
    x0 = gC->a[0].x; y0 = gC->a[0].y;
    x1 = gC->a[1].x; y1 = gC->a[1].y;
    /* towards the middle, whichever corner each has */
    SendKey(x0 < 7 * UNIT ? XK_Right : XK_Left, 1);
    SendKey(x1 < 7 * UNIT ? XK_d : XK_a, 1);
    Frames(12);
    CHECK(gC->a[0].x != x0 && gC->a[0].y == y0, "player 1 walks");
    CHECK(gC->a[1].x != x1 && gC->a[1].y == y1, "player 2 walks too");
    CHECK((gC->a[0].x > x0) == (x0 < 7 * UNIT), "player 1 the right way");
    CHECK((gC->a[1].x > x1) == (x1 < 7 * UNIT), "player 2 the right way");
    CHECK(Capture("twoplayers"), "a picture of the two");
    SendKey(XK_Right, 0); SendKey(XK_Left, 0); SendKey(XK_d, 0); SendKey(XK_a, 0);
    Frames(2);

    /* Esc asks in the panel's header; alone, the game waits for the answer */
    Tap(XK_Escape);
    CHECK(gGame.currentScreen == SCREEN_GAME && gC->phase == PHASE_PLAY,
          "Esc in play asks first");
    now = gC->now;
    Screens_Redraw();
    CHECK(Capture("asked"), "the panel while asked");
    Frames(100);
    CHECK(gC->now == now && gC->phase == PHASE_PLAY, "it stands still");
    Tap(XK_Return);
    CHECK(gC->now > now && gC->now - now < 180, "Return goes on from there");
    Focus(0);
    now = gC->now;
    Frames(50);
    CHECK(gC->now == now, "it waits behind another program");
    Focus(1);
    CHECK(gC->now == now, "and in front again, until told");
    Tap(XK_Return);
    CHECK(gC->now > now, "then it goes on");

    /* with another machine play goes on, and the question closes by itself */
    gC->peers[0].used = 1;
    Tap(XK_Escape);
    now = gC->now;
    Frames(2);
    CHECK(gC->now > now, "with others play goes on");
    CHECK(Capture("asked-others"), "the panel says so");
    Frames(100);
    Tap(XK_Escape);
    CHECK(gGame.currentScreen == SCREEN_GAME, "a late Esc only asks again");
    Frames(100);
    gC->peers[0].used = 0;

    /* after a round the clock stays as it last read; before one it is full */
    gC->playStart = gC->now - 40 * 60;
    CHECK(Capture("clock-play"), "a picture in play");
    gC->phase = PHASE_SCORE;
    gC->phaseStart = gC->now;            /* the field still up, no card yet */
    CHECK(Capture("clock-after"), "a picture after play");
    CHECK(SameClock("clock-play", "clock-after"), "the clock holds after play");
    gC->phase = PHASE_WAIT;
    CHECK(Capture("clock-before"), "a picture before play");
    CHECK(!SameClock("clock-play", "clock-before"), "full time before play");
    Sound_SetEnabled(FALSE);             /* M, which main's loop reads */
    gC->now += 30;                       /* the header is looked at again */
    CHECK(Capture("muted-play"), "the panel with sound off");
    Sound_SetEnabled(TRUE);
    gC->now += 30;
    CHECK(Capture("unmuted-play"), "the panel with sound back on");
    CHECK(!SameClock("muted-play", "unmuted-play"),
          "a sign beside the clock says sound is off");
    Sound_Suspend(TRUE);                 /* behind another application */
    CHECK(Sound_IsEnabled(), "what was chosen stays chosen in the background");
    gC->now += 30;
    CHECK(Capture("behind-play"), "the panel in the background");
    CHECK(SameClock("behind-play", "unmuted-play"),
          "in the background nothing says sound is off");
    Sound_Suspend(FALSE);

    /* sudden death: the tile the next wall takes is marked */
    gC->phase = PHASE_PLAY;
    gC->playStart = gC->now - SUDDEN_DEATH_TICKS;
    Round_SetClosed(4);
    CHECK(Capture("closing"), "a picture of the next wall marked");

    /* the last round's card can be gone past */
    Session_EndRound(0);
    gC->matchOver = 1;
    gC->phaseStart = gC->now - ROUND_SETTLE_TICKS;
    CHECK(Capture("lastcard"), "the last score card");
    Tap(XK_Return);
    CHECK(gC->phase == PHASE_MATCH, "Return goes on to the winner");

    /* cut off from a match: the lobby says so until a key */
    Session_LeaveMatch();
    gC->dropped = 1;
    Frames(40);
    Screens_Redraw();
    CHECK(Capture("cutoff"), "the lobby after a lost match");
    Tap(XK_m);
    Screens_Redraw();
    CHECK(Capture("muted-lobby"), "the lobby with sound off");
    CHECK(!gC->dropped, "any key clears it, M too");
    Tap(XK_m);
}

int main(int argc, char *argv[])
{
    SDL_SysWMinfo info;

    gOut = argc > 1 ? argv[1] : ".";
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) != 0) {
        printf("SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    gGame.tileSize = 64;
    TileMap_Init();
    gGame.playWidth = TileMap_GetCols() * gGame.tileSize;
    gGame.playHeight = TileMap_GetRows() * gGame.tileSize;
    gGame.winWidth = gGame.playWidth + ART_PANEL_TILES * gGame.tileSize;
    gGame.winHeight = gGame.playHeight;
    InitGameState();
    Input_Init();
    Renderer_Init(gGame.window);
    Sound_Init();
    Net_Init("FuseBots");
    Screens_Init();

    gWin = SDL_GetWindowFromID(1);
    SDL_VERSION(&info.version);
    if (gWin == NULL || !SDL_GetWindowWMInfo(gWin, &info)) {
        printf("no X window: %s\n", SDL_GetError());
        return 1;
    }
    gDpy = info.info.x11.display;
    gXWin = info.info.x11.window;
    Focus(1);
    Frames(100);
    CHECK(gGame.currentScreen == SCREEN_MENU, "the menu after loading");

    Windows();
    Pads();
    Keyboard();

    printf("sdl_drive: %d checks, %d failed\n", gChecks, gFailed);
    Net_Shutdown();
    Sound_Shutdown();
    Input_Shutdown();
    Renderer_Shutdown();
    SDL_Quit();
    return gFailed != 0;
}
