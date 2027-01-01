/*
 * renderer.h -- GWorld double-buffered rendering
 *
 * Two offscreen buffers: background (static tiles) and work (per-frame).
 * Source: Black Art (1996), Tricks of the Gurus (1995),
 *         Sex Lies and Video Games (1996) buffered animation.
 */

#ifndef RENDERER_H
#define RENDERER_H

#include "coredefs.h"

/* window is the platform's window; the backend keeps it. */
void Renderer_Init(void *window);
void Renderer_Shutdown(void);

/* Rebuild the static background (call when blocks destroyed) */
void Renderer_RebuildBackground(void);

/* Request deferred rebuild -- coalesces multiple calls into one per frame */
void Renderer_RequestRebuildBackground(void);

/* Per-frame rendering: copy bg to work, draw sprites, blit to window */
void Renderer_BeginFrame(void);
void Renderer_DrawSplashBackground(void);

/* Bracket all per-frame sprite drawing to batch port save/restore */
void Renderer_BeginSpriteDraw(void);
void Renderer_EndSpriteDraw(void);

void Renderer_EndFrame(void);
void Renderer_BlitToWindow(void);

/* Dirty rectangle tracking */
void Renderer_MarkDirty(short col, short row);

/*
 * Screen drawing helpers -- for non-gameplay screens (menu, lobby, loading).
 * BeginScreenDraw clears the work buffer and sets the drawing port to it.
 * EndScreenDraw restores the port and blits the work buffer to the window.
 * Between the two calls use only the Renderer_ calls below: they draw into the
 * offscreen buffer -- no flicker.
 */
void Renderer_BeginScreenDraw(void);
void Renderer_EndScreenDraw(void);
typedef struct { short left, top, right, bottom; } UiRect;
/* Redraw only these parts of the screen already shown. FALSE: it cannot, so
 * use Renderer_BeginScreenDraw. After TRUE, draw the screen as usual (it is
 * clipped to the rects) and finish with Renderer_EndScreenDraw. */
int Renderer_BeginScreenPatch(const UiRect *rects, short count);

/* FPS overlay -- draws directly on window */
void Renderer_DrawFPS(short fps);

/*
 * ---- 2.0 drawing interface (see artdefs.h for the numbers) ----
 *
 * Coordinates are game pixels: gGame.tileSize per tile, origin at the top left
 * of the field. The panel starts at x == gGame.playWidth and is
 * ART_PANEL_TILES tiles wide. Every call falls back to simple shapes when its
 * art is missing. Actor/bomb/flame/powerup/crumble calls belong between
 * Renderer_BeginSpriteDraw and Renderer_EndSpriteDraw. The caller marks dirty
 * tiles; an actor also covers the tile row above its feet.
 */
void Renderer_SetTheme(short theme);
void Renderer_DrawActor(short colour, short pixelX, short pixelY, short pose);
/* look: ART_MARK_*, the reach the bomb shows; colour: its owner's. */
void Renderer_DrawBombFrame(short pixelX, short pixelY, short frame,
                            short look, short colour);
/* The lower part of a bomb, drawn over the player standing on it. */
void Renderer_DrawBombOver(short pixelX, short pixelY, short frame,
                           short look, short colour);
void Renderer_DrawFlame(short col, short row, short piece, short frame);  /* SDL */
/* A row of the field at once: where left is not 0 the piece burns there, and
 * shows frames[left].  An arm's end with `fresh` left is not drawn yet. */
void Renderer_DrawFlames(short row, const unsigned char *left,
                         const unsigned char *piece,
                         const unsigned char *frames, short fresh);
void Renderer_DrawPowerup(short col, short row, short type, short frame);
/* A cell of the floor with something to draw in it, x and y in pixels. */
typedef struct {
    unsigned char c, r, power;   /* its picture + 1; 0 if it only crumbles */
    unsigned char phase;         /* how many pictures ahead of tile 0, 0 */
    short x, y;
} FloorCell;
/* The power-ups of n cells, where tile 0, 0 would show picture `first`. */
void Renderer_DrawPowerups(const FloorCell *f, short n, short first);
void Renderer_DrawCrumble(short col, short row, short frame);
/* On a screen, anywhere: a tile of the Garden (ART_TILE_*), or a piece of
 * flame. */
void Renderer_DrawTile(short x, short y, short look);
void Renderer_DrawFire(short x, short y, short piece, short frame);
/* The mark where sudden death's next wall comes down. */
void Renderer_DrawFalling(short col, short row);
/* Over a border tile: a flower that nods, a valve, a light (Anim_Life). */
void Renderer_DrawLife(short col, short row, short frame);
/* The tiles that are to carry a scorch, a row of bits each: stamped into the
 * background, where one costs nothing until it goes.  0 where a tier does not
 * do that: draw them as sprites. */
int Renderer_StampScorches(const TileBits *want);
/* Words in the middle of the field's top row, or NULL for none; the text is
 * known by its address. Before the frame's sprites, and 0, as above. */
int Renderer_StampTop(const char *text);
/* An ART_MARK_* cell on its own: a scorch or a puff. */
void Renderer_DrawMarks(short pixelX, short pixelY, short look, short colour);
/* ART_FX_*; pixel position of the cell's top left. */
void Renderer_DrawEffect(short pixelX, short pixelY, short kind, short frame);
/* The bubble round an actor: ART_SHIELD_* frame. Same coordinates as
 * Renderer_DrawActor, called straight after that actor's. */
void Renderer_DrawShield(short pixelX, short pixelY, short frame);
/* In place of Renderer_DrawActor on the off beat of a safe player's blink:
 * SDL draws it faint, the classic builds draw nothing. */
void Renderer_DrawActorBlink(short colour, short pixelX, short pixelY,
                             short pose);

#define HUD_MARK_SHIELD 1
#define HUD_MARK_PIERCE 2
#define HUD_MARK_KICK   4
#define HUD_MARKS       3      /* how many kinds */

/* Side panel during play. The renderer copies what it needs and redraws the
 * panel only when the contents differ from the last call. */
typedef struct {
    short active;       /* slot is in this match */
    short alive;
    short left;         /* its machine has gone: not a death */
    short colour;
    short score;        /* rounds won */
    short bombs;
    short range;
    short speed;        /* 0..3 steps above the start */
    char  name[16];     /* C string, already shortened */
    short lift[3];      /* bombs, range, speed: draw the number this many
                         * game pixels higher (it just went up); 0 = rest */
    short marks;        /* HUD_MARK_* bits: what the player holds */
    short pop;          /* draw the shield mark this many game pixels bigger
                         * all round (it was just won or lost); 0 = rest */
} HudSlot;

typedef struct {
    HudSlot slot[MAX_PLAYERS];
    char    title[24];  /* the header's two lines: the match, and what */
    char    note[40];   /* the player should know (Esc, out, waiting) */
    short   textSeq;    /* changes whenever either line does */
    short   secondsLeft; /* -1: sudden death; -1 - n: the middle
                          * stands n seconds yet */
    short   muted;       /* sound off: a sign beside the clock */
    short   ask;         /* leaving is being asked: a question's frame */
    short   changed;     /* a bit for each slot not as at the last call */
} HudState;

void Renderer_DrawHud(const HudState *hud);

/* ---- Animation (2.0) ----
 * anim.h decides when and how much; these only draw it.
 *
 * Renderer_DrawIris blacks out the whole window, panel included, outside a
 * circle centred on (cx, cy) in game pixels: step 0 is all black,
 * RENDERER_IRIS_STEPS is fully open and draws nothing. It belongs to the
 * frame it is called in: call it last, after the sprites, text and HUD and
 * before Renderer_EndFrame or Renderer_EndScreenDraw. While an iris moves the
 * caller redraws the whole picture every step, so a renderer may paint it
 * straight over the frame. A small machine may draw a wipe of the same
 * shape (a square) instead.
 *
 * Renderer_SetShake moves the field (not the panel) by (dx, dy) game pixels
 * in every frame presented from now on, until it is called again; (0, 0) is
 * at rest. Call it before Renderer_BeginFrame. Offsets are at most a tenth
 * of a tile. A renderer that cannot afford it may ignore it.
 *
 * Renderer_DrawText may also be called inside a field frame, after
 * Renderer_EndSpriteDraw (the 3, 2, 1, GO count). The screen redraws the
 * whole field while such text is up or moving.
 *
 * Renderer_DrawEffect may also be called in a screen draw, in window pixels
 * (the sparks on the title).
 *
 * Renderer_DrawActor may also be called in a screen draw, between
 * Renderer_BeginScreenDraw and Renderer_EndScreenDraw (characters in the
 * lobby, the winner on the score card). pixelX and pixelY are then window
 * pixels, with the same meaning (the top left of the tile under the feet),
 * and actors are drawn in the order of the calls. Such a screen redraws
 * whole whenever a pose changes, as it does for any other change. */
/* A character shown large on a whole screen: `times` the tile size, centred
 * on cx with the bottom of its tile at `bottom`, in window pixels. A renderer
 * that cannot scale draws it at its own size, placed the same way. */
void Renderer_DrawActorBig(short colour, short cx, short bottom, short pose,
                           short times);
/* The size Renderer_DrawActorBig really draws when asked for `times`. */
short Renderer_ActorScale(short times);
/* For a renderer with the big art (artdefs.h ART_BIG_*): the column that
 * shows a player pose in Renderer_DrawActorBig, or -1 where only the player
 * sheet has it. Shared code (poses.c), so every renderer animates alike. */
/* The column of the tiles sheet (artdefs.h) that shows a place of the map.
 * It hangs on that place, the row above and the two beside it. plain: one
 * shadow, for the Mac SE, where its ends cost a crate's blast a tick or two. */
short Renderer_TileColumn(const TileMap *map, short c, short r,
                          short cols, short rows, int plain);

short Renderer_BigColumn(short pose);
/* The player sheet's pose that stands in for one only the big art has. */
short Renderer_SmallPose(short pose);

/* A piece of confetti or a small mark, a filled w x h slip with its top left
 * at (x, y), in window pixels; colour UI_P0 + 0..3 or a UI_* text colour (on
 * a 1-bit screen UI_INK is black, the rest white). */
void Renderer_DrawPaper(short x, short y, short w, short h, short colour);

#define RENDERER_IRIS_STEPS 16

void Renderer_DrawIris(short cx, short cy, short step);

/* The Mac SE's screen change, as it has no iris: black closes in on the old
 * screen in a few boxes, painted straight on the window, and whatever is
 * drawn next replaces it.  Takes about a quarter of a second, so only outside
 * play and never before a round.  Does nothing on the other machines. */
void Renderer_Wipe(void);
void Renderer_SetShake(short dx, short dy);

/* Whole-window screens (menu, lobby, scores): use between
 * Renderer_BeginScreenDraw and Renderer_EndScreenDraw. x and y are game
 * pixels over the full window, gGame.winWidth x gGame.winHeight. */
#define UI_SMALL        0
#define UI_NORMAL       1
#define UI_BIG          2
#define UI_STRONG       3   /* Chicago 12 on the SE; SDL: UI_SMALL */
#define UI_LEFT         0
#define UI_CENTRE       1
#define UI_RIGHT        2
#define UI_WHITE        0
#define UI_DIM          1
#define UI_ACCENT       2   /* highlight: selection, titles */
#define UI_WARN         3
#define UI_P0           4   /* UI_P0 + colour: a player's colour */
#define UI_INK          8   /* black words, on a light piece */
#define UI_PLAIN        16  /* added: no outline or shadow, on a piece */

/* ---- the menus' and the panel's pieces: uiplaces.def's sheets ----
 * A part of a sheet copied to the window, both in that window's pixels (SDL:
 * its sheets and its window are both the colour ones doubled).  On the Mac SE
 * only the black dots of a "D" sheet are drawn, in `ink`; elsewhere `ink`
 * does nothing.  FALSE: there is no such sheet (no art, or no memory). */
#define UI_BOX(n, a, b, c, d, e, f, g, h)
#define UI_TEXT(n, al, sz, a, b, c, d, e, f)
#define UI_SHEET(n, f, c, r, sw, sh, sc, how, cw, ch, cc, gr)  UIS_##n,
enum {
#include "uiplaces.def"
    UIS_SHEETS
};
#undef UI_BOX
#undef UI_TEXT
#undef UI_SHEET
#define UI_INK_BLACK 0
#define UI_INK_WHITE 1
int   Renderer_UiPart(short sheet, const UiRect *part, short x, short y,
                      short ink);
/* Loads ahead what the menus would otherwise wait for. */
void Renderer_Prepare(void);
/* Before a round, once a frame: the Mac SE makes one marked bomb's cell. */
void Renderer_PrepareMarks(void);
/* Mac SE: put the screen's picture by, and bring it back as if it had just
 * been drawn. The next EndScreenDraw shows all of it. FALSE: there is none. */
void Renderer_KeepScreen(void);
int  Renderer_RecallScreen(void);
/* While a part of a screen is drawn again: whether none of this box is in it, so
 * that what stands there need not even be measured. */
int  Renderer_Untouched(short x, short y, short w, short h);
/* Slips of white paper that fall before the backdrop of the screen shown: `slips`
 * has the `was` shown last, then the `count` that take their place.  One that
 * would touch anything else is left out.  Those shown are moved to the front and
 * counted.  The screen itself does not know of them, so nothing of it is drawn
 * again.  Only where Renderer_SlipsLoose says so: a Mac SE, which has no time for
 * more. */
int  Renderer_SlipsLoose(void);
short Renderer_Slips(UiRect *slips, short was, short count);
/* Mac SE, during a whole screen: put what is drawn so far on the window, so
 * that a screen which takes a second shows at once that it is coming. */
void Renderer_ShowSoFar(void);
/* TRUE when a frame of this sheet may be made by repeating what was drawn:
 * opaque pieces, and the whole screen being drawn. */
int Renderer_UiRepeats(short sheet);
/* The w x h pixels drawn at (x, y) repeated over wide x high. */
void Renderer_UiRepeat(short x, short y, short w, short h, short wide,
                       short high);
/* How far into its w x h cell at (sx, sy) the drawing reaches: 0 if clear. */
short Renderer_UiInkWidth(short sheet, short sx, short sy, short w, short h);

void  Renderer_DrawPicture(short pic);              /* ART_PIC_* */
/* The title's robots, from left to right, with their eyes shut, and where. */
void  Renderer_DrawTitleLids(short robot);
void  Renderer_TitleLids(short robot, UiRect *at);
/* Grass and stars, a step a beat; only a fast machine has the art for it. */
void  Renderer_DrawTitleWind(unsigned short beat);
/* And breathing out: 0 half way, 1 all the way. Only where there is art for
 * it, in the SDL version's large window. */
int   Renderer_TitleBreathes(void);
void  Renderer_DrawTitleBreath(short robot, short frame);
void  Renderer_DrawIcon(short x, short y, short icon); /* top left */
void  Renderer_DrawText(short x, short y, const char *text, short size,
                        short align, short colour);    /* y = top of line */
short Renderer_TextWidth(const char *text, short size);
short Renderer_LineHeight(short size);

/* Menu pieces.  Each kind is where a sheet of rendered art goes (uiplaces.def);
 * words are drawn over their middle afterwards.  A state: rest, chosen (the
 * keys are on it), pressed (held down), off (not to be had).  Menus draw when
 * they change, never each frame. */
enum { UI_BOX_FRAME, UI_BOX_BUTTON, UI_BOX_PLATE, UI_BOX_DRAWER,
       UI_BOX_HAZARD };         /* HAZARD: a question */
enum { UI_BTN_REST, UI_BTN_CHOSEN, UI_BTN_PRESSED, UI_BTN_OFF };
void  Renderer_DrawBox(short kind, short x, short y, short w, short h,
                       short state);

/* SDL: a point in the window, in game pixels. */
void  Renderer_ToGame(int *x, int *y);

#endif /* RENDERER_H */
