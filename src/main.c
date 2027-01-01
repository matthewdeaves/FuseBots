/*
 * main.c -- FuseBots entry point
 *
 * InitToolbox, window creation, main event loop with screen dispatch.
 * Source: Black Art of Macintosh Game Programming (1996) Ch. 2-3,
 *         Tricks of the Mac Game Programming Gurus (1995) p.12-45.
 */

#include "game.h"
#include "screens.h"
#include "renderer.h"
#include "tilemap.h"
#include "input.h"
#include "net.h"
#include "sound.h"
#include "artdefs.h"
#include <Devices.h>
#include <Events.h>
#include <Gestalt.h>
#include <LowMem.h>
#include <Patches.h>
#include <Script.h>

#include "bt_profile.h"
#include "core.h"
#ifdef BT_SHOTS
#include "shot.h"
#endif
#include <gk_full.h>
#include <gk_leave.h>
#include <gk_time.h>
#include <clog.h>

/* The single global game state */
GameState gGame;

/* ---- Local state ---- */
static int      gQuitting = FALSE;
static int      gSuspended = FALSE;     /* another application is in front */
static WindowPtr gBackdrop = NULL;      /* black surround of a plain window */

/*
 * Game_RequestQuit -- Set the quit flag so the main loop exits cleanly.
 *
 * The way to quit: ExitToShell() lets go of the Mac too (LetGo), but keeps
 * neither the choices nor the last lines of the log.
 * Source: Macintosh Game Programming Techniques (1996) Ch. 4 — global
 * quit flag pattern: while (!bQuitting) ... then CleanupDesertTrek().
 */
void Game_RequestQuit(void)
{
    gQuitting = TRUE;
}

#ifdef BT_PROFILE
unsigned long Prof_Clock(void) { return GkTime_Micros(); }
#endif /* BT_PROFILE */

/*
 * InitToolbox -- Initialize all Mac Toolbox managers
 *
 * MaxApplZone + MoreMasters MUST come first (CLAUDE.md gotcha), and only
 * SetApplLimit may come before them. A Mac SE gives a program 8 K of stack;
 * play uses 2.4 K and we take 8 K more where there is a megabyte of heap to
 * take it from: on a 1 MB Mac those 8 K are the last of the art. On an update event QuickDraw's region
 * code (BeginUpdate) fills the stack to about 1 K from its limit, whatever the
 * size: its scratch follows what is free, so that depth is no need of ours and
 * the bench leaves it out. The bench fails above three quarters in play.
 * Source: Tricks of the Mac Game Programming Gurus (1995) p.12,
 *         Black Art (1996) Ch. 2.
 */
#define MORE_STACK  8192L
#define BIG_HEAP    0x100000L

static void InitToolbox(void)
{
#ifdef __m68k__
    if (GetApplLimit() - (Ptr)ApplicationZone() >= BIG_HEAP)
        SetApplLimit(GetApplLimit() - MORE_STACK);
#endif
    MaxApplZone();
    MoreMasters();
    MoreMasters();
    MoreMasters();
    MoreMasters();

    InitGraf(&qd.thePort);
    InitFonts();
    FlushEvents(everyEvent, 0);
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0L);
    InitCursor();

    qd.randSeed = TickCount();
}

#define rAlertMemory    128
#define rAlertAbout     129

#ifdef __m68k__
/* A 1 MB Mac gives a heap of some 650 K: the program, and then neither the
 * art nor the network.  Say so before anything else. */
static int TooSmall(void)
{
    if (GetApplLimit() - (Ptr)ApplicationZone() >= BIG_HEAP) return 0;
    StopAlert(rAlertMemory, NULL);
    return 1;
}
#endif

/* The main screen. */
static void BT_GetScreenBounds(Rect *out)
{
    /* the device knows its size after a change of resolution */
    *out = gGame.isMacSE ? qd.screenBits.bounds
                         : (**GetMainDevice()).gdRect;
}

/*
 * SetupMenus -- Apple menu + File menu with Quit
 *
 * Source: Macintosh Game Programming Techniques (1996) Ch. 4.
 */
static void SetupMenus(void)
{
    MenuHandle appleMenu, fileMenu;

    appleMenu = NewMenu(rMenuApple, (ConstStr255Param)"\p\x14");
    AppendMenu(appleMenu, (ConstStr255Param)"\pAbout FuseBots\xC9;(-");
    AppendResMenu(appleMenu, 'DRVR');
    InsertMenu(appleMenu, 0);

    fileMenu = NewMenu(rMenuFile, (ConstStr255Param)"\pFile");
    AppendMenu(fileMenu, (ConstStr255Param)"\pQuit/Q");
    InsertMenu(fileMenu, 0);

    DrawMenuBar();
}

/* What Gestalt says of this, 0 if nothing. System 6 before 6.0.4 has no
 * Gestalt, and to call it there is the end of the program. */
long Mac_Version(OSType what)
{
    long version = 0;

    if (NGetTrapAddress(0xA1AD, OSTrap) == NGetTrapAddress(0xA89F, ToolTrap)
        || Gestalt(what, &version) != noErr) return 0;
    return version;
}

/*
 * DetectMachine -- choose the drawing tier.
 *
 * The 32 px colour tier needs GWorlds (32-Bit QuickDraw, asked of Gestalt),
 * a 640 x 480 screen and more than black and white on it at launch. Anything
 * else (Mac SE, a 512-wide screen, a screen set to 1-bit) gets the 24 px
 * 1-bit tier, which uses original QuickDraw only.
 */
static int gLacksQuickDraw;     /* for colour, only 32-Bit QuickDraw is missing */

/* Only with Color QuickDraw, or there is no main device to ask. */
static int ColourScreen(void)
{
    const GDevice *d = *GetMainDevice();

    return d->gdRect.right - d->gdRect.left >= 640
        && d->gdRect.bottom - d->gdRect.top >= 480
        && (**d->gdPMap).pixelSize > 1;
}

static void DetectMachine(void)
{
    const long quickDraw = Mac_Version(gestaltQuickdrawVersion);
    const int colour = quickDraw >= gestalt8BitQD && ColourScreen();

    gGame.isMacSE = !colour || quickDraw < gestalt32BitQD;
    gLacksQuickDraw = colour && gGame.isMacSE;
    gGame.tileSize = gGame.isMacSE ? TILE_SIZE_SMALL : TILE_SIZE_LARGE;
    /* playWidth/playHeight set after TileMap_Init (dynamic grid dims) */
}

/*
 * The game is a plain box with no title bar. Where the screen is bigger than
 * that, a black window behind it hides the desktop: all of it in colour, where
 * the menu bar is hidden (GkFull), and what is below the menu bar on the
 * 1-bit tier, a few rows on a Mac SE.
 */
static void PaintBackdrop(void)
{
    GrafPtr save;

    GetPort(&save);
    SetPort(gBackdrop);
    ForeColor(blackColor);
    PaintRect(&(((GrafPtr)gBackdrop)->portRect));
    SetPort(save);
}

/* Painted at once: its update event is not looked at until the art is in, and
 * the screen would be white till then. */
static void CreateBackdrop(const Rect *screen)
{
    Rect r;

    SetRect(&r, screen->left,
            (short)(screen->top + (gGame.isMacSE ? 20 : 0)),
            screen->right, screen->bottom);
    gBackdrop = NewWindow(0L, &r, (ConstStr255Param)"\p", TRUE, plainDBox,
                          (WindowPtr)-1L, FALSE, 0L);
    if (gBackdrop != NULL) PaintBackdrop();
}

/*
 * CreateGameWindow -- Open the game window sized to play area
 *
 * Uses NewCWindow for color Macs, NewWindow for Mac SE.
 * Source: Black Art (1996) p.34, CLAUDE.md Mac SE gotcha.
 */
static void CreateGameWindow(void)
{
    Rect bounds;
    Rect screenRect;
    short screenW, screenH;
    short winLeft, winTop;

    BT_GetScreenBounds(&screenRect);
    screenW = screenRect.right - screenRect.left;
    screenH = screenRect.bottom - screenRect.top;

    winLeft = (screenW - gGame.winWidth) / 2;
    if (gGame.isMacSE) {
        /* centred in what the menu bar leaves */
        winTop = 20 + (screenH - 20 - gGame.winHeight) / 2;
        if (winTop < 20) winTop = 20;
    } else {
        winTop = (screenH - gGame.winHeight) / 2;   /* the menu bar is away */
    }

    SetRect(&bounds, winLeft, winTop,
            winLeft + gGame.winWidth, winTop + gGame.winHeight);

    if (screenW > gGame.winWidth || screenH - 20 > gGame.winHeight) {
        CreateBackdrop(&screenRect);
    }
    if (gGame.isMacSE) {
        /* Mac SE: no Color QuickDraw, use NewWindow */
        gGame.window = NewWindow(
            0L, &bounds, (ConstStr255Param)"\pFuseBots", TRUE,
            plainDBox, (WindowPtr)-1L, FALSE, 0L);
    } else {
        gGame.window = (WindowPtr)NewCWindow(
            0L, &bounds, (ConstStr255Param)"\pFuseBots", TRUE,
            plainDBox, (WindowPtr)-1L, FALSE, 0L);
    }

    if (gGame.window == NULL) {
        CLOG_ERR("Failed to create game window");
        SysBeep(30);
        ExitToShell();
    }

    SetPort(gGame.window);
}

static long gLastFrame;     /* when the time last went on */

/* Is a frame due?  Then gGame.deltaTicks says for how long. */
static int FrameDue(void)
{
    long now = TickCount();
    long passed = (long)((unsigned long)now - (unsigned long)gLastFrame);

    if (passed < FRAME_TICKS) return FALSE;
    if (passed > 30) passed = 30;   /* half a second: the rules slice it */
    gGame.deltaTicks = (short)passed;
    gLastFrame = now;
    return TRUE;
}

/* MenuSelect keeps the program for as long as the button is held, a box until
 * it is answered, and after 8 s PeerTalk would drop the link: the Toolbox
 * calls this meanwhile.  Nothing is drawn. */
static pascal void WhileHeld(void)
{
    Net_Poll();
    if (FrameDue()) Screens_Held();
}

static void WatchMenus(void)
{
#ifdef __m68k__
    LMSetMenuHook(WhileHeld);
#else
    LMSetMenuHook(NewMenuHookUPP(WhileHeld));
#endif
}

/* A box with a filter of its own gets no Return from the Dialog Manager. */
static pascal Boolean WhileAsked(DialogPtr box, EventRecord *event, short *item)
{
    char key = (char)(event->message & charCodeMask);

    (void)box;
    WhileHeld();
    if (event->what != keyDown || (key != '\r' && key != 3)) return FALSE;
    *item = ok;
    return TRUE;
}

static void About(void)
{
    ModalFilterUPP filter = NewModalFilterUPP(WhileAsked);

    NoteAlert(rAlertAbout, filter);
    DisposeModalFilterUPP(filter);
    Input_Poll();               /* the Return that closed it was for the box */
    Input_ConsumeFrame();
}

/*
 * HandleMenuChoice -- Process menu selections
 */
static void HandleMenuChoice(long menuChoice)
{
    short menu, item;

    menu = (short)((menuChoice >> 16) & 0xFFFF);
    item = (short)(menuChoice & 0xFFFF);

    if (menu == rMenuFile && item == 1) {
        gQuitting = TRUE;
    } else if (menu == rMenuApple && item == 1) {
        About();
    } else if (menu == rMenuApple) {
        Str255 name;

        GetMenuItemText(GetMenuHandle(rMenuApple), item, name);
        (void)OpenDeskAcc(name);
    }

    HiliteMenu(0);
}

/* The arrow would sit on the field, so it is hidden while a game is on
 * screen and this application is in front. HideCursor and ShowCursor count,
 * so only changes are passed on. */
static void UpdateCursor(void)
{
    static int hidden = FALSE;
    int hide = !gQuitting && !gSuspended && !Screens_WantsPointer();

    if (hide == hidden) return;
    hidden = hide;
    if (hide) {
        HideCursor();
    } else {
        ShowCursor();
    }
}

/* Somebody else has the keys, or we have them again. */
static void Away(int away)
{
    Input_Init();       /* forget held keys: their release will not be seen */
    Sound_Suspend(away);
    if (away) Game_Away();
}

/*
 * SetSuspended -- another application came to the front, or went away.
 * The network keeps running; keys are not read and sound stops.
 */
static void SetSuspended(int suspended)
{
    if (suspended == gSuspended) return;
    gSuspended = suspended;
    GkFull_MenuBar(suspended);
    Away(suspended);
}

/* Zone size and use. */
static void LogHeapZone(long obtainable)
{
    long size = (long)(GetApplLimit() - (Ptr)ApplicationZone());

    CLOG_WARN("Heap zone: %ld bytes, %ld in use", size, size - obtainable);
    (void)size;     /* unused when logging is off */
    (void)obtainable;
}

#define STALE_KEY_TICKS 20    /* in play, a tap older than this is let go */
/* A menu or a card may take the Mac SE seconds to draw; a key pressed
 * meanwhile is meant for it. */
#define STALE_MENU_TICKS 240

static long StaleTicks(void)
{
    return gGame.currentScreen == SCREEN_GAME && gC->phase == PHASE_PLAY
        ? STALE_KEY_TICKS : STALE_MENU_TICKS;
}

/* A desk accessory in front, on a System that runs it inside us.  The game
 * draws straight onto the screen, so it holds still until the window is gone
 * or behind. */
static int gDeskOpen;

/* Asked after events, which alone can change it: the trap takes a Mac SE 1 % of
 * a quiet picture when asked wherever it matters. */
static void LookForDesk(void)
{
    WindowPeek front = (WindowPeek)FrontWindow();
    int open = front != NULL && front->windowKind < 0;

    if (open == gDeskOpen) return;
    gDeskOpen = open;
    Away(open);
}

static void HandleKey(const EventRecord *event)
{
    if (event->modifiers & cmdKey) {
        HandleMenuChoice(MenuKey((char)(event->message & charCodeMask)));
    } else if (event->what == keyDown &&
               (long)(TickCount() - event->when) < StaleTicks()) {
        Input_KeyDown((unsigned char)((event->message & keyCodeMask) >> 8));
    }
}

/* A click in the game's window, in its own pixels. */
static void Click(Point where)
{
    GrafPtr old;

    GetPort(&old);
    SetPort(gGame.window);
    GlobalToLocal(&where);
    SetPort(old);
    Screens_Click(where.h, where.v);
}

/*
 * HandleEvent -- Process Mac OS events
 *
 * Keyboard input for movement uses GetKeys() polling (input.c),
 * NOT keyDown events. keyDown serves Cmd-Q and catches taps GetKeys missed.
 * Source: Black Art (1996) Ch. 3, all six books agree.
 */
static void HandleEvent(EventRecord *event)
{
    WindowPtr whichWindow;
    short part;

    switch (event->what) {
    case mouseDown:
        part = FindWindow(event->where, &whichWindow);
        switch (part) {
        case inMenuBar:
            HandleMenuChoice(MenuSelect(event->where));
            break;
        case inSysWindow:
            SystemClick(event, whichWindow);
            break;
        case inContent:
            /* a click on the black surround must not cover the game */
            if (whichWindow == gBackdrop) break;
            if (whichWindow != FrontWindow())
                SelectWindow(whichWindow);
            else
                Click(event->where);
            break;
        }
        break;

    case keyDown:
    case autoKey:
        HandleKey(event);
        break;

    case updateEvt:
        whichWindow = (WindowPtr)event->message;
        PROF_SYSTEM_DRAW(1);
        BeginUpdate(whichWindow);
        if (whichWindow == gBackdrop) {
            PaintBackdrop();
        } else {
            Renderer_BlitToWindow();    /* the whole window */
        }
        EndUpdate(whichWindow);
        PROF_SYSTEM_DRAW(0);
        break;

    case osEvt:
        if (((event->message >> 24) & 0xFF) == suspendResumeMessage) {
            SetSuspended((event->message & resumeFlag) == 0);
        }
        break;
    }
}

#define ROUND_EVENT_TICKS 30    /* WaitNextEvent during a round */

/* Is a key press waiting? Only reads the system's queue: no time is given away. */
static int KeyWaiting(void)
{
    const EvQEl *e = (const EvQEl *)GetEvQHdr()->qHead;
    short n;

    for (n = 0; e != NULL && n < 32; n++) {
        if (e->evtQWhat == keyDown) return TRUE;
        e = (const EvQEl *)e->qLink;
    }
    return FALSE;
}

/*
 * Every WaitNextEvent hands time to other programs: some 20 ms a pass on a real
 * SE under MultiFinder, 12 on a Performa 6200. In a round the keys come from
 * GetKeys(), so the queue is only looked at twice a second, and then emptied,
 * which is soon enough for update and suspend events, or at once when a key
 * press waits. Auto-key events are left out: a held key would never let the
 * queue run dry.
 */
static void PumpEvents(long sleep)
{
    EventRecord event;
    static long lastLook;
    short n;

    if (gGame.currentScreen == SCREEN_GAME && !gSuspended && !gDeskOpen) {
        if (TickCount() - lastLook < ROUND_EVENT_TICKS && !KeyWaiting()) {
            return;
        }
        lastLook = TickCount();
        for (n = 0; n < 8; n++) {
            if (!WaitNextEvent(everyEvent & ~autoKeyMask, &event, 0L, NULL)) {
                break;
            }
            HandleEvent(&event);
        }
        LookForDesk();
        return;
    }
    if (WaitNextEvent(everyEvent, &event, sleep, NULL)) HandleEvent(&event);
    LookForDesk();
}

/* On a colour Mac the menu bar is away.  It comes while the arrow is at the
 * top edge of the screen, except in a round, and goes when that leaves it. */
static void BarForArrow(void)
{
    static int shown = FALSE;
    Rect screen;
    Point at;
    int want;

    if (gGame.isMacSE) return;
    if (gSuspended) {               /* SetSuspended has seen to it */
        shown = FALSE;
        return;
    }
    SetPort(gGame.window);
    GetMouse(&at);
    LocalToGlobal(&at);
    BT_GetScreenBounds(&screen);
    want = Screens_WantsPointer() &&
           at.v < screen.top + (shown ? GetMBarHeight() : 1);
    if (want == shown) return;
    shown = want;
    GkFull_MenuBar(shown);
}

/* What every pass does, whether a frame is due or not. */
static void Poll(void)
{
    PROF_BEGIN(PROF_EVENTS);
    PumpEvents(EVENT_TICKS);
    PROF_END(PROF_EVENTS);

    PROF_BEGIN(PROF_NET);
    Net_Poll();
    PROF_END(PROF_NET);
    PROF_BEGIN(PROF_INPUT);
    /* key edges here, and not just once a frame */
    if (!gSuspended && !gDeskOpen) Input_Poll();
    PROF_END(PROF_INPUT);
    UpdateCursor();
}

/* The picture, unless a desk accessory lies over it. */
static void DrawAll(void)
{
    static int covered = FALSE;

    if (gDeskOpen) {
        SystemTask();
        covered = TRUE;
        return;
    }
    if (covered) Screens_Redraw();
    covered = FALSE;
    Screens_Draw();
}

/* Frames a second, for F in development builds. */
static void CountFrames(long now)
{
    static short frames = 0;
    static long since = 0;

    frames++;
    if ((unsigned long)now - (unsigned long)since >= 60) {
        gGame.fpsValue = frames;
        frames = 0;
        since = now;
    }
    if (gGame.showFPS) Renderer_DrawFPS(gGame.fpsValue);
}

/* Memory that can be had, purgeable blocks included, now and then in play. */
static void CheckHeap(void)
{
    long total, contig;

    if (gGame.currentScreen != SCREEN_GAME) return;
    gGame.heapCheckTimer += gGame.deltaTicks;
    if (gGame.heapCheckTimer < HEAP_CHECK_INTERVAL_TICKS) return;
    gGame.heapCheckTimer = 0;
    PurgeSpace(&total, &contig);
    LogHeapZone(total);
    if (total < LOW_HEAP_WARNING_BYTES)
        CLOG_WARN("Low heap during gameplay: %ld bytes obtainable "
                  "(contig %ld)", total, contig);
}

/* One step of the game and its picture. */
static void Frame(long now)
{
    static int shown = -1;      /* the screen GkFull_Keep last saw to */
#ifdef BT_SHOTS
    int done;

    if (Shot_Frame(&done)) {
        Input_ConsumeFrame();
        return;
    }
#endif

#ifndef CLOG_STRIP
    /* development builds only: F is not a player's key */
    if (Input_WasKeyPressed(KEY_F)) gGame.showFPS = !gGame.showFPS;
#endif
    BarForArrow();
    Screens_SoundKeys();
    PROF_BEGIN(PROF_UPDATE);
    Screens_Update();
    if ((int)gGame.currentScreen != shown) {
        shown = gGame.currentScreen;
        GkFull_Keep();
    }
    PROF_END(PROF_UPDATE);
    PROF_BEGIN(PROF_DRAW);
    DrawAll();
    PROF_END(PROF_DRAW);
    PROF_FRAME();
    CountFrames(now);
    CheckHeap();
    Input_ConsumeFrame();
}

/* Everything is polled at every pass; a frame is due every FRAME_TICKS.
 * Source: Black Art (1996) Ch. 8, Tricks of the Gurus (1995). */
static void MainLoop(void)
{
    gLastFrame = TickCount();
    WatchMenus();
    while (!gQuitting) {
        Poll();
        if (FrameDue()) Frame(gLastFrame);
    }
    UpdateCursor();     /* quitting: the arrow comes back */
}

/*
 * InitGameState -- Zero out the global game state
 */
static void InitGameState(void)
{
    gGame.currentScreen = SCREEN_LOADING;
    gGame.deltaTicks = FRAME_TICKS;
    gGame.showFPS = FALSE;
    gGame.fpsValue = 0;
    gGame.heapCheckTimer = 0;
}

unsigned long App_Hour(void)
{
    unsigned long secs;

    GetDateTime(&secs);
    return secs / 3600;
}

long App_Ticks(void)
{
    return (long)TickCount();
}

char App_KeyLetter(int code)
{
    static char letter[KEY_SIGNS];  /* 1: asked, and it said nothing of use */
    static Handle layout;
    unsigned long state = 0;
    long said;
    char c;

    if (letter[code]) return (char)(letter[code] == 1 ? 0 : letter[code]);
    letter[code] = 1;
    if (layout == NULL)
        layout = GetResource('KCHR', (short)GetScriptVariable(
            (short)GetScriptManagerVariable(smKeyScript), smScriptKeys));
    if (layout == NULL) return 0;
    LoadResource(layout);
    if (*layout == NULL) return 0;
    HLock(layout);
    said = KeyTranslate(*layout, (unsigned short)code, &state);
    HUnlock(layout);
    c = (char)(said & 0xFF);
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c > ' ' && c != 127) letter[code] = c;  /* no accents: char has a sign */
    return (char)(letter[code] == 1 ? 0 : letter[code]);
}

const char *App_Autoplay(void)
{
#ifdef BT_AUTOPLAY_TEXT
    return BT_AUTOPLAY_TEXT;
#else
    return NULL;    /* no environment on a classic Mac */
#endif
}

void App_LogRoom(const char *after)
{
#ifdef BT_AUTOPLAY_TEXT
    CLOG_INFO("ROOM after=%s free=%ld block=%ld", after, FreeMem(), MaxBlock());
#else
    (void)after;
#endif
}

#define CHOICES_NAME ((ConstStr255Param)"\pFuseBots Prefs")

/* Beside the application, where the log goes. */
int App_ReadOldChoices(unsigned char *bytes, int len)
{
    short ref;
    long n = len;
    OSErr err;

    if (FSOpen(CHOICES_NAME, 0, &ref) != noErr) return 0;
    err = FSRead(ref, &n, bytes);
    FSClose(ref);
    return err == noErr || err == eofErr ? (int)n : 0;
}

void App_DropOldChoices(void)
{
    (void)FSDelete(CHOICES_NAME, 0);
}

/* ---- Leaving ---- */

/* What must not outlive the program, each safe to call twice: at Quit, and by
 * gk_leave.h whichever way it ends else. Under MultiFinder and System 7 the game
 * can be started again after a bomb in the middle of a sound (tried on an
 * emulated SE); under the Finder alone a Mac starts anew then. */
static void LetGo(void)
{
    LMSetMenuHook(NULL);
    /* The network first: no MacTCP or Open Transport completion may come for
     * the buffers freed below. PT_Shutdown tells each linked machine that we
     * leave and waits for none to answer, so two machines quitting together
     * cannot wait on each other. */
    Net_Shutdown();
    /* On a Mac SE the sound driver's interrupt reads our samples, with our
     * code (sound_mac.c): the Finder loaded over them bombs. */
    Sound_Shutdown();
    /* turns QuickDraw to the window before the GWorlds go: Sex, Lies & Video
     * Games (1996) p.104 */
    Renderer_Shutdown();
    if (gGame.window != NULL) DisposeWindow(gGame.window);
    if (gBackdrop != NULL) DisposeWindow(gBackdrop);
    gGame.window = gBackdrop = NULL;
    GkFull_Leave();
}

/* White, in the middle of the black window. */
static void SayAt(short y, ConstStr255Param words)
{
    MoveTo((short)((gGame.winWidth - StringWidth(words)) / 2), y);
    DrawString(words);
}

/* The art takes seconds to come in on a slow Mac: say so at once, and why a
 * colour Mac has the black and white game. */
static void SayLoading(void)
{
    SetCursor(*GetCursor(watchCursor));
    SetPort((WindowPtr)gGame.window);
    PaintRect(&((WindowPtr)gGame.window)->portRect);
    TextFont(0);
    TextSize(12);
    TextMode(srcBic);       /* white on the black */
    SayAt((short)(gGame.winHeight / 2),
          (ConstStr255Param)"\pFuseBots is loading\xC9");
    if (gLacksQuickDraw)
        SayAt((short)(gGame.winHeight / 2 + 24), (ConstStr255Param)
              "\pFor colour, this Mac needs 32-Bit QuickDraw or System 7.");
    TextMode(srcOr);
}

/* 640 x 480 if the monitor can, and no menu bar. Before the first window. */
static void TakeScreen(void)
{
    switch (GkFull_Enter()) {
    case GK_FULL_SWITCHED: CLOG_INFO("Screen: switched to 640 x 480"); break;
    case GK_FULL_NONE: CLOG_INFO("Screen: no 640 x 480 to switch to"); break;
    case GK_FULL_FAILED: CLOG_WARN("Screen: the switch to 640 x 480 failed");
    }
}

/* The log beside the application. */
static void OpenLog(void)
{
#ifndef CLOG_STRIP
    clog_set_file(GAME_NAME " Log");
    /* Warnings and errors go to disk at once so they survive a crash.
     * The Mac SE logs nothing below a warning: one File Manager write per
     * line is far too slow there. */
    clog_set_flush(CLOG_FLUSH_ERRORS);
#ifdef BT_AUTOPLAY_TEXT
    clog_init(GAME_NAME, CLOG_LVL_INFO);    /* the log is the result */
#else
    clog_init(GAME_NAME, gGame.isMacSE ? CLOG_LVL_WARN : CLOG_LVL_DBG);
#endif
#endif
    CLOG_INFO("FuseBots starting");
}

/* The field's size makes the window's, and the buffers'. */
static void Measure(void)
{
    TileMap_Init();
    gGame.playWidth = TileMap_GetCols() * gGame.tileSize;
    gGame.playHeight = TileMap_GetRows() * gGame.tileSize;
    /* the 1-bit panel is narrower than five tiles: field + panel = 512 */
    gGame.winWidth = gGame.isMacSE ? ART_SE_WIN_W
                     : (short)(gGame.playWidth
                               + ART_PANEL_TILES * gGame.tileSize);
    gGame.winHeight = gGame.playHeight;
}

static void StartSession(void)
{
#if defined(BT_PROFILE) && !defined(BT_MATCH_STATS)
    /* the benchmark is offline, and the same on every machine */
    Session_Init(0, GAME_NAME, 0, BENCH_SEED);
#else
    Net_Init(GAME_NAME);
#endif
}

/* What is left once everything is in. */
static void LogHeap(void)
{
    long total, contig;

    PurgeSpace(&total, &contig);
    LogHeapZone(total);
    CLOG_WARN("Heap after init: %ld bytes obtainable (contig %ld)",
              total, contig);
    if (total < LOW_HEAP_WARNING_BYTES)
        CLOG_WARN("Low heap warning: %ld bytes obtainable (threshold: %ld)",
                  total, (long)LOW_HEAP_WARNING_BYTES);
}

/* ---- Entry Point ---- */
int main(void)
{
    InitToolbox();
#ifdef __m68k__
    if (TooSmall()) return 0;
#endif
    DetectMachine();
    GkLeave_Do(LetGo);
    OpenLog();
    Measure();

    SetupMenus();
    if (!gGame.isMacSE) TakeScreen();   /* the SE's picture fits below the bar */
    CreateGameWindow();
    SayLoading();
    InitGameState();

    Input_Init();
    Renderer_Init(gGame.window);
    Sound_Init();
    StartSession();
    Screens_Init();
    InitCursor();
    LogHeap();

    CLOG_INFO("Entering main loop");
    MainLoop();

    CLOG_WARN("Shutting down");     /* on the SE too: tools/play-se.sh asks */
    Screens_KeepChoices();
    LetGo();

#ifndef CLOG_STRIP
    clog_shutdown();
#endif
    PROF_FINISH();

    ExitToShell();
    return 0; /* not reached */
}
