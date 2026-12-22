/*
 * fullscreen.c -- Menu bar and monitor resolution, classic Mac OS.
 *
 * The menu bar goes the way games always did it: no height, and its strip
 * added to the grey region so that windows may cover it.
 *
 * The resolution is the Display Manager's, version 2 (System 7.5.x and later;
 * asked of Gestalt). On a PowerPC its newer calls live in DisplayLib, which
 * is looked up at run time so that the game still starts without it, as is
 * the Control Strip, which floats above every window and so is put away. A mode
 * is taken only if the monitor is known to show it, so that no confirming
 * dialog, and no black screen, can follow.
 */
#include "fullscreen.h"

#ifdef BT_CARBON

void Fullscreen_Enter(int colour) { (void)colour; }
void Fullscreen_Keep(void) { }
void Fullscreen_Leave(void) { }
void Fullscreen_ShowMenuBar(int show) { (void)show; }

#else

#include <ControlStrip.h>
#include <Displays.h>
#include <Gestalt.h>
#include <LowMem.h>
#include <Menus.h>
#include <Quickdraw.h>
#include <Video.h>
#include <Windows.h>
#if defined(__POWERPC__) || defined(__ppc__)
#include <CodeFragments.h>
#define FROM_LIBRARY
#endif
#include "clog.h"

#define WANT_W      640
#define WANT_H      480
#define WANT_DEPTH  8

typedef struct {
    GDHandle        device;
    VDSwitchInfoRec info;
    int             found;
} Search;

static RgnHandle gOldGrey = NULL;       /* the grey region we found */
static RgnHandle gStrip = NULL;         /* what hiding the bar adds to it */
static short     gBarHeight = 0;
static int       gHidden = FALSE;

static int       gStripAway = FALSE;    /* we hid the Control Strip */

static GDHandle        gSwitched = NULL;    /* the screen we changed */
static VDSwitchInfoRec gOldMode;

/* ---- the Display Manager calls that need a library on a PowerPC ---- */

#ifdef FROM_LIBRARY

typedef OSErr (*GetModeProc)(GDHandle, VDSwitchInfoPtr);
typedef OSErr (*NewListProc)(DisplayIDType, unsigned long, unsigned long,
                             DMListIndexType *, DMListType *);
typedef OSErr (*IndexedProc)(DMListType, DMListIndexType, unsigned long,
                             DMDisplayModeListIteratorUPP, void *);
typedef OSErr (*DisposeProc)(DMListType);

static GetModeProc pGetMode;
static NewListProc pNewList;
static IndexedProc pIndexed;
static DisposeProc pDispose;

#define GetMode     (*pGetMode)
#define NewList     (*pNewList)
#define Indexed     (*pIndexed)
#define DisposeList (*pDispose)

static Ptr Find(CFragConnectionID lib, ConstStr255Param name)
{
    Ptr p = NULL;
    CFragSymbolClass kind;

    return FindSymbol(lib, name, &p, &kind) == noErr ? p : NULL;
}

static int Library(ConstStr63Param name, CFragConnectionID *lib)
{
    Ptr entry;
    Str255 why;

    return GetSharedLibrary(name, kPowerPCCFragArch, kReferenceCFrag, lib,
                            &entry, why) == noErr;
}

static int HaveCalls(void)
{
    CFragConnectionID lib;

    if (!Library((ConstStr63Param)"\pDisplayLib", &lib)) return FALSE;
    pGetMode = (GetModeProc)Find(lib, (ConstStr255Param)"\pDMGetDisplayMode");
    pNewList = (NewListProc)Find(lib,
                                 (ConstStr255Param)"\pDMNewDisplayModeList");
    pIndexed = (IndexedProc)Find(lib,
                   (ConstStr255Param)"\pDMGetIndexedDisplayModeFromList");
    pDispose = (DisposeProc)Find(lib, (ConstStr255Param)"\pDMDisposeList");
    return pGetMode != NULL && pNewList != NULL && pIndexed != NULL
           && pDispose != NULL;
}

typedef Boolean (*StripVisibleProc)(void);
typedef void (*StripShowProc)(Boolean);

static StripVisibleProc pStripVisible;
static StripShowProc    pStripShow;

#define StripVisible (*pStripVisible)
#define StripShow    (*pStripShow)

static int HaveStrip(void)
{
    CFragConnectionID lib;

    if (!Library((ConstStr63Param)"\pControlStripLib", &lib)) return FALSE;
    pStripVisible = (StripVisibleProc)Find(lib,
                        (ConstStr255Param)"\pSBIsControlStripVisible");
    pStripShow = (StripShowProc)Find(lib,
                        (ConstStr255Param)"\pSBShowHideControlStrip");
    return pStripVisible != NULL && pStripShow != NULL;
}

#else   /* the calls are traps */

#define GetMode     DMGetDisplayMode
#define NewList     DMNewDisplayModeList
#define Indexed     DMGetIndexedDisplayModeFromList
#define DisposeList DMDisposeList
#define HaveCalls() TRUE
#define StripVisible SBIsControlStripVisible
#define StripShow    SBShowHideControlStrip
#define HaveStrip() TRUE

#endif

/* ---- resolution ---- */

static int Safe(GDHandle device, const VDSwitchInfoRec *info)
{
    unsigned long flags = 0;
    Boolean ok = FALSE;

    if (DMCheckDisplayMode(device, info->csData, info->csMode, &flags, 0L,
                           &ok) != noErr) return FALSE;
    return ok && (flags & (1UL << kNoSwitchConfirmBit)) != 0;
}

/* Called for each resolution the monitor has; the data is only lent. */
static pascal void Consider(void *userData, DMListIndexType index,
                            DMDisplayModeListEntryPtr mode)
{
    Search *s = (Search *)userData;
    const DMDepthInfoBlockRec *depths = mode->displayModeDepthBlockInfo;
    unsigned long i;

    (void)index;
    if (s->found || depths == NULL
        || mode->displayModeResolutionInfo == NULL
        || mode->displayModeResolutionInfo->csHorizontalPixels != WANT_W
        || mode->displayModeResolutionInfo->csVerticalLines != WANT_H) return;
    for (i = 0; i < depths->depthBlockCount && !s->found; i++) {
        const DMDepthInfoRec *d = &depths->depthVPBlock[i];

        if (d->depthVPBlock == NULL || d->depthSwitchInfo == NULL
            || d->depthVPBlock->vpPixelSize != WANT_DEPTH) continue;
        s->info = *d->depthSwitchInfo;
        s->found = Safe(s->device, &s->info);
    }
}

static void Search_Run(Search *s)
{
    DMDisplayModeListIteratorUPP each;
    DisplayIDType id;
    DMListIndexType count = 0, i;
    DMListType list;

    if (DMGetDisplayIDByGDevice(s->device, &id, FALSE) != noErr
        || NewList(id, 0L, 0L, &count, &list) != noErr) return;
    each = NewDMDisplayModeListIteratorUPP(Consider);
    if (each != NULL) {
        for (i = 0; i < count && !s->found; i++)
            (void)Indexed(list, i, 0L, each, s);
        DisposeDMDisplayModeListIteratorUPP(each);
    }
    (void)DisposeList(list);
}

static OSErr Switch(GDHandle device, VDSwitchInfoRec *to)
{
    unsigned long depth = to->csMode;

    return DMSetDisplayMode(device, to->csData, &depth, (unsigned long)to,
                            NULL);
}

static void SetResolution(void)
{
    Search s;
    long version = 0;
    const Rect *now;

    s.device = GetMainDevice();
    s.found = FALSE;
    now = &(**s.device).gdRect;
    if (now->right - now->left <= WANT_W && now->bottom - now->top <= WANT_H)
        return;
    if (Gestalt(gestaltDisplayMgrVers, &version) != noErr
        || version < 0x00020000L || !HaveCalls()) return;
    if (GetMode(s.device, &gOldMode) != noErr) return;
    Search_Run(&s);
    if (!s.found) {
        CLOG_INFO("Screen: no 640 x 480 to switch to");
    } else if (Switch(s.device, &s.info) == noErr) {
        gSwitched = s.device;
        CLOG_INFO("Screen: switched to 640 x 480");
    } else {
        CLOG_WARN("Screen: the switch to 640 x 480 failed");
    }
}

/* ---- Control Strip ---- */

static void ShowControlStrip(int show)
{
    long attr = 0;

    if (show) {
        if (gStripAway) StripShow(TRUE);
        gStripAway = FALSE;
    } else if (Gestalt(gestaltControlStripAttr, &attr) == noErr
               && (attr & (1L << gestaltControlStripExists)) != 0
               && HaveStrip() && StripVisible()) {
        StripShow(FALSE);
        gStripAway = TRUE;
    }
}

/* ---- menu bar ---- */

/* The strip changed hands: windows gain or lose it, and it is redrawn. */
static void Expose(void)
{
    WindowPtr front = FrontWindow();

    if (front != NULL) {
        CalcVisBehind((WindowRef)front, gStrip);
        PaintBehind((WindowRef)front, gStrip);
    }
}

void Fullscreen_ShowMenuBar(int show)
{
    RgnHandle grey = LMGetGrayRgn();

    if (gStrip == NULL || show != gHidden) return;
    gHidden = !show;
    ShowControlStrip(show);
    if (show) {
        LMSetMBarHeight(gBarHeight);
        CopyRgn(gOldGrey, grey);
    } else {
        LMSetMBarHeight(0);
        UnionRgn(gOldGrey, gStrip, grey);
    }
    Expose();
    if (show) DrawMenuBar();
}

void Fullscreen_Keep(void)
{
    if (gHidden && !gStripAway) ShowControlStrip(FALSE);
}

void Fullscreen_Enter(int colour)
{
    RgnHandle old, strip;

    if (!colour) return;    /* the Mac SE's picture is made to fit below it */
    SetResolution();
    old = NewRgn();
    strip = NewRgn();
    if (old == NULL || strip == NULL) return;   /* the bar just stays */
    CopyRgn(LMGetGrayRgn(), old);
    RectRgn(strip, &(**GetMainDevice()).gdRect);
    DiffRgn(strip, old, strip);
    gBarHeight = LMGetMBarHeight();
    gOldGrey = old;
    gStrip = strip;
    Fullscreen_ShowMenuBar(FALSE);
}

void Fullscreen_Leave(void)
{
    Fullscreen_ShowMenuBar(TRUE);
    if (gSwitched != NULL) {
        if (Switch(gSwitched, &gOldMode) != noErr)
            CLOG_WARN("Screen: could not go back to the old size");
        gSwitched = NULL;
    }
}

#endif /* BT_CARBON */
