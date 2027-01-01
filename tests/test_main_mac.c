/* The classic Macs' main.c, whole, over GameKit's pretended Toolbox: which game
 * a Mac gets, switching to another program and back, a desk accessory, a menu
 * held down, and that every way out leaves the Mac as it was. */
#include "game.h"
#include "core.h"
#include "test_util.h"
#undef CHECK
#define CHECK(cond) CHECK_MSG(cond, #cond)
#define CHECK_MSG(cond, msg) CHECK_EQ(!!(cond), 1, msg)
#include <gk_full.h>
#include <gk_leave.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* ---- The Mac ---- */

typedef struct {
    int quickDraw;              /* as Gestalt says; 0: none */
    short wide, high, bits;
    int noWindow;
} Machine;

static const Machine *sMac;
#define HAS_TRAP(trap) 0
#define GESTALT(what) \
    ((what) == gestaltQuickdrawVersion ? sMac->quickDraw : 0L)
#include "exit.h"

QDGlobals qd;
static struct Window sWindow[2];        /* the black one behind, and the game */
static Rect sPlace[2];                  /* where they stand */
static int sWindows;
static GrafPtr sPort;
static jmp_buf sGone;                   /* to the end of a scene */
static char sMenus[100];
static struct Window sDesk;             /* a desk accessory's */
static WindowPtr sFront;
static long sNow = 1000;
static int sHidden;                     /* the arrow */
static MenuHookUPP sHook;
static ModalFilterUPP sFilter;
static char sSaid[200];                 /* on the loading screen */
static short sPointer = 200;            /* how far down it is */

/* What the game has open, and what it did */
static int sNet, sSound, sDrawing, sFull, sBar = 1;
static char sClosed[8];
static struct {
    int polls, keys, held, drawn, redrawn, away, sound, input, kept, updates;
    int beeps, systemTasks, repainted, dark, black;
} sDid;

unsigned long TickCount(void) { return (unsigned long)sNow; }

GDHandle GetMainDevice(void)
{
    static PixMap map;
    static PixMapHandle maps;
    static PixMap *mapAt;
    static GDevice device;
    static GDevice *at = &device;

    CHECK(sMac->quickDraw >= gestalt8BitQD);    /* a black and white Mac has none */
    mapAt = &map;
    maps = &mapAt;
    map.pixelSize = sMac->bits;
    device.gdPMap = maps;
    SetRect(&device.gdRect, 0, 0, sMac->wide, sMac->high);
    return &at;
}

void SetRect(Rect *r, short left, short top, short right, short bottom)
{
    r->left = left;
    r->top = top;
    r->right = right;
    r->bottom = bottom;
}

WindowPtr NewWindow(void *room, const Rect *r, ConstStr255Param title, Boolean seen,
                    short kind, WindowPtr behind, Boolean box, long refCon)
{
    WindowPtr w = &sWindow[sWindows];

    (void)room; (void)title; (void)behind; (void)refCon;
    CHECK(seen && kind == plainDBox && !box);
    if (sMac->noWindow) return NULL;
    CHECK(sWindows < 2);
    SetRect(&w->portRect, 0, 0, (short)(r->right - r->left), (short)(r->bottom - r->top));
    sPlace[sWindows] = *r;
    w->portBits.rowBytes = 8;           /* the kind of a program's own */
    sWindows++;
    return sFront = w;
}

WindowPtr NewCWindow(void *room, const Rect *r, ConstStr255Param title, Boolean seen,
                     short kind, WindowPtr behind, Boolean box, long refCon)
{
    CHECK(sMac->quickDraw >= gestalt32BitQD);
    return NewWindow(room, r, title, seen, kind, behind, box, refCon);
}

void DisposeWindow(WindowPtr w)
{
    CHECK(w == &sWindow[0] || w == &sWindow[1]);
    sWindows--;
    if (!strchr(sClosed, 'w')) strcat(sClosed, "w");
}

WindowPtr FrontWindow(void) { return sFront; }
void SelectWindow(WindowPtr w) { sFront = w; }
void DrawString(ConstStr255Param s)
{
    if (strlen(sSaid) + strlen((const char *)s) < sizeof(sSaid)) strcat(sSaid, (const char *)s);
}
void HideCursor(void) { sHidden++; }
void ShowCursor(void) { CHECK(sHidden > 0); sHidden--; }
void GetMouse(Point *p) { p->h = 100; p->v = sPointer; }
void SysBeep(short ticks) { (void)ticks; sDid.beeps++; }
void SystemTask(void) { sDid.systemTasks++; }
short GetMBarHeight(void) { return 20; }
void LMSetMenuHook(MenuHookUPP p) { sHook = p; }
MenuHookUPP NewMenuHookUPP(MenuHookUPP p) { return p; }
ModalFilterUPP NewModalFilterUPP(ModalFilterUPP f) { return f; }
void DisposeModalFilterUPP(ModalFilterUPP f) { (void)f; sFilter = NULL; }
void BeginUpdate(WindowPtr w) { (void)w; sDid.updates++; }
void EndUpdate(WindowPtr w) { (void)w; sDid.updates--; }
static char sZone[0x200000];            /* two megabytes */
Ptr GetApplLimit(void) { return sZone + sizeof(sZone); }
Ptr ApplicationZone(void) { return sZone; }
void PurgeSpace(long *total, long *contig) { *total = *contig = 0x100000; }
CursHandle GetCursor(short id)
{
    static const Cursor watch = { { 0 } };
    static const Cursor *at = &watch;

    CHECK(id == watchCursor);
    return &at;
}

#define NONE(call) void call { }
NONE(MaxApplZone(void)) NONE(MoreMasters(void)) NONE(InitGraf(void *port))
NONE(InitFonts(void)) NONE(FlushEvents(int which, int until)) NONE(InitWindows(void))
NONE(InitMenus(void)) NONE(TEInit(void)) NONE(InitDialogs(void *resume))
NONE(InitCursor(void)) NONE(SetCursor(const Cursor *c))
NONE(AppendResMenu(MenuHandle m, ResType type)) NONE(InsertMenu(MenuHandle m, short before))
NONE(DrawMenuBar(void)) NONE(ForeColor(long c))
NONE(TextFont(short f)) NONE(TextSize(short s)) NONE(TextMode(short m))
NONE(MoveTo(short h, short v)) NONE(GlobalToLocal(Point *p)) NONE(LocalToGlobal(Point *p))
NONE(SystemClick(const EventRecord *e, WindowPtr w))
NONE(GetDateTime(unsigned long *secs)) NONE(LoadResource(Handle h)) NONE(HLock(Handle h))
NONE(HUnlock(Handle h)) NONE(GetMenuItemText(MenuHandle m, short item, Str255 name))
void SetPort(GrafPtr w)
{
    if (!w && sExits) longjmp(sGone, 1);    /* as in Renderer_Init */
    sPort = w;
}
void GetPort(GrafPtr *w) { *w = sPort; }
void PaintRect(const Rect *r) { if (r == &sWindow[0].portRect) sDid.black++; }
void HiliteMenu(short id) { sDid.dark += id == 0; }
void AppendMenu(MenuHandle m, ConstStr255Param s) { strcat(sMenus, (const char *)s); }
MenuHandle NewMenu(short id, ConstStr255Param title) { (void)id; (void)title; return NULL; }
MenuHandle GetMenuHandle(short id) { (void)id; return NULL; }
short StringWidth(ConstStr255Param s) { return (short)(6 * strlen((const char *)s)); }
long GetScriptManagerVariable(short what) { (void)what; return 0; }
long GetScriptVariable(short script, short what) { (void)script; (void)what; return 0; }
long KeyTranslate(const void *l, unsigned short c, unsigned long *s) { (void)l; (void)c; (void)s; return 0; }
Handle GetResource(ResType type, short id) { (void)type; (void)id; return NULL; }
OSErr FSOpen(ConstStr255Param n, short v, short *f) { (void)n; (void)v; (void)f; return fnfErr; }
OSErr FSDelete(ConstStr255Param n, short v) { (void)n; (void)v; return fnfErr; }
OSErr FSRead(short f, long *n, void *p) { (void)f; (void)n; (void)p; return ioErr; }
OSErr FSClose(short f) { (void)f; return noErr; }

/* ---- The game ---- */

static Core sCore;
Core *gC = &sCore;
static int sFailing;            /* the art's loading gives up */

int  GkFull_Enter(void) { sFull = 1; sBar = 0; return GK_FULL_SWITCHED; }
void GkFull_Leave(void) { sFull = 0; sBar = 1; }
void GkFull_MenuBar(int show) { sBar = show || sMac->quickDraw < gestalt32BitQD; }
void GkFull_Keep(void) { }

static void Closes(int *what, const char *name)
{
    if (*what) strcat(sClosed, name);
    *what = 0;
}

void Net_Init(const char *name) { (void)name; sNet = 1; }
void Net_Shutdown(void) { Closes(&sNet, "n"); }
/* Every pass comes here: the time goes on, and a scene has an end. */
void Net_Poll(void)
{
    CHECK(sNet);
    sNow++;
    if (++sDid.polls < 5000) return;
    CHECK_EQ(sDid.polls, 0, "it hangs");
    longjmp(sGone, 1);
}

void Sound_Init(void) { sSound = 1; }
void Sound_Shutdown(void) { Closes(&sSound, "s"); }
void Sound_Suspend(int away) { sDid.sound = away; }
void Renderer_Init(void *window)
{
    if (sExits) longjmp(sGone, 1);      /* the pretended way out comes back */
    CHECK(window == gGame.window);
    sDrawing = 1;
    if (!sFailing) return;
    ExitToShell();
    longjmp(sGone, 1);
}
void Renderer_Shutdown(void) { CHECK(!sDrawing || sWindows); Closes(&sDrawing, "r"); }
void Renderer_BlitToWindow(void) { sDid.repainted++; }
void Renderer_DrawFPS(short fps) { (void)fps; }
void Input_Init(void) { sDid.input++; }
void Input_Poll(void) { sDid.keys++; }
void Input_ConsumeFrame(void) { }
static int sKey;                        /* the last handed on */
void Input_KeyDown(unsigned char code) { sKey = code; }
int  Input_WasKeyPressed(unsigned char code) { (void)code; return 0; }
void Screens_Init(void) { gGame.currentScreen = SCREEN_MENU; }
void Screens_Update(void) { }
void Screens_Draw(void) { sDid.drawn++; }
void Screens_Redraw(void) { sDid.redrawn++; }
void Screens_Held(void) { sDid.held++; }
void Screens_SoundKeys(void) { }
static short sClickX = -1;
void Screens_Click(short x, short y) { sClickX = x; (void)y; }
int  Screens_WantsPointer(void) { return gGame.currentScreen != SCREEN_GAME; }
void Screens_KeepChoices(void) { sDid.kept++; }
void Game_Away(void) { sDid.away++; }
void TileMap_Init(void) { }
short TileMap_GetCols(void) { return 15; }
short TileMap_GetRows(void) { return 13; }

/* ---- What happens, one after the other ---- */

static void (*sNext)(int step, EventRecord *e); /* a scene: e->what stays 0 for nothing */
static int sStep, sMask;
static EvQEl sWaiting;                  /* in the system's queue */
static QHdr sQueue;

QHdr *GetEvQHdr(void) { return &sQueue; }

/* One step of the scene every time that the game asks for an event; between
 * them a picture is due. */
Boolean WaitNextEvent(int mask, EventRecord *e, UInt32 sleep, void *region)
{
    (void)sleep; (void)region;
    memset(e, 0, sizeof(*e));
    sMask = mask;
    sNow += 6;
    (*sNext)(++sStep, e);
    return e->what != 0;
}

static void Suspends(EventRecord *e, int away)
{
    e->what = osEvt;
    e->message = (unsigned long)suspendResumeMessage << 24 | (away ? 0 : resumeFlag);
}

static void CommandKey(EventRecord *e, char c)
{
    e->what = keyDown;
    e->message = (unsigned char)c;
    e->modifiers = cmdKey;
}

long MenuKey(char c) { return c == 'q' ? (long)rMenuFile << 16 | 1 : 0; }

#define SECOND 10                       /* passes that make one */
static long sChoice;                    /* what the player picks in the menu */

/* He holds the button for a second. */
long MenuSelect(Point p)
{
    int i;

    (void)p;
    CHECK(sHook != NULL);
    for (i = 0; i < SECOND; i++) {
        sNow += 6;
        (*sHook)();
    }
    return sChoice;
}

short FindWindow(Point p, WindowPtr *w)
{
    *w = p.v < 20 ? NULL : &sWindow[p.h < 50 ? 0 : sWindows - 1];
    return p.v < 20 ? inMenuBar : inContent;
}

short OpenDeskAcc(ConstStr255Param name)
{
    (void)name;
    sDesk.portBits.rowBytes = -5;       /* its kind: below 0 */
    sFront = &sDesk;
    return -5;
}

/* The box stays for a second; then Return, which only the game's filter sees. */
short NoteAlert(short id, ModalFilterUPP f)
{
    EventRecord e;
    short item = 0;
    int i;

    CHECK(id == 129 && f != NULL);
    memset(&e, 0, sizeof(e));
    for (i = 0; i < SECOND; i++) {
        sNow += 6;
        CHECK(!(*f)(NULL, &e, &item));
    }
    e.what = keyDown;
    e.message = 'x';
    CHECK(!(*f)(NULL, &e, &item));
    e.message = '\r';
    CHECK((*f)(NULL, &e, &item) && item == ok);
    return item;
}

int Mac_Main(void);

/* Plays the scene on this Mac until the program has gone. */
static void Play(const Machine *mac, void (*scene)(int step, EventRecord *e))
{
    sMac = mac;
    sNext = scene;
    SetRect(&qd.screenBits.bounds, 0, 0, mac->wide, mac->high);
    if (setjmp(sGone) == 0) Mac_Main();
}

/* The Mac is as it was: the network goes first, for its completions write into
 * what is freed after it, and the windows last. */
static void LeftBehind(void)
{
    CHECK_EQ(sExits, 1, "out, and once");
    CHECK_MSG(!strcmp(sClosed, "nsrw"), sClosed);
    CHECK(!sNet && !sSound && !sDrawing && sWindows == 0);
    CHECK(!sFull && sBar);
    CHECK(sHook == NULL);
    CHECK(sTrap == &sExit);
}

/* ---- The scenes ---- */

static const Machine kSE = { 0, 512, 342, 1, 0 };
static const Machine kColour = { 0x230, 832, 624, 8, 0 };

static void Quits(int step, EventRecord *e)
{
    (void)step;
    CommandKey(e, 'q');
}

static void Scene_Quit(void)
{
    Play(&kColour, Quits);
    CHECK(!gGame.isMacSE && gGame.tileSize == 32);
    CHECK(strstr(sSaid, "loading") && !strstr(sSaid, "QuickDraw"));
    CHECK_EQ(sDid.kept, 1, "the choices are kept");
    CHECK_EQ(sHidden, 0, "the arrow is back");
    CHECK(sPlace[0].top == 0 && sPlace[0].right == 832);        /* all of it black */
    CHECK_EQ(sPlace[1].left, (832 - gGame.winWidth) / 2, "in the middle");
    CHECK_EQ(sPlace[1].top, (624 - gGame.winHeight) / 2, "of the height too");
    CHECK(sDid.black > 0);
    CHECK(strstr(sMenus, "About FuseBots") && strstr(sMenus, "Quit/Q"));
    LeftBehind();
}

static void Scene_SE(void)
{
    Play(&kSE, Quits);
    CHECK(gGame.isMacSE && gGame.tileSize == 24 && !strstr(sSaid, "QuickDraw"));
    CHECK_EQ(sPlace[1].top, 20 + (342 - 20 - gGame.winHeight) / 2, "below the menu bar");
    LeftBehind();
}

/* Colour, but without what the colour game is made with: he is told. */
static void Scene_OldColour(void)
{
    static const Machine kOld = { 0x100, 640, 480, 8, 0 };

    Play(&kOld, Quits);
    CHECK(gGame.isMacSE && strstr(sSaid, "needs 32-Bit QuickDraw or System 7"));
    LeftBehind();
}

/* A small screen, or one set to black and white, has the SE's game; nothing is
 * missing there. */
static void Scene_SmallScreen(void)
{
    static const Machine kSmall = { 0x230, 512, 384, 8, 0 };

    Play(&kSmall, Quits);
    CHECK(gGame.isMacSE && !strstr(sSaid, "QuickDraw"));
}

static void Scene_OneBit(void)
{
    static const Machine kOneBit = { 0x230, 640, 480, 1, 0 };

    Play(&kOneBit, Quits);
    CHECK(gGame.isMacSE && !strstr(sSaid, "QuickDraw"));
}

static void Scene_NoWindow(void)
{
    static const Machine kFull = { 0x230, 640, 480, 8, 1 };

    Play(&kFull, Quits);
    CHECK(sDid.beeps == 1 && sExits == 1 && !sFull && sBar);
}

/* Another program in front in the middle of a round, and back. */
static void Switches(int step, EventRecord *e)
{
    static int keys, polls, input;

    switch (step) {
    case 1: gGame.currentScreen = SCREEN_GAME; break;
    case 3:
        CHECK(sHidden == 1 && !sBar);   /* a round: neither arrow nor bar */
        input = sDid.input;
        Suspends(e, 1);
        break;
    case 5:
        CHECK(sBar && sHidden == 0);
        CHECK(sDid.sound == 1 && sDid.away == 1);
        CHECK(sDid.input == input + 1); /* held keys are let go */
        keys = sDid.keys;
        polls = sDid.polls;
        break;
    case 5 + SECOND:
        CHECK_EQ(sDid.keys, keys, "the other program's keys are not ours");
        CHECK(sDid.polls >= polls + SECOND);    /* but the others hear us */
        sPointer = 0;                   /* at his menu bar: ours does nothing */
        Suspends(e, 0);
        break;
    case 7 + SECOND:
        CHECK(!sBar && sHidden == 1);
        CHECK(sDid.sound == 0 && sDid.away == 1 && sDid.keys > keys);
        Suspends(e, 1);
        break;
    case 9 + SECOND: CommandKey(e, 'q'); break;
    default: break;
    }
}

static void Scene_Switch(void)
{
    Play(&kColour, Switches);
    CHECK_EQ(sHidden, 0, "the arrow is back");
    LeftBehind();
}

/* The menu bar comes with the arrow at the top, and goes with it. */
static void Points(int step, EventRecord *e)
{
    switch (step) {
    case 2: CHECK(!sBar); sPointer = 0; break;
    case 4: CHECK(sBar); sPointer = 15; break;
    case 6: CHECK(sBar); sPointer = 25; break;
    case 8: CHECK(!sBar); sPointer = 0; gGame.currentScreen = SCREEN_GAME; break;
    case 10: CHECK(!sBar); CommandKey(e, 'q'); break;
    default: break;
    }
}

static void Scene_Bar(void)
{
    Play(&kColour, Points);
    LeftBehind();
}

/* A desk accessory on an SE: the game holds still, and draws all afterwards. */
static void Desk(int step, EventRecord *e)
{
    static int drawn, input;

    switch (step) {
    case 2:
        input = sDid.input;
        sChoice = (long)rMenuApple << 16 | 3;
        e->what = mouseDown;
        break;
    case 4:
        drawn = sDid.drawn;
        CHECK(sDid.sound == 1 && sDid.away == 1);       /* as for a program */
        CHECK(sDid.input == input + 1);
        break;
    case 4 + SECOND:
        CHECK_EQ(sDid.drawn, drawn, "nothing is drawn over it");
        CHECK(sDid.systemTasks > 0 && sDid.redrawn == 0);
        sFront = &sWindow[1];
        break;
    case 6 + SECOND:
        CHECK(sDid.redrawn == 1 && sDid.drawn > drawn);
        CHECK(sDid.sound == 0 && sDid.away == 1);
        CommandKey(e, 'q');
        break;
    default: break;
    }
}

static void Scene_Desk(void)
{
    Play(&kSE, Desk);
    CHECK_EQ(sDid.redrawn, 1, "once");
    LeftBehind();
}

/* About, and then Quit out of the File menu: while a box or a menu is there the
 * others hear from this machine, and the time goes on. */
static void Menus(int step, EventRecord *e)
{
    static int polls, held;

    if (step == 2 || step == 4) {
        polls = sDid.polls;
        held = sDid.held;
        sChoice = step == 2 ? (long)rMenuApple << 16 | 1 : (long)rMenuFile << 16 | 1;
        e->what = mouseDown;
    }
    if (step == 3) {
        CHECK(sDid.polls >= polls + 2 * SECOND && sDid.held >= held + 2 * SECOND);
        CHECK_EQ(sExits, 0, "About is no way out");
    }
    CHECK(step <= 4);
}

static void Scene_Menus(void)
{
    Play(&kSE, Menus);
    CHECK_EQ(sDid.kept, 1, "the choices are kept");
    CHECK_EQ(sDid.dark, 2, "no title of a menu stays dark");
    LeftBehind();
}

/* In a round the events are left alone for half a second, but not a key that
 * waits; and keys held down do not keep the queue from running dry. */
static void Round(int step, EventRecord *e)
{
    static long last;

    if (step == 1) gGame.currentScreen = SCREEN_GAME;
    if (step == 3) CHECK(!(sMask & autoKeyMask));
    if (step == 4) {
        CHECK(sNow - last >= 30);
        sWaiting.evtQWhat = keyDown;
        sQueue.qHead = &sWaiting;
    }
    if (step == 5) {
        CHECK(sNow - last < 30);
        sQueue.qHead = NULL;
        CommandKey(e, 'q');
    }
    last = sNow;
}

static void Scene_Round(void)
{
    Play(&kColour, Round);
    LeftBehind();
}

/* A key and a click go to the game, a click on the black around it does not. */
static void Hands(int step, EventRecord *e)
{
    switch (step) {
    case 2:
        e->what = keyDown;
        e->message = 49 << 8;
        e->when = (unsigned long)sNow;
        break;
    case 3:
        CHECK_EQ(sKey, 49, "a key");
        e->what = keyDown;
        e->message = 50 << 8;
        e->when = (unsigned long)(sNow - 241);
        break;
    case 4:
        CHECK_EQ(sKey, 49, "not one from four seconds ago");
        e->what = mouseDown;
        e->where.v = 100;
        e->where.h = 77;
        sPort = &sDesk;
        break;
    case 5:
        CHECK_EQ(sClickX, 77, "a click");
        CHECK(gGame.deltaTicks >= FRAME_TICKS && gGame.deltaTicks < 12);
        sNow += 600;                    /* the disk was busy */
        e->what = updateEvt;
        e->message = (unsigned long)&sWindow[1];
        break;
    case 6:
        CHECK(sDid.repainted == 1 && sDid.updates == 0);
        CHECK_EQ(gGame.deltaTicks, 30, "no more than half a second at once");
        sClickX = -1;
        e->what = mouseDown;
        e->where.v = 100;
        e->where.h = 10;
        break;
    case 7:
        CHECK(sClickX == -1 && sFront == &sWindow[1]);  /* the black: nothing */
        CommandKey(e, 'q');
        break;
    default: break;
    }
}

static void Scene_Hands(void)
{
    Play(&kColour, Hands);
    LeftBehind();
}

/* A library gives up, or the button of a debugger, in the middle of a picture. */
static void Bombs(int step, EventRecord *e)
{
    (void)e;
    if (step == 3) {
        ExitToShell();
        longjmp(sGone, 1);
    }
}

static void Scene_Bomb(void)
{
    Play(&kColour, Bombs);
    CHECK_EQ(sDid.kept, 0, "there is no time for that");
    LeftBehind();
}

static void Scene_NoArt(void)
{
    sFailing = 1;
    Play(&kColour, Bombs);
    CHECK_MSG(!strcmp(sClosed, "rw"), sClosed);
    CHECK(sExits == 1 && !sFull && sBar && sWindows == 0);
}

int main(void)
{
    static void (*const kScene[])(void) = {
        Scene_Quit, Scene_SE, Scene_OldColour, Scene_SmallScreen, Scene_OneBit,
        Scene_NoWindow, Scene_Switch, Scene_Bar, Scene_Desk, Scene_Menus,
        Scene_Round, Scene_Hands, Scene_Bomb, Scene_NoArt
    };
    unsigned int i;
    int status;

    /* the program is started anew for each: it ends only once */
    for (i = 0; i < sizeof(kScene) / sizeof(kScene[0]); i++) {
        fflush(stdout);
        if (fork() == 0) {
            (*kScene[i])();
            if (g_fails) printf("  in scene %u\n", i);
            fflush(stdout);
            _exit(g_fails != 0);
        }
        (void)wait(&status);
        CHECK_EQ(status, 0, "a scene");
    }
    return TEST_RESULT();
}
