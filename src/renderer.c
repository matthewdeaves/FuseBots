/*
 * renderer.c -- Double-buffered rendering for the classic builds
 *
 * Two tiers, chosen at startup (gGame.isMacSE):
 *   colour -- 32 px tiles, 8-bit GWorlds with one fixed colour table at any
 *             screen depth, sprites through the masked copy in blit8.c.
 *   1-bit  -- 24 px tiles, plain bitmaps and the word blitter in blit1.c.
 *             Original QuickDraw only, so it runs on the Mac SE.
 *
 * Buffers: background (the field's tiles) and work (the whole window: field
 * plus side panel). A game frame restores only the tiles that were marked or
 * drawn on, draws the sprites, and copies those tiles to the window.
 *
 * Every sheet comes from a PICT; a missing PICT is replaced by shapes drawn
 * into the same sheet at startup, so there is one drawing path.
 *
 * Source: Tricks of the Mac Game Programming Gurus (1995), Sex Lies and
 * Video Games (1996) buffered animation, Mac Game Programming (2002) Ch.6.
 */

#include "game.h"
#include "renderer.h"
#include "tilemap.h"
#include "artdefs.h"
#include "layout.h"
#include "blit1.h"
#include "blit8.h"
#include "frameplan.h"
#include "bt_profile.h"
#include <gk_bits1.h>
#include <Dialogs.h>
#include <clog.h>
#include <string.h>

#include <QDOffscreen.h>
#include <Gestalt.h>
#include <Palettes.h>

/* ---- Resource ids (notes/v2-plan.md, art delivery) ---- */
#define SHEET_TILES     0
#define SHEET_PLAYERS   1
#define SHEET_BOMBS     2
#define SHEET_FLAME     3
#define SHEET_POWER     4
#define SHEET_ICONS     5
#define SHEET_FX        6
#define SHEET_SHIELD    7
#define SHEET_BIG       8       /* loaded only while a screen wants it */
#define SHEET_MARKS     9
#define SHEET_ARMED     10      /* 1-bit: the bombs with their marks on, */
#define SHEET_MOODS     11      /* each cell made when first drawn */
#define SHEET_LIFE      12      /* what stirs on the border */
#define SHEET_COUNT     13
#define SHEET_BASE      SHEET_BIG   /* loaded at init, kept */

#define ID_COLOUR_PIC   306     /* + ART_PIC_* */
#define ID_CLUT         300
#define ID_SE_PIC       406     /* + ART_PIC_* */
#define ID_SE_MASK      410     /* + SHEET_* */
#define ID_SE_OFFSET    100     /* a sheet's 1-bit picture after its colour one */
#define ID_SE_BIG       419     /* the big bombers, which break that rule */
#define ID_SE_MARKS     502     /* and the marks, whose rule's ids are taken */
#define ID_SE_MARKS_MASK 512
#define ID_SE_LIFECELLS 505
#define ID_SE_LIFECELLS_MASK 515

/* Effects and shield came later: 306 and 307 are pictures. */
static const short kColourSheetId[SHEET_COUNT] = {
    300, 301, 302, 303, 304, 305, 308, 309, 310, 311, 341, 312, 314
};

#define SCREEN_BANDS    16

static const short kSheetCols[SHEET_COUNT] = {
    ART_TILE_COLS, ART_POSE_COLS, ART_BOMB_FRAMES, ART_FLAME_PIECES,
    ART_POWER_TYPES, ART_ICONS, ART_FX_FRAMES, ART_SHIELD_FRAMES,
    ART_BIG_COLS * 2, ART_MARK_COLS, ART_BOMB_FRAMES, ART_MOOD_COLS,
    ART_LIFE_FRAMES
};
static const short kSheetRows[SHEET_COUNT] = {
    ART_THEMES, ART_COLOURS * ART_POSE_ROWS, 1, ART_FLAME_FRAMES,
    ART_POWER_FRAMES, 1, ART_FX_ROWS, 1, ART_COLOURS, ART_COLOURS,
    ART_COLOURS * ART_MARK_SCORCH,      /* a row a colour and a bomb's look */
    ART_COLOURS, ART_THEMES
};

typedef struct {
    GWorldPtr       gw;         /* colour tier */
    BitMap          maskBM;     /* colour tier: whole-sheet mask */
    unsigned short *bits;       /* 1-bit tier */
    unsigned short *mask;       /* 1-bit tier */
    short           rowWords;   /* 1-bit tier */
    Blit1Packed    *packed;     /* 1-bit tier: the cells for the field, or
                                 * NULL; the rest is in gPacked */
    short           cellW;
    short           cellH;
    short           pitch;      /* from one cell to the next, across */
    int             ok;
} Sheet;

static Sheet gSheet[SHEET_COUNT];

/* The Mac SE's flame and effect sheets leave out the rows it never draws. */
static short SheetRows(short which)
{
    if (gGame.isMacSE) {
        if (which == SHEET_FLAME) return ART_SE_FLAME_ROWS;
        if (which == SHEET_FX) return ART_SE_FX_ROWS;
    }
    return kSheetRows[which];
}

/* What the plan needs of a sheet, for each sprite over the field: Sheet is
 * 54 bytes, which a 68000 has to multiply by. All 0 while it is not loaded. */
typedef struct {
    unsigned char w, h;
    unsigned char lowTop, lowH;     /* the same for SPRITE_LOW */
} CellSize;

static CellSize gCell[SHEET_COUNT];
static Blit1Sheet gPacked[SHEET_COUNT];

#define LOW_SKIP(h)    ((h) * 3 / 8)    /* rows SPRITE_LOW leaves out */

/* ---- Buffers ---- */
static GWorldPtr gBgWorld = NULL;
static GWorldPtr gWorkWorld = NULL;
static GWorldPtr gPicWorld = NULL;      /* holds one full-window picture */
static short     gPicLoaded = -1;
static CTabHandle gColours = NULL;
static PaletteHandle gPalette = NULL;
static int       gPaletteSet = FALSE;
static long      gDeviceSeed = -1;
static int       gDeviceMatches = FALSE;

static GrafPort gBgPort;
static GrafPort gWorkPort;
static GrafPort gDrawPort;              /* for drawing into sheets */
static BitMap   gBgBits;
static BitMap   gWorkBits;
static BitMap   gPicBits[ART_PICS];
static int      gPicHas[ART_PICS];

static int gReady = FALSE;

/* ---- Frame state ---- */
static FramePlan *gPlan = NULL;          /* what to restore, draw and show */
static int   gPlanned = TRUE;           /* this frame's sprites are drawn */
static short gCols = 0;
static short gRows = 0;
static unsigned char gTileArt[MAX_GRID_ROWS][MAX_GRID_COLS]; /* column + 1 */
static int   gBgValid = FALSE;
static int   gNeedRebuild = FALSE;
static short gTheme = 0;
static int   gScreenInWork = TRUE;      /* work buffer holds a screen */

/* Redrawing part of a screen (Renderer_BeginScreenPatch). */
#define PATCH_MAX   72
#define LOG_MAX     48
static Rect      gPatch[PATCH_MAX];
static Rect gPatchBound;            /* around all of them */
static short     gPatchCount;           /* 0: not patching */
static Rect      gDrawn[LOG_MAX];       /* where the screen's sprites are */
static short     gDrawnCount;           /* over LOG_MAX: lost count */
static int       gScreenShown;          /* a whole screen is in the work buffer */
static RgnHandle gPatchRgn, gOneRgn;
/* Mac SE: a whole screen put by (Renderer_KeepScreen), 20 K */
static Ptr       gKept;
static Rect      gKeptDrawn[LOG_MAX];
static short     gKeptCount;
static int       gWhole;                /* show all of the next screen */
static short gShakeX = 0;               /* the field on screen is moved */
static short gShakeY = 0;

static HudState gHud;
static int gOnBlack;       /* Mac SE: the text goes onto the black panel */

/* What of the side panel was redrawn.  Header: PANEL_ALL, PANEL_CLOCK.
 * Slot: PANEL_ALL, PANEL_TOP, a PANEL_MARK for each mark and a PANEL_COUNT
 * for each number. */
#define PANEL_COUNT(i) (1 << (i))       /* i: the icon's order */
#define PANEL_TOP      8                /* all above the icons */
#define PANEL_CLOCK    8
#define PANEL_ALL      16
#define PANEL_MARK(i)  (32 << (i))      /* of the top, only that mark */
#define PANEL_MARKS    (PANEL_MARK(HUD_MARKS) - PANEL_MARK(0))
static unsigned char gPanelDirty[1 + MAX_PLAYERS];  /* header, slots */

static unsigned long gBandSum[SCREEN_BANDS];
static int   gBandsValid = FALSE;

/* ==== Ports ==== */

typedef struct {
    CGrafPtr port;
    GDHandle device;
} PortSave;

static void SaveCurrentPort(PortSave *save)
{
    if (gGame.isMacSE) {
        GetPort((GrafPtr *)&save->port);
        save->device = NULL;
        return;
    }
    GetGWorld(&save->port, &save->device);
}

static void RestorePort(const PortSave *save)
{
    if (gGame.isMacSE) {
        SetPort((GrafPtr)save->port);
        return;
    }
    SetGWorld(save->port, save->device);
}

/* The window's port, and on a colour Mac its screen's colours with it. */
static void ToWindow(WindowPtr window)
{
    if (gGame.isMacSE) SetPort(window);
    else SetGWorld((CGrafPtr)window, GetMainDevice());
}

/* CopyBits needs black foreground and white background on the port. */
static void NormalColours(void)
{
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void EnterBuffer(PortSave *save, int background)
{
    SaveCurrentPort(save);
    if (gGame.isMacSE) {
        SetPort(background ? &gBgPort : &gWorkPort);
    } else {
        SetGWorld(background ? gBgWorld : gWorkWorld, NULL);
    }
    NormalColours();
}

/* GetGWorldPixMap gives rubbish up to 32-Bit QuickDraw 1.2, which is what a
 * Mac II with System 6 has. A world is a colour port wherever we make one. */
static PixMapHandle WorldPixels(GWorldPtr gw)
{
    return ((CGrafPtr)gw)->portPixMap;
}

static BitMap *WorldBits(GWorldPtr gw)
{
    return (BitMap *)*WorldPixels(gw);
}

/* ==== Small drawing helpers (current port) ==== */

static void SetColour(unsigned long rgb)
{
    RGBColor c;
    c.red = (unsigned short)(((rgb >> 16) & 0xFF) * 0x0101);
    c.green = (unsigned short)(((rgb >> 8) & 0xFF) * 0x0101);
    c.blue = (unsigned short)((rgb & 0xFF) * 0x0101);
    RGBForeColor(&c);
}

/* Ink for both tiers: the colour, or on 1-bit black or white. */
static void Ink(unsigned long rgb, int seBlack)
{
    if (gGame.isMacSE) {
        ForeColor(seBlack ? blackColor : whiteColor);
    } else {
        SetColour(rgb);
    }
}

/* jscpd:ignore-start  one Toolbox call each */
static void FillBox(short l, short t, short r, short b)
{
    Rect rc;
    SetRect(&rc, l, t, r, b);
    PaintRect(&rc);
}

static void FrameBox(short l, short t, short r, short b)
{
    Rect rc;
    SetRect(&rc, l, t, r, b);
    FrameRect(&rc);
}

static void FillDot(short l, short t, short r, short b)
{
    Rect rc;
    SetRect(&rc, l, t, r, b);
    PaintOval(&rc);
}
/* jscpd:ignore-end */

static void PatternBox(short l, short t, short r, short b, const Pattern *pat)
{
    Rect rc;
    SetRect(&rc, l, t, r, b);
    FillRect(&rc, pat);
}

/* ==== Fallback shapes ====
 * Coordinates are in sixteenths of a tile so one routine serves both tiers.
 * maskPass draws the silhouette only (all black), for the 1-bit masks. */

#define U(v) ((short)(((v) * u) / 16))

static const unsigned long kPlayerRGB[ART_COLOURS] = {
    0xFFFFFFUL, 0xEE2222UL, 0x3366FFUL, 0xFFDD00UL
};
static const unsigned long kThemeFloor[ART_THEMES] = {
    0x339933UL, 0x666666UL, 0x99CCFFUL
};
static const unsigned long kThemeFloorB[ART_THEMES] = {
    0x339966UL, 0x777777UL, 0xCCCCFFUL
};
static const unsigned long kThemeWall[ART_THEMES] = {
    0x999999UL, 0x996633UL, 0x336699UL
};

static void ShapeCrumble(short f, short x, short y, short u)
{
    short i;

    Ink(0x996633UL, 1);
    for (i = 0; i < 4; i++) {
        short cx = (short)(x + U((i & 1) ? 9 + f : 4 - f));
        short cy = (short)(y + U((i & 2) ? 9 + f : 4 - f));
        short s = U(4 - f);
        if (s < 1) s = 1;
        FillBox(cx, cy, (short)(cx + s), (short)(cy + s));
    }
}

static void ShapeFloor(short col, short theme, short x, short y, short u)
{
    short r = (short)(x + u);

    Ink(col == ART_TILE_FLOOR_B ? kThemeFloorB[theme] : kThemeFloor[theme], 0);
    FillBox(x, y, r, (short)(y + u));
    if (col == ART_TILE_FLOOR_A || col == ART_TILE_FLOOR_B) return;
    if (gGame.isMacSE) {                /* the shade of what stands above */
        ForeColor(blackColor);
        PatternBox(x, y, r, (short)(y + U(3)), &qd.gray);
    } else {
        SetColour(0x333333UL);
        FillBox(x, y, r, (short)(y + U(3)));
    }
}

static void ShapeTile(short col, short theme, short x, short y, short u,
                      int maskPass)
{
    short l = x, t = y, r = (short)(x + u), b = (short)(y + u);
    int se = gGame.isMacSE;

    if (col >= ART_TILE_CRUMBLE && col <= ART_TILE_FALLING) {
        ShapeCrumble((short)(col - ART_TILE_CRUMBLE), x, y, u);
        return;
    }
    if (maskPass) {
        ForeColor(blackColor);
        FillBox(l, t, r, b);
        return;
    }

    switch (col) {
    case ART_TILE_BORDER:
    case ART_TILE_BORDER_B:
    case ART_TILE_PILLAR:
    case ART_TILE_PILLAR_B:
        Ink(kThemeWall[theme], 1);
        FillBox(l, t, r, b);
        Ink(0x333333UL, 0);
        if (col == ART_TILE_PILLAR || col == ART_TILE_PILLAR_B) {
            FrameBox((short)(x + U(3)), (short)(y + U(3)),
                     (short)(r - U(3)), (short)(b - U(3)));
        } else {
            FrameBox(l, t, r, b);
        }
        break;
    case ART_TILE_BLOCK:
    case ART_TILE_BLOCK_B:
    case ART_TILE_BLOCK_C:
        if (se) {
            ForeColor(blackColor);
            PatternBox(l, t, r, b, &qd.gray);
            FrameBox(l, t, r, b);
            break;
        }
        SetColour(0x996633UL);
        FillBox(l, t, r, b);
        SetColour(0x663300UL);
        FrameBox(l, t, r, b);
        FillBox(l, (short)(y + U(8)), r, (short)(y + U(8) + 1));
        break;
    default:
        ShapeFloor(col, theme, x, y, u);
        break;
    }
}

/* 1-bit players are told apart by body fill: white, black, stripes, checks. */
static void ShapeBody(short colour, short l, short t, short r, short b,
                      int maskPass)
{
    Rect rc;
    short i;

    SetRect(&rc, l, t, r, b);
    if (maskPass) {
        ForeColor(blackColor);
        PaintRoundRect(&rc, (short)((r - l) / 2), (short)((r - l) / 2));
        return;
    }
    if (!gGame.isMacSE) {
        SetColour(kPlayerRGB[colour]);
        PaintRoundRect(&rc, (short)((r - l) / 2), (short)((r - l) / 2));
        ForeColor(blackColor);
        FrameRoundRect(&rc, (short)((r - l) / 2), (short)((r - l) / 2));
        return;
    }
    ForeColor(colour == 1 ? blackColor : whiteColor);
    PaintRect(&rc);
    ForeColor(blackColor);
    if (colour == 2) {
        for (i = (short)(t + 2); i < b; i = (short)(i + 3)) {
            FillBox(l, i, r, (short)(i + 1));
        }
    } else if (colour == 3) {
        PatternBox(l, t, r, b, &qd.gray);
    }
    FrameRect(&rc);
}

/* How the fallback figure stands in a walking, idle or winning pose. */
typedef struct {
    short dir, liftL, liftR, bob;
    short arms, blink;
} Stance;

static void PoseStance(short pose, Stance *st)
{
    static const signed char kLiftL[ART_WALK_FRAMES] = { 1, 2, 1, 0, 0, 0 };
    static const signed char kLiftR[ART_WALK_FRAMES] = { 0, 0, 0, 1, 2, 1 };

    st->dir = DIR_DOWN;
    st->liftL = st->liftR = st->bob = 0;
    st->arms = st->blink = FALSE;
    if (pose < ART_POSE_IDLE) {             /* stand, then six walk frames */
        short sub = (short)(pose % (ART_WALK_FRAMES + 1));
        st->dir = (short)(pose / (ART_WALK_FRAMES + 1) + 1);
        if (sub > 0) {
            st->liftL = kLiftL[sub - 1];
            st->liftR = kLiftR[sub - 1];
            st->bob = (short)(st->liftL == 2 || st->liftR == 2);
        }
    } else if (pose < ART_POSE_DEATH) {     /* breathe, blink */
        st->bob = (short)((pose - ART_POSE_IDLE) & 1);
        st->blink = (pose == ART_POSE_IDLE + 2);
    } else {                                /* dance */
        short d = (short)(pose - ART_POSE_WIN);
        st->arms = TRUE;
        st->bob = (short)((d & 1) ? 2 : 0);
        st->liftL = (short)(d < 3 ? 2 : 0);
        st->liftR = (short)(d < 3 ? 0 : 2);
    }
}

/* Flashes, then falls apart. */
static void ShapeDeath(short d, short colour, short x, short feet, short u,
                       int maskPass)
{
    short gap = U(d), half = U(6 - d / 2), i;

    if (d < 2) {
        ShapeBody((short)(d == 0 ? 1 : colour), (short)(x + U(2)),
                  (short)(feet - U(18)), (short)(x + u - U(2)), feet,
                  maskPass);
        return;
    }
    for (i = 0; i < 4; i++) {
        short l = (short)((i & 1) ? x + U(8) + gap / 2
                                  : x + U(8) - gap / 2 - half);
        short t = (short)((i & 2) ? feet - half : feet - U(16) + gap);
        ShapeBody(colour, l, t, (short)(l + half), (short)(t + half),
                  maskPass);
    }
}

/* Popping in: grows. */
static void ShapeSpawn(short d, short colour, short x, short feet, short u,
                       int maskPass)
{
    short in = U(6 - 2 * d);

    ShapeBody(colour, (short)(x + U(2) + in / 2), (short)(feet - U(8 + 3 * d)),
              (short)(x + u - U(2) - in / 2), feet, maskPass);
}

/* Eyes, moved toward the way the player faces. */
static void ShapeEyes(const Stance *st, short colour, short x, short headTop,
                      short u)
{
    short shift = 0;
    short ey = (short)(headTop + U(st->blink ? 6 : 4));
    short eh = U(st->blink ? 1 : 3);

    ForeColor(gGame.isMacSE && colour == 1 ? whiteColor : blackColor);
    if (st->dir == DIR_LEFT) shift = (short)-U(2);
    else if (st->dir == DIR_RIGHT) shift = U(2);
    FillBox((short)(x + U(5) + shift), ey,
            (short)(x + U(7) + shift), (short)(ey + eh));
    FillBox((short)(x + U(9) + shift), ey,
            (short)(x + U(11) + shift), (short)(ey + eh));
}

static void ShapeStanding(short pose, short colour, short x, short y, short u,
                          int maskPass)
{
    Stance st;
    short headTop, feet = (short)(y + u + u / 2);

    PoseStance(pose, &st);
    headTop = (short)(y + U(3 - st.bob));
    /* legs */
    ForeColor(blackColor);
    FillBox((short)(x + U(4)), (short)(feet - U(4 + st.liftL)),
            (short)(x + U(7)), (short)(feet - U(st.liftL)));
    FillBox((short)(x + U(9)), (short)(feet - U(4 + st.liftR)),
            (short)(x + U(12)), (short)(feet - U(st.liftR)));
    /* body and head */
    ShapeBody(colour, (short)(x + U(2)), (short)(y + U(11 - st.bob)),
              (short)(x + u - U(2)), (short)(feet - U(3)), maskPass);
    ShapeBody(colour, (short)(x + U(3)), headTop,
              (short)(x + u - U(3)), (short)(headTop + U(10)), maskPass);
    if (st.arms) {
        ShapeBody(colour, x, headTop, (short)(x + U(3)),
                  (short)(headTop + U(10)), maskPass);
        ShapeBody(colour, (short)(x + u - U(3)), headTop, (short)(x + u),
                  (short)(headTop + U(10)), maskPass);
    }
    if (!maskPass && st.dir != DIR_UP) ShapeEyes(&st, colour, x, headTop, u);
}

/* Actor cell: u wide, u * 3 / 2 tall, feet at the bottom. */
static void ShapePlayer(short pose, short colour, short x, short y, short u,
                        int maskPass)
{
    short feet = (short)(y + u + u / 2);

    if (pose >= ART_POSE_SPAWN) {
        ShapeSpawn((short)(pose - ART_POSE_SPAWN), colour, x, feet, u,
                   maskPass);
    } else if (pose >= ART_POSE_DEATH && pose < ART_POSE_WIN) {
        ShapeDeath((short)(pose - ART_POSE_DEATH), colour, x, feet, u,
                   maskPass);
    } else {
        ShapeStanding(pose, colour, x, y, u, maskPass);
    }
}

/* ---- Marks ---- */

/* A plate under the bomb with a rivet for each place of its owner's colour:
 * one to four, the same in every round. */
static void ShapeRivets(short colour, short x, short y, short u, int maskPass)
{
    short n = (short)(colour + 1), i;
    short left = (short)(x + (u - n * U(4)) / 2);
    short top = (short)(y + u - U(4));

    ForeColor(blackColor);
    FillBox(left, top, (short)(left + n * U(4)), (short)(y + u));
    if (maskPass) return;
    Ink(kPlayerRGB[colour], 0);
    for (i = 0; i < n; i++, left = (short)(left + U(4)))
        FillBox((short)(left + 1), (short)(top + 1),
                (short)(left + U(4) - 1), (short)(y + u - 1));
}

/* No band reaches 1 and 2 tiles, one 3 and 4, two 5 and more. */
static void ShapeBands(short size, short x, short y, short u, int maskPass)
{
    static const signed char kAt[ART_MARK_SIZES - 1][2] = {
        { 8, -1 }, { 6, 10 }
    };
    short i, top;

    for (i = 0; size > 0 && i < 2; i++) {
        if (kAt[size - 1][i] < 0) continue;
        top = (short)(y + U(kAt[size - 1][i]));
        ForeColor(blackColor);
        FillBox((short)(x + U(2)), (short)(top - 1),
                (short)(x + u - U(2)), (short)(top + U(2) + 1));
        if (maskPass) continue;
        Ink(0xFFDD00UL, 0);
        FillBox((short)(x + U(2) + 1), top,
                (short)(x + u - U(2) - 1), (short)(top + U(2)));
    }
}

/* White strokes edged in black, so that they read on any floor.  Each is
 * four numbers in sixteenths: from, to. */
static void Strokes(const signed char *at, short n, short x, short y, short u,
                    int maskPass)
{
    short pass, i;

    for (pass = 0; pass < (maskPass ? 1 : 2); pass++) {
        short wide = (short)(pass ? U(1) : U(3));
        short in = (short)(pass ? U(1) : 0);

        if (pass) Ink(0xFFFFFFUL, 0);
        else ForeColor(blackColor);
        PenSize(wide, wide);
        for (i = 0; i < n; i++) {
            const signed char *s = at + i * 4;

            MoveTo((short)(x + U(s[0]) + in), (short)(y + U(s[1]) + in));
            LineTo((short)(x + U(s[2]) + in), (short)(y + U(s[3]) + in));
        }
    }
    PenNormal();
}

/* A piercing bomb has spikes all round it. */
static void ShapeSpikes(short x, short y, short u, int maskPass)
{
    static const signed char kSpike[] = {
        0, 3, 3, 6,   13, 3, 10, 6,   0, 9, 2, 9,   13, 9, 11, 9
    };

    Strokes(kSpike, 4, x, y, u, maskPass);
}

/* Where the fire of your own bomb will end. */
static void ShapeScorch(short x, short y, short u, int maskPass)
{
    static const signed char kCross[] = { 4, 4, 9, 9,   9, 4, 4, 9 };

    Strokes(kCross, 2, x, y, u, maskPass);
}

/* Dust kicked up by one who only just got away. */
static void ShapePuff(short x, short y, short u, int maskPass)
{
    static const signed char kAt[3][3] = {
        { 0, 9, 6 }, { 10, 10, 6 }, { 5, 12, 4 }
    };
    short i;

    for (i = 0; i < 3; i++) {
        short l = (short)(x + U(kAt[i][0])), t = (short)(y + U(kAt[i][1]));
        short d = (short)U(kAt[i][2]);

        ForeColor(blackColor);
        FillDot(l, t, (short)(l + d), (short)(t + d));
        if (maskPass) continue;
        Ink(0xFFFFFFUL, 0);
        FillDot((short)(l + 1), (short)(t + 1), (short)(l + d - 1),
                (short)(t + d - 1));
    }
}

/* Who is out, on the rim: a burst over its owner's rivets. */
static void ShapeSpark(short colour, short x, short y, short u, int maskPass)
{
    static const signed char kRay[] = {
        7, 1, 7, 9,   3, 5, 11, 5,   4, 2, 10, 8,   10, 2, 4, 8
    };

    Strokes(kRay, 4, x, y, u, maskPass);
    ShapeRivets(colour, x, y, u, maskPass);
}

/* A crate is about to stand here: its outline. */
static void ShapeComing(short x, short y, short u, int maskPass)
{
    static const signed char kBox[] = {
        2, 2, 12, 2,   12, 2, 12, 12,   12, 12, 2, 12,   2, 12, 2, 2
    };

    Strokes(kBox, 4, x, y, u, maskPass);
}

static void ShapeMark(short col, short colour, short x, short y, short u,
                      int maskPass)
{
    if (col == ART_MARK_SCORCH) {
        ShapeScorch(x, y, u, maskPass);
    } else if (col == ART_MARK_PUFF) {
        ShapePuff(x, y, u, maskPass);
    } else if (col == ART_MARK_SPARK) {
        ShapeSpark(colour, x, y, u, maskPass);
    } else if (col == ART_MARK_COMING) {
        ShapeComing(x, y, u, maskPass);
    } else {
        if (col >= ART_MARK_SIZES) ShapeSpikes(x, y, u, maskPass);
        ShapeBands((short)(col % ART_MARK_SIZES), x, y, u, maskPass);
        ShapeRivets(colour, x, y, u, maskPass);
    }
}

/* 0..5 pulse with a moving spark; 6 and 7 swap black and white. */
static void ShapeBomb(short frame, short x, short y, short u, int maskPass)
{
    static const signed char kIn[ART_BOMB_FRAMES] = { 3, 2, 2, 1, 2, 2, 1, 1 };
    short in = kIn[frame];
    short spark = (short)(10 + (frame & 1) * 2);

    ForeColor(blackColor);
    FillDot((short)(x + U(in)), (short)(y + U(in + 1)),
            (short)(x + u - U(in)), (short)(y + u - U(in - 1)));
    FillBox((short)(x + U(8)), (short)(y + U(1)),
            (short)(x + U(10)), (short)(y + U(in + 2)));
    Ink(0xFF9900UL, 1);
    FillBox((short)(x + U(spark)), y, (short)(x + U(spark + 3)),
            (short)(y + U(3)));
    if (maskPass) return;
    if (frame == ART_BOMB_HOT + 1) {
        Ink(0xFFFFFFUL, 0);
        FillDot((short)(x + U(in + 2)), (short)(y + U(in + 3)),
                (short)(x + u - U(in + 2)), (short)(y + u - U(in + 1)));
    } else {            /* highlight */
        Ink(0xCCCCCCUL, 0);
        FillBox((short)(x + U(5)), (short)(y + U(6)),
                (short)(x + U(7)), (short)(y + U(8)));
    }
}

static void ShapeArm(short piece, short x, short y, short u, short half)
{
    short mid = U(8);
    short lo = (short)(mid - half), hi = (short)(mid + half);
    short l = lo, t = lo, r = hi, b = hi;

    switch (piece) {
    case ART_FLAME_CENTRE: l = 0; t = lo; r = u; b = hi; break;
    case ART_FLAME_H:      l = 0; r = u; break;
    case ART_FLAME_V:      t = 0; b = u; break;
    case ART_FLAME_END_U:  b = u; break;
    case ART_FLAME_END_D:  t = 0; break;
    case ART_FLAME_END_L:  r = u; break;
    case ART_FLAME_END_R:  l = 0; break;
    }
    FillBox((short)(x + l), (short)(y + t), (short)(x + r), (short)(y + b));
    if (piece == ART_FLAME_CENTRE) {
        FillBox((short)(x + lo), y, (short)(x + hi), (short)(y + u));
    }
}

/* A dark rim and a light core, so crossing flames never cancel out. */
static void ShapeFlame(short piece, short frame, short x, short y, short u,
                       int maskPass)
{
    /* burst out, burn, die away */
    static const signed char kHalf[ART_FLAME_FRAMES] = {
        4, 6, 6, 5, 6, 5, 4
    };
    short half = U(kHalf[frame]);

    Ink(0xFF6600UL, 1);
    ShapeArm(piece, x, y, u, half);
    if (maskPass) return;
    Ink(0xFFEE33UL, 0);
    ShapeArm(piece, x, y, u, (short)(half - U(3)));
}

/* 7 x 7, a bit per pixel: shield, pierce, kick, and sound off. */
#define GLYPH_MUTED HUD_MARKS
static const unsigned char kGlyph[HUD_MARKS + 1][7] = {
    { 0x7F, 0x41, 0x41, 0x41, 0x22, 0x14, 0x08 },
    { 0x08, 0x04, 0x02, 0x7F, 0x02, 0x04, 0x08 },
    { 0x38, 0x38, 0x38, 0x3C, 0x3F, 0x3F, 0x36 },    /* a boot */
    { 0x08, 0x18, 0x7D, 0x7A, 0x7D, 0x18, 0x08 }     /* a speaker, an x */
};

static void DrawGlyph(short which, short x, short y, short unit)
{
    short r, c, from;

    for (r = 0; r < 7; r++) {
        for (c = 0; c < 7; c++) {
            if (!(kGlyph[which][r] & (0x40 >> c))) continue;
            from = c;       /* a box for the whole run: each is a trap */
            while (kGlyph[which][r] & (0x40 >> (c + 1))) c++;
            FillBox((short)(x + from * unit), (short)(y + r * unit),
                    (short)(x + (c + 1) * unit), (short)(y + (r + 1) * unit));
        }
    }
}

static void ShapePower(short type, short frame, short x, short y, short u,
                       int maskPass)
{
    static const signed char kBob[ART_POWER_FRAMES] = { 0, 0, 1, 2, 2, 1 };
    short in = U(2);

    y = (short)(y + U(kBob[frame]) - U(1));
    Ink(0x3333CCUL, 1);
    FillBox((short)(x + in), (short)(y + in),
            (short)(x + u - in), (short)(y + u - in));
    if (maskPass) return;
    Ink(0xFFFFFFUL, 0);
    FrameBox((short)(x + in), (short)(y + in),
             (short)(x + u - in), (short)(y + u - in));
    if (type == ART_POWER_FLAME) {          /* a plus of fire */
        FillBox((short)(x + U(7)), (short)(y + U(4)),
                (short)(x + U(9)), (short)(y + U(12)));
        FillBox((short)(x + U(4)), (short)(y + U(7)),
                (short)(x + U(12)), (short)(y + U(9)));
    } else if (type == ART_POWER_BOMB) {    /* a bomb */
        FillDot((short)(x + U(4)), (short)(y + U(6)),
                (short)(x + U(11)), (short)(y + U(13)));
        FillBox((short)(x + U(9)), (short)(y + U(4)),
                (short)(x + U(11)), (short)(y + U(7)));
    } else if (type >= ART_POWER_SHIELD) {
        short unit = (short)((u - 6) / 7);
        DrawGlyph((short)(type - ART_POWER_SHIELD),
                  (short)(x + (u - 7 * unit) / 2),
                  (short)(y + (u - 7 * unit) / 2), unit);
    } else {                                /* two bars pointing right */
        FillBox((short)(x + U(4)), (short)(y + U(5)),
                (short)(x + U(12)), (short)(y + U(7)));
        FillBox((short)(x + U(4)), (short)(y + U(9)),
                (short)(x + U(12)), (short)(y + U(11)));
        FillBox((short)(x + U(10)), (short)(y + U(7)),
                (short)(x + U(12)), (short)(y + U(9)));
    }
}

/* Where particle i of four sits, from the cell's centre. */
static void FxOffset(short kind, short i, short spread, short u, short *dx,
                     short *dy)
{
    if (kind == ART_FX_PICKUP) {    /* a cross, not a square */
        *dx = (short)(i == 0 ? -spread : i == 1 ? spread : 0);
        *dy = (short)(i == 2 ? -spread : i == 3 ? spread : 0);
        return;
    }
    *dx = (short)((i & 1) ? spread : -spread);
    *dy = (short)((i & 2) ? spread : -spread);
    if (kind == ART_FX_DUST) *dy = (short)(U(5) - ((i & 2) ? U(1) : 0));
}

/* Show only: small, and never shaped like flame. */
static void ShapeEffect(short kind, short frame, short x, short y, short u,
                        int maskPass)
{
    short spread = U(2 + frame);
    short size = U(kind == ART_FX_PICKUP ? 2 : 3) - frame / 2;
    short i;

    if (size < 1) size = 1;
    Ink(kind == ART_FX_PICKUP ? 0xFFFF99UL
        : kind == ART_FX_CHIPS ? 0x996633UL : 0xBBBBBBUL, 1);
    if (maskPass) ForeColor(blackColor);
    for (i = 0; i < 4; i++) {
        short dx, dy;
        short l, t;

        FxOffset(kind, i, spread, u, &dx, &dy);
        l = (short)(x + u / 2 + dx - size / 2);
        t = (short)(y + u / 2 + dy - size / 2);
        if (kind == ART_FX_CHIPS) {
            FillBox(l, t, (short)(l + size), (short)(t + size));
        } else {
            FillDot(l, t, (short)(l + size + 1), (short)(t + size + 1));
        }
    }
}

static void ShapeIcon(short icon, short x, short y, short u, int maskPass)
{
    if (icon < ART_COLOURS) {               /* portrait */
        ShapeBody(icon, (short)(x + U(2)), (short)(y + U(2)),
                  (short)(x + u - U(2)), (short)(y + u - U(2)), maskPass);
        if (!maskPass) {
            ForeColor(gGame.isMacSE && icon == 1 ? whiteColor : blackColor);
            FillBox((short)(x + U(5)), (short)(y + U(6)),
                    (short)(x + U(7)), (short)(y + U(9)));
            FillBox((short)(x + U(9)), (short)(y + U(6)),
                    (short)(x + U(11)), (short)(y + U(9)));
        }
        return;
    }
    /* the rest: a black card with a white mark */
    ForeColor(blackColor);
    FillBox((short)(x + U(1)), (short)(y + U(1)),
            (short)(x + u - U(1)), (short)(y + u - U(1)));
    if (maskPass) return;
    Ink(icon == ART_ICON_TROPHY ? 0xFFCC00UL : 0xFFFFFFUL, 0);
    switch (icon) {
    case ART_ICON_TROPHY:
        FillBox((short)(x + U(4)), (short)(y + U(3)),
                (short)(x + U(12)), (short)(y + U(8)));
        FillBox((short)(x + U(7)), (short)(y + U(8)),
                (short)(x + U(9)), (short)(y + U(12)));
        FillBox((short)(x + U(5)), (short)(y + U(12)),
                (short)(x + U(11)), (short)(y + U(13)));
        break;
    case ART_ICON_BOT:
        FrameBox((short)(x + U(3)), (short)(y + U(4)),
                 (short)(x + U(13)), (short)(y + U(13)));
        FillBox((short)(x + U(5)), (short)(y + U(6)),
                (short)(x + U(7)), (short)(y + U(8)));
        FillBox((short)(x + U(9)), (short)(y + U(6)),
                (short)(x + U(11)), (short)(y + U(8)));
        FillBox((short)(x + U(7)), (short)(y + U(2)),
                (short)(x + U(9)), (short)(y + U(4)));
        break;
    default:                /* ready: a tick */
        PenSize(U(2) > 0 ? U(2) : 1, U(2) > 0 ? U(2) : 1);
        MoveTo((short)(x + U(3)), (short)(y + U(8)));
        LineTo((short)(x + U(6)), (short)(y + U(11)));
        LineTo((short)(x + U(12)), (short)(y + U(4)));
        PenSize(1, 1);
        break;
    }
}

/* A ring round the actor, which stays readable inside it; breaking, the ring
 * comes apart into four corners that fly outwards. */
static void ShapeShield(short frame, short x, short y, short u, int maskPass)
{
    short d = (short)(frame - ART_SHIELD_BREAK);
    short l = (short)(x + U(1)), t = (short)(y + U(2));
    short r = (short)(x + u - U(1)), b = (short)(y + u + u / 2 - U(1));
    short i, side = U(2);
    Rect rc;

    Ink(maskPass ? 0x000000UL : 0x66CCFFUL, maskPass);
    if (d < 0) {
        SetRect(&rc, l, t, r, b);
        FrameOval(&rc);
        /* the glint goes round the four quarters */
        i = (short)(frame & 3);
        FillBox((short)((i == 1 || i == 2) ? r - U(5) : l + U(3)),
                (short)((i & 2) ? b - U(6) : t + U(3)),
                (short)((i == 1 || i == 2) ? r - U(3) : l + U(5)),
                (short)((i & 2) ? b - U(4) : t + U(5)));
        return;
    }
    for (i = 0; i < 4; i++) {
        short sx = (short)((i & 1) ? r - U(5) + U(d) : l + U(3) - U(d));
        short sy = (short)((i & 2) ? b - U(5) + U(d) : t + U(3) - U(d));
        FillBox(sx, sy, (short)(sx + side), (short)(sy + side));
    }
}

/* The effect a row of the sheet shows: see artdefs.h. */
static short FxKind(short row)
{
    if (gGame.isMacSE) return row == 0 ? ART_FX_PICKUP : ART_FX_CHIPS;
    if (row >= ART_FX_ROW_CHIPS) return ART_FX_CHIPS;
    return row >= ART_FX_ROW_SMOKE ? ART_FX_SMOKE : row;
}

static void DrawShapes(short which, int maskPass)
{
    const Sheet *s = &gSheet[which];
    short u = gGame.tileSize;
    short c, r;

    for (r = 0; r < SheetRows(which); r++) {
        for (c = 0; c < kSheetCols[which]; c++) {
            short x = (short)(c * s->pitch);
            short y = (short)(r * s->cellH);
            /* 1-bit tiles other than crumbles are opaque */
            switch (which) {
            case SHEET_TILES:   ShapeTile(c, r, x, y, u, maskPass); break;
            case SHEET_PLAYERS:
                ShapePlayer((short)(c + (r % ART_POSE_ROWS) * ART_POSE_COLS),
                            (short)(r / ART_POSE_ROWS), x, y, u, maskPass);
                break;
            case SHEET_FX:
                ShapeEffect(FxKind(r), c, x, y, u, maskPass);
                break;
            case SHEET_BOMBS:   ShapeBomb(c, x, y, u, maskPass); break;
            case SHEET_FLAME:
                ShapeFlame(c, (short)(gGame.isMacSE ? r + ART_SE_FLAME_FIRST
                                      : r), x, y, u, maskPass);
                break;
            case SHEET_POWER:   ShapePower(c, r, x, y, u, maskPass); break;
            case SHEET_SHIELD:  ShapeShield(c, x, y, u, maskPass); break;
            case SHEET_MARKS:   ShapeMark(c, r, x, y, u, maskPass); break;
            default:            ShapeIcon(c, x, y, u, maskPass); break;
            }
        }
    }
    NormalColours();
}

/* ==== Sheet loading ==== */

static void SetLoaded(short which, int ok)
{
    Sheet *s = &gSheet[which];
    CellSize *c = &gCell[which];
    short top = (short)(LOW_SKIP(s->cellH));

    s->ok = ok;
    c->w = (unsigned char)(ok ? s->cellW : 0);
    c->h = (unsigned char)(ok ? s->cellH : 0);
    c->lowTop = (unsigned char)(ok ? top : 0);
    c->lowH = (unsigned char)(ok ? s->cellH - top : 0);
}

static void FreeSheet(short which)
{
    Sheet *s = &gSheet[which];

    if (gGame.isMacSE) {
        if (s->ok) {
            DisposePtr((Ptr)s->bits);
            DisposePtr((Ptr)s->mask);
            if (s->packed != NULL) DisposePtr((Ptr)s->packed);
        }
        s->packed = NULL;
        gPacked[which].count = 0;
        SetLoaded(which, FALSE);
        return;
    }
    if (s->gw != NULL) DisposeGWorld(s->gw);
    if (s->maskBM.baseAddr != NULL) DisposePtr(s->maskBM.baseAddr);
    s->gw = NULL;
    s->maskBM.baseAddr = NULL;
    SetLoaded(which, FALSE);
}

/* A sheet picture must be exactly the size of its grid: art made for another
 * layout is worse than the shapes. */
static PicHandle SheetPicture(short id, short w, short h)
{
    PicHandle pic = GetPicture(id);
    const Rect *f;

    if (pic == NULL) return NULL;
    f = &(**pic).picFrame;
    if (f->right - f->left != w || f->bottom - f->top != h) {
        CLOG_WARN("PICT %d is not %dx%d, using shapes", (int)id, (int)w,
                  (int)h);
        ReleaseResource((Handle)pic);
        return NULL;
    }
    return pic;
}

static void OpenBitsPort(GrafPort *port, BitMap *bits)
{
    OpenPort(port);
    SetPortBits(bits);
    port->portRect = bits->bounds;
    RectRgn(port->visRgn, &bits->bounds);
    ClipRect(&bits->bounds);
}

static int AllocBits(BitMap *bm, short width, short height)
{
    short rowBytes = (short)(((width + 31) / 32) * 4);

    bm->baseAddr = NewPtrClear((long)rowBytes * height);
    bm->rowBytes = rowBytes;
    SetRect(&bm->bounds, 0, 0, width, height);
    return bm->baseAddr != NULL;
}

/* Draw a PICT, or the fallback shapes, into a bitmap. */
static void DrawIntoBits(BitMap *bm, PicHandle pic, short which, int maskPass)
{
    GrafPtr save;

    GetPort(&save);
    OpenBitsPort(&gDrawPort, bm);
    EraseRect(&bm->bounds);
    if (pic != NULL) {
        DrawPicture(pic, &bm->bounds);
    } else {
        DrawShapes(which, maskPass);
    }
    SetPort(save);
    ClosePort(&gDrawPort);
}

/* Draw a packed sheet picture and spread its cells to the blitter's pitch.
 * CopyBits does the sub-word shifting, once, at load time. */
static int LoadPacked(BitMap *dst, PicHandle pic, short which)
{
    const Sheet *s = &gSheet[which];
    BitMap packed;
    short c, r, cw = s->cellW, ch = s->cellH;
    GrafPtr save;

    if (!AllocBits(&packed, (short)(kSheetCols[which] * cw),
                   (short)(SheetRows(which) * ch))) {
        return FALSE;
    }
    DrawIntoBits(&packed, pic, which, FALSE);
    GetPort(&save);
    OpenBitsPort(&gDrawPort, dst);
    for (r = 0; r < SheetRows(which); r++) {
        for (c = 0; c < kSheetCols[which]; c++) {
            Rect from, to;
            SetRect(&from, (short)(c * cw), (short)(r * ch),
                    (short)((c + 1) * cw), (short)((r + 1) * ch));
            to = from;
            OffsetRect(&to, (short)(c * (s->pitch - cw)), 0);
            CopyBits(&packed, dst, &from, &to, srcCopy, NULL);
        }
    }
    SetPort(save);
    ClosePort(&gDrawPort);
    DisposePtr(packed.baseAddr);
    return TRUE;
}

/* Is this cell of a sheet ever drawn over the field?  Of the tiles only what
 * breaks and the mark of a falling wall: the rest is the field. */
static int OverField(short which, short col)
{
    return which != SHEET_TILES
           || (col >= ART_TILE_CRUMBLE && col <= ART_TILE_FALLING);
}

/* Lays out the cells of a sheet the field is drawn from for speed. Short of
 * memory, it goes without. */
static void PackSheet(short which)
{
    Sheet *s = &gSheet[which];
    short cells = (short)(kSheetCols[which] * SheetRows(which));
    long longs;
    unsigned int *pairs;
    Blit1Src cell;
    short c, r, i = 0, used = 0;

    for (c = 0; c < kSheetCols[which]; c++) used += OverField(which, c);
    longs = (long)used * SheetRows(which) * s->cellH * 2;
    s->packed = NULL;
    gPacked[which].count = 0;
    if (which == SHEET_BIG || which == SHEET_ICONS
        || s->cellW > BLIT1_PACK_W || s->cellH > BLIT1_PACK_H) return;
    s->packed = (Blit1Packed *)NewPtr((long)cells * sizeof(Blit1Packed)
                                      + longs * 2 * sizeof(unsigned int));
    if (s->packed == NULL) return;
    gPacked[which].cells = s->packed;
    gPacked[which].half = longs;
    gPacked[which].cols = kSheetCols[which];
    gPacked[which].count = (unsigned short)cells;
    gPacked[which].h = s->cellH;
    pairs = (unsigned int *)(s->packed + cells);
    cell.rowWords = s->rowWords;
    cell.w = s->cellW;
    cell.h = s->cellH;
    for (r = 0; r < SheetRows(which); r++) {
        for (c = 0; c < kSheetCols[which]; c++) {
            long at = (long)r * s->cellH * s->rowWords
                      + c * (BLIT1_PITCH / 16);
            cell.bits = s->bits + at;
            cell.mask = s->mask + at;
            if (!OverField(which, c)) {
                s->packed[i].pair = pairs;
                s->packed[i].first = s->packed[i].rows = 0;
                i++;
                continue;
            }
            Blit1_Pack(&cell, pairs, longs, &s->packed[i++]);
            pairs += s->cellH * 2;
        }
    }
}

static void LoadSheetMono(short which)
{
    Sheet *s = &gSheet[which];
    short packedW = (short)(kSheetCols[which] * s->cellW);
    short w = (short)(kSheetCols[which] * s->pitch);
    short h = (short)(SheetRows(which) * s->cellH);
    short id = (short)(which == SHEET_BIG ? ID_SE_BIG
                       : which == SHEET_MARKS ? ID_SE_MARKS
                       : which == SHEET_LIFE ? ID_SE_LIFECELLS
                       : kColourSheetId[which] + ID_SE_OFFSET);
    short maskId = (short)(which == SHEET_MARKS ? ID_SE_MARKS_MASK
                           : which == SHEET_LIFE ? ID_SE_LIFECELLS_MASK
                           : ID_SE_MASK + which);
    BitMap bits, mask;
    PicHandle pic, maskPic;
    int art;

    if (!AllocBits(&bits, w, h)) return;
    if (!AllocBits(&mask, w, h)) {
        DisposePtr(bits.baseAddr);
        return;
    }
    pic = SheetPicture(id, packedW, h);
    maskPic = pic != NULL ? SheetPicture(maskId, packedW, h) : NULL;
    art = pic != NULL && LoadPacked(&bits, pic, which);
    if (art) {
        if (maskPic == NULL || !LoadPacked(&mask, maskPic, which)) {
            /* no mask: the black pixels are the sprite */
            BlockMove(bits.baseAddr, mask.baseAddr, (long)bits.rowBytes * h);
        }
    } else {
        DrawIntoBits(&bits, NULL, which, FALSE);
        DrawIntoBits(&mask, NULL, which, TRUE);
    }
    if (pic != NULL) ReleaseResource((Handle)pic);
    if (maskPic != NULL) ReleaseResource((Handle)maskPic);

    s->bits = (unsigned short *)bits.baseAddr;
    s->mask = (unsigned short *)mask.baseAddr;
    s->rowWords = (short)(bits.rowBytes / 2);
    SetLoaded(which, TRUE);
    PackSheet(which);
    CLOG_INFO("Sheet %d: %s", (int)which, art ? "PICT" : "shapes");
}

/* What the game still needs once its art is in: sound, the network and the
 * Toolbox's own. */
#define ART_SPARE   (96L * 1024)

/* Is there room for art the game can do without? */
static int Room(long bytes)
{
    return FreeMem() >= bytes + ART_SPARE;
}

/* ---- Bombs with their marks on (1-bit) ----
 * Drawn as two sprites, a mark costs the field as much again as its bomb; laid
 * on the bomb once, it costs nothing. */

#define ARMED_CELLS     (ART_COLOURS * ART_MARK_SCORCH * ART_BOMB_FRAMES)

static unsigned char gArmed[ARMED_CELLS];   /* 1: the cell is made */
static short gArmNext;          /* how far Renderer_PrepareMarks has got */

/* Takes the room for the sheet; without it the marks stay sprites. */
static void AllocArmed(void)
{
    Sheet *s = &gSheet[SHEET_ARMED];
    short rows = SheetRows(SHEET_ARMED);
    short rowWords = (short)(ART_BOMB_FRAMES * BLIT1_PITCH / 16);
    long words = (long)rows * s->cellH * rowWords;
    long pairs = (long)ARMED_CELLS * s->cellH * 2;
    long packed = (long)ARMED_CELLS * sizeof(Blit1Packed)
                  + pairs * 2 * sizeof(unsigned int);

    memset(gArmed, 0, sizeof(gArmed));
    gArmNext = 0;
    if (!gSheet[SHEET_BOMBS].ok || !gSheet[SHEET_MARKS].ok
        || !Room(words * 4 + packed)) return;
    s->bits = (unsigned short *)NewPtr(words * 2);
    s->mask = (unsigned short *)NewPtr(words * 2);
    if (s->bits == NULL || s->mask == NULL) {
        if (s->bits != NULL) DisposePtr((Ptr)s->bits);
        if (s->mask != NULL) DisposePtr((Ptr)s->mask);
        return;
    }
    s->rowWords = rowWords;
    s->packed = (Blit1Packed *)NewPtr(packed);
    gPacked[SHEET_ARMED].cells = s->packed;
    gPacked[SHEET_ARMED].half = pairs;
    gPacked[SHEET_ARMED].h = s->cellH;
    gPacked[SHEET_ARMED].cols = ART_BOMB_FRAMES;
    gPacked[SHEET_ARMED].count =
        (unsigned short)(s->packed != NULL ? rows * ART_BOMB_FRAMES : 0);
    SetLoaded(SHEET_ARMED, TRUE);
}

/* The bomb's frame with the mark of this row (colour, look) on it. */
#ifdef __GNUC__
__attribute__((noinline))       /* its frame would be made for every bomb */
#endif
static void ArmCell(short frame, short row)
{
    const Sheet *bomb = &gSheet[SHEET_BOMBS], *mark = &gSheet[SHEET_MARKS];
    Sheet *s = &gSheet[SHEET_ARMED];
    short i = (short)(row * ART_BOMB_FRAMES + frame), y, w;
    short col = (short)(frame * (BLIT1_PITCH / 16));
    long to = (long)row * s->cellH * s->rowWords + col;
    long from = col;
    long by = (long)(row / ART_MARK_SCORCH) * mark->cellH * mark->rowWords
              + (row % ART_MARK_SCORCH) * (BLIT1_PITCH / 16);
    Blit1Src cell;

    gArmed[i] = 1;
    cell.bits = s->bits + to;
    cell.mask = s->mask + to;
    cell.rowWords = s->rowWords;
    cell.w = s->cellW;
    cell.h = s->cellH;
    for (y = 0; y < s->cellH; y++) {
        for (w = 0; w < BLIT1_PITCH / 16; w++) {
            unsigned short over = mark->mask[by + w];

            s->mask[to + w] = (unsigned short)(bomb->mask[from + w] | over);
            s->bits[to + w] = (unsigned short)((bomb->bits[from + w] & ~over)
                                               | (mark->bits[by + w] & over));
        }
        to += s->rowWords;
        from += bomb->rowWords;
        by += mark->rowWords;
    }
    if (s->packed != NULL)
        Blit1_Pack(&cell,
                   (unsigned int *)(s->packed + ARMED_CELLS)
                       + (long)i * s->cellH * 2,
                   gPacked[SHEET_ARMED].half, &s->packed[i]);
}

/* The row of SHEET_ARMED to draw this bomb from, or -1: it has none. */
static short Armed(short frame, short look, short colour)
{
    short row;

    if (!gSheet[SHEET_ARMED].ok || frame < 0 || frame >= ART_BOMB_FRAMES ||
        look < 0 || look >= ART_MARK_SCORCH)
        return -1;
    row = (short)((colour & 3) * ART_MARK_SCORCH + look);
    if (!gArmed[row * ART_BOMB_FRAMES + frame]) ArmCell(frame, row);
    return row;
}

/* A cell takes a few milliseconds on an SE, felt when a bomb is first laid:
 * the next one is made here, the commonest reach first. */
void Renderer_PrepareMarks(void)
{
    short looks = ART_COLOURS * ART_BOMB_FRAMES, i;

    if (!gReady || !gSheet[SHEET_ARMED].ok) return;
    while (gArmNext < ARMED_CELLS) {
        /* look, then colour, then frame */
        i = gArmNext++;
        i = (short)(((i % looks / ART_BOMB_FRAMES) * ART_MARK_SCORCH
                     + i / looks) * ART_BOMB_FRAMES + i % ART_BOMB_FRAMES);
        if (gArmed[i]) continue;
        ArmCell((short)(i % ART_BOMB_FRAMES), (short)(i / ART_BOMB_FRAMES));
        return;
    }
}

static GWorldPtr NewColourWorld(short w, short h)
{
    GWorldPtr gw = NULL;
    Rect r;

    SetRect(&r, 0, 0, w, h);
    if (NewGWorld(&gw, 8, &r, gColours, NULL, 0) != noErr || gw == NULL) {
        return NULL;
    }
    LockPixels(WorldPixels(gw));
    /* the record too: CopyBits is given its address (WorldBits) and may move
     * memory */
    HLock((Handle)WorldPixels(gw));
    return gw;
}

static void LoadSheetColour(short which)
{
    Sheet *s = &gSheet[which];
    short w = (short)(kSheetCols[which] * s->cellW);
    short h = (short)(SheetRows(which) * s->cellH);
    short maskRow = (short)(((w + 31) / 32) * 4);
    PicHandle pic;
    PortSave save;
    Rect r;
    PixMapHandle pm;
    const unsigned char *src;
    unsigned char *dst;
    long srcRow;
    unsigned char key;
    short x, y;

    s->gw = NewColourWorld(w, h);
    s->maskBM.baseAddr = NewPtrClear((long)maskRow * h);
    if (s->gw == NULL || s->maskBM.baseAddr == NULL) return;
    s->maskBM.rowBytes = maskRow;
    SetRect(&s->maskBM.bounds, 0, 0, w, h);

    pm = WorldPixels(s->gw);
    src = (const unsigned char *)GetPixBaseAddr(pm);
    srcRow = (**pm).rowBytes & 0x3FFF;
    SetRect(&r, 0, 0, w, h);

    SaveCurrentPort(&save);
    SetGWorld(s->gw, NULL);
    SetColour(0xFF00FFUL);      /* magenta is transparent */
    PaintRect(&r);
    key = src[0];
    NormalColours();
    pic = SheetPicture(kColourSheetId[which], w, h);
    if (pic != NULL) {
        DrawPicture(pic, &r);
        ReleaseResource((Handle)pic);
    } else {
        DrawShapes(which, FALSE);
    }
    RestorePort(&save);

    dst = (unsigned char *)s->maskBM.baseAddr;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (src[x] != key) dst[x >> 3] |= (unsigned char)(0x80 >> (x & 7));
        }
        src += srcRow;
        dst += maskRow;
    }
    SetLoaded(which, TRUE);
    CLOG_INFO("Sheet %d: %s", (int)which, pic != NULL ? "PICT" : "shapes");
}

/* ==== Cells ==== */

/* where DrawCell() draws, and what it clips to */
#define INTO_FIELD      0   /* sprite over the field, in the work buffer */
#define INTO_WINDOW     1   /* sprite anywhere in the window */
#define INTO_BACKGROUND 2   /* tile into the background buffer, opaque */
#define INTO_STAMP      3   /* 1-bit: a mark onto the background, masked */

/* Added to a sheet number: draw every other pixel of the cell, so a player
 * who is safe for a moment stays in sight. It is part of the sprite's look,
 * so the frame plan redraws when it comes and goes. */
#define SPRITE_FAINT   BLIT1_FAINT
#define SPRITE_LOW     0x40    /* only the lower part of the cell */
#define SPRITE_FLAGS   (SPRITE_FAINT | SPRITE_LOW)
#define FAINT_ROWS     48           /* the tallest actor cell */
#define FAINT_BYTES    4            /* a row of up to 32 pixels */

/* Swap a 1-bit cell for a copy of it with a checkered mask. */
static void FaintCell1(GkCell1 *cell)
{
    static unsigned short bits[FAINT_ROWS * 2], mask[FAINT_ROWS * 2];
    const unsigned short *from = (const unsigned short *)cell->bits;
    const unsigned short *through = (const unsigned short *)cell->mask;
    short words = (short)((cell->w + 15) / 16);
    short r, i;

    for (r = 0; r < cell->h; r++) {
        unsigned short odd = (unsigned short)((r & 1) ? 0x5555 : 0xAAAA);
        long row = (long)r * (cell->step / 2);

        for (i = 0; i < words; i++) {
            bits[r * 2 + i] = from[row + i];
            mask[r * 2 + i] = (unsigned short)(through[row + i] & odd);
        }
    }
    cell->bits = (const unsigned char *)bits;
    cell->mask = (const unsigned char *)mask;
    cell->step = 4;
}

static int Meets(const Rect *a, const Rect *b)
{
    return a->left < b->right && b->left < a->right
        && a->top < b->bottom && b->top < a->bottom;
}

/*
 * A sprite on a screen. Patching: FALSE if it lies outside what is being
 * redrawn, since the blitters pay no heed to the clip. Its place is noted
 * so that a later patch touching it can take in the whole of it.
 */
static int LogSprite(short x, short y, short w, short h)
{
    Rect r;
    short i;

    SetRect(&r, x, y, (short)(x + w), (short)(y + h));
    if (gPatchCount > 0) {
        for (i = 0; i < gPatchCount && !Meets(&r, &gPatch[i]); i++) { }
        if (i == gPatchCount) return FALSE;
    }
    for (i = 0; i < gDrawnCount && i < LOG_MAX; i++) {
        if (gDrawn[i].left == r.left && gDrawn[i].top == r.top
            && gDrawn[i].right == r.right && gDrawn[i].bottom == r.bottom)
            return TRUE;
    }
    if (gDrawnCount < LOG_MAX) gDrawn[gDrawnCount] = r;
    if (gDrawnCount <= LOG_MAX) gDrawnCount++;
    return TRUE;
}

/* One cell of a sheet, resolved: what DrawCell hands to either tier. */
typedef struct {
    Sheet *s;
    short col, row, skip, h, into, faint;
} CellPick;

/* 1-bit: the blitter, into one of the two buffers. */
static void DrawCell1(const CellPick *p, short x, short y)
{
    const Sheet *s = p->s;
    int opaque = (p->into == INTO_BACKGROUND);
    int background = opaque || (p->into == INTO_STAMP);
    GkPic to;
    GkCell1 cell;
    BitMap *bm = background ? &gBgBits : &gWorkBits;
    /* 16 bits times 16: no call for a long multiply */
    long offset = (long)(short)(p->row * s->cellH + p->skip) * s->rowWords
                  + p->col * (BLIT1_PITCH / 16);

    to.bits = (unsigned char *)bm->baseAddr;
    to.rowBytes = bm->rowBytes;
    to.w = (p->into == INTO_WINDOW) ? gGame.winWidth : gGame.playWidth;
    to.h = (p->into == INTO_WINDOW) ? gGame.winHeight : gGame.playHeight;
    to.deep = 0;
    cell.bits = (const unsigned char *)(s->bits + offset);
    cell.mask = opaque ? NULL : (const unsigned char *)(s->mask + offset);
    cell.step = (short)(s->rowWords * 2);
    cell.w = s->cellW;
    cell.h = p->h;
    if (p->faint && cell.mask != NULL && cell.w <= FAINT_BYTES * 8
        && cell.h <= FAINT_ROWS) {
        FaintCell1(&cell);
    }
    GkBits1_Cell(&to, x, y, &cell);
}

/* Colour: straight from the sheet's world to the buffer. Every world has 8
 * bits a pixel and the same colours, and its pixels stay locked. */
static void DrawCellColour(const CellPick *p, short x, short y)
{
    const Sheet *s = p->s;
    int masked = (p->into != INTO_BACKGROUND);
    GWorldPtr into = masked ? gWorkWorld : gBgWorld;
    CellClip c;

    c.dx = x;
    c.dy = y;
    c.sx = (short)(p->col * s->cellW);
    c.sy = (short)(p->row * s->cellH + p->skip);
    c.w = s->cellW;
    c.h = p->h;
    if (!Clip_Cell(&c,
                   (p->into == INTO_WINDOW) ? gGame.winWidth : gGame.playWidth,
                   (p->into == INTO_WINDOW) ? gGame.winHeight
                                            : gGame.playHeight)) return;
    if (masked) {
        PixMapHandle to = WorldPixels(into);
        PixMapHandle from = WorldPixels(s->gw);
        long toRow = (**to).rowBytes & 0x3FFF;
        Blit8Src src;

        src.pixels = (const unsigned char *)GetPixBaseAddr(from);
        src.mask = (const unsigned char *)s->maskBM.baseAddr;
        src.rowBytes = (**from).rowBytes & 0x3FFF;
        src.maskRowBytes = s->maskBM.rowBytes;
        src.x = c.sx;
        src.y = c.sy;
        src.faint = p->faint;
        Blit8_Masked((unsigned char *)GetPixBaseAddr(to) + c.dy * toRow + c.dx,
                     toRow, &src, c.w, c.h);
    } else {
        Rect from, to;

        SetRect(&from, c.sx, c.sy, (short)(c.sx + c.w), (short)(c.sy + c.h));
        SetRect(&to, c.dx, c.dy, (short)(c.dx + c.w), (short)(c.dy + c.h));
        CopyBits(WorldBits(s->gw), WorldBits(into), &from, &to, srcCopy, NULL);
    }
}

/*
 * Draw one sheet cell at x, y in the work (or background) buffer, clipped to
 * boundW x boundH. The buffer's port must be current on the colour tier.
 */
static void DrawCell(short which, short col, short row, short x, short y,
                     short into)
{
    CellPick p;
    int low = (which & SPRITE_LOW) != 0;

    p.into = into;
    p.faint = (which & SPRITE_FAINT) != 0;
    which = (short)(which & ~SPRITE_FLAGS);
    p.s = &gSheet[which];
    if (!p.s->ok) return;
    p.skip = (short)(low ? LOW_SKIP(p.s->cellH) : 0);
    p.h = (short)(p.s->cellH - p.skip);    /* y is the top of what is drawn */
    p.col = (col < 0 || col >= kSheetCols[which]) ? 0 : col;
    p.row = (row < 0 || row >= SheetRows(which)) ? 0 : row;
    if (into == INTO_WINDOW && gScreenInWork
        && !LogSprite(x, y, p.s->cellW, p.h)) return;
    if (gGame.isMacSE) {
        DrawCell1(&p, x, y);
        return;
    }
    DrawCellColour(&p, x, y);
}

/* A sprite anywhere on a screen, drawn at once. */
static void DrawOnScreen(short which, short col, short row, short x, short y)
{
    const Sheet *s = &gSheet[which & ~SPRITE_FLAGS];
    PortSave save;

    if (!gReady || !s->ok) return;
    if (which & SPRITE_LOW) y = (short)(y + LOW_SKIP(s->cellH));
    if (!gGame.isMacSE) EnterBuffer(&save, FALSE);
    DrawCell(which, col, row, x, y, INTO_WINDOW);
    if (!gGame.isMacSE) RestorePort(&save);
}

/* Or one over the field, collected until Plan_Resolve: up to a hundred a
 * frame, so it goes into its callers, which all name their sheet. */
#ifdef __GNUC__
__attribute__((always_inline)) static __inline__
#else
static
#endif
void DrawSprite(short which, short col, short row, short x, short y)
{
    const CellSize *c = &gCell[which & ~SPRITE_FLAGS];
    PlanSprite *q;

    if (gScreenInWork) {
        DrawOnScreen(which, col, row, x, y);
        return;
    }
    if (c->w == 0) return;
    q = gPlan->next;
    q->x = x;
    q->y = (which & SPRITE_LOW) ? (short)(y + c->lowTop) : y;
    q->w = c->w;
    q->h = (which & SPRITE_LOW) ? c->lowH : c->h;
    q->which = (unsigned char)which;
    q->col = (unsigned char)col;
    q->row = (unsigned short)row;
    Plan_Added(gPlan);
}

/* ==== Dirty tiles and background ==== */

void Renderer_MarkDirty(short col, short row)
{
    if (!gReady || col < 0 || col >= gCols || row < 0 || row >= gRows) return;
    gPlan->dirty[row] |= (TileBits)(1 << col);
}

/* Cover the flowers of the garden border tile drawn at x, y
 * (ART_HEDGE_PICK), colour only; the background's port must be current. */
static void CoverFlowers(short x, short y, short pick)
{
    static const unsigned char kAt[ART_HEDGE_FLOWERS][4] = ART_HEDGE_RECTS;
    const Sheet *s = &gSheet[SHEET_TILES];
    short ts = gGame.tileSize, left = (short)(ART_TILE_BORDER * s->cellW);
    short i;
    Rect from, to;

    for (i = 0; i < ART_HEDGE_FLOWERS; i++) {
        if (!(pick & (1 << i))) continue;
        SetRect(&to, (short)(kAt[i][0] * ts / 64), (short)(kAt[i][1] * ts / 64),
                (short)(kAt[i][2] * ts / 64), (short)(kAt[i][3] * ts / 64));
        from = to;
        OffsetRect(&from, left, (short)(ART_HEDGE_COVER * ts / 64));
        OffsetRect(&to, x, y);
        CopyBits(WorldBits(s->gw), WorldBits(gBgWorld), &from, &to, srcCopy,
                 NULL);
    }
}

/* The tiles of a row that are others than when it was last looked at. */
static TileBits RowChanged(const TileMap *map, short r)
{
    static unsigned char seen[MAX_GRID_ROWS][MAX_GRID_COLS];
    const unsigned char *is = map->tiles[r];
    unsigned char *was = seen[r];
    TileBits changed = 0;
    short c;

    for (c = 0; c < gCols; c++, is++, was++) {
        if (*is == *was) continue;
        *was = *is;
        changed |= (TileBits)(1 << c);
    }
    return changed;
}

/* The scorches in the background now, and the words on its top row. */
static TileBits gStamped[MAX_GRID_ROWS];
static struct { const char *text; short from, to; } gTopWords;  /* columns */

/* Those of a row's tiles in `look` whose picture changed. */
static void RebuildRow(const TileMap *map, short r, TileBits look)
{
    short c, col, ts = gGame.tileSize;

    for (c = 0; look; c++, look >>= 1) {
        if (!(look & 1)) continue;
        col = Renderer_TileColumn(map, c, r, gCols, gRows,
                                  gGame.isMacSE);
        if (gBgValid && gTileArt[r][c] == (unsigned char)(col + 1)) continue;
        gTileArt[r][c] = (unsigned char)(col + 1);
        DrawCell(SHEET_TILES, col, gTheme, (short)(c * ts), (short)(r * ts),
                 INTO_BACKGROUND);
        if (col == ART_TILE_BORDER && gTheme == 0 && !gGame.isMacSE
            && gSheet[SHEET_TILES].ok) {
            CoverFlowers((short)(c * ts), (short)(r * ts),
                         (short)ART_HEDGE_PICK(c, r));
        }
        gPlan->dirty[r] |= (TileBits)(1 << c);
        gStamped[r] &= (TileBits)~(1 << c);    /* drawn over */
        if (r == 0) gTopWords.text = NULL;
    }
}

/* Redraws only the tiles whose picture changed. That hangs on the map's tile
 * and the three above it, and on those to its left and right. */
void Renderer_RebuildBackground(void)
{
    const TileMap *map = TileMap_Get();
    PortSave save;
    TileBits changed, near, above = 0, all;
    short r;

    gNeedRebuild = FALSE;
    if (!gReady) return;
    gCols = TileMap_GetCols();
    gRows = TileMap_GetRows();
    gPlan->cols = gCols;
    gPlan->rows = gRows;
    gPlan->tile = gGame.tileSize;
    all = (TileBits)((1UL << gCols) - 1);

    if (!gGame.isMacSE) EnterBuffer(&save, TRUE);
    for (r = 0; r < gRows; r++) {
        changed = RowChanged(map, r);
        near = (TileBits)(changed | above);
        near |= (TileBits)(near << 1 | near >> 1);
        RebuildRow(map, r, (TileBits)(gBgValid ? near & all : all));
        above = changed;
    }
    if (!gGame.isMacSE) RestorePort(&save);
    gBgValid = TRUE;
}

void Renderer_RequestRebuildBackground(void)
{
    gNeedRebuild = TRUE;
}

void Renderer_SetTheme(short theme)
{
    if (theme < 0 || theme >= ART_THEMES) theme = 0;
    if (theme == gTheme) return;
    gTheme = theme;
    gBgValid = FALSE;
    gNeedRebuild = TRUE;
}

int Renderer_StampScorches(const TileBits *want)
{
    short r, c, ts = gGame.tileSize;

    if (!gGame.isMacSE || !gReady || !gBgValid) return 0;
    for (r = 0; r < gRows; r++) {
        TileBits diff = (TileBits)(want[r] ^ gStamped[r]);

        if (!diff) continue;
        for (c = 0; c < gCols; c++) {
            if (!(diff & (1 << c))) continue;
            if (want[r] & (1 << c)) {
                DrawCell(SHEET_MARKS, ART_MARK_SCORCH, 0, (short)(c * ts),
                         (short)(r * ts), INTO_STAMP);
            } else {
                DrawCell(SHEET_TILES, (short)(gTileArt[r][c] - 1), gTheme,
                         (short)(c * ts), (short)(r * ts), INTO_BACKGROUND);
            }
        }
        gPlan->dirty[r] |= diff;
        gStamped[r] = want[r];
    }
    return 1;
}

/* The background's tiles that are to be restored, into the work buffer. */
static void RestoreTiles(void)
{
    PixMapHandle from, to;
    const unsigned char *src;
    unsigned char *dst;
    TileBits row;
    short fromRow, toRow, r, start, len, ts = gGame.tileSize;

    if (gGame.isMacSE) {
        Copy_Tiles((unsigned char *)gWorkBits.baseAddr, gWorkBits.rowBytes,
                   (const unsigned char *)gBgBits.baseAddr, gBgBits.rowBytes,
                   gPlan->dirty, gRows);
        return;
    }
    /* a byte a pixel, and both have our colours */
    from = WorldPixels(gBgWorld);
    to = WorldPixels(gWorkWorld);
    src = (const unsigned char *)GetPixBaseAddr(from);
    dst = (unsigned char *)GetPixBaseAddr(to);
    fromRow = (short)((**from).rowBytes & 0x3FFF);
    toRow = (short)((**to).rowBytes & 0x3FFF);
    for (r = 0; r < gRows; r++) {
        row = gPlan->dirty[r];
        while (row) {
            Dirty_NextRun(&row, &start, &len);
            GkBits1_Copy(dst + (long)r * ts * toRow, toRow,
                         src + (long)r * ts * fromRow, fromRow,
                         (short)(start * ts), (short)((start + len) * ts), ts);
        }
    }
}

/* ==== Big bombers ==== */

#define BIG_SPARE   (96L * 1024)    /* left free once they are in */

static int gBigTried;               /* and failed, on this screen */
static void FreeScreenPieces(void);

static void FreeBig(void)
{
    /* the Mac SE's is 34 K: kept, for loading it takes two seconds */
    if (gGame.isMacSE) return;
    FreeSheet(SHEET_BIG);
    gBigTried = FALSE;
}

/*
 * For the lobby and the score card: in while they are up, out before a round.
 * FALSE when the art is missing or memory is short.
 */
static int LoadBig(void)
{
    const Sheet *s = &gSheet[SHEET_BIG];
    short w = (short)(kSheetCols[SHEET_BIG] * s->cellW);
    short h = (short)(kSheetRows[SHEET_BIG] * s->cellH);
    long bytes, total, contig;
    PicHandle pic;
    PortSave save;

    if (s->ok) return TRUE;
    if (!gReady || gBigTried) return FALSE;
    gBigTried = TRUE;

    /* the sheet and its mask; the packed picture takes a third as much
       again while it loads (96 K of 297 K in colour) */
    bytes = gGame.isMacSE
        ? 2L * (kSheetCols[SHEET_BIG] * BLIT1_PITCH / 8) * h
        : (long)w * h + (long)w * h / 8;
    PurgeSpace(&total, &contig);
    if (total < bytes + bytes / 2 + BIG_SPARE || contig < bytes) {
        CLOG_WARN("No big bombers: %ld free", total);
        return FALSE;
    }
    pic = SheetPicture((short)(gGame.isMacSE ? ID_SE_BIG
                               : kColourSheetId[SHEET_BIG]), w, h);
    if (pic == NULL) return FALSE;
    ReleaseResource((Handle)pic);

    SaveCurrentPort(&save);
    if (gGame.isMacSE) {
        LoadSheetMono(SHEET_BIG);
    } else {
        LoadSheetColour(SHEET_BIG);
    }
    RestorePort(&save);
    if (!s->ok) FreeSheet(SHEET_BIG);
    return s->ok;
}

/* The work buffer holds a menu or nothing: make it a game frame again. */
static void EnterGameFrame(void)
{
    PortSave save;

    if (!gScreenInWork) return;
    FreeBig();
    FreeScreenPieces();
    gScreenShown = FALSE;
    gScreenInWork = FALSE;
    gBandsValid = FALSE;
    Plan_Reset(gPlan);
    EnterBuffer(&save, FALSE);
    FillBox(gGame.playWidth, 0, gGame.winWidth, gGame.winHeight);
    RestorePort(&save);
}

static void DrawPlanned(void)
{
    const PlanSprite *sprites = Plan_Sprites(gPlan), *q;
    short i;

    if (gGame.isMacSE) {
        Blit1Surf field;

        field.base = (unsigned short *)gWorkBits.baseAddr;
        field.rowWords = (short)(gWorkBits.rowBytes / 2);
        field.width = gGame.playWidth;
        field.height = gGame.playHeight;
        i = 0;
        while ((i = Blit1_DrawList(&field, gPacked, gPlan, i))
               < gPlan->count) {
            q = &sprites[i++];
            DrawCell(q->which, q->col, q->row, q->x, q->y, INTO_FIELD);
        }
        return;
    }
    for (i = 0, q = sprites; i < gPlan->count; i++, q++) {
        if (gPlan->draw[i])
            DrawCell(q->which, q->col, q->row, q->x, q->y, INTO_FIELD);
    }
}

/* Restore what has to be, then draw the sprites that stand on it. */
static void FinishSprites(void)
{
    PortSave save;

    if (gPlanned) return;
    gPlanned = TRUE;

    PROF_BEGIN(PROF_RESTORE);
    Plan_Resolve(gPlan);
    if (!gGame.isMacSE) EnterBuffer(&save, FALSE);
    RestoreTiles();
    PROF_END(PROF_RESTORE);

    PROF_BEGIN(PROF_SPRITES);
    DrawPlanned();
    if (!gGame.isMacSE) RestorePort(&save);
    PROF_END(PROF_SPRITES);
}

void Renderer_BeginFrame(void)
{
    if (!gReady) return;
    if (gNeedRebuild || !gBgValid) Renderer_RebuildBackground();
    EnterGameFrame();
    Plan_Begin(gPlan);
    gPlanned = FALSE;
}

void Renderer_BeginSpriteDraw(void)
{
}

void Renderer_EndSpriteDraw(void)
{
    if (gReady) FinishSprites();
}

/* ==== Sprites ==== */

/* how: 0 or SPRITE_FAINT */
static void DrawPose(short how, short colour, short x, short y, short pose)
{
    y = (short)(y - gGame.tileSize / 2);
    if (pose >= ART_POSE_MOOD) {
        if (gSheet[SHEET_MOODS].ok) {
            DrawSprite((short)(SHEET_MOODS | how), (short)(pose - ART_POSE_MOOD),
                       (short)(colour & 3), x, y);
            return;
        }
        pose = Renderer_SmallPose(pose);
    }
    if (pose < 0 || pose >= ART_POSES) pose = ART_POSE_STAND(DIR_DOWN);
    DrawSprite((short)(SHEET_PLAYERS | how), ART_PLAYER_COL(pose),
               ART_PLAYER_ROW(colour & 3, pose), x, y);
}

void Renderer_DrawActor(short colour, short pixelX, short pixelY, short pose)
{
    DrawPose(0, colour, pixelX, pixelY, pose);
}

void Renderer_DrawActorBig(short colour, short cx, short bottom, short pose,
                           short times)
{
    short t = gGame.tileSize;
    short col = (short)(Renderer_ActorScale(times) > 1
                        ? Renderer_BigColumn(pose) : -1);

    if (col < 0) {
        Renderer_DrawActor(colour, (short)(cx - t / 2), (short)(bottom - t),
                           Renderer_SmallPose(pose));
        return;
    }
    DrawSprite(SHEET_BIG, (short)(col * 2), (short)(colour & 3),
               (short)(cx - t), (short)(bottom - 3 * t));
    DrawSprite(SHEET_BIG, (short)(col * 2 + 1), (short)(colour & 3),
               cx, (short)(bottom - 3 * t));
}

short Renderer_ActorScale(short times)
{
    return (short)(times >= ART_BIG_SCALE_CLASSIC && LoadBig()
                   ? ART_BIG_SCALE_CLASSIC : 1);
}

static void DrawMarkedBomb(short low, short pixelX, short pixelY, short frame,
                           short look, short colour)
{
    short row = Armed(frame, look, colour);

    if (row >= 0) {
        DrawSprite((short)(SHEET_ARMED | low), frame, row, pixelX, pixelY);
        return;
    }
    DrawSprite((short)(SHEET_BOMBS | low), frame, 0, pixelX, pixelY);
    DrawSprite((short)(SHEET_MARKS | low), look, (short)(colour & 3), pixelX,
               pixelY);
}

void Renderer_DrawBombFrame(short pixelX, short pixelY, short frame,
                            short look, short colour)
{
    DrawMarkedBomb(0, pixelX, pixelY, frame, look, colour);
}

/* The lower part again, over the legs of a bomber standing behind it. */
void Renderer_DrawBombOver(short pixelX, short pixelY, short frame,
                           short look, short colour)
{
    DrawMarkedBomb(SPRITE_LOW, pixelX, pixelY, frame, look, colour);
}

void Renderer_DrawMarks(short pixelX, short pixelY, short look, short colour)
{
    DrawSprite(SHEET_MARKS, look, (short)(colour & 3), pixelX, pixelY);
}

/* A blast lights some thirty tiles, and each is asked for in every frame. */
/* DrawSprite() written out for a row of one sheet: a big blast has dozens. */
void Renderer_DrawFlames(short row, const unsigned char *left,
                         const unsigned char *piece,
                         const unsigned char *frames)
{
    short first = (short)(gGame.isMacSE ? ART_SE_FLAME_FIRST : 0);
    short ts = gGame.tileSize, x, n, i, count = gPlan->count;
    PlanSprite *q = gPlan->next, one;

    one.w = gCell[SHEET_FLAME].w;
    one.h = gCell[SHEET_FLAME].h;
    if (gScreenInWork || one.w == 0) return;
    one.x = 0;
    one.y = (short)(row * ts);
    one.which = SHEET_FLAME;
    one.col = 0;
    one.row = 0;
    for (n = gCols; n > 0; n = (short)(n - 4), left += 4, piece += 4) {
        x = one.x;
        one.x = (short)(x + 4 * ts);
        if (!ANY4(left)) continue;
        for (i = 0; i < 4; i++, x = (short)(x + ts)) {
            if (!left[i] || count >= PLAN_SPRITES - 1) continue;
            *q = one;
            q->x = x;
            q->col = piece[i];
            q->row = (unsigned short)(frames[left[i]] - first);
            q++;
            count++;
        }
    }
    gPlan->count = count;
    gPlan->next = q;
}

/* Faint rather than gone, so the player can still be followed. */
void Renderer_DrawActorBlink(short colour, short pixelX, short pixelY,
                             short pose)
{
    DrawPose(SPRITE_FAINT, colour, pixelX, pixelY, pose);
}

void Renderer_DrawShield(short pixelX, short pixelY, short frame)
{
    if (frame < 0 || frame >= ART_SHIELD_FRAMES) return;
    DrawSprite(SHEET_SHIELD, frame, 0, pixelX,
               (short)(pixelY - gGame.tileSize / 2));
}

void Renderer_DrawPowerup(short col, short row, short type, short frame)
{
    DrawSprite(SHEET_POWER, type, frame,
               (short)(col * gGame.tileSize), (short)(row * gGame.tileSize));
}

void Renderer_DrawEffect(short pixelX, short pixelY, short kind, short frame)
{
    if (kind < 0 || kind >= ART_FX_KINDS
        || frame < 0 || frame >= ART_FX_FRAMES) return;
    /* smoke and chips are the map's own (artdefs.h) */
    if (gGame.isMacSE) {
        if (kind != ART_FX_PICKUP && kind != ART_FX_CHIPS) return;
        kind = (short)(kind == ART_FX_CHIPS ? ART_SE_FX_ROW_CHIPS + gTheme : 0);
    } else if (kind == ART_FX_CHIPS) {
        kind = (short)(ART_FX_ROW_CHIPS + gTheme);
    } else if (kind == ART_FX_SMOKE) {
        kind = (short)(ART_FX_ROW_SMOKE + gTheme);
    }
    DrawSprite(SHEET_FX, frame, kind, pixelX, pixelY);
}

void Renderer_DrawPowerups(const FloorCell *f, short n, short first)
{
    PlanSprite *q = gPlan->next;
    short frame, count = gPlan->count, w = gCell[SHEET_POWER].w;
    short h = gCell[SHEET_POWER].h;

    if (gScreenInWork || w == 0) return;
    for (; n > 0 && count < PLAN_SPRITES - 1; n--, f++) {
        if (!f->power) continue;
        frame = (short)(first + f->phase);      /* Anim_PowerFrame(c, r) */
        if (frame >= ART_POWER_FRAMES) frame -= ART_POWER_FRAMES;
        q->x = f->x;
        q->y = f->y;
        q->w = (unsigned char)w;
        q->h = (unsigned char)h;
        q->which = SHEET_POWER;
        q->col = (unsigned char)(f->power - 1);
        q->row = (unsigned short)frame;
        q++;
        count++;
    }
    gPlan->count = count;
    gPlan->next = q;
}

void Renderer_DrawCrumble(short col, short row, short frame)
{
    if (frame < 0) frame = 0;
    if (frame >= ART_CRUMBLE_FRAMES) frame = ART_CRUMBLE_FRAMES - 1;
    DrawSprite(SHEET_TILES, (short)(ART_TILE_CRUMBLE + frame), gTheme,
               (short)(col * gGame.tileSize), (short)(row * gGame.tileSize));
}

void Renderer_DrawLife(short col, short row, short frame)
{
    DrawSprite(SHEET_LIFE, frame, gTheme, (short)(col * gGame.tileSize),
               (short)(row * gGame.tileSize));
}

void Renderer_DrawFalling(short col, short row)
{
    DrawSprite(SHEET_TILES, ART_TILE_FALLING, gTheme,
               (short)(col * gGame.tileSize), (short)(row * gGame.tileSize));
}

/* ==== Presenting ==== */

static short ScreenDepth(void)
{
    GDHandle gd = GetMainDevice();
    return (**(**gd).gdPMap).pixelSize;
}

/* On an 8-bit screen, claim our colours so no translation is needed. */
static void UsePalette(WindowPtr window)
{
    if (gGame.isMacSE || gPalette == NULL || ScreenDepth() != 8) return;
    if (!gPaletteSet) {
        SetPalette(window, gPalette, TRUE);
        ActivatePalette(window);
        gPaletteSet = TRUE;
    }
}

/* TRUE when the 8-bit screen holds our colour table. The upper 8 bits decide,
 * more it cannot show: System 6 makes a 0 of the 1 a second black has, and every
 * picture was translated dot by dot, seconds for a page on a Mac II. */
static int DeviceHasOurColours(void)
{
    CTabHandle dev;
    short i;

    if (gGame.isMacSE || ScreenDepth() != 8) return FALSE;
    dev = (**(**GetMainDevice()).gdPMap).pmTable;
    if ((**dev).ctSeed != gDeviceSeed) {
        gDeviceSeed = (**dev).ctSeed;
        gDeviceMatches = (**dev).ctSize == (**gColours).ctSize;
        for (i = 0; gDeviceMatches && i <= (**gColours).ctSize; i++) {
            const RGBColor *a = &(**dev).ctTable[i].rgb;
            const RGBColor *b = &(**gColours).ctTable[i].rgb;
            gDeviceMatches = (unsigned short)((a->red ^ b->red)
                | (a->green ^ b->green) | (a->blue ^ b->blue)) < 256;
        }
    }
    return gDeviceMatches;
}

typedef struct {
    PortSave   save;
    WindowPtr  window;
    CTabHandle table;
    long       seed;
    unsigned char *screen;  /* the window's top left, when rows may go there */
} Present;

/* EqualRect without the trap. */
static int SameRect(const Rect *a, const Rect *b)
{
    return a->top == b->top && a->left == b->left && a->bottom == b->bottom
        && a->right == b->right;
}

/*
 * A Mac without Color QuickDraw has a screen of plain 1-bit memory, so rows
 * can go there without CopyBits. Only while all of the window shows (nothing
 * over it, and not inside a partial update), sits on a word boundary and has
 * rows as long as the work buffer's. NULL otherwise. The cursor is shielded
 * until PresentEnd.
 */
static unsigned char *ScreenDirect(WindowPtr window)
{
    static short colour = -1;
    RgnHandle vis = window->visRgn;
    Point at, none;
    Rect r;

    if (colour < 0) {
        colour = (short)(Mac_Version(gestaltQuickdrawVersion)
                         >= gestalt8BitQD);
    }
    if (colour || !gGame.isMacSE || window != FrontWindow()
        || qd.screenBits.rowBytes != SE_ROW
        || gWorkBits.rowBytes != SE_ROW) return NULL;
    if ((**vis).rgnSize != 10
        || !SameRect(&(**vis).rgnBBox, &window->portRect)) return NULL;
    /* LocalToGlobal and SetRect without the traps: this is every frame */
    at.h = (short)-window->portBits.bounds.left;
    at.v = (short)-window->portBits.bounds.top;
    r.left = at.h;
    r.top = at.v;
    r.right = (short)(at.h + gGame.winWidth);
    r.bottom = (short)(at.v + gGame.winHeight);
    if ((at.h & 15) != 0 || r.left < 0 || r.top < 0
        || r.right > qd.screenBits.bounds.right
        || r.bottom > qd.screenBits.bounds.bottom) return NULL;
    none.h = none.v = 0;
    ShieldCursor(&r, none);
    return (unsigned char *)qd.screenBits.baseAddr
           + (long)at.v * qd.screenBits.rowBytes + at.h / 8;
}

static int PresentBegin(Present *p, WindowPtr window)
{
    if (window == NULL || !gReady) return FALSE;
    SaveCurrentPort(&p->save);
    UsePalette(window);
    ToWindow(window);
    p->window = window;
    p->table = NULL;
    if (DeviceHasOurColours()) {
        /* same seed, so CopyBits moves the indices untranslated */
        p->table = (**WorldPixels(gWorkWorld)).pmTable;
        p->seed = (**p->table).ctSeed;
        (**p->table).ctSeed = gDeviceSeed;
    }
    p->screen = NULL;
    p->screen = ScreenDirect(window);
    if (p->screen == NULL) NormalColours();     /* for CopyBits */
    return TRUE;
}

static void PresentRect(const Present *p, short l, short t, short r, short b)
{
    Rect rc;

    SetRect(&rc, l, t, r, b);
    if (p->screen != NULL) {
        long from;

        if (rc.left < 0) rc.left = 0;
        if (rc.top < 0) rc.top = 0;
        if (rc.right > gGame.winWidth) rc.right = gGame.winWidth;
        if (rc.bottom > gGame.winHeight) rc.bottom = gGame.winHeight;
        if (EmptyRect(&rc)) return;
        from = (long)rc.top * gWorkBits.rowBytes;
        GkBits1_Copy(p->screen + from, gWorkBits.rowBytes,
                     (const unsigned char *)gWorkBits.baseAddr + from,
                     gWorkBits.rowBytes, (short)(rc.left >> 3),
                     (short)((rc.right + 7) >> 3), (short)(rc.bottom - rc.top));
        return;
    }
    if (gGame.isMacSE) {
        /* whole words are the fast case, and the work buffer is complete */
        rc.left &= ~15;
        rc.right = (short)((rc.right + 15) & ~15);
        if (rc.right > gGame.winWidth) rc.right = gGame.winWidth;
        CopyBits(&gWorkBits, &p->window->portBits, &rc, &rc,
                 srcCopy, NULL);
        return;
    }
    CopyBits(WorldBits(gWorkWorld), &p->window->portBits,
             &rc, &rc, srcCopy, NULL);
}

static void PresentEnd(const Present *p)
{
    if (p->screen != NULL) ShowCursor();
    if (p->table != NULL) (**p->table).ctSeed = p->seed;
    RestorePort(&p->save);
}

/* Part of the field, moved by the shake and kept inside the field. */
static void PresentField(const Present *p, short l, short t, short r, short b)
{
    Rect from, to;

    if (gShakeX == 0 && gShakeY == 0) {
        PresentRect(p, l, t, r, b);
        return;
    }
    if (l + gShakeX < 0) l = (short)-gShakeX;
    if (t + gShakeY < 0) t = (short)-gShakeY;
    if (r + gShakeX > gGame.playWidth) r = (short)(gGame.playWidth - gShakeX);
    if (b + gShakeY > gGame.playHeight) {
        b = (short)(gGame.playHeight - gShakeY);
    }
    if (l >= r || t >= b) return;
    SetRect(&from, l, t, r, b);
    to = from;
    OffsetRect(&to, gShakeX, gShakeY);
    /* only the colour tier shakes */
    CopyBits(WorldBits(gWorkWorld), &p->window->portBits,
             &from, &to, srcCopy, NULL);
}

/* The dirty tiles, which it forgets on the way or leaves to Plan_End. */
static void PresentTiles(const Present *p)
{
    DirtyBlock block;
    short ts = gGame.tileSize;

    if (p->screen != NULL) {
        Show_Tiles(p->screen, (const unsigned char *)gWorkBits.baseAddr,
                   gPlan->dirty, gRows);
        return;
    }
    block.row = 0;
    while (Dirty_TakeBlock(gPlan->dirty, gRows, &block)) {
        PresentField(p, (short)(block.col * ts), (short)(block.row * ts),
                     (short)((block.col + block.width) * ts),
                     (short)((block.row + block.height) * ts));
    }
}

/* The strips the moved field leaves uncovered. */
static void BlackEdges(void)
{
    short w = gGame.playWidth, h = gGame.playHeight;

    ForeColor(blackColor);
    if (gShakeX > 0) FillBox(0, 0, gShakeX, h);
    else if (gShakeX < 0) FillBox((short)(w + gShakeX), 0, w, h);
    if (gShakeY > 0) FillBox(0, 0, w, gShakeY);
    else if (gShakeY < 0) FillBox(0, (short)(h + gShakeY), w, h);
}

void Renderer_SetShake(short dx, short dy)
{
    if (gGame.isMacSE) return;          /* a whole-field copy every frame */
    if (dx == gShakeX && dy == gShakeY) return;
    gShakeX = dx;
    gShakeY = dy;
    if (gReady) gPlan->fullPresent = 1;
}

/* The whole window: update events and screen changes. */
void Renderer_BlitToWindow(void)
{
    WindowPtr window = (WindowPtr)gGame.window;
    Present p;

    if (!PresentBegin(&p, window)) return;
    if (gScreenInWork || (gShakeX == 0 && gShakeY == 0)) {
        PresentRect(&p, 0, 0, gGame.winWidth, gGame.winHeight);
    } else {
        BlackEdges();
        NormalColours();
        PresentField(&p, 0, 0, gGame.playWidth, gGame.playHeight);
        PresentRect(&p, gGame.playWidth, 0, gGame.winWidth, gGame.winHeight);
    }
    PresentEnd(&p);
}

/* Where the clock is in the header. */
/* The panel's places are uiplaces.def's, from the panel's left edge; dx and
 * dy move them into a player's share. */
static void HudPlace(short id, short dx, short dy, LayPlace *p)
{
    Layout_At(gGame.isMacSE ? LAY_SE : LAY_COLOUR, id,
              (short)(gGame.playWidth + dx), dy, p);
}

static void HudRect(short id, short dx, short dy, Rect *rc)
{
    LayPlace p;

    HudPlace(id, dx, dy, &p);
    SetRect(rc, p.x, p.y, (short)(p.x + p.w), (short)(p.y + p.h));
}

/* The i-th of what a player may hold, under the name. */
static void MarkRect(short i, short top, Rect *rc)
{
    LayPlace step;

    Layout_Get(gGame.isMacSE ? LAY_SE : LAY_COLOUR, UI_HUD_MARK_STEP, &step);
    HudRect(UI_HUD_MARK, (short)(i * step.x), top, rc);
}

/* How far right of the first the i-th icon and its number stand. */
static short PowerX(short i)
{
    LayPlace step;

    Layout_Get(gGame.isMacSE ? LAY_SE : LAY_COLOUR, UI_HUD_POWER_STEP, &step);
    return (short)(i * step.x);
}

static void HudHeights(short *headerH, short *slotH)
{
    LayPlace slots;

    HudPlace(UI_HUD_SLOT, 0, 0, &slots);
    *headerH = slots.y;
    *slotH = slots.h;
}

static void PresentHeader(const Present *p, int parts, short headerH)
{
    Rect rc;

    if (parts & PANEL_ALL) {
        PresentRect(p, gGame.playWidth, 0, gGame.winWidth, headerH);
    } else if (parts) {
        HudRect(UI_HUD_CLOCK_CALM, 0, 0, &rc);
        PresentRect(p, rc.left, rc.top, rc.right, rc.bottom);
    }
}

static void PresentSlot(const Present *p, int parts, short top, short height)
{
    Rect rc;
    short i;

    if (parts & PANEL_ALL) {
        PresentRect(p, gGame.playWidth, top, gGame.winWidth,
                    (short)(top + height));
        return;
    }
    if (parts & PANEL_TOP) {
        HudRect(UI_HUD_SLOT_TOP, 0, top, &rc);
        PresentRect(p, rc.left, rc.top, rc.right, rc.bottom);
    }
    for (i = 0; parts & PANEL_MARKS && i < HUD_MARKS; i++) {
        if (!(parts & PANEL_MARK(i))) continue;
        MarkRect(i, top, &rc);
        PresentRect(p, rc.left, rc.top, rc.right, rc.bottom);
    }
    for (i = 0; i <= ART_POWER_SPEED; i++) {
        if (!(parts & PANEL_COUNT(i))) continue;
        HudRect(UI_HUD_COUNT_CALM, PowerX(i), top, &rc);
        PresentRect(p, rc.left, rc.top, rc.right, rc.bottom);
    }
}

void Renderer_EndFrame(void)
{
    WindowPtr window = (WindowPtr)gGame.window;
    Present p;
    short i, headerH, slotH;

    if (!gReady) return;
    FinishSprites();
    PROF_BEGIN(PROF_PRESENT);
    if (gPlan->fullPresent) {
        Renderer_BlitToWindow();
        gPlan->fullPresent = 0;
    } else if (PresentBegin(&p, window)) {
        PresentTiles(&p);
        HudHeights(&headerH, &slotH);
        PresentHeader(&p, gPanelDirty[0], headerH);
        for (i = 0; i < MAX_PLAYERS; i++)
            PresentSlot(&p, gPanelDirty[1 + i],
                        (short)(headerH + i * slotH), slotH);
        PresentEnd(&p);
    }
    Plan_End(gPlan);
    memset(gPanelDirty, 0, sizeof(gPanelDirty));
    PROF_END(PROF_PRESENT);
}

/* ==== Iris ==== */

#define IRIS_BAND 8     /* rows painted at a time on the colour tier */

/* A circle in bands. The 1-bit tier has no iris: see Renderer_DrawIris. */
static void IrisCircle(short cx, short cy, short radius)
{
    short w = gGame.winWidth, h = gGame.winHeight;
    short top;

    for (top = 0; top < h; top = (short)(top + IRIS_BAND)) {
        short half = Iris_Half(radius, (short)(top + IRIS_BAND / 2 - cy));
        short bottom = (short)(top + IRIS_BAND);
        if (half == 0) {
            FillBox(0, top, w, bottom);
            continue;
        }
        if (cx - half > 0) FillBox(0, top, (short)(cx - half), bottom);
        if (cx + half < w) FillBox((short)(cx + half), top, w, bottom);
    }
}

void Renderer_DrawIris(short cx, short cy, short step)
{
    PortSave save;
    short w = gGame.winWidth, h = gGame.winHeight;
    short farX, farY, radius;

    /* an 8 MHz 68000 takes too long over each step: screens change in one */
    if (!gReady || gGame.isMacSE || step >= RENDERER_IRIS_STEPS) return;
    if (step < 0) step = 0;
    farX = (short)(cx > w - cx ? cx : w - cx);
    farY = (short)(cy > h - cy ? cy : h - cy);
    /* reaches the far corner when fully open */
    radius = (short)(farX + farY);
    radius = (short)((long)radius * step / RENDERER_IRIS_STEPS);

    if (!gScreenInWork) FinishSprites();
    EnterBuffer(&save, FALSE);
    ForeColor(blackColor);
    IrisCircle(cx, cy, radius);
    RestorePort(&save);

    if (!gScreenInWork) Plan_Cover(gPlan);
}

#define WIPE_STEPS 4
#define WIPE_TICKS 3

void Renderer_Wipe(void)
{
    GrafPtr was;
    Rect r;
    unsigned long done;
    short w = gGame.winWidth, h = gGame.winHeight;
    short i, x, y, px = 0, py = 0;

    if (!gReady || !gGame.isMacSE) return;
    GetPort(&was);
    SetPort((WindowPtr)gGame.window);
    for (i = 1; i <= WIPE_STEPS; i++, px = x, py = y) {
        x = (short)(w / 2);
        y = (short)(h / 2);
        if (i < WIPE_STEPS) {
            x = (short)(x * i / WIPE_STEPS);
            y = (short)(y * i / WIPE_STEPS);
        }
        /* only the new ring: above, below, left and right of the hole */
        SetRect(&r, px, py, (short)(w - px), y);
        PaintRect(&r);
        SetRect(&r, px, (short)(h - y), (short)(w - px), (short)(h - py));
        PaintRect(&r);
        SetRect(&r, px, y, x, (short)(h - y));
        PaintRect(&r);
        SetRect(&r, (short)(w - x), y, (short)(w - px), (short)(h - y));
        PaintRect(&r);
        Delay(WIPE_TICKS, &done);
    }
    SetPort(was);
    gBandsValid = FALSE;        /* the window is not the last screen now */
}

/* ==== The menus' and the panel's pieces (uiplaces.def) ==== */

#define ID_UI_COLOUR    320     /* + UIS_* */
#define ID_UI_SE        420
#define ID_UI_SE_MASK   440

/* how a piece is drawn on the Mac SE */
#define HOW_P 0     /* copied whole */
#define HOW_M 1     /* with a mask */
#define HOW_D 2     /* its black dots alone */

typedef struct {
    short w[2], h[2];           /* the whole sheet: Mac SE, colour */
    unsigned char how, screens; /* HOW_*; drawn on the screens only */
} PieceInfo;

static const PieceInfo kPiece[UIS_SHEETS] = {
#define UI_BOX(n, a, b, c, d, e, f, g, h)
#define UI_TEXT(n, al, sz, a, b, c, d, e, f)
#define UI_SHEET(n, f, c, r, sw, sh, sc, how, cw, ch, cc, gr) \
    { { (c) * (sw), (c) * (cw) }, { (r) * (sh), (r) * (ch) }, HOW_##how, gr },
#include "uiplaces.def"
#undef UI_BOX
#undef UI_TEXT
#undef UI_SHEET
};

typedef struct {
    BitMap    bits, mask;       /* Mac SE */
    GWorldPtr gw;               /* colour */
    unsigned char clear;        /* colour: the pixel that is not drawn */
    char      tried;
} Piece;

static Piece gUiPiece[UIS_SHEETS];

#define MARK_MUTE 9             /* rows of the sheet of marks */
#define SIGN_CUP  5             /* the rounds-won sign among the signs */

static int LoadPieceBits(BitMap *bm, short id, short w, short h)
{
    PicHandle pic = SheetPicture(id, w, h);

    if (pic == NULL) return FALSE;
    if (AllocBits(bm, w, h)) DrawIntoBits(bm, pic, 0, FALSE);
    ReleaseResource((Handle)pic);
    return bm->baseAddr != NULL;
}

static void FreePiece(short i)
{
    Piece *p = &gUiPiece[i];

    if (p->bits.baseAddr != NULL) DisposePtr(p->bits.baseAddr);
    if (p->mask.baseAddr != NULL) DisposePtr(p->mask.baseAddr);
    if (p->gw != NULL) DisposeGWorld(p->gw);
    memset(p, 0, sizeof(*p));
}

static void LoadPieceMono(short i)
{
    Piece *p = &gUiPiece[i];
    const PieceInfo *in = &kPiece[i];

    if (LoadPieceBits(&p->bits, (short)(ID_UI_SE + i), in->w[0], in->h[0])
        && in->how == HOW_M
        && !LoadPieceBits(&p->mask, (short)(ID_UI_SE_MASK + i), in->w[0],
                          in->h[0])) {
        FreePiece(i);
    }
}

static void LoadPieceColour(short i)
{
    Piece *p = &gUiPiece[i];
    const PieceInfo *in = &kPiece[i];
    PicHandle pic = SheetPicture((short)(ID_UI_COLOUR + i), in->w[1],
                                 in->h[1]);
    PortSave save;
    Rect r;

    if (pic == NULL) return;
    p->gw = NewColourWorld(in->w[1], in->h[1]);
    if (p->gw != NULL) {
        SetRect(&r, 0, 0, in->w[1], in->h[1]);
        SaveCurrentPort(&save);
        SetGWorld(p->gw, NULL);
        SetColour(0xFF00FFUL);      /* magenta is clear */
        PaintRect(&r);
        p->clear = *(const unsigned char *)GetPixBaseAddr(WorldPixels(p->gw));
        NormalColours();
        DrawPicture(pic, &r);
        RestorePort(&save);
    }
    ReleaseResource((Handle)pic);
}

/* Loaded when first drawn; one that will not is not tried again until the
 * screens' pieces are next let go. */
static Piece *UiSheet(short i)
{
    Piece *p = &gUiPiece[i];

    if (!p->tried) {
        /* picture and mask, a bit a pixel */
        if (!gGame.isMacSE) LoadPieceColour(i);
        else if (Room((long)kPiece[i].w[0] * kPiece[i].h[0] / 4))
            LoadPieceMono(i);
        p->tried = TRUE;
        /* one with no size here is not made for this Mac: lines do */
        if (kPiece[i].w[gGame.isMacSE ? 0 : 1] != 0
            && p->bits.baseAddr == NULL && p->gw == NULL)
            CLOG_WARN("No pieces %d", (int)i);
    }
    return (p->bits.baseAddr != NULL || p->gw != NULL) ? p : NULL;
}

/* For a round: the colour tier's memory is wanted back.  The Mac SE's are a
 * few thousand bytes and stay. */
static void FreeScreenPieces(void)
{
    short i;

    if (gGame.isMacSE) return;
    for (i = 0; i < UIS_SHEETS; i++)
        if (kPiece[i].screens) FreePiece(i);
}

/* the Mac SE's work buffer, whole */
static void MonoSurf(Blit1Surf *out)
{
    out->base = (unsigned short *)gWorkBits.baseAddr;
    out->rowWords = (short)(gWorkBits.rowBytes / 2);
    out->width = gGame.winWidth;
    out->height = gGame.winHeight;
}

/* The Mac SE's sheet, one part of a piece. */
static void PartMono(const Piece *p, short how, const Blit1Cut *cut,
                     short x, short y, short ink)
{
    Blit1Surf out;
    Blit1Image in;

    MonoSurf(&out);
    in.bits = (const unsigned short *)p->bits.baseAddr;
    in.mask = (const unsigned short *)p->mask.baseAddr;
    in.rowWords = (short)(p->bits.rowBytes / 2);
    Blit1_Part(&out, x, y, &in, cut,
               (short)(how == HOW_P ? BLIT1_COPY
                       : how == HOW_M ? BLIT1_MASKED
                       : how == HOW_D && ink == UI_INK_WHITE ? BLIT1_BIC
                       : BLIT1_OR));
}

static void PartColour(const Piece *p, const Blit1Cut *cut, short x, short y)
{
    PixMapHandle from = WorldPixels(p->gw), to = WorldPixels(gWorkWorld);
    long fromRow = (**from).rowBytes & 0x3FFF, toRow = (**to).rowBytes & 0x3FFF;

    Blit8_Keyed((unsigned char *)GetPixBaseAddr(to) + y * toRow + x, toRow,
                (const unsigned char *)GetPixBaseAddr(from)
                    + cut->sy * fromRow + cut->sx, fromRow,
                cut->w, cut->h, p->clear);
}

/* Straight into the work buffer: a menu is hundreds of small pieces, and
 * CopyBits took seconds over them, on a Mac SE and in colour on a Mac II.
 * While patching, only inside the rects. */
static void DrawPiece(const Piece *p, short how, const Rect *from,
                      const Rect *to, short ink)
{
    Blit1Cut cut;
    Rect r, all;
    short i;

    SetRect(&all, 0, 0, gGame.winWidth, gGame.winHeight);
    for (i = 0; i < (gPatchCount ? gPatchCount : 1); i++) {
        if (!gPatchCount) r = *to;
        else if (!Meets(to, &gPatch[i])
                 || !SectRect(&gPatch[i], to, &r)) continue;
        /* the Mac SE's blitter sees to the window's edge itself */
        if (!gGame.isMacSE && !SectRect(&all, &r, &r)) continue;
        cut.sx = (short)(from->left + r.left - to->left);
        cut.sy = (short)(from->top + r.top - to->top);
        cut.w = (short)(r.right - r.left);
        cut.h = (short)(r.bottom - r.top);
        if (gGame.isMacSE) PartMono(p, how, &cut, r.left, r.top, ink);
        else PartColour(p, &cut, r.left, r.top);
    }
}

/* While patching, what lies outside every rect need not be drawn. */
static int Unseen(const Rect *to)
{
    short i;

    if (!gPatchCount) return FALSE;
    /* nearly every piece of a card is outside all of them */
    if (!Meets(to, &gPatchBound)) return TRUE;
    for (i = 0; i < gPatchCount; i++)
        if (Meets(to, &gPatch[i])) return FALSE;
    return TRUE;
}

int Renderer_UiPart(short sheet, const UiRect *part, short x, short y,
                    short ink)
{
    const Piece *p;
    Rect from, to;

    if (!gReady) return FALSE;
    p = UiSheet(sheet);
    if (p == NULL) return FALSE;
    SetRect(&from, part->left, part->top, part->right, part->bottom);
    SetRect(&to, x, y, (short)(x + from.right - from.left),
            (short)(y + from.bottom - from.top));
    if (Unseen(&to)) return TRUE;
    if (!gScreenInWork) {       /* over the field */
        FinishSprites();
        Plan_MarkArea(gPlan, to.left, to.top, to.right, to.bottom);
    }
    DrawPiece(p, kPiece[sheet].how, &from, &to, ink);
    return TRUE;
}

void Renderer_Prepare(void)
{
    short i;

    if (!gReady) return;
    (void)LoadBig();
    for (i = 0; i < UIS_SHEETS; i++) (void)UiSheet(i);
}

int Renderer_UiRepeats(short sheet)
{
    return gReady && gGame.isMacSE && gScreenInWork && !gPatchCount
           && kPiece[sheet].how == HOW_P;
}

void Renderer_UiRepeat(short x, short y, short w, short h, short wide,
                       short high)
{
    Blit1Surf out;
    Blit1Cut block;

    MonoSurf(&out);
    block.sx = block.sy = 0;
    block.w = w;
    block.h = h;
    Blit1_Repeat(&out, x, y, &block, wide, high);
}

static int PieceDot(const Piece *p, short x, short y)
{
    const unsigned char *base;

    if (gGame.isMacSE) {
        base = (const unsigned char *)p->bits.baseAddr
               + (long)y * p->bits.rowBytes;
        return (base[x >> 3] >> (7 - (x & 7))) & 1;
    }
    {
        PixMapHandle pm = WorldPixels(p->gw);
        base = (const unsigned char *)GetPixBaseAddr(pm);
        /* the sheet's first pixel is clear */
        return base[(long)y * ((**pm).rowBytes & 0x3FFF) + x] != base[0];
    }
}

short Renderer_UiInkWidth(short sheet, short sx, short sy, short w, short h)
{
    const Piece *p = gReady ? UiSheet(sheet) : NULL;
    short x, y;

    if (p == NULL) return 0;
    for (x = (short)(w - 1); x >= 0; x--)
        for (y = 0; y < h; y++)
            if (PieceDot(p, (short)(sx + x), (short)(sy + y)))
                return (short)(x + 1);
    return 0;
}

/* ==== Text ==== */

static void UiFont(short size)
{
    short font, points, face = 0;

    if (gGame.isMacSE) {
        if (size == UI_SMALL) {
            font = kFontIDGeneva;
            points = 9;
        } else {
            font = systemFont;      /* UI_NORMAL and UI_STRONG */
            points = (short)(size == UI_BIG ? 24 : 12);
        }
    } else {
        font = kFontIDGeneva;
        if (size == UI_SMALL) {
            points = 12;
        } else if (size == UI_STRONG) {
            points = 12;
            face = bold;
        } else {
            points = (short)(size == UI_BIG ? 24 : 14);
            face = bold;
        }
    }
    TextFont(font);
    TextSize(points);
    TextFace(face);
    TextMode(srcOr);
}

short Renderer_LineHeight(short size)
{
    if (gGame.isMacSE) {
        return (short)(size == UI_BIG ? 28 : (size == UI_SMALL ? 11 : 15));
    }
    return (short)(size == UI_BIG ? 30 : (size == UI_NORMAL ? 18 : 15));
}

static short Baseline(short size)
{
    if (gGame.isMacSE) {
        return (short)(size == UI_BIG ? 22 : (size == UI_SMALL ? 9 : 11));
    }
    return (short)(size == UI_BIG ? 23 : (size == UI_NORMAL ? 14 : 12));
}

static void UiPascal(const char *text, Str255 out)
{
    size_t n = strlen(text);

    if (n > 255) n = 255;
    memcpy(out + 1, text, n);
    out[0] = (unsigned char)n;
}

short Renderer_TextWidth(const char *text, short size)
{
    Str255 s;
    PortSave save;
    short w;

    if (!gReady) return 0;
    s[0] = 0;  /* cppcheck cannot see that Str255 is an array */
    UiPascal(text, s);
    EnterBuffer(&save, FALSE);
    UiFont(size);
    w = StringWidth((ConstStr255Param)s);
    RestorePort(&save);
    return w;
}

static const unsigned long kTextRGB[] = {
    0xFFF6DCUL, 0xAAB0CCUL, 0xFFCC22UL, 0xFF7A66UL,
    0xE9EBF2UL, 0xFF9080UL, 0x8CB8FFUL, 0xFFC61AUL, 0x000000UL
};

static void TextAt(short x, short y, ConstStr255Param s)
{
    MoveTo(x, y);
    DrawString(s);
}

/* The work port is current. */
static void TextInPort(short x, short y, const char *text, short size,
                       short align, short colour)
{
    Str255 s;
    short w, base, plain;

    s[0] = 0;  /* cppcheck cannot see that Str255 is an array */
    UiPascal(text, s);
    UiFont(size);
    w = StringWidth((ConstStr255Param)s);
    if (align == UI_CENTRE) x = (short)(x - w / 2);
    else if (align == UI_RIGHT) x = (short)(x - w);
    base = (short)(y + Baseline(size));
    plain = (short)(colour & UI_PLAIN);
    colour = (short)(colour & ~UI_PLAIN);
    if (colour < 0 || colour > UI_INK) colour = UI_WHITE;

    if (colour == UI_INK) {                 /* on a light piece */
        ForeColor(blackColor);
        TextAt(x, base, (ConstStr255Param)s);
        return;
    }
    if (gGame.isMacSE) {
        Rect box;
        SetRect(&box, (short)(x - 2), y, (short)(x + w + 2),
                (short)(y + Renderer_LineHeight(size)));
        ForeColor(blackColor);
        if (colour == UI_ACCENT && !plain) {    /* selected: black on white */
            EraseRect(&box);
            TextAt(x, base, (ConstStr255Param)s);
            return;
        }
        /* white with a black outline, readable over any picture */
        if (!gOnBlack && !plain) {  /* on black it could not be seen */
            TextAt((short)(x - 1), base, (ConstStr255Param)s);
            TextAt((short)(x + 1), base, (ConstStr255Param)s);
            TextAt(x, (short)(base - 1), (ConstStr255Param)s);
            TextAt(x, (short)(base + 1), (ConstStr255Param)s);
        }
        TextMode(srcBic);
        TextAt(x, base, (ConstStr255Param)s);
        TextMode(srcOr);
        return;
    }
    if (!plain) {
        ForeColor(blackColor);              /* drop shadow */
        TextAt((short)(x + 1), (short)(base + 1), (ConstStr255Param)s);
    }
    SetColour(kTextRGB[colour]);
    TextAt(x, base, (ConstStr255Param)s);
    NormalColours();
}

/* The tiles under the words are drawn anew, or marked as changed only. */
static void TopTiles(int draw)
{
    short c, ts = gGame.tileSize;

    for (c = gTopWords.from; c <= gTopWords.to; c++) {
        if (draw)
            DrawCell(SHEET_TILES, (short)(gTileArt[0][c] - 1), gTheme,
                     (short)(c * ts), 0, INTO_BACKGROUND);
        gPlan->dirty[0] |= (TileBits)(1 << c);
        if (draw) gStamped[0] &= (TileBits)~(1 << c);
    }
}

int Renderer_StampTop(const char *text)
{
    PortSave save;
    short w, ts = gGame.tileSize, mid = (short)(gGame.playWidth / 2);
    Rect box;

    if (!gGame.isMacSE || !gReady || !gBgValid) return 0;
    if (text == gTopWords.text) return 1;
    if (gTopWords.text != NULL) TopTiles(TRUE);
    gTopWords.text = text;
    if (text == NULL) return 1;
    w = (short)(Renderer_TextWidth(text, UI_NORMAL) / 2 + 6);
    gTopWords.from = (short)(w < mid ? (mid - w) / ts : 0);
    gTopWords.to = (short)(w < mid ? (mid + w) / ts : gCols - 1);
    EnterBuffer(&save, TRUE);
    /* on a black box: words alone are lost on the ice */
    SetRect(&box, (short)(mid - w), 0, (short)(mid + w),
            (short)(ts / 12 + Renderer_LineHeight(UI_NORMAL)));
    PaintRect(&box);
    TextInPort(mid, (short)(ts / 12), text, UI_NORMAL, UI_CENTRE,
               UI_WHITE | UI_PLAIN);
    RestorePort(&save);
    TopTiles(FALSE);
    return 1;
}

void Renderer_DrawText(short x, short y, const char *text, short size,
                       short align, short colour)
{
    PortSave save;

    if (!gReady) return;
    if (!gScreenInWork) {   /* over the field: outline and shadow included */
        short w = Renderer_TextWidth(text, size);
        short l = x;
        if (align == UI_CENTRE) l = (short)(x - w / 2);
        else if (align == UI_RIGHT) l = (short)(x - w);
        FinishSprites();    /* the text goes on top of them */
        Plan_MarkArea(gPlan, (short)(l - 2), (short)(y - 1), (short)(l + w + 2),
                 (short)(y + Renderer_LineHeight(size) + 1));
    }
    EnterBuffer(&save, FALSE);
    TextInPort(x, y, text, size, align, colour);
    RestorePort(&save);
}

/* ==== Boxes, icons, pictures ==== */

void Renderer_DrawPaper(short x, short y, short w, short h, short colour)
{
    static const unsigned long kPaper[4] = {
        0xF2F2F2UL, 0xEC483CUL, 0x548EFFUL, 0xFAD430UL
    };
    PortSave save;

    if (!gReady || colour < 0 || colour > UI_INK) return;
    EnterBuffer(&save, FALSE);
    /* the Mac SE has black for UI_INK and white for the rest */
    Ink(colour >= UI_P0 && colour < UI_INK ? kPaper[colour - UI_P0]
                                           : kTextRGB[colour],
        colour == UI_INK);
    FillBox(x, y, (short)(x + w), (short)(y + h));
    NormalColours();
    RestorePort(&save);
}

/* Chosen is framed twice, pressed filled, off dotted; a question is framed
 * thick in the warning colour.  The port is the work buffer. */
static void BoxFrame(short kind, short l, short t, short r, short b,
                     short state)
{
    if (kind == UI_BOX_HAZARD) {
        Ink(0xFF5533UL, 0);
        PenSize(3, 3);
    } else if (state == UI_BTN_CHOSEN) {
        Ink(0xFFCC40UL, 0);
    } else if (state == UI_BTN_OFF) {
        Ink(0x444466UL, 0);
        if (gGame.isMacSE) PenPat(&qd.gray);
    } else {
        Ink(0x6666CCUL, 0);
    }
    FrameBox(l, t, r, b);
    PenNormal();
    if (state == UI_BTN_CHOSEN || state == UI_BTN_PRESSED)
        FrameBox((short)(l + 2), (short)(t + 2), (short)(r - 2),
                 (short)(b - 2));
}

void Renderer_DrawBox(short kind, short x, short y, short w, short h,
                      short state)
{
    PortSave save;

    if (!gReady) return;
    EnterBuffer(&save, FALSE);
    Ink(state == UI_BTN_PRESSED ? 0x333377UL : 0x111144UL, 1);
    FillBox(x, y, (short)(x + w), (short)(y + h));
    BoxFrame(kind, x, y, (short)(x + w), (short)(y + h), state);
    NormalColours();
    RestorePort(&save);
}

#define ID_COLOUR_LIFE 313
#define ID_SE_LIFE     504

void Renderer_TitleLids(short robot, UiRect *at)
{
    static const short kAt[2][ART_COLOURS][2] = {
        { { ART_TITLE_LIFE_SE_X0, ART_TITLE_LIFE_SE_Y0 },
          { ART_TITLE_LIFE_SE_X1, ART_TITLE_LIFE_SE_Y1 },
          { ART_TITLE_LIFE_SE_X2, ART_TITLE_LIFE_SE_Y2 },
          { ART_TITLE_LIFE_SE_X3, ART_TITLE_LIFE_SE_Y3 } },
        { { ART_TITLE_LIFE_COLOUR_X0, ART_TITLE_LIFE_COLOUR_Y0 },
          { ART_TITLE_LIFE_COLOUR_X1, ART_TITLE_LIFE_COLOUR_Y1 },
          { ART_TITLE_LIFE_COLOUR_X2, ART_TITLE_LIFE_COLOUR_Y2 },
          { ART_TITLE_LIFE_COLOUR_X3, ART_TITLE_LIFE_COLOUR_Y3 } }
    };
    int se = gGame.isMacSE;

    at->left = kAt[!se][robot][0];
    at->top = kAt[!se][robot][1];
    at->right = (short)(at->left + (se ? ART_TITLE_LIFE_SE_W
                                       : ART_TITLE_LIFE_COLOUR_W));
    at->bottom = (short)(at->top + (se ? ART_TITLE_LIFE_SE_H
                                       : ART_TITLE_LIFE_COLOUR_H));
}

/* From the resource each time: it is small, and a blink is seldom. */
int Renderer_TitleBreathes(void)
{
    return FALSE;
}

void Renderer_DrawTitleBreath(short robot, short frame)
{
    (void)robot;
    (void)frame;
}

void Renderer_DrawTitleLids(short robot)
{
    PicHandle pic = GetPicture((short)(gGame.isMacSE ? ID_SE_LIFE
                                                     : ID_COLOUR_LIFE));
    RgnHandle clip = pic != NULL ? NewRgn() : NULL;
    PortSave save;
    UiRect at;
    Rect cell, all;
    short w;

    if (!gReady || clip == NULL) return;
    Renderer_TitleLids(robot, &at);
    SetRect(&cell, at.left, at.top, at.right, at.bottom);
    w = (short)(at.right - at.left);
    SetRect(&all, (short)(at.left - robot * w), at.top,
            (short)(at.left + (ART_COLOURS - robot) * w), at.bottom);
    EnterBuffer(&save, FALSE);
    GetClip(clip);
    ClipRect(&cell);
    DrawPicture(pic, &all);
    SetClip(clip);
    RestorePort(&save);
    DisposeRgn(clip);
}

void Renderer_DrawIcon(short x, short y, short icon)
{
    PortSave save;

    if (!gReady || icon < 0 || icon >= ART_ICONS) return;
    EnterBuffer(&save, FALSE);
    DrawCell(SHEET_ICONS, icon, 0, x, y, INTO_WINDOW);
    RestorePort(&save);
}

/* The port of an empty picture buffer is current. */
static void ShapePicture(short pic)
{
    short w = gGame.winWidth, h = gGame.winHeight;
    short step = (short)(gGame.tileSize * 2);
    short x, y;

    Ink(0x000033UL, 1);
    FillBox(0, 0, w, h);
    Ink(0x222266UL, 0);
    FrameBox(2, 2, (short)(w - 2), (short)(h - 2));
    if (pic == ART_PIC_TITLE) {
        for (x = step; x < w - step; x = (short)(x + step)) {
            for (y = 0; y < 2; y++) {
                short top = (short)(y ? h - step : step / 4);
                FillDot(x, top, (short)(x + step / 2),
                        (short)(top + step / 2));
            }
        }
    }
    NormalColours();
}

/* A part of a whole picture to the same place: CopyBits takes much longer
 * over a card's twenty small ones. */
static void PictureMono(const BitMap *bm, const Rect *r)
{
    Blit1Surf out;
    Blit1Image in;
    Blit1Cut cut;

    MonoSurf(&out);
    in.bits = (const unsigned short *)bm->baseAddr;
    in.mask = NULL;
    in.rowWords = (short)(bm->rowBytes / 2);
    cut.sx = r->left;
    cut.sy = r->top;
    cut.w = (short)(r->right - r->left);
    cut.h = (short)(r->bottom - r->top);
    Blit1_Part(&out, r->left, r->top, &in, &cut, BLIT1_COPY);
}

void Renderer_DrawPicture(short pic)
{
    PortSave save;
    Rect r;
    PicHandle p;
    Rect part;
    short i;

    if (!gReady || pic < 0 || pic >= ART_PICS) return;
    SetRect(&r, 0, 0, gGame.winWidth, gGame.winHeight);

    if (gGame.isMacSE) {
        if (!gPicHas[pic]) {
            EnterBuffer(&save, FALSE);
            ShapePicture(pic);
            RestorePort(&save);
            return;
        }
        if (gPatchCount > 0) {      /* clipped to the patch */
            for (i = 0; i < gPatchCount; i++) {
                if (SectRect(&gPatch[i], &r, &part))
                    PictureMono(&gPicBits[pic], &part);
            }
        } else {
            BlockMove(gPicBits[pic].baseAddr, gWorkBits.baseAddr,
                      (long)gWorkBits.rowBytes * gGame.winHeight);
        }
        return;
    }
    if (gPicWorld != NULL && gPicLoaded != pic) {
        SaveCurrentPort(&save);
        SetGWorld(gPicWorld, NULL);
        NormalColours();
        p = GetPicture((short)(ID_COLOUR_PIC + pic));
        if (p != NULL) {
            DrawPicture(p, &r);
            ReleaseResource((Handle)p);
        } else {
            ShapePicture(pic);
        }
        RestorePort(&save);
        gPicLoaded = pic;
    }
    EnterBuffer(&save, FALSE);
    if (gPicWorld != NULL) {
        CopyBits(WorldBits(gPicWorld), WorldBits(gWorkWorld), &r, &r,
                 srcCopy, NULL);
    } else {                /* no memory for a copy: draw it every time */
        p = GetPicture((short)(ID_COLOUR_PIC + pic));
        if (p != NULL) {
            DrawPicture(p, &r);
            ReleaseResource((Handle)p);     /* memory is short */
        } else {
            ShapePicture(pic);
        }
    }
    RestorePort(&save);
}

void Renderer_DrawSplashBackground(void)
{
    Renderer_DrawPicture(ART_PIC_TITLE);
}

/* Pictures live in fixed buffers; there is nothing to give back. */
void Renderer_ReleaseSplash(void)
{
}

/* ==== Side panel ==== */

/* What the panel is written on: black for the 1-bit tier. */
static void HudWords(short id, short dy, const char *text, short colour)
{
    LayPlace p;

    HudPlace(id, 0, dy, &p);
    TextInPort(p.x, p.y, text, p.size, p.align, colour);
}

/* The inside of the panel's frames. */
static void PanelInk(void)
{
    if (gGame.isMacSE) ForeColor(blackColor);
    else Ink(0x141A34UL, 1);
}

static void PanelClear(const Rect *rc)
{
    PanelInk();
    PaintRect(rc);
    NormalColours();
}

/* A cell of a piece, `height` of it, into the work buffer. */
static int PanelPiece(short sheet, short row, short x, short y, short height,
                      short ink)
{
    const Piece *p = UiSheet(sheet);
    LaySheet cell;
    Rect from, to;

    if (p == NULL) return FALSE;
    Layout_Sheet(gGame.isMacSE ? LAY_SE : LAY_COLOUR, sheet, &cell);
    if (height <= 0) height = cell.ch;
    SetRect(&from, 0, (short)(row * cell.ch), cell.cw,
            (short)(row * cell.ch + height));
    SetRect(&to, x, y, (short)(x + cell.cw), (short)(y + height));
    DrawPiece(p, kPiece[sheet].how, &from, &to, ink);
    return TRUE;
}

/* The header's or a slot's frame, whole. */
static void PanelFrame(short row, short top, short height)
{
    Rect rc;

    if (PanelPiece(UIS_PANEL, row, gGame.playWidth, top, height,
                   UI_INK_BLACK)) return;
    SetRect(&rc, gGame.playWidth, top, gGame.winWidth, (short)(top + height));
    PanelClear(&rc);
}

static void NumberText(short value, char *out)
{
    char tmp[8];
    short n = 0, i = 0;

    if (value < 0) value = 0;
    do {
        tmp[n++] = (char)('0' + value % 10);
        value = (short)(value / 10);
    } while (value != 0 && n < 7);
    while (n > 0) out[i++] = tmp[--n];
    out[i] = 0;
}

static void DrawClock(short secondsLeft)
{
    char line[24];
    LayPlace at;
    short n;

    if (secondsLeft < 0) {
        const char *say = "SUDDEN DEATH";

        if (secondsLeft < -1) {
            strcpy(line, "MIDDLE IN ");
            NumberText((short)(-1 - secondsLeft), line + 10);
            say = line;
        }
        HudWords(UI_HUD_SUDDEN, 0, say,
                 (short)(gGame.isMacSE ? UI_WHITE | UI_PLAIN : UI_WARN));
        return;
    }
    NumberText((short)(secondsLeft / 60), line);
    n = (short)strlen(line);
    line[n++] = ':';
    line[n++] = (char)('0' + (secondsLeft % 60) / 10);
    line[n++] = (char)('0' + secondsLeft % 10);
    line[n] = 0;
    HudPlace(UI_HUD_CLOCK, 0, 0, &at);
    TextInPort(at.x, at.y, line, gGame.isMacSE ? at.size : UI_BIG, at.align,
               (short)(secondsLeft <= 30 ? UI_WARN : UI_WHITE));
}

static void DrawHudHeader(const HudState *hud, int parts, short headerH)
{
    int se = gGame.isMacSE;
    Rect rc;
    LayPlace mute;

    if (parts & PANEL_ALL) {
        PanelFrame((short)(hud->ask ? 1 : 0), 0, headerH);
        HudWords(UI_HUD_TITLE, 0, hud->title,
                 (short)((hud->ask && !se ? UI_ACCENT : UI_WHITE) | UI_PLAIN));
        HudWords(UI_HUD_NOTE, 0, hud->note,
                 (short)((se || hud->ask ? UI_WHITE : UI_DIM) | UI_PLAIN));
    } else {
        HudRect(UI_HUD_CLOCK_CALM, 0, 0, &rc);
        PanelClear(&rc);
    }
    DrawClock(hud->secondsLeft);
    if (hud->muted && !hud->ask) {  /* beside the clock */
        HudPlace(UI_HUD_MUTE, 0, 0, &mute);
        PanelPiece(UIS_MARK, MARK_MUTE, mute.x, mute.y, 0, UI_INK_WHITE);
    }
}

/* Rounds won: the count near the panel's edge, a trophy before it. */
static void DrawWins(short score, short top)
{
    char num[8];
    LayPlace cup;

    NumberText(score, num);
    HudWords(UI_HUD_WINS, top, num,
             (short)((gGame.isMacSE ? UI_WHITE : UI_ACCENT) | UI_PLAIN));
    HudPlace(UI_HUD_CUP, 0, top, &cup);
    if (gGame.isMacSE)
        DrawCell(SHEET_ICONS, ART_ICON_TROPHY, 0, cup.x, cup.y, INTO_WINDOW);
    else
        PanelPiece(UIS_SIGN, SIGN_CUP, cup.x, cup.y, 0, UI_INK_BLACK);
}

/* Held is its mark, not held a dot; inverted while it is won or lost. */
static void DrawMark(short i, int held, int inverted, short top)
{
    Rect rc;

    MarkRect(i, top, &rc);
    if (inverted) {
        Ink(0x5566AAUL, 0);
        PaintRect(&rc);
        NormalColours();
    }
    if (held) {
        PanelPiece(UIS_MARK, i, rc.left, rc.top, 0,
                   (short)(inverted ? UI_INK_BLACK : UI_INK_WHITE));
        return;
    }
    Ink(0xAAB0CCUL, inverted);
    InsetRect(&rc, (short)((rc.right - rc.left - 2) / 2),
              (short)((rc.bottom - rc.top - 2) / 2));
    PaintRect(&rc);
    NormalColours();
}

/* pop: the shield was just won or lost, so its mark is shown inverted. */
static void DrawMarks(short marks, int pop, short top)
{
    short i;

    for (i = 0; i < HUD_MARKS; i++)
        DrawMark(i, marks & (HUD_MARK_SHIELD << i), pop && i == 0, top);
}

/* The marks that changed alone, on a Mac SE: in a fight they do so far more
 * often than the name, trophy and portrait, which take much longer. */
static void RedrawMarks(const HudSlot *slot, int parts, short top)
{
    Rect rc;
    short i;

    for (i = 0; i < HUD_MARKS; i++) {
        if (!(parts & PANEL_MARK(i))) continue;
        MarkRect(i, top, &rc);
        PanelClear(&rc);
        DrawMark(i, slot->marks & (HUD_MARK_SHIELD << i),
                 i == 0 && slot->pop > 0, top);
    }
}

/* Face, name, trophy and marks. */
static void DrawSlotTop(const HudSlot *slot, short top)
{
    LayPlace face;

    HudPlace(UI_HUD_FACE, 0, top, &face);
    DrawCell(SHEET_ICONS, (short)(slot->colour & 3), 0, face.x, face.y,
             INTO_WINDOW);
    HudWords(UI_HUD_NAME, top, slot->name,
             (short)((gGame.isMacSE ? UI_WHITE
                      : slot->alive ? UI_P0 + (slot->colour & 3)
                                    : UI_DIM) | UI_PLAIN));
    DrawWins(slot->score, top);
    if (slot->alive) {
        DrawMarks(slot->marks, slot->pop > 0, top);
        return;
    }
    if (!slot->left)                    /* gone is not dead: no cross */
        PanelPiece(UIS_CROSS, 0, face.x, face.y, 0, UI_INK_WHITE);
    HudWords(UI_HUD_GONE, top, slot->left ? "Left" : "Out",
             (short)((gGame.isMacSE ? UI_WHITE : UI_WARN) | UI_PLAIN));
}

/* HudSlot.lift is bombs, range, speed; the icons are in sheet order. */
static const short kLiftOf[ART_POWER_SPEED + 1] = { 1, 0, 2 };

static short CountOf(const HudSlot *slot, short i)
{
    if (i == ART_POWER_BOMB) return slot->bombs;
    return i == ART_POWER_FLAME ? slot->range : slot->speed;
}

static void DrawCount(const HudSlot *slot, short i, short top)
{
    char num[8];
    LayPlace at;

    HudPlace(UI_HUD_COUNT, PowerX(i), top, &at);
    NumberText(CountOf(slot, i), num);
    TextInPort(at.x, (short)(at.y - slot->lift[kLiftOf[i]]), num, at.size,
               at.align, UI_WHITE | UI_PLAIN);
}

static void DrawHudSlot(const HudSlot *slot, int parts, short top,
                        short height)
{
    Rect rc;
    LayPlace icon;
    short i;

    /* a free seat is its card with nothing on it */
    if (parts & PANEL_ALL) PanelFrame(2, top, height);
    if (!slot->active) return;

    if (parts & PANEL_TOP) {
        HudRect(UI_HUD_SLOT_TOP, 0, top, &rc);
        PanelClear(&rc);
    }
    if (parts & (PANEL_ALL | PANEL_TOP)) DrawSlotTop(slot, top);
    else if (parts & PANEL_MARKS) RedrawMarks(slot, parts, top);
    for (i = 0; i <= ART_POWER_SPEED; i++) {
        if (parts & PANEL_ALL) {
            HudPlace(UI_HUD_POWER, PowerX(i), top, &icon);
            DrawCell(SHEET_POWER, i, 0, icon.x, icon.y, INTO_WINDOW);
        } else if (parts & PANEL_COUNT(i)) {
            HudRect(UI_HUD_COUNT_CALM, PowerX(i), top, &rc);
            PanelClear(&rc);
        } else {
            continue;
        }
        DrawCount(slot, i, top);
    }
}

/* The library's memcmp goes byte by byte on a 68000. This is asked for every
 * slot in every frame. A slot is all shorts: a word may be left at its end. */
typedef unsigned int __attribute__((may_alias, aligned(2))) SlotLong;
typedef unsigned short __attribute__((may_alias)) SlotWord;

static int SameSlot(const HudSlot *a, const HudSlot *b)
{
    const SlotLong *p = (const SlotLong *)a, *q = (const SlotLong *)b;
    short n = (short)(sizeof(*a) / (2 * sizeof(*p)));

    do {
        if (*p++ != *q++ || *p++ != *q++) return 0;
    } while (--n);
    /* what is left after whole turns; the compiler knows which it is */
    /* cppcheck-suppress-begin knownConditionTrueFalse */
    if ((sizeof(*a) & 4) && *p++ != *q++) return 0;
    return !(sizeof(*a) & 2) || *(const SlotWord *)p == *(const SlotWord *)q;
    /* cppcheck-suppress-end knownConditionTrueFalse */
}

/* What differs above the counts: PANEL_TOP, some of PANEL_MARKS or 0. */
static int TopParts(const HudSlot *a, const HudSlot *b)
{
    int marks = a->marks ^ b->marks;

    if (a->alive != b->alive || a->left != b->left
        || a->colour != b->colour || a->score != b->score
        || strncmp(a->name, b->name, sizeof(a->name)) != 0)
        return PANEL_TOP;
    if ((a->pop > 0) != (b->pop > 0)) marks |= HUD_MARK_SHIELD;
    if (!marks) return 0;
    return a->alive && gGame.isMacSE ? marks * PANEL_MARK(0) : PANEL_TOP;
}

/* The parts of a slot that differ: 0 for none. */
static int SlotParts(const HudSlot *a, const HudSlot *b)
{
    int parts;
    short i;

    if (SameSlot(a, b)) return 0;       /* nearly every slot of every frame */
    if (a->active != b->active) return PANEL_ALL;
    parts = TopParts(a, b);
    for (i = 0; i <= ART_POWER_SPEED; i++) {
        if (CountOf(a, i) != CountOf(b, i)
            || a->lift[kLiftOf[i]] != b->lift[kLiftOf[i]])
            parts |= PANEL_COUNT(i);
    }
    return parts;
}

static int HeaderParts(const HudState *a, const HudState *b)
{
    if (a->textSeq != b->textSeq) return PANEL_ALL;
    if (a->muted != b->muted) return PANEL_ALL;
    return a->secondsLeft != b->secondsLeft ? PANEL_CLOCK : 0;
}

void Renderer_DrawHud(const HudState *hud)
{
    PortSave save;
    short headerH, slotH, i;
    int part[1 + MAX_PLAYERS];      /* header, slots */
    int any;

    if (!gReady || hud == NULL) return;
    EnterGameFrame();

    any = part[0] = gPlan->hudValid ? HeaderParts(hud, &gHud) : PANEL_ALL;
    for (i = 0; i < MAX_PLAYERS; i++) {
        part[1 + i] = !gPlan->hudValid ? PANEL_ALL
                      : (hud->changed & (1 << i))
                          ? SlotParts(&hud->slot[i], &gHud.slot[i]) : 0;
        any |= part[1 + i];
    }
    if (!any) return;

    PROF_BEGIN(PROF_HUD);
    gHud = *hud;
    gPlan->hudValid = 1;
    HudHeights(&headerH, &slotH);

    EnterBuffer(&save, FALSE);
    gOnBlack = TRUE;
    if (part[0]) DrawHudHeader(&gHud, part[0], headerH);
    for (i = 0; i < MAX_PLAYERS; i++) {
        gHud.slot[i].name[sizeof(gHud.slot[i].name) - 1] = 0;
        if (part[1 + i])
            DrawHudSlot(&gHud.slot[i], part[1 + i],
                        (short)(headerH + i * slotH), slotH);
    }
    for (i = 0; i <= MAX_PLAYERS; i++)
        gPanelDirty[i] = (unsigned char)(gPanelDirty[i] | part[i]);
    gOnBlack = FALSE;
    RestorePort(&save);
    PROF_END(PROF_HUD);
}

/* ==== Screens ==== */

void Renderer_KeepScreen(void)
{
    long size = (long)gWorkBits.rowBytes * gGame.winHeight;

    if (!gReady || !gGame.isMacSE || gPatchCount || gDrawnCount > LOG_MAX)
        return;
    if (gKept == NULL && Room(size)) gKept = NewPtr(size);
    if (gKept == NULL) return;
    BlockMoveData(gWorkBits.baseAddr, gKept, size);
    BlockMoveData(gDrawn, gKeptDrawn, sizeof(gDrawn));
    gKeptCount = gDrawnCount;
}

int Renderer_RecallScreen(void)
{
    if (!gReady || gKept == NULL) return FALSE;
    BlockMoveData(gKept, gWorkBits.baseAddr,
                  (long)gWorkBits.rowBytes * gGame.winHeight);
    BlockMoveData(gKeptDrawn, gDrawn, sizeof(gDrawn));
    gDrawnCount = gKeptCount;
    gScreenInWork = gScreenShown = gWhole = TRUE;
    return TRUE;
}

void Renderer_BeginScreenDraw(void)
{
    if (!gReady) return;
    gScreenInWork = TRUE;
    gDrawnCount = 0;
    /* leave the work port current: screens draw with plain QuickDraw */
    if (gGame.isMacSE) {
        SetPort(&gWorkPort);
    } else {
        SetGWorld(gWorkWorld, NULL);
    }
    NormalColours();
    FillBox(0, 0, gGame.winWidth, gGame.winHeight);
}

/* Grow each rect until no sprite on the screen is half in it. */
static void TakeInSprites(void)
{
    short i, k;
    int grown;

    do {
        grown = FALSE;
        for (i = 0; i < gPatchCount; i++) {
            Rect *p = &gPatch[i];
            for (k = 0; k < gDrawnCount; k++) {
                const Rect *d = &gDrawn[k];
                if (!Meets(p, d) || (d->left >= p->left && d->top >= p->top
                    && d->right <= p->right && d->bottom <= p->bottom))
                    continue;
                UnionRect(p, d, p);
                grown = TRUE;
            }
        }
    } while (grown);
}

static void ClipWork(RgnHandle rgn)
{
    PortSave save;
    Rect all;

    EnterBuffer(&save, FALSE);
    if (rgn != NULL) {
        SetClip(rgn);
    } else {
        SetRect(&all, 0, 0, gGame.winWidth, gGame.winHeight);
        ClipRect(&all);
    }
    RestorePort(&save);
}

int Renderer_BeginScreenPatch(const UiRect *rects, short count)
{
    short i;

    if (!gReady || !gScreenShown || count < 1 || count > PATCH_MAX
        || gDrawnCount > LOG_MAX) return FALSE;
    if (gPatchRgn == NULL) gPatchRgn = NewRgn();
    if (gOneRgn == NULL) gOneRgn = NewRgn();
    if (gPatchRgn == NULL || gOneRgn == NULL) return FALSE;

    for (i = 0; i < count; i++) {
        SetRect(&gPatch[i], rects[i].left, rects[i].top, rects[i].right,
                rects[i].bottom);
    }
    gPatchCount = count;
    TakeInSprites();
    SetEmptyRgn(gPatchRgn);
    gPatchBound = gPatch[0];
    for (i = 0; i < gPatchCount; i++) {
        UnionRect(&gPatchBound, &gPatch[i], &gPatchBound);
        RectRgn(gOneRgn, &gPatch[i]);
        UnionRgn(gPatchRgn, gOneRgn, gPatchRgn);
    }
    ClipWork(gPatchRgn);
    if (gGame.isMacSE) {
        SetPort(&gWorkPort);
    } else {
        SetGWorld(gWorkWorld, NULL);
    }
    NormalColours();
    return TRUE;
}

/* Put the patched rects on the window. */
static void EndScreenPatch(WindowPtr window)
{
    Present p;
    Rect r, all;
    short i;

    ClipWork(NULL);
    SetRect(&all, 0, 0, gGame.winWidth, gGame.winHeight);
    /* off the offscreen's device before anything touches the window */
    if (gGame.isMacSE) {
        SetPort(window);
    } else {
        SetGWorld((CGrafPtr)window, GetMainDevice());
    }
    if (PresentBegin(&p, window)) {
        for (i = 0; i < gPatchCount; i++) {
            if (SectRect(&gPatch[i], &all, &r))
                PresentRect(&p, r.left, r.top, r.right, r.bottom);
        }
        PresentEnd(&p);
    }
    gPatchCount = 0;
    gBandsValid = FALSE;        /* the sums are of the screen before */
}

/* Show only the horizontal bands that changed since the last screen. */
static void PresentBands(WindowPtr window)
{
    Present p;
    const char *base;
    long rowBytes;
    short h = gGame.winHeight;
    short band = (short)((h + SCREEN_BANDS - 1) / SCREEN_BANDS);
    short i, top, first = -1, bottom = 0;

    if (gGame.isMacSE) {
        base = gWorkBits.baseAddr;
        rowBytes = gWorkBits.rowBytes;
        SetPort(window);
    } else {
        PixMapHandle pm = WorldPixels(gWorkWorld);
        base = (const char *)GetPixBaseAddr(pm);
        rowBytes = (**pm).rowBytes & 0x3FFF;
        SetGWorld((CGrafPtr)window, GetMainDevice());
    }

    if (!PresentBegin(&p, window)) return;
    for (i = 0, top = 0; top < h; i++, top = (short)(top + band)) {
        short rows = (short)(top + band > h ? h - top : band);
        unsigned long sum = Band_Sum(base + (long)top * rowBytes,
                                     rowBytes * rows);
        int changed = !gBandsValid || sum != gBandSum[i];

        gBandSum[i] = sum;
        if (changed) {
            if (first < 0) first = top;
            bottom = (short)(top + rows);
        } else if (first >= 0) {
            PresentRect(&p, 0, first, gGame.winWidth, bottom);
            first = -1;
        }
    }
    if (first >= 0) PresentRect(&p, 0, first, gGame.winWidth, bottom);
    PresentEnd(&p);
    gBandsValid = TRUE;
}

void Renderer_EndScreenDraw(void)
{
    WindowPtr window = (WindowPtr)gGame.window;

    if (!gReady || window == NULL) return;
    if (gPatchCount > 0 && !gWhole) {
        EndScreenPatch(window);
        return;
    }
    if (gWhole) {               /* patched, but the window has another */
        if (gPatchCount > 0) ClipWork(NULL);
        gPatchCount = 0;
        gWhole = gBandsValid = FALSE;
    }
    gScreenShown = TRUE;
    PresentBands(window);
}

void Renderer_ShowSoFar(void)
{
    if (!gReady || !gGame.isMacSE || gGame.window == NULL) return;
    PresentBands((WindowPtr)gGame.window);
    SetPort(&gWorkPort);
}

/* ==== FPS overlay, straight onto the window ==== */

void Renderer_DrawFPS(short fps)
{
    PortSave save;
    char line[16];
    Str255 s;
    short w, x, y;

    if (gGame.window == NULL || !gReady) return;

    NumberText(fps, line);
    strcat(line, " fps");
    s[0] = 0;  /* cppcheck cannot see that Str255 is an array */
    UiPascal(line, s);

    SaveCurrentPort(&save);
    ToWindow(gGame.window);
    UiFont(UI_SMALL);
    w = StringWidth((ConstStr255Param)s);
    x = (short)(gGame.playWidth - w - 3);
    y = (short)(gGame.playHeight - 3);
    ForeColor(blackColor);
    FillBox((short)(x - 2), (short)(y - 10), gGame.playWidth, gGame.playHeight);
    ForeColor(whiteColor);
    TextAt(x, y, (ConstStr255Param)s);
    NormalColours();
    RestorePort(&save);

    /* show these tiles again next frame, so turning it off clears it */
    Renderer_MarkDirty((short)(gCols - 1), (short)(gRows - 1));
    Renderer_MarkDirty((short)(gCols - 2), (short)(gRows - 1));
    Renderer_MarkDirty((short)(gCols - 3), (short)(gRows - 1));
    gBandsValid = FALSE;
}

/* ==== Init / Shutdown ==== */

#define rAlertNoRoom 130

static void Fatal(const char *what)
{
    CLOG_ERR("Renderer: %s", what);
    (void)what;
    InitCursor();
    StopAlert(rAlertNoRoom, NULL);
    ExitToShell();      /* main.c lets go of the screen and the rest */
}

/* A sheet that could not be allocated would draw nothing at all, so bombers
 * or flames would be invisible: better not to start.  The big sheet is
 * loaded later and the game does without it. */
static void RequireSheets(void)
{
    short i;

    for (i = 0; i < SHEET_BASE; i++) {
        if (!gSheet[i].ok) {
            CLOG_ERR("No memory for sheet %d", (int)i);
            Fatal("no memory for art");
        }
    }
}

/* The moods and the border's life, where there is art and room for them: else
 * the plain poses, and a border that stands still. */
static void LoadExtra(short which)
{
    const Sheet *s = &gSheet[which];
    long cells = (long)kSheetCols[which] * SheetRows(which);
    short id = (short)(gGame.isMacSE ? ID_SE_LIFECELLS : kColourSheetId[which]);

    if (GetResource('PICT', id) == NULL) return;
    /* its pixels and their mask, twice while they are made */
    if (!Room(cells * gGame.tileSize * s->cellH * 3)) return;
    if (gGame.isMacSE) LoadSheetMono(which);
    else LoadSheetColour(which);
}

static void InitColour(void)
{
    short i;

    gColours = GetCTable(ID_CLUT);
    if (gColours == NULL) {
        CLOG_WARN("clut %d missing, using the system colours", ID_CLUT);
        gColours = GetCTable(8);
    }
    if (gColours == NULL) Fatal("no colour table");

    gWorkWorld = NewColourWorld(gGame.winWidth, gGame.winHeight);
    gBgWorld = NewColourWorld(gGame.playWidth, gGame.playHeight);
    if (gWorkWorld == NULL || gBgWorld == NULL) Fatal("no memory for buffers");

    for (i = 0; i < SHEET_BASE; i++) LoadSheetColour(i);
    LoadSheetColour(SHEET_MARKS);
    LoadExtra(SHEET_MOODS);
    LoadExtra(SHEET_LIFE);
    /* last, so a small partition loses this and not a sheet */
    gPicWorld = NewColourWorld(gGame.winWidth, gGame.winHeight);
    /* explicit as well as tolerant puts entry i at screen index i, so that
     * presenting copies the indices; tolerant alone places them anywhere
     * and every copy translates */
    gPalette = NewPalette((short)((**gColours).ctSize + 1), gColours,
                          pmTolerant + pmExplicit, 0);
}

static void InitMono(void)
{
    short i;

    if (!AllocBits(&gBgBits, gGame.playWidth, gGame.playHeight)
        || !AllocBits(&gWorkBits, gGame.winWidth, gGame.winHeight)) {
        Fatal("no memory for buffers");
    }
    OpenBitsPort(&gBgPort, &gBgBits);
    OpenBitsPort(&gWorkPort, &gWorkBits);

    for (i = 0; i < SHEET_BASE; i++) LoadSheetMono(i);
    LoadSheetMono(SHEET_MARKS);
    LoadExtra(SHEET_LIFE);

    for (i = 0; i < ART_PICS; i++) {
        PicHandle pic = SheetPicture((short)(ID_SE_PIC + i), gGame.winWidth,
                                     gGame.winHeight);
        gPicHas[i] = FALSE;
        if (pic == NULL) continue;
        /* without it the screen is drawn in plain shapes */
        if (Room((long)gGame.winWidth / 8 * gGame.winHeight)
            && AllocBits(&gPicBits[i], gGame.winWidth, gGame.winHeight)) {
            DrawIntoBits(&gPicBits[i], pic, 0, FALSE);
            gPicHas[i] = TRUE;
        }
        ReleaseResource((Handle)pic);
    }
    AllocArmed();               /* last: the pictures come before it */
}

void Renderer_Init(void *window)
{
    PortSave save;
    GrafPtr savePort;
    short i;
    long freeBefore;

    /* port setup below changes the current port */
    GetPort(&savePort);

    for (i = 0; i < SHEET_COUNT; i++) {
        gSheet[i].cellW = gGame.tileSize;
        gSheet[i].cellH = gGame.tileSize;
        gSheet[i].pitch = gGame.isMacSE ? BLIT1_PITCH : gGame.tileSize;
    }
    gSheet[SHEET_PLAYERS].cellH = (short)(gGame.tileSize * 3 / 2);
    gSheet[SHEET_SHIELD].cellH = gSheet[SHEET_PLAYERS].cellH;
    gSheet[SHEET_MOODS].cellH = gSheet[SHEET_PLAYERS].cellH;
    gSheet[SHEET_BIG].cellH = (short)(gGame.tileSize * 3);

    gCols = TileMap_GetCols();
    gRows = TileMap_GetRows();
    gPlan = (FramePlan *)NewPtrClear(sizeof(FramePlan));    /* 17 KB */
    if (gPlan == NULL) Fatal("no memory for the frame plan");

    freeBefore = FreeMem();
    if (gGame.isMacSE) {
        InitMono();
    } else {
        InitColour();
    }
    RequireSheets();
    SetPort(savePort);
    CLOG_WARN("Renderer: buffers and art use %ld bytes, %ld free",
              freeBefore - FreeMem(), (long)FreeMem());
    (void)freeBefore;

    gReady = TRUE;
    Renderer_RebuildBackground();

    /* a clean black work buffer for the first update event */
    EnterBuffer(&save, FALSE);
    FillBox(0, 0, gGame.winWidth, gGame.winHeight);
    RestorePort(&save);
    UsePalette(window);

    CLOG_INFO("Renderer: %dx%d window, tile %d, %s", gGame.winWidth,
              gGame.winHeight, gGame.tileSize,
              gGame.isMacSE ? "1-bit" : "8-bit");
}

static void FreeMono(void)
{
    short i;

    ClosePort(&gBgPort);
    ClosePort(&gWorkPort);
    DisposePtr(gBgBits.baseAddr);
    DisposePtr(gWorkBits.baseAddr);
    for (i = 0; i < ART_PICS; i++) {
        if (gPicHas[i]) DisposePtr(gPicBits[i].baseAddr);
        gPicHas[i] = FALSE;
    }
    for (i = 0; i < SHEET_COUNT; i++) FreeSheet(i);
}

static void FreeColour(void)
{
    short i;

    for (i = 0; i < SHEET_COUNT; i++) FreeSheet(i);
    if (gPicWorld != NULL) DisposeGWorld(gPicWorld);
    if (gBgWorld != NULL) DisposeGWorld(gBgWorld);
    if (gWorkWorld != NULL) DisposeGWorld(gWorkWorld);
    gPicWorld = gBgWorld = gWorkWorld = NULL;
    gPicLoaded = -1;
    if (gPalette != NULL) {
        if (gGame.window != NULL) SetPalette(gGame.window, NULL, FALSE);
        DisposePalette(gPalette);
        gPalette = NULL;
    }
    if (gColours != NULL) {
        DisposeCTable(gColours);
        gColours = NULL;
    }
}

void Renderer_Shutdown(void)
{
    if (!gReady) return;
    gReady = FALSE;
    DisposePtr((Ptr)gPlan);
    gPlan = NULL;
    {
        short i;
        for (i = 0; i < UIS_SHEETS; i++) FreePiece(i);
    }

    /* Never dispose the current port: the Font Manager would keep pointers
     * into it and the next application crashes drawing text (Sex, Lies and
     * Video Games p.104). */
    if (gGame.window) {
        ToWindow(gGame.window);
    }

    if (gPatchRgn != NULL) DisposeRgn(gPatchRgn);
    if (gOneRgn != NULL) DisposeRgn(gOneRgn);
    gPatchRgn = gOneRgn = NULL;
    if (gKept != NULL) DisposePtr(gKept);
    gKept = NULL;
    if (gGame.isMacSE) {
        FreeMono();
        return;
    }
    FreeColour();
}
