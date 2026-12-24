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
#include "fullscreen.h"
#include "tilemap.h"
#include "input.h"
#include "net.h"
#include "sound.h"
#include "artdefs.h"
#include "bt_profile.h"
#ifdef BT_PROFILE
#include "core.h"
#endif
#include <clog.h>
#ifndef BT_CARBON
#include <Gestalt.h>
#ifdef BT_PROFILE
#include <Patches.h>
#include <Timer.h>
#endif
#endif

/* The single global game state */
GameState gGame;

/* ---- Local state ---- */
static int      gQuitting = FALSE;
static int      gSuspended = FALSE;     /* another application is in front */
static int      gSoundBeforeSuspend = TRUE;
#ifndef BT_CARBON
static WindowPtr gBackdrop = NULL;      /* black surround of a plain window */
#endif

/*
 * Game_RequestQuit -- Set the quit flag so the main loop exits cleanly.
 *
 * All quit paths MUST go through this instead of calling ExitToShell()
 * directly, so the shutdown sequence in main() runs (Net_Shutdown,
 * Renderer_Shutdown port redirection, DisposeWindow, clog_shutdown).
 * Source: Macintosh Game Programming Techniques (1996) Ch. 4 — global
 * quit flag pattern: while (!bQuitting) ... then CleanupDesertTrek().
 */
void Game_RequestQuit(void)
{
    gQuitting = TRUE;
}

static long     gLastFrameTick = 0;
static short    gFPSFrameCount = 0;
static long     gFPSLastTick = 0;

#ifdef BT_PROFILE
/* The timing build's clock (bt_profile.h): microseconds where the trap
 * exists, else ticks scaled to the same unit. */
unsigned long Prof_Clock(void)
{
    UnsignedWide now;
#ifndef BT_CARBON
    static int checked = 0;

    if (checked == 0) {
        checked = NGetTrapAddress(0xA193, OSTrap)
                  != NGetTrapAddress(0xA89F, ToolTrap) ? 1 : -1;
    }
    if (checked < 0) return (unsigned long)TickCount() * 16626UL;
#endif
    Microseconds(&now);
    return now.lo;
}
#endif /* BT_PROFILE */

/*
 * InitToolbox -- Initialize all Mac Toolbox managers
 *
 * MaxApplZone + MoreMasters MUST come first (CLAUDE.md gotcha).
 * Source: Tricks of the Mac Game Programming Gurus (1995) p.12,
 *         Black Art (1996) Ch. 2.
 */
static void InitToolbox(void)
{
#ifdef BT_CARBON
    /* Carbon on OS X: the Toolbox is already initialized by the time main()
     * runs — no InitGraf/InitWindows/qd globals. Just transform this plain
     * Mach-O into a foreground UI process so it can own windows and the
     * menu bar (011-macosx-sdl2). */
    ProcessSerialNumber psn;
    psn.highLongOfPSN = 0;
    psn.lowLongOfPSN = kCurrentProcess;
    TransformProcessType(&psn, kProcessTransformToForegroundApplication);
    SetFrontProcess(&psn);
#else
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
#endif
}

/*
 * BT_GetScreenBounds -- Main-screen bounds, portably.
 *
 * Classic: qd.screenBits.bounds. Carbon: qd globals are gone, so read the
 * screen BitMap via the accessor (011-macosx-sdl2).
 */
static void BT_GetScreenBounds(Rect *out)
{
#ifdef BT_CARBON
    BitMap sb;
    GetQDGlobalsScreenBits(&sb);
    *out = sb.bounds;
#else
    /* the device knows its size after a change of resolution */
    *out = gGame.isMacSE ? qd.screenBits.bounds
                         : (**GetMainDevice()).gdRect;
#endif
}

#ifdef BT_CARBON
/*
 * BT_OpenBundleResources -- Add the app bundle's PICT resources to the
 * Resource Manager chain (011-macosx-sdl2).
 *
 * A Mach-O app has no resource fork, so GetPicture() finds nothing and the
 * renderer falls back to colored shapes. We ship the classic PICTs as a
 * data-fork resource file at
 * Contents/Resources/FuseBots.rsrc (built by Rez in tools/build-macosx.sh)
 * and open it here, before Renderer_Init loads the sheets. Missing or
 * unopenable resources are non-fatal — the fallback path still works
 * (Constitution VI). Run either as the .app or as the inner binary; CFBundle
 * locates the enclosing bundle from the executable path.
 */
static void BT_OpenBundleResources(void)
{
    CFBundleRef bundle;
    CFURLRef    url;
    FSRef       ref;

    bundle = CFBundleGetMainBundle();
    if (bundle == NULL) { CLOG_WARN("No main bundle; PICT resources skipped"); return; }

    url = CFBundleCopyResourceURL(bundle, CFSTR("FuseBots"), CFSTR("rsrc"), NULL);
    if (url == NULL) { CLOG_WARN("FuseBots.rsrc not in bundle; using fallback graphics"); return; }

    if (CFURLGetFSRef(url, &ref)) {
        HFSUniStr255    dataForkName;
        ResFileRefNum   refNum;
        OSErr           err;

        FSGetDataForkName(&dataForkName);
        err = FSOpenResourceFile(&ref, dataForkName.length, dataForkName.unicode,
                                 fsRdPerm, &refNum);
        if (err != noErr) {
            CLOG_WARN("FSOpenResourceFile(FuseBots.rsrc) failed: %d", (int)err);
        } else {
            CLOG_INFO("Opened bundle PICT resources (refNum %d)", (int)refNum);
        }
    }
    CFRelease(url);
}
#endif

/*
 * SetupMenus -- Apple menu + File menu with Quit
 *
 * Source: Macintosh Game Programming Techniques (1996) Ch. 4.
 */
static void SetupMenus(void)
{
    MenuHandle appleMenu, fileMenu;

    appleMenu = NewMenu(rMenuApple, (ConstStr255Param)"\p\x14");
    AppendResMenu(appleMenu, 'DRVR');
    InsertMenu(appleMenu, 0);

    fileMenu = NewMenu(rMenuFile, (ConstStr255Param)"\pFile");
    AppendMenu(fileMenu, (ConstStr255Param)"\pQuit/Q");
    InsertMenu(fileMenu, 0);

    DrawMenuBar();
}

/*
 * DetectMachine -- choose the drawing tier.
 *
 * The 32 px colour tier needs GWorlds (32-Bit QuickDraw, asked of Gestalt),
 * a 640 x 480 screen and more than black and white on it at launch. Anything
 * else (Mac SE, a 512-wide screen, a screen set to 1-bit) gets the 24 px
 * 1-bit tier, which uses original QuickDraw only.
 */
static void DetectMachine(void)
{
#ifdef BT_CARBON
    gGame.isMacSE = FALSE;
#else
    long qdVersion = 0;
    Rect screenRect;

    gGame.isMacSE = TRUE;       /* until shown otherwise */
    BT_GetScreenBounds(&screenRect);
    if (Gestalt(gestaltQuickdrawVersion, &qdVersion) == noErr
        && qdVersion >= gestalt32BitQD
        && screenRect.right - screenRect.left >= 640
        && screenRect.bottom - screenRect.top >= 480
        && (**(**GetMainDevice()).gdPMap).pixelSize > 1) {
        gGame.isMacSE = FALSE;
    }
#endif
    gGame.tileSize = gGame.isMacSE ? TILE_SIZE_SMALL : TILE_SIZE_LARGE;
    /* playWidth/playHeight set after TileMap_Init (dynamic grid dims) */
}

#ifndef BT_CARBON
/*
 * The game is a plain box with no title bar. Where the screen is bigger than
 * that, a black window behind it hides the desktop: all of it in colour, where
 * the menu bar is hidden (fullscreen.c), and what is below the menu bar on the
 * 1-bit tier, a few rows on a Mac SE.
 */
static void CreateBackdrop(const Rect *screen)
{
    Rect r;

    SetRect(&r, screen->left,
            (short)(screen->top + (gGame.isMacSE ? 20 : 0)),
            screen->right, screen->bottom);
    gBackdrop = NewWindow(0L, &r, (ConstStr255Param)"\p", TRUE, plainDBox,
                          (WindowPtr)-1L, FALSE, 0L);
}

static void PaintBackdrop(void)
{
    GrafPtr save;

    GetPort(&save);
    BT_SetWindowPort(gBackdrop);
    ForeColor(blackColor);
    PaintRect(&(((GrafPtr)gBackdrop)->portRect));
    SetPort(save);
}

#endif

/* Full screen on the classic Mac OS, so no title bar; Carbon keeps one. */
#ifdef BT_CARBON
#define kWindowProc noGrowDocProc
#else
#define kWindowProc plainDBox
#endif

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
#ifndef BT_CARBON
        winTop = (screenH - gGame.winHeight) / 2;   /* the menu bar is away */
#else
        winTop = (screenH - gGame.winHeight) / 2 + 20; /* menu bar offset */
        if (winTop < 39) winTop = 39;           /* menu bar and title bar */
        if (winTop + gGame.winHeight > screenH) {
            winTop = screenH - gGame.winHeight;
        }
#endif
    }

    SetRect(&bounds, winLeft, winTop,
            winLeft + gGame.winWidth, winTop + gGame.winHeight);

#ifndef BT_CARBON
    if (screenW > gGame.winWidth || screenH - 20 > gGame.winHeight) {
        CreateBackdrop(&screenRect);
    }
    if (gGame.isMacSE) {
        /* Mac SE: no Color QuickDraw, use NewWindow */
        gGame.window = NewWindow(
            0L, &bounds, (ConstStr255Param)"\pFuseBots", TRUE,
            plainDBox, (WindowPtr)-1L, FALSE, 0L);
    } else
#endif
    {
        gGame.window = (WindowPtr)NewCWindow(
            0L, &bounds, (ConstStr255Param)"\pFuseBots", TRUE,
            kWindowProc, (WindowPtr)-1L, FALSE, 0L);
    }

    if (gGame.window == NULL) {
        CLOG_ERR("Failed to create game window");
        Fullscreen_Leave();
        SysBeep(30);
        ExitToShell();
    }

    BT_SetWindowPort(gGame.window);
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

/*
 * SetSuspended -- another application came to the front, or went away.
 * The network keeps running; keys are not read and sound stops.
 */
static void SetSuspended(int suspended)
{
    if (suspended == gSuspended) return;
    gSuspended = suspended;
    Fullscreen_ShowMenuBar(suspended);
    Input_Init();       /* forget held keys: their release will not be seen */
    if (suspended) {
        gSoundBeforeSuspend = Sound_IsEnabled();
        Sound_SetEnabled(FALSE);
    } else {
        Sound_SetEnabled(gSoundBeforeSuspend);
    }
}

/* Zone size and use. Carbon has no application zone to measure. */
static void LogHeapZone(long obtainable)
{
#ifndef BT_CARBON
    long size = (long)(GetApplLimit() - (Ptr)ApplicationZone());

    CLOG_WARN("Heap zone: %ld bytes, %ld in use", size, size - obtainable);
    (void)size;     /* unused when logging is off */
#endif
    (void)obtainable;
}

#define STALE_KEY_TICKS 20    /* a tap older than this is let go */

static void HandleKey(const EventRecord *event)
{
    if (event->modifiers & cmdKey) {
        HandleMenuChoice(MenuKey((char)(event->message & charCodeMask)));
    } else if (event->what == keyDown &&
               TickCount() - event->when < STALE_KEY_TICKS) {
        Input_KeyDown((unsigned char)((event->message & keyCodeMask) >> 8));
    }
}

/* A click in the game's window, in its own pixels. */
static void Click(Point where)
{
    GrafPtr old;

    GetPort(&old);
    BT_SetWindowPort(gGame.window);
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
        case inDrag:
            {
                Rect dragBounds;
                BT_GetScreenBounds(&dragBounds);
                DragWindow(whichWindow, event->where, &dragBounds);
            }
            break;
        case inContent:
#ifndef BT_CARBON
            /* a click on the black surround must not cover the game */
            if (whichWindow == gBackdrop) break;
#endif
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
        BeginUpdate(whichWindow);
#ifndef BT_CARBON
        if (whichWindow == gBackdrop) {
            PaintBackdrop();
        } else
#endif
        {
            Renderer_BlitToWindow();    /* the whole window */
        }
        EndUpdate(whichWindow);
        break;

    case osEvt:
        if (((event->message >> 24) & 0xFF) == suspendResumeMessage) {
            SetSuspended((event->message & resumeFlag) == 0);
        }
        break;
    }
}

#define ROUND_EVENT_TICKS 30    /* WaitNextEvent during a round */

#ifndef BT_CARBON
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
#endif

/*
 * Every WaitNextEvent hands time to other programs: some 20 ms a pass on a real
 * SE under MultiFinder, 12 on a Performa 6200. In a round the keys come from GetKeys(), so the
 * queue is only looked at twice a second, and then emptied, which is soon
 * enough for update and suspend events, or at once when a key press waits. Auto-key events are left out:
 * a held key would never let the queue run dry.
 */
static void PumpEvents(long sleep)
{
    EventRecord event;
#ifndef BT_CARBON
    static long lastLook;
    short n;

    if (gGame.currentScreen == SCREEN_GAME && !gSuspended) {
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
        return;
    }
#endif
    if (WaitNextEvent(everyEvent, &event, sleep, NULL)) HandleEvent(&event);
}

/*
 * MainLoop -- WaitNextEvent + fixed-rate game update
 *
 * Source: Black Art (1996) Ch. 8, Tricks of the Gurus (1995).
 * WaitNextEvent(sleep=0) so we never yield CPU.
 * GetKeys() for input, PT_Poll() for networking, every iteration.
 */
static void MainLoop(void)
{
    int shown = -1;     /* the screen Fullscreen_Keep last saw to */
    long currentTick;
    long elapsed;
    /* WaitNextEvent sleep. KI-007: on OS X the loop runs on a preemptive
     * kernel, so a sleep=0 WaitNextEvent pins a CPU core (the G5's fans
     * spin up). Yield ~1 tick per iteration there: a frame is a tick at
     * the least, deltaTicks absorbs the jitter, and Net_Poll still runs
     * ~60x/sec, ample for this game. The Classic Macs keep
     * sleep=0 (Constitution VII): those CPUs have nothing to yield to and
     * need every cycle. */
#ifdef BT_CARBON
    const long kEventSleep = 1L;
#else
    const long kEventSleep = EVENT_TICKS;
#endif

    gLastFrameTick = TickCount();

    while (!gQuitting) {
        PROF_BEGIN(PROF_EVENTS);
        PumpEvents(kEventSleep);
        PROF_END(PROF_EVENTS);

        PROF_BEGIN(PROF_NET);
        Net_Poll();
        PROF_END(PROF_NET);
        PROF_BEGIN(PROF_INPUT);
        if (!gSuspended) {
            Input_Poll();  /* key edges every iteration, not just per frame */
        }
        Sound_Idle();
        PROF_END(PROF_INPUT);
        UpdateCursor();

        currentTick = TickCount();
        if (currentTick - gLastFrameTick >= FRAME_TICKS) {
            elapsed = currentTick - gLastFrameTick;
            if (elapsed > 30) elapsed = 30; /* half a second: the rules slice it */
            gGame.deltaTicks = (short)elapsed;
            gLastFrameTick = currentTick;

#ifndef CLOG_STRIP
            /* development builds only: F is not a player's key */
            if (Input_WasKeyPressed(KEY_F)) {
                gGame.showFPS = !gGame.showFPS;
            }
#endif

            Screens_SoundKeys();

            PROF_BEGIN(PROF_UPDATE);
            Screens_Update();
            if ((int)gGame.currentScreen != shown) {
                shown = gGame.currentScreen;
                Fullscreen_Keep();
            }
            PROF_END(PROF_UPDATE);
            PROF_BEGIN(PROF_DRAW);
            Screens_Draw();
            PROF_END(PROF_DRAW);
            PROF_FRAME();

            /* FPS counting: update every second (60 ticks) */
            gFPSFrameCount++;
            if (currentTick - gFPSLastTick >= 60) {
                gGame.fpsValue = gFPSFrameCount;
                gFPSFrameCount = 0;
                gFPSLastTick = currentTick;
            }

            /* Draw FPS overlay directly on window */
            if (gGame.showFPS) {
                Renderer_DrawFPS(gGame.fpsValue);
            }

            /* Periodic heap check during gameplay (005).
             * Use PurgeSpace instead of FreeMem (008 FR-007): PurgeSpace
             * reports obtainable memory including purgeable blocks, matching
             * Inside Macintosh IV semantics. FreeMem under-counts. */
            if (gGame.currentScreen == SCREEN_GAME) {
                gGame.heapCheckTimer += gGame.deltaTicks;
                if (gGame.heapCheckTimer >= HEAP_CHECK_INTERVAL_TICKS) {
                    long total, contig;
                    gGame.heapCheckTimer = 0;
                    PurgeSpace(&total, &contig);
        LogHeapZone(total);
                    if (total < LOW_HEAP_WARNING_BYTES) {
                        CLOG_WARN("Low heap during gameplay: %ld bytes "
                                  "obtainable (contig %ld)",
                                  total, contig);
                    }
                }
            }

            Input_ConsumeFrame();  /* clear accumulated edges after frame */
        }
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

long App_Ticks(void)
{
    return (long)TickCount();
}

const char *App_Autoplay(void)
{
#ifdef BT_AUTOPLAY_TEXT
    return BT_AUTOPLAY_TEXT;
#else
    return NULL;    /* no environment on a classic Mac */
#endif
}

#define CHOICES_NAME ((ConstStr255Param)"\pFuseBots Prefs")

/* Beside the application, where the log goes. */
static OSErr OpenChoices(short *ref)
{
#ifdef BT_CARBON
    OSErr err = HCreate(0, 0, CHOICES_NAME, 'FBot', 'pref');

    if (err != noErr && err != dupFNErr) return err;
    return HOpenDF(0, 0, CHOICES_NAME, fsRdWrPerm, ref);
#else
    OSErr err = Create(CHOICES_NAME, 0, 'FBot', 'pref');

    if (err != noErr && err != dupFNErr) return err;
    return FSOpen(CHOICES_NAME, 0, ref);
#endif
}

int App_ReadChoices(unsigned char *bytes, int len)
{
    short ref;
    long n = len;
    OSErr err;

    if (OpenChoices(&ref) != noErr) return 0;
    err = FSRead(ref, &n, bytes);
    FSClose(ref);
    return err == noErr || err == eofErr ? (int)n : 0;
}

void App_WriteChoices(const unsigned char *bytes, int len)
{
    short ref;
    long n = len;

    if (OpenChoices(&ref) != noErr) return;
    FSWrite(ref, &n, bytes);
    FSClose(ref);
    FlushVol(NULL, 0);
}

/* ---- Entry Point ---- */
int main(void)
{
    InitToolbox();
    DetectMachine();

#ifndef CLOG_STRIP
    clog_set_file("FuseBots Log");
    /* Warnings and errors go to disk at once so they survive a crash.
     * The Mac SE logs nothing below a warning: one File Manager write per
     * line is far too slow there. */
    clog_set_flush(CLOG_FLUSH_ERRORS);
#ifdef BT_AUTOPLAY_TEXT
    clog_init("FuseBots", CLOG_LVL_INFO);   /* the log is the result */
#else
    clog_init("FuseBots", gGame.isMacSE ? CLOG_LVL_WARN : CLOG_LVL_DBG);
#endif
#endif

    CLOG_INFO("FuseBots starting");

#ifdef BT_CARBON
    /* OS X: pull PICT resources out of the app bundle into the resource
     * chain before anything loads pictures (011-macosx-sdl2). */
    BT_OpenBundleResources();
#endif

    /* Load tilemap early so dimensions are known for window/buffer sizing */
    TileMap_Init();

    /* Update play dimensions from loaded tilemap (T027/T030) */
    gGame.playWidth = TileMap_GetCols() * gGame.tileSize;
    gGame.playHeight = TileMap_GetRows() * gGame.tileSize;
    /* the 1-bit panel is narrower than five tiles: field + panel = 512 */
    gGame.winWidth = gGame.isMacSE ? ART_SE_WIN_W
                     : (short)(gGame.playWidth
                               + ART_PANEL_TILES * gGame.tileSize);
    gGame.winHeight = gGame.playHeight;

    SetupMenus();
    Fullscreen_Enter(!gGame.isMacSE);
    CreateGameWindow();
    InitGameState();

    Input_Init();
    Renderer_Init(gGame.window);
    Sound_Init();
#if defined(BT_PROFILE) && !defined(BT_MATCH_STATS)
    /* the benchmark is offline, and the same on every machine */
    Session_Init(0, "FuseBots", 0, BENCH_SEED);
#else
    Net_Init("FuseBots");
#endif

    Screens_Init();

    /* Memory budget check (T038; 008 FR-007: PurgeSpace over FreeMem) */
    {
        long total, contig;
        PurgeSpace(&total, &contig);
        LogHeapZone(total);
        CLOG_WARN("Heap after init: %ld bytes obtainable (contig %ld)",
                  total, contig);
        if (total < LOW_HEAP_WARNING_BYTES) {
            CLOG_WARN("Low heap warning: %ld bytes obtainable "
                      "(threshold: %ld)",
                      total, (long)LOW_HEAP_WARNING_BYTES);
        }
    }

    CLOG_INFO("Entering main loop");
    MainLoop();

    CLOG_INFO("Shutting down");

    /* Shut down networking first: clears the clog UDP sink and tears
     * down MacTCP/OT streams before we free GWorlds and the window.
     * Prevents async MacTCP completions from referencing freed buffers
     * after ExitToShell reclaims the app heap.
     *
     * No goodbye is sent to the peers first: PT_Shutdown drops the
     * connections abortively, so two machines quitting together cannot
     * wait on each other. */
    Screens_KeepChoices();
    Net_Shutdown();

    Sound_Shutdown();

    /* Renderer_Shutdown redirects QuickDraw to the window before
     * disposing GWorlds — required per Sex, Lies & Video Games (1996)
     * p.104 to avoid leaving stale Font Manager references in the
     * System heap (Bus Error in Finder's StdText after exit). */
    Renderer_Shutdown();

    if (gGame.window) {
        DisposeWindow(gGame.window);
        gGame.window = NULL;
    }
#ifndef BT_CARBON
    if (gBackdrop != NULL) DisposeWindow(gBackdrop);
#endif
    Fullscreen_Leave();

#ifndef CLOG_STRIP
    clog_shutdown();
#endif
    PROF_FINISH();

    ExitToShell();
    return 0; /* not reached */
}
