/*
 * renderer_sdl.c -- SDL2 renderer for FuseBots 2.0.
 *
 * Everything is drawn with SDL_Renderer from textures, in "game pixels"
 * (gGame.tileSize per tile, a 20 x 13 tile window) mapped to the output with a
 * whole number of screen pixels per tile, centred, so the picture keeps its
 * shape at any window size. When that number changes the art is resampled once
 * to the new size, so every blit during play is 1:1. That keeps the software
 * renderer and 2003-era GPUs fast: no per-frame texture uploads.
 *
 * Only SDL 2.0.3 calls (the OS X PowerPC build links that version).
 */
#include "app.h"
#include "renderer.h"
#include "tilemap.h"
#include "artdefs.h"
#include "layout.h"
#include "panel.h"
#include "sdl_backend.h"
#include "sdl_font.h"
#include <gk_text.h>
#include <gk_font.h>
#include "bt_profile.h"
#include <clog.h>
#include <string.h>

#define SRC_T        64     /* tile size of the shipped art */
#define MAX_CELL     144    /* largest resampled tile; above this the GPU scales */
#define MIN_CELL     16     /* the window cannot be dragged smaller than this */
#define MAX_QUEUE    16
#define BIG_FILES    4      /* of one sheet at 128 (ART_128_*) */

enum {
    SHEET_TILES, SHEET_PLAYERS, SHEET_BOMBS, SHEET_FLAME, SHEET_POWERUPS,
    SHEET_ICONS, SHEET_FX, SHEET_SHIELD, SHEET_BIG, SHEET_MARKS,
    SHEET_MOODS, SHEET_LIFE, SHEET_COUNT
};

typedef struct {
    const char  *file;
    short        cols, rows;
    short        cw, ch;        /* cell size in the source art */
    short        files, across; /* at twice the size: files, cells in a row */
    SDL_Surface *src;           /* as loaded */
    SDL_Surface *big[BIG_FILES];    /* twice the size, for large windows */
    SDL_Surface *scaled;        /* resampled to the current tile size */
    SDL_Texture *tex;
    short        tw, th;        /* cell size in scaled/tex */
    char         bigTried;
} Sheet;

static void DropTexture(SDL_Texture **tex)
{
    if (*tex != NULL) SDL_DestroyTexture(*tex);
    *tex = NULL;
}

static void DropSurface(SDL_Surface **surface)
{
    SDL_FreeSurface(*surface);      /* it takes NULL */
    *surface = NULL;
}

#define NOT_YET NULL, { NULL }, NULL, NULL, 0, 0, 0
static Sheet gSheet[SHEET_COUNT] = {
    { "gfx/sdl/tiles.bmp",    ART_TILE_COLS,    ART_THEMES,  64, 64, ART_THEMES, ART_128_TILES_ACROSS, NOT_YET },
    { "gfx/sdl/players.bmp",  ART_POSE_COLS,    ART_COLOURS * ART_POSE_ROWS,
                                                 64, 96, ART_COLOURS, ART_128_POSES_ACROSS, NOT_YET },
    { "gfx/sdl/bombs.bmp",    ART_BOMB_FRAMES,  1,           64, 64, 1, ART_BOMB_FRAMES, NOT_YET },
    { "gfx/sdl/flame.bmp",    ART_FLAME_PIECES, ART_FLAME_FRAMES, 64, 64, 1, ART_FLAME_PIECES, NOT_YET },
    { "gfx/sdl/powerups.bmp", ART_POWER_TYPES,  ART_POWER_FRAMES, 64, 64, 1, ART_POWER_TYPES, NOT_YET },
    { "gfx/sdl/icons.bmp",    ART_ICONS,        1,           64, 64, 1, ART_ICONS, NOT_YET },
    { "gfx/sdl/fx.bmp",       ART_FX_FRAMES,    ART_FX_ROWS, 64, 64, 1, ART_FX_FRAMES, NOT_YET },
    { "gfx/sdl/shield.bmp",   ART_SHIELD_FRAMES, 1,          64, 96, 1, ART_SHIELD_FRAMES, NOT_YET },
    { "gfx/sdl/bigbots.bmp",  ART_BIG_COLS,      ART_COLOURS,
      ART_BIG_SCALE_SDL * 64, ART_BIG_SCALE_SDL * 96, 0, 0, NOT_YET },
    { "gfx/sdl/marks.bmp",    ART_MARK_COLS,    ART_COLOURS, 64, 64, 1, ART_MARK_COLS, NOT_YET },
    { "gfx/sdl/moods.bmp",    ART_MOOD_COLS,    ART_COLOURS, 64, 96, 1, ART_MOOD_COLS, NOT_YET },
    { "gfx/sdl/life.bmp",     ART_LIFE_FRAMES,  ART_THEMES,  64, 64, 1, ART_LIFE_FRAMES, NOT_YET }
};

typedef struct {
    const char  *file;
    SDL_Surface *src;
    SDL_Texture *tex;
} Picture;

#define PIC_LIFE ART_PICS       /* the title's robots with their eyes shut */
#define PIC_BREATH (ART_PICS + 1)
#define PIC_WIND   (ART_PICS + 2)
#define PICS     (ART_PICS + 3)
static Picture gPic[PICS] = {
    { "gfx/sdl/title.bmp", NULL, NULL }, { "gfx/sdl/backdrop.bmp", NULL, NULL },
    { "gfx/sdl/titlelife.bmp", NULL, NULL },
    { "gfx/sdl/titlebreath.bmp", NULL, NULL },
    { "gfx/sdl/titlewind.bmp", NULL, NULL }
};

/* pose or shield -1: none of that to draw */
typedef struct { short colour, x, y, pose, shield;     short faint;                /* the off beat of a safe blink */
} QueuedActor;

static SDL_Window   *gWindow;
static SDL_Renderer *gSDL;
static int           gAccel;

/* Layout: gS screen pixels per tile, field origin gOX/gOY. */
static int gOutW, gOutH, gS, gOX, gOY, gCell;
/* The GPU's largest texture, 0 for none, and the floor's own tile size. */
static int gMaxW, gMaxH, gBgCell;
static int gShakeX, gShakeY;

static SDL_Surface *gBgSurface;     /* the field, composed on the CPU */
static SDL_Texture *gBgTexture;     /* uploaded only when blocks change */
static int          gBgDirty = TRUE;

static SDL_Surface *gFontSrc;
static SDL_Texture *gFontTex;
static SDL_Rect     gGlyph[SDL_FONT_SIZES][SDL_FONT_GLYPHS];

static SDL_Texture *gShadowTex, *gGlowTex;

/* A window larger than the art: the title is put together here at the art's
 * own size and enlarged as one. NULL where it is not. */
static SDL_Texture *gTitleTex;


static short       gTheme;
static HudState    gHud;
static int         gHudValid;
static short       gFps = -1;
static const char *gShotPath;

static QueuedActor gQueue[MAX_QUEUE];
static short       gQueued;
static int         gSpriteBracket;

static short gJoltX, gJoltY;                 /* Renderer_SetShake */
static short gIrisX, gIrisY, gIris = RENDERER_IRIS_STEPS;

#define SDL_RGB(rgb) { (rgb) >> 16, (rgb) >> 8 & 255, (rgb) & 255, 255 },
static const SDL_Color kUiColour[] = {
#define UI_COLOUR SDL_RGB
#include "uicolours.def"
};
static const SDL_Color kBodyColour[4] = {
#define BODY_COLOUR SDL_RGB
#include "uicolours.def"
};

/* ==== Coordinates ==== */

static int Scale(int v)
{
    int n = v * gS;
    int ts = gGame.tileSize;
    return n >= 0 ? n / ts : -((-n + ts - 1) / ts);
}

static SDL_Rect MapRect(int x, int y, int w, int h)
{
    SDL_Rect r;
    r.x = gOX + gShakeX + Scale(x);
    r.y = gOY + gShakeY + Scale(y);
    r.w = gOX + gShakeX + Scale(x + w) - r.x;
    r.h = gOY + gShakeY + Scale(y + h) - r.y;
    return r;
}

/* ==== Primitive shapes (fallback art and panels) ==== */

/* Fill and Resample take more parameters than the limit: each is a source and
 * a destination or a rectangle and a colour, spelled out to spare the callers
 * a struct. */
static void Fill(int x, int y, int w, int h, int cr, int cg, int cb, int ca)
{
    SDL_Rect r = MapRect(x, y, w, h);
    SDL_SetRenderDrawBlendMode(gSDL, ca < 255 ? SDL_BLENDMODE_BLEND
                                              : SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(gSDL, (Uint8)cr, (Uint8)cg, (Uint8)cb, (Uint8)ca);
    SDL_RenderFillRect(gSDL, &r);
}

static void Disc(int cx, int cy, int rad, const SDL_Color *c)
{
    SDL_Rect r = MapRect(cx - rad, cy - rad, rad * 2, rad * 2);
    int i, half = r.h / 2, dx = 0;

    if (half < 1) return;
    SDL_SetRenderDrawBlendMode(gSDL, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(gSDL, c->r, c->g, c->b, 255);
    for (i = 0; i < r.h; i++) {
        int dy = i - half;
        while (dx < half && (dx + 1) * (dx + 1) + dy * dy <= half * half) dx++;
        while (dx > 0 && dx * dx + dy * dy > half * half) dx--;
        SDL_RenderDrawLine(gSDL, r.x + half - dx, r.y + i,
                           r.x + half + dx, r.y + i);
    }
}

/* ==== Images ==== */

static SDL_Surface *NewSurface(int w, int h)
{
    return SDL_CreateRGBSurface(0, w, h, 32, 0x00FF0000u, 0x0000FF00u,
                                0x000000FFu, 0xFF000000u);
}

static Uint32 Get16(const Uint8 *p) { return p[0] | ((Uint32)p[1] << 8); }
static Uint32 Get32(const Uint8 *p) { return Get16(p) | (Get16(p + 2) << 16); }

static Uint8 Channel(Uint32 v, Uint32 mask)
{
    if (mask == 0) return 255;
    /* and no more than 24 bits, or the product is too long */
    while (!(mask & 1) || mask > 0xFFFFFFu) { mask >>= 1; v >>= 1; }
    return (Uint8)((v & mask) * 255 / mask);
}

/*
 * Own BMP reader for uncompressed 24 and 32 bit files. SDL 2.0.3's loader
 * misreads the BITFIELDS headers current image tools write.
 */
typedef struct {
    Uint32 offset, mr, mg, mb, ma;
    int w, h, bpp, topDown;
} BmpInfo;

/* The sizes and layouts read here. */
static int BmpFits(const BmpInfo *b, Uint32 comp)
{
    if (b->w <= 0 || b->h <= 0 || b->w > 4096 || b->h > 4096) return 0;
    if (b->bpp == 24) return comp == 0;
    return b->bpp == 32 && (comp == 0 || comp == 3);
}

/* Read and judge the header: 24 bit, or 32 bit plain or with masks. */
static int BmpHeader(SDL_RWops *rw, BmpInfo *b)
{
    Uint8 head[70];
    Uint32 comp;

    memset(head, 0, sizeof(head));
    if (SDL_RWread(rw, head, 1, sizeof(head)) < 54 ||
        head[0] != 'B' || head[1] != 'M') return 0;
    b->offset = Get32(head + 10);
    b->w = (int)Get32(head + 18);
    b->h = (int)Get32(head + 22);
    b->bpp = (int)Get16(head + 28);
    comp = Get32(head + 30);
    if (b->h < -4096) return 0;         /* the least has no opposite */
    b->topDown = b->h < 0;
    if (b->topDown) b->h = -b->h;
    if (!BmpFits(b, comp)) return 0;
    b->mr = 0x00FF0000u; b->mg = 0x0000FF00u; b->mb = 0x000000FFu;
    b->ma = b->bpp == 32 ? 0xFF000000u : 0;
    if (comp == 3) {
        b->mr = Get32(head + 54);
        b->mg = Get32(head + 58);
        b->mb = Get32(head + 62);
        b->ma = Get32(head + 14) >= 56 ? Get32(head + 66) : 0;
    }
    return 1;
}

/* One stored row as ARGB. */
static void BmpRow(const BmpInfo *b, const Uint8 *row, Uint32 *out)
{
    int x;

    for (x = 0; x < b->w; x++) {
        Uint32 v;
        if (b->bpp == 24) {
            v = row[x * 3] | ((Uint32)row[x * 3 + 1] << 8) |
                ((Uint32)row[x * 3 + 2] << 16);
        } else {
            v = Get32(row + x * 4);
        }
        out[x] = ((Uint32)Channel(v, b->ma) << 24) |
                 ((Uint32)Channel(v, b->mr) << 16) |
                 ((Uint32)Channel(v, b->mg) << 8) | Channel(v, b->mb);
    }
}

static SDL_Surface *BmpPixels(SDL_RWops *rw, const BmpInfo *b)
{
    Uint32 rowBytes = (Uint32)((b->w * (b->bpp / 8) + 3) & ~3);
    Uint8 *row = (Uint8 *)SDL_malloc(rowBytes);
    SDL_Surface *s = NewSurface(b->w, b->h);
    int y;

    if (row == NULL || s == NULL ||
        SDL_RWseek(rw, (Sint64)b->offset, RW_SEEK_SET) < 0) goto fail;
    for (y = 0; y < b->h; y++) {
        if (SDL_RWread(rw, row, 1, rowBytes) != rowBytes) goto fail;
        BmpRow(b, row, (Uint32 *)((Uint8 *)s->pixels +
                                  (b->topDown ? y : b->h - 1 - y) *
                                      s->pitch));
    }
    SDL_free(row);
    return s;
fail:
    SDL_free(row);
    SDL_FreeSurface(s);
    return NULL;
}

static SDL_Surface *LoadBmp(const char *name)
{
    char path[1200];
    SDL_RWops *rw;
    SDL_Surface *s = NULL;
    BmpInfo info;

    if (Assets_Find(name, path, sizeof(path)) != 0) return NULL;
    rw = SDL_RWFromFile(path, "rb");
    if (rw == NULL) return NULL;
    if (BmpHeader(rw, &info)) s = BmpPixels(rw, &info);
    SDL_RWclose(rw);
    return s;
}

/* The colour sums of a resample reach sw * sh * 255 * 255 >> shift: a whole
 * picture needs the larger shift to stay inside 32 bits. */
static int SumShift(int sw, int sh)
{
    return (Uint32)sw * (Uint32)sh > 0x100000u ? 8 : 4;
}

/* One output pixel: the mean of what it covers, colour weighted by alpha.
 * `in` is the first source pixel, `pitch` its row in pixels.  Coordinates in
 * 1/dw (1/dh) source pixels; the weights sum to sw * sh. */
static Uint32 Average(const Uint32 *in, int pitch, const SDL_Rect *part,
                      int dw, int dh, int shift)
{
    int x0 = part->x, x1 = x0 + part->w, y0 = part->y, y1 = y0 + part->h;
    Uint32 a = 0, r = 0, g = 0, b = 0, total = 0, d;
    int i, j;

    for (j = y0 / dh; j * dh < y1; j++) {
        int wy = SDL_min(y1, (j + 1) * dh) - SDL_max(y0, j * dh);
        for (i = x0 / dw; i * dw < x1; i++) {
            Uint32 wgt = (Uint32)((SDL_min(x1, (i + 1) * dw) -
                                   SDL_max(x0, i * dw)) * wy);
            Uint32 p = in[j * pitch + i];
            Uint32 wa = wgt * (p >> 24);
            total += wgt;
            a += wa;
            r += (wa >> shift) * ((p >> 16) & 255);
            g += (wa >> shift) * ((p >> 8) & 255);
            b += (wa >> shift) * (p & 255);
        }
    }
    if (a == 0 || total == 0) return 0;
    d = a >> shift;
    if (d == 0) d = 1;
    return ((a / total) << 24) | (SDL_min(r / d, 255u) << 16) |
           (SDL_min(g / d, 255u) << 8) | SDL_min(b / d, 255u);
}

/* Area resample of one rectangle. */
static void Resample(const SDL_Surface *src, int sx, int sy, int sw, int sh,
                     SDL_Surface *dst, int dx, int dy, int dw, int dh)
{
    const Uint32 *in = (const Uint32 *)((const Uint8 *)src->pixels +
                                        sy * src->pitch) + sx;
    int x, y, shift = SumShift(sw, sh), pitch = src->pitch / 4;

    for (y = 0; y < dh; y++) {
        Uint32 *out = (Uint32 *)((Uint8 *)dst->pixels +
                                 (dy + y) * dst->pitch) + dx;
        for (x = 0; x < dw; x++) {
            SDL_Rect part;

            part.x = x * sw;
            part.y = y * sh;
            part.w = sw;
            part.h = sh;
            out[x] = sw == dw && sh == dh ? in[y * pitch + x]
                     : Average(in, pitch, &part, dw, dh, shift);
        }
    }
}

static SDL_Texture *Upload(SDL_Surface *s, int blend)
{
    SDL_Texture *t = SDL_CreateTexture(gSDL, SDL_PIXELFORMAT_ARGB8888,
                                       SDL_TEXTUREACCESS_STATIC, s->w, s->h);
    if (t == NULL) {
        CLOG_WARN("Texture %dx%d failed: %s", s->w, s->h, SDL_GetError());
        return NULL;
    }
    SDL_UpdateTexture(t, NULL, s->pixels, s->pitch);
    SDL_SetTextureBlendMode(t, blend ? SDL_BLENDMODE_BLEND
                                     : SDL_BLENDMODE_NONE);
    return t;
}

static void LoadArt(void)
{
    short i;
    for (i = 0; i < SHEET_COUNT; i++) {
        Sheet *sh = &gSheet[i];
        sh->src = LoadBmp(sh->file);
        if (sh->src != NULL && (sh->src->w < sh->cols * sh->cw ||
                                sh->src->h < sh->rows * sh->ch)) {
            CLOG_WARN("%s is %dx%d, too small", sh->file,
                      sh->src->w, sh->src->h);
            SDL_FreeSurface(sh->src);
            sh->src = NULL;
        }
        if (sh->src == NULL) CLOG_WARN("No %s; drawing shapes", sh->file);
    }
    for (i = 0; i < PICS; i++) {
        gPic[i].src = LoadBmp(gPic[i].file);
    }
    gFontSrc = LoadBmp("font/ui.bmp");
    if (gFontSrc == NULL) CLOG_WARN("No font/ui.bmp; using the 8x8 font");
}

/* gCell, or less where the whole sheet would not fit in one texture. */
static int SheetCell(const Sheet *sh)
{
    /* the big art is drawn several tiles wide */
    int cell = sh == &gSheet[SHEET_BIG] ? SDL_min(gS * ART_BIG_SCALE_SDL, sh->cw)
                                        : gCell;

    if (gMaxW > 0) cell = SDL_min(cell, gMaxW / sh->cols);
    if (gMaxH > 0) cell = SDL_min(cell, gMaxH / sh->rows * sh->cw / sh->ch);
    return cell;
}

static void DropBig(Sheet *sh)
{
    int n;

    for (n = 0; n < BIG_FILES; n++) DropSurface(&sh->big[n]);
}

/* The sheet at 128 pixels a tile, the first time a window is that large: all
 * its files, or none and the smaller art is enlarged. */
static void LoadBig(Sheet *sh)
{
    int n, cells = sh->cols * sh->rows, high;
    char name[64], which[2] = { 0, 0 };

    if (sh->bigTried || sh->files == 0) return;
    sh->bigTried = 1;
    cells /= sh->files;
    high = (cells + sh->across - 1) / sh->across * sh->ch * 2;
    for (n = 0; n < sh->files; n++) {
        const char *stem = sh->file + sizeof("gfx/sdl/") - 1;
        int len = (int)(strchr(stem, '.') - stem);

        which[0] = (char)(sh->files > 1 ? '0' + n : 0);
        SDL_snprintf(name, sizeof(name), "gfx/sdl128/%.*s%s.bmp", len, stem,
                     which);
        sh->big[n] = LoadBmp(name);
        if (sh->big[n] == NULL || sh->big[n]->w < sh->across * sh->cw * 2 ||
            sh->big[n]->h < high) {
            CLOG_WARN("No %s; enlarging the small one", name);
            DropBig(sh);
            return;
        }
    }
}

/* Resample one cell from the art that suits the window. */
static void SheetCellInto(Sheet *sh, int c, int r)
{
    const SDL_Surface *from = sh->src;
    int x = c, y = r, times = 1;

    if (gS > SRC_T && sh->big[0] != NULL) {
        int rows = sh->rows / sh->files, k = r % rows * sh->cols + c;

        from = sh->big[r / rows];
        x = k % sh->across;
        y = k / sh->across;
        times = 2;
    }
    Resample(from, x * sh->cw * times, y * sh->ch * times, sh->cw * times,
             sh->ch * times, sh->scaled, c * sh->tw, r * sh->th, sh->tw,
             sh->th);
}

static void BuildSheet(Sheet *sh)
{
    int c, r;

    DropTexture(&sh->tex);
    DropSurface(&sh->scaled);
    if (sh->src == NULL) return;
    if (gS > SRC_T) LoadBig(sh);
    sh->tw = (short)SheetCell(sh);
    sh->th = (short)((sh->tw * sh->ch + sh->cw / 2) / sh->cw);
    sh->scaled = NewSurface(sh->cols * sh->tw, sh->rows * sh->th);
    if (sh->scaled == NULL) return;
    for (r = 0; r < sh->rows; r++) {
        for (c = 0; c < sh->cols; c++) SheetCellInto(sh, c, r);
    }
    SDL_SetSurfaceBlendMode(sh->scaled, SDL_BLENDMODE_NONE);
    sh->tex = Upload(sh->scaled, 1);
}

/* Where each glyph goes in a sheet `width` wide; returns its height. */
static int PlaceGlyphs(int width)
{
    int size, i, x = 0, y = 0, rowH = 0;

    for (size = 0; size < SDL_FONT_SIZES; size++) {
        for (i = 0; i < SDL_FONT_GLYPHS; i++) {
            const SdlGlyph *g = &kSdlFont[size][i];
            SDL_Rect *d = &gGlyph[size][i];
            d->w = g->w ? (g->w * gS + SRC_T - 1) / SRC_T : 0;
            d->h = g->h ? (g->h * gS + SRC_T - 1) / SRC_T : 0;
            if (x + d->w + 1 > width) { x = 0; y += rowH + 1; rowH = 0; }
            d->x = x;
            d->y = y;
            x += d->w + 1;
            if (d->h > rowH) rowH = d->h;
        }
    }
    return y + rowH + 1;
}

/* Glyphs repacked at the output size so text is drawn 1:1. */
static void BuildFont(void)
{
    SDL_Surface *s;
    int size, i, width = gS > 96 ? 2048 : 1024;

    DropTexture(&gFontTex);
    if (gFontSrc == NULL) return;
    s = NewSurface(width, PlaceGlyphs(width));
    if (s == NULL) return;
    for (size = 0; size < SDL_FONT_SIZES; size++) {
        for (i = 0; i < SDL_FONT_GLYPHS; i++) {
            const SdlGlyph *g = &kSdlFont[size][i];
            const SDL_Rect *d = &gGlyph[size][i];
            if (d->w == 0 || d->h == 0 || g->x + g->w > gFontSrc->w ||
                g->y + g->h > gFontSrc->h) continue;
            Resample(gFontSrc, g->x, g->y, g->w, g->h,
                     s, d->x, d->y, d->w, d->h);
        }
    }
    gFontTex = Upload(s, 1);
    SDL_FreeSurface(s);
}

/* The title's own canvas, if this window needs one and the driver has it. */
static void BuildTitleCanvas(void)
{
    DropTexture(&gTitleTex);
    if (gS <= SRC_T || gGame.tileSize != SRC_T || !gAccel ||
        !SDL_RenderTargetSupported(gSDL)) return;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    gTitleTex = SDL_CreateTexture(gSDL, SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_TARGET, gGame.winWidth,
                                  gGame.winHeight);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (gTitleTex != NULL)
        SDL_SetTextureBlendMode(gTitleTex, SDL_BLENDMODE_NONE);
}

/* A piece of the title at (x, y) of it, in game pixels. On the canvas first,
 * where there is one; then the whole tiles it touches go to the window, so
 * that they fall on whole pixels there and no piece has an edge of its own. */
static void TitlePiece(SDL_Texture *tex, const SDL_Rect *from, int x, int y,
                       int w, int h)
{
    SDL_Rect to, part;

    if (gTitleTex != NULL) {
        to.x = x;
        to.y = y;
        to.w = w;
        to.h = h;
        if (SDL_SetRenderTarget(gSDL, gTitleTex) == 0) {
            SDL_RenderCopy(gSDL, tex, from, &to);
            SDL_SetRenderTarget(gSDL, NULL);
            part.x = SDL_max(x - 1, 0) / SRC_T * SRC_T;
            part.y = SDL_max(y - 1, 0) / SRC_T * SRC_T;
            part.w = SDL_min((x + w + SRC_T) / SRC_T * SRC_T,
                             gGame.winWidth) - part.x;
            part.h = SDL_min((y + h + SRC_T) / SRC_T * SRC_T,
                             gGame.winHeight) - part.y;
            to = MapRect(part.x, part.y, part.w, part.h);
            SDL_RenderCopy(gSDL, gTitleTex, &part, &to);
            return;
        }
        DropTexture(&gTitleTex);
    }
    to = MapRect(x, y, w, h);
    SDL_RenderCopy(gSDL, tex, from, &to);
}

static void BuildPictures(void)
{
    short i;
    int w = (gGame.winWidth / gGame.tileSize) * gS;
    int h = (gGame.winHeight / gGame.tileSize) * gS;

    for (i = 0; i < PICS; i++) {
        Picture *p = &gPic[i];
        SDL_Surface *s;
        int tw = w, th = h;
        DropTexture(&p->tex);
        if (p->src == NULL) continue;
        if (tw > p->src->w) { tw = p->src->w; th = p->src->h; }
        s = NewSurface(tw, th);
        if (s == NULL) continue;
        Resample(p->src, 0, 0, p->src->w, p->src->h, s, 0, 0, tw, th);
        /* the wall is enlarged as it is, the title from its canvas */
        if (gS > SRC_T && i == ART_PIC_BACKDROP)
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
        p->tex = Upload(s, 0);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        SDL_FreeSurface(s);
    }
    BuildTitleCanvas();
}

/* Soft round sprites made in code: the drop shadow and the flame glow. */
static SDL_Texture *MakeBlob(int r, int g, int b, int peak)
{
    SDL_Surface *s = NewSurface(64, 64);
    SDL_Texture *t;
    int x, y;

    if (s == NULL) return NULL;
    for (y = 0; y < 64; y++) {
        Uint32 *out = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch);
        for (x = 0; x < 64; x++) {
            int dx = 2 * x - 63, dy = 2 * y - 63;
            int d = dx * dx + dy * dy;
            int a = d >= 63 * 63 ? 0 : peak * (63 * 63 - d) / (63 * 63);
            out[x] = ((Uint32)a << 24) | ((Uint32)r << 16) |
                     ((Uint32)g << 8) | (Uint32)b;
        }
    }
    t = Upload(s, 1);
    SDL_FreeSurface(s);
    return t;
}

/* ==== Layout ==== */

static void UpdateLayout(void)
{
    int w = 0, h = 0, cols, rows, s, i;

    if (gSDL == NULL) return;
    SDL_GetRendererOutputSize(gSDL, &w, &h);
    if (w == gOutW && h == gOutH) return;
    gOutW = w;
    gOutH = h;
    /* some back ends keep the old window's viewport across fullscreen */
    SDL_RenderSetViewport(gSDL, NULL);
    cols = gGame.winWidth / gGame.tileSize;
    rows = gGame.winHeight / gGame.tileSize;
    s = SDL_min(w / cols, h / rows);
    if (s < 8) s = 8;
    gOX = (w - cols * s) / 2;
    gOY = (h - rows * s) / 2;
    if (s == gS) return;
    gS = s;
    gCell = SDL_min(s, MAX_CELL);
    for (i = 0; i < SHEET_COUNT; i++) BuildSheet(&gSheet[i]);
    BuildPictures();
    BuildFont();
    DropTexture(&gBgTexture);
    DropSurface(&gBgSurface);
    gBgDirty = TRUE;
}

/* ==== Init / Shutdown ==== */

/* The largest texture the sheets and the floor may be. */
static void TextureLimits(const SDL_RendererInfo *info)
{
    const char *stand;

    gMaxW = info->max_texture_width;
    gMaxH = info->max_texture_height;
    /* captures can stand in for an old GPU */
    stand = SDL_getenv("BT_MAXTEX");
    if (stand != NULL && SDL_getenv("BT_SCREENSHOT") != NULL)
        gMaxW = gMaxH = SDL_atoi(stand);
}

/* The game opens full screen; BT_WINDOW=off and captures open a window. */
static Uint32 WindowFlags(void)
{
    const char *size = SDL_getenv("BT_WINDOW");
    Uint32 flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE |
                   SDL_WINDOW_ALLOW_HIGHDPI;

    if (SDL_getenv("BT_SCREENSHOT") == NULL &&
        (size == NULL || SDL_strcmp(size, "off") != 0)) {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    return flags;
}

/* No pointer over a full-screen game. */
static void PointerForWindow(void)
{
    int full = (SDL_GetWindowFlags(gWindow) & SDL_WINDOW_FULLSCREEN) != 0;

    SDL_ShowCursor(full ? SDL_DISABLE : SDL_ENABLE);
}

/* Unseen, the game would still play its music and answer the others. */
static void NoWindow(void)
{
    char why[200];

    GkText_Form(GK_FIELD(why), "FuseBots cannot open its window (%s).", SDL_GetError());
    CLOG_ERR("%s", why);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FuseBots", why, NULL);
    SDL_Log("%s", why);
    Game_RequestQuit();
}

void Renderer_Init(void *window)
{
    SDL_RendererInfo info;
    SDL_DisplayMode mode;
    int cols, rows, s = SRC_T;

    (void)window;
    cols = gGame.winWidth / gGame.tileSize;
    rows = gGame.winHeight / gGame.tileSize;
    /* headless captures are taken at the full 1280x832 */
    if (SDL_getenv("BT_SCREENSHOT") == NULL &&
        SDL_GetDesktopDisplayMode(0, &mode) == 0) {
        /* leave room for a title bar, menu bar and dock */
        s = SDL_min(s, SDL_min(mode.w / cols, (mode.h - 96) / rows));
        if (s < 24) s = 24;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    gWindow = SDL_CreateWindow("FuseBots", SDL_WINDOWPOS_CENTERED,
                               SDL_WINDOWPOS_CENTERED, cols * s, rows * s,
                               WindowFlags());
    if (gWindow == NULL) {
        NoWindow();
        return;
    }
    gSDL = SDL_CreateRenderer(gWindow, -1, SDL_RENDERER_ACCELERATED);
    if (gSDL != NULL && SDL_GetRendererInfo(gSDL, &info) == 0 &&
        info.max_texture_width > 0 && info.max_texture_width < 2048) {
        /* The sprite sheets would not fit (very old GPUs). */
        SDL_DestroyRenderer(gSDL);
        gSDL = NULL;
    }
    gAccel = gSDL != NULL;
    if (gSDL == NULL) {
        gSDL = SDL_CreateRenderer(gWindow, -1, SDL_RENDERER_SOFTWARE);
    }
    if (gSDL == NULL) {
        NoWindow();
        return;
    }
    if (SDL_GetRendererInfo(gSDL, &info) == 0) {
        gAccel = (info.flags & SDL_RENDERER_SOFTWARE) == 0;
        TextureLimits(&info);
        CLOG_INFO("SDL renderer: %s, textures to %dx%d", info.name,
                  gMaxW, gMaxH);
    }
    PointerForWindow();
    LoadArt();
    gShadowTex = MakeBlob(0, 0, 0, 170);
    if (gAccel) {
        gGlowTex = MakeBlob(255, 140, 32, 110);
        if (gGlowTex) SDL_SetTextureBlendMode(gGlowTex, SDL_BLENDMODE_ADD);
    }
    UpdateLayout();
    SDL_SetWindowMinimumSize(gWindow, cols * MIN_CELL, rows * MIN_CELL);
    CLOG_INFO("Window %dx%d game pixels, %d screen pixels per tile",
              gGame.winWidth, gGame.winHeight, gS);
}

static void FreePieces(void);

static void FreeSheets(void)
{
    int i;

    for (i = 0; i < SHEET_COUNT; i++) {
        DropTexture(&gSheet[i].tex);
        DropSurface(&gSheet[i].scaled);
        DropSurface(&gSheet[i].src);
        DropBig(&gSheet[i]);
        gSheet[i].bigTried = 0;
    }
}

void Renderer_Shutdown(void)
{
    int i;

    FreeSheets();
    FreePieces();
    for (i = 0; i < PICS; i++) {
        DropTexture(&gPic[i].tex);
        DropSurface(&gPic[i].src);
    }
    DropTexture(&gFontTex);
    DropSurface(&gFontSrc);
    DropTexture(&gTitleTex);
    DropTexture(&gShadowTex);
    DropTexture(&gGlowTex);
    DropTexture(&gBgTexture);
    DropSurface(&gBgSurface);
    if (gSDL) SDL_DestroyRenderer(gSDL);
    if (gWindow) SDL_DestroyWindow(gWindow);
    gSDL = NULL;
    gWindow = NULL;
    gOutW = gOutH = gS = 0;
}

void Renderer_ToggleFullscreen(void)
{
    Uint32 on;
    if (gWindow == NULL) return;
    on = SDL_GetWindowFlags(gWindow) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (SDL_SetWindowFullscreen(gWindow,
                                on ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
        CLOG_WARN("Fullscreen: %s", SDL_GetError());
    } else {
        SDL_ShowCursor(on ? SDL_ENABLE : SDL_DISABLE);
    }
}

void Renderer_SetWindowSize(int w, int h)
{
    if (gWindow == NULL) return;
    if (w > 0 && h > 0) SDL_SetWindowSize(gWindow, w, h);
    else Renderer_ToggleFullscreen();
}

/* ==== Sheets ==== */

/* Draw one cell with its top left at (x, y), w x h game pixels. */
static int Blit(int sheet, int col, int row, int x, int y, int w, int h)
{
    Sheet *sh = &gSheet[sheet];
    SDL_Rect src, dst;

    if (sh->tex == NULL) return 0;
    if (col < 0 || col >= sh->cols) col = 0;
    if (row < 0 || row >= sh->rows) row = 0;
    src.x = col * sh->tw;
    src.y = row * sh->th;
    src.w = sh->tw;
    src.h = sh->th;
    dst = MapRect(x, y, w, h);
    SDL_RenderCopy(gSDL, sh->tex, &src, &dst);
    return 1;
}

static void Shadow(int cx, int cy, int w, int h)
{
    SDL_Rect r;
    if (gShadowTex == NULL) return;
    r = MapRect(cx - w / 2, cy - h / 2, w, h);
    SDL_RenderCopy(gSDL, gShadowTex, NULL, &r);
}

/* ==== Background ==== */

static void BgFill(int col, int row, int r, int g, int b, int inset)
{
    SDL_Rect rc;
    rc.x = col * gBgCell + inset;
    rc.y = row * gBgCell + inset;
    rc.w = rc.h = gBgCell - 2 * inset;
    SDL_FillRect(gBgSurface, &rc, SDL_MapRGB(gBgSurface->format, (Uint8)r,
                                             (Uint8)g, (Uint8)b));
}

/* Cover the flowers of the garden border tile just drawn (ART_HEDGE_PICK). */
static void CoverFlowers(const SDL_Rect *cell, int col, int row)
{
    static const unsigned char kAt[ART_HEDGE_FLOWERS][4] = ART_HEDGE_RECTS;
    Sheet *sh = &gSheet[SHEET_TILES];
    int i;

    for (i = 0; i < ART_HEDGE_FLOWERS; i++) {
        SDL_Rect from, to;

        if (!(ART_HEDGE_PICK(col, row) & (1 << i))) continue;
        from.x = cell->x + kAt[i][0] * sh->tw / 64;
        from.y = cell->y + (kAt[i][1] + ART_HEDGE_COVER) * sh->th / 64;
        from.w = (kAt[i][2] - kAt[i][0]) * sh->tw / 64;
        from.h = (kAt[i][3] - kAt[i][1]) * sh->th / 64;
        to.x = col * gBgCell + kAt[i][0] * gBgCell / 64;
        to.y = row * gBgCell + kAt[i][1] * gBgCell / 64;
        to.w = (kAt[i][2] - kAt[i][0]) * gBgCell / 64;
        to.h = (kAt[i][3] - kAt[i][1]) * gBgCell / 64;
        SDL_BlitScaled(sh->scaled, &from, gBgSurface, &to);
    }
}

static void BgTile(int tile, int col, int row)
{
    Sheet *sh = &gSheet[SHEET_TILES];
    SDL_Rect src, dst;

    src.x = tile * sh->tw;
    src.y = (gTheme >= 0 && gTheme < ART_THEMES ? gTheme : 0) * sh->th;
    src.w = sh->tw;
    src.h = sh->th;
    dst.x = col * gBgCell;
    dst.y = row * gBgCell;
    dst.w = dst.h = gBgCell;
    if (sh->tw == gBgCell) SDL_BlitSurface(sh->scaled, &src, gBgSurface, &dst);
    else SDL_BlitScaled(sh->scaled, &src, gBgSurface, &dst);
    if (tile == ART_TILE_BORDER && src.y == 0) CoverFlowers(&src, col, row);
}

static void ShapeTile(int tile, int col, int row)
{
    static const unsigned char kFloor[ART_THEMES][3] = {
        { 72, 140, 68 }, { 92, 96, 108 }, { 160, 200, 224 }
    };
    const unsigned char *f = kFloor[gTheme >= 0 && gTheme < ART_THEMES ?
                                    gTheme : 0];
    int edge = SDL_max(1, gBgCell / 12);

    if (tile >= ART_TILE_FLOOR_C) tile = ART_TILE_FLOOR_A;
    if (tile >= ART_TILE_SIDE_L) tile = ART_TILE_BORDER;
    switch (tile) {
    case ART_TILE_FLOOR_A:
        BgFill(col, row, f[0], f[1], f[2], 0);
        break;
    case ART_TILE_FLOOR_B:
        BgFill(col, row, f[0] * 9 / 10, f[1] * 9 / 10, f[2] * 9 / 10, 0);
        break;
    case ART_TILE_FLOOR_SHADE:
    case ART_TILE_SHADE_L:
    case ART_TILE_SHADE_R:
    case ART_TILE_SHADE_LR:
        BgFill(col, row, f[0] * 7 / 10, f[1] * 7 / 10, f[2] * 7 / 10, 0);
        break;
    case ART_TILE_BORDER:
    case ART_TILE_BORDER_B:
        BgFill(col, row, 40, 44, 56, 0);
        BgFill(col, row, 74, 80, 96, edge);
        break;
    case ART_TILE_PILLAR:
    case ART_TILE_PILLAR_B:
        BgFill(col, row, 70, 74, 84, 0);
        BgFill(col, row, 132, 138, 150, edge);
        break;
    default:
        BgFill(col, row, 96, 58, 28, 0);
        BgFill(col, row, 172, 112, 56, edge);
        BgFill(col, row, 150, 94, 44, edge * 3);
        break;
    }
}

/* A surface of the map's size, made again when the map or scale changes. */
static int BackgroundSurface(int w, int h)
{
    if (gBgSurface != NULL && (gBgSurface->w != w || gBgSurface->h != h)) {
        DropSurface(&gBgSurface);
        DropTexture(&gBgTexture);
    }
    if (gBgSurface == NULL) gBgSurface = NewSurface(w, h);
    return gBgSurface != NULL;
}

static void ComposeBackground(void)
{
    const TileMap *map = TileMap_Get();
    short cols = TileMap_GetCols(), rows = TileMap_GetRows();
    short r, c;

    gBgDirty = FALSE;
    gBgCell = gS;
    if (gMaxW > 0) gBgCell = SDL_min(gBgCell, gMaxW / cols);
    if (gMaxH > 0) gBgCell = SDL_min(gBgCell, gMaxH / rows);
    if (!BackgroundSurface(cols * gBgCell, rows * gBgCell)) return;

    for (r = 0; r < rows; r++) {
        for (c = 0; c < cols; c++) {
            int tile = Renderer_TileColumn(map, c, r, cols,
                                           rows, 0);
            if (gSheet[SHEET_TILES].scaled != NULL) BgTile(tile, c, r);
            else ShapeTile(tile, c, r);
        }
    }
    if (gBgTexture == NULL) gBgTexture = Upload(gBgSurface, 0);
    else SDL_UpdateTexture(gBgTexture, NULL, gBgSurface->pixels,
                           gBgSurface->pitch);
}

void Renderer_RebuildBackground(void)         { gBgDirty = TRUE; }
void Renderer_RequestRebuildBackground(void)  { gBgDirty = TRUE; }

void Renderer_SetTheme(short theme)
{
    if (theme != gTheme) {
        gTheme = theme;
        gBgDirty = TRUE;
    }
}

/* ==== Frame ==== */

static void Clear(void)
{
    SDL_RenderSetClipRect(gSDL, NULL);
    SDL_SetRenderDrawColor(gSDL, 0, 0, 0, 255);
    SDL_RenderClear(gSDL);
}

void Renderer_SetShake(short dx, short dy)
{
    gJoltX = dx;
    gJoltY = dy;
}

void Renderer_DrawIris(short cx, short cy, short step)
{
    gIrisX = cx;
    gIrisY = cy;
    gIris = step < 0 ? 0 : step;
}

void Renderer_Wipe(void)
{
    /* the Mac SE's: here the iris does it */
}

/* Black outside the circle, as plain fills: nothing to upload. */
static void PaintIris(void)
{
    SDL_Rect r[64];
    long cx, cy, fx, fy, radius;
    int n = 0, y, band;

    if (gIris >= RENDERER_IRIS_STEPS) return;
    cx = gOX + Scale(gIrisX);
    cy = gOY + Scale(gIrisY);
    fx = cx > gOutW / 2 ? cx : gOutW - cx;
    fy = cy > gOutH / 2 ? cy : gOutH - cy;
    radius = (long)SDL_sqrt((double)(fx * fx + fy * fy)) + 1;
    radius = radius * gIris / RENDERER_IRIS_STEPS;
    band = gS / 16 > 0 ? gS / 16 : 1;
    SDL_SetRenderDrawBlendMode(gSDL, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(gSDL, 0, 0, 0, 255);
    for (y = 0; y < gOutH; y += band) {
        long dy = y + band / 2 - cy;
        long half = dy * dy >= radius * radius ? -1 :
                    (long)SDL_sqrt((double)(radius * radius - dy * dy));
        SDL_Rect a;

        a.x = 0;
        a.y = y;
        a.h = band;
        a.w = half < 0 ? gOutW : (int)(cx - half);
        if (a.w > 0) r[n++] = a;
        if (half >= 0 && cx + half < gOutW) {
            a.x = (int)(cx + half);
            a.w = gOutW - a.x;
            r[n++] = a;
        }
        if (n > 62) {
            SDL_RenderFillRects(gSDL, r, n);
            n = 0;
        }
    }
    if (n > 0) SDL_RenderFillRects(gSDL, r, n);
}

void Renderer_BeginFrame(void)
{
    SDL_Rect field;

    if (gSDL == NULL) return;
    UpdateLayout();
    if (gBgDirty) ComposeBackground();
    Clear();
    gShakeX = gShakeY = 0;
    field = MapRect(0, 0, gGame.playWidth, gGame.playHeight);
    gShakeX = Scale(gJoltX);
    gShakeY = Scale(gJoltY);
    SDL_RenderSetClipRect(gSDL, &field);
    if (gBgTexture != NULL) {
        SDL_Rect dst = MapRect(0, 0, gGame.playWidth, gGame.playHeight);
        SDL_RenderCopy(gSDL, gBgTexture, NULL, &dst);
    }
    gQueued = 0;
}

/* What a pose looks like: offsets in pixels, eyes 0 shut, 1 one side,
 * 2 both. */
typedef struct {
    int bob, lean, shrink, feet, arms, eyes, face;
} Shape;

static void WalkShape(Shape *s, int pose, int ts)
{
    static const signed char kBob[ART_WALK_FRAMES] = { 0, 2, 1, 0, 2, 1 };
    static const signed char kFoot[ART_WALK_FRAMES] =
        { 2, 1, -1, -2, -1, 1 };
    int f = pose % (ART_WALK_FRAMES + 1);

    s->face = pose / (ART_WALK_FRAMES + 1) + 1;
    if (f == 0) return;             /* standing */
    s->bob = kBob[f - 1] * ts / 40;
    s->feet = kFoot[f - 1] * ts / 20;
}

static void StillShape(Shape *s, int pose, int ts)
{
    if (pose < ART_POSE_DEATH) {
        int f = pose - ART_POSE_IDLE;
        s->bob = f == 1 ? -ts / 32 : 0;         /* breathe */
        s->eyes = f == 2 ? 0 : 2;               /* blink */
        s->lean = f == 3 ? ts / 12 : 0;         /* look round */
    } else if (pose < ART_POSE_WIN) {
        s->shrink = (pose - ART_POSE_DEATH + 1) * ts / 24;
        s->lean = ((pose & 1) ? ts : -ts) / 24;
        s->eyes = 0;
    } else if (pose < ART_POSE_SPAWN) {
        static const signed char kHop[ART_WIN_FRAMES] = { 0, 3, 6, 6, 3, 0 };
        s->bob = kHop[pose - ART_POSE_WIN] * ts / 32;
        s->arms = 1;
    } else {
        s->shrink = (ART_SPAWN_FRAMES - 1 - (pose - ART_POSE_SPAWN)) *
                    ts / 10;
    }
}

static Shape PoseShape(int pose, int ts)
{
    Shape s;

    SDL_zero(s);
    s.eyes = 2;
    s.face = DIR_DOWN;
    if (pose < ART_POSE_IDLE) WalkShape(&s, pose, ts);
    else StillShape(&s, pose, ts);
    if (s.face == DIR_UP) {
        s.eyes = 0;
    } else if (s.face == DIR_LEFT || s.face == DIR_RIGHT) {
        s.eyes = s.eyes ? 1 : 0;
        s.lean = s.face == DIR_LEFT ? -ts / 10 : ts / 10;
    }
    return s;
}

/* A round little character that still shows what it is doing. */
static void ShapeActor(int x, int y, int pose, const SDL_Color *body,
                       const SDL_Color *dark, const SDL_Color *skin)
{
    int ts = gGame.tileSize;
    int cx = x + ts / 2, edge = ts / 24;
    Shape s = PoseShape(pose, ts);

    Disc(cx - ts / 6 + s.feet, y + ts * 7 / 8 - s.shrink / 2, ts / 9, dark);
    Disc(cx + ts / 6 - s.feet, y + ts * 7 / 8 - s.shrink / 2, ts / 9, dark);
    Disc(cx, y + ts * 5 / 8 - s.bob, ts * 5 / 16 - s.shrink, dark);
    Disc(cx, y + ts * 5 / 8 - s.bob, ts * 5 / 16 - edge - s.shrink, body);
    if (s.arms) {
        Disc(cx - ts * 3 / 8, y + ts / 8 - s.bob, ts / 10, body);
        Disc(cx + ts * 3 / 8, y + ts / 8 - s.bob, ts / 10, body);
    }
    Disc(cx + s.lean / 2, y + ts / 8 - s.bob + s.shrink,
         ts * 9 / 32 - s.shrink, dark);
    Disc(cx + s.lean / 2, y + ts / 8 - s.bob + s.shrink,
         ts * 9 / 32 - edge - s.shrink, skin);
    if (s.shrink < ts / 6) {
        int ey = y + ts / 8 - s.bob + s.shrink;
        int h = s.eyes ? ts / 10 : ts / 32;
        if (s.face == DIR_UP) return;
        if (s.eyes == 2 || s.face == DIR_DOWN || s.face == DIR_LEFT)
            Fill(cx + s.lean - ts / 8, ey - h / 2, ts / 20, h,
                 dark->r, dark->g, dark->b, 255);
        if (s.eyes == 2 || s.face == DIR_DOWN || s.face == DIR_RIGHT)
            Fill(cx + s.lean + ts / 12, ey - h / 2, ts / 20, h,
                 dark->r, dark->g, dark->b, 255);
    }
}

/* Without art: a ring of dots, flying apart as it breaks. */
static void ShieldShape(int x, int y, int ts, int frame)
{
    static const signed char kRing[12][2] = {
        { 0, -16 }, { 8, -14 }, { 14, -8 }, { 16, 0 }, { 14, 8 }, { 8, 14 },
        { 0, 16 }, { -8, 14 }, { -14, 8 }, { -16, 0 }, { -14, -8 }, { -8, -14 }
    };
    int out = frame < ART_SHIELD_BREAK ? 32
                                       : 32 + (frame - ART_SHIELD_BREAK) * 6;
    int i, size = ts / 12 + 1;

    for (i = 0; i < 12; i++) {
        int lit = frame < ART_SHIELD_BREAK && i == (frame * 2) % 12;

        Fill(x + ts / 2 + kRing[i][0] * ts * out / 1024 - size / 2,
             y + ts / 4 + kRing[i][1] * ts * out * 5 / 4096 - size / 2,
             size, size, lit ? 255 : 120, lit ? 255 : 220, 255, 255);
    }
}

static void PaintShield(const QueuedActor *a)
{
    int ts = gGame.tileSize;

    if (!Blit(SHEET_SHIELD, a->shield, 0, a->x, a->y - ts / 2,
              ts, ts * 3 / 2))
        ShieldShape(a->x, a->y, ts, a->shield);
}

#define FAINT_ALPHA 110

static void FadeSheet(int sheet, int alpha)
{
    if (gSheet[sheet].tex != NULL)
        SDL_SetTextureAlphaMod(gSheet[sheet].tex, (Uint8)alpha);
}

static void PaintBody(const QueuedActor *a)
{
    short pose = a->pose;
    int ts = gGame.tileSize;
    SDL_Color body = kBodyColour[a->colour & 3];
    SDL_Color dark = { 24, 24, 32, 255 };
    SDL_Color skin = { 246, 206, 170, 255 };

    if (a->faint) {             /* shapes cannot fade: go pale instead */
        body.r = (Uint8)(128 + body.r / 2);
        body.g = (Uint8)(128 + body.g / 2);
        body.b = (Uint8)(128 + body.b / 2);
    }
    if (pose >= ART_POSE_MOOD) {
        FadeSheet(SHEET_MOODS, a->faint ? FAINT_ALPHA : 255);
        if (Blit(SHEET_MOODS, pose - ART_POSE_MOOD, a->colour & 3,
                 a->x, a->y - ts / 2, ts, ts * 3 / 2)) return;
        pose = Renderer_SmallPose(pose);
    }
    FadeSheet(SHEET_PLAYERS, a->faint ? FAINT_ALPHA : 255);
    if (!Blit(SHEET_PLAYERS, ART_PLAYER_COL(pose),
              ART_PLAYER_ROW(a->colour & 3, pose),
              a->x, a->y - ts / 2, ts, ts * 3 / 2))
        ShapeActor(a->x, a->y, pose, &body, &dark, &skin);
    FadeSheet(SHEET_PLAYERS, 255);
}

static void PaintActor(const QueuedActor *a)
{
    if (a->pose >= 0) PaintBody(a);
    if (a->shield >= 0) PaintShield(a);
}

static void FlushActors(void)
{
    short i, j;

    /* Draw from the back so a lower player overlaps the one above. */
    for (i = 1; i < gQueued; i++) {
        QueuedActor a = gQueue[i];
        for (j = i; j > 0 && gQueue[j - 1].y > a.y; j--) {
            gQueue[j] = gQueue[j - 1];
        }
        gQueue[j] = a;
    }
    for (i = 0; i < gQueued; i++) PaintActor(&gQueue[i]);
    gQueued = 0;
}

void Renderer_BeginSpriteDraw(void) { gSpriteBracket = 1; }

void Renderer_EndSpriteDraw(void)
{
    if (gSDL != NULL) FlushActors();
    gSpriteBracket = 0;
}

static void QueueActor(short colour, short pixelX, short pixelY, short pose,
                       short faint)
{
    int ts = gGame.tileSize;
    QueuedActor a;

    if (gSDL == NULL) return;
    a.colour = colour;
    a.x = pixelX;
    a.y = pixelY;
    a.pose = (pose >= 0 && pose < ART_POSE_MOOD + ART_MOOD_COLS) ? pose : 0;
    a.shield = -1;
    a.faint = faint;
    Shadow(a.x + ts / 2, a.y + ts * 7 / 8, ts * 7 / 8, ts * 3 / 8);
    if (gSpriteBracket && gQueued < MAX_QUEUE) gQueue[gQueued++] = a;
    else PaintActor(&a);
}

void Renderer_DrawActor(short colour, short pixelX, short pixelY, short pose)
{
    QueueActor(colour, pixelX, pixelY, pose, 0);
}

void Renderer_DrawActorBlink(short colour, short pixelX, short pixelY,
                             short pose)
{
    QueueActor(colour, pixelX, pixelY, pose, 1);
}

/* Goes with the actor just queued, so that it sorts with it; a player who
 * is blinking has none, and the bubble queues on its own. */
void Renderer_DrawShield(short pixelX, short pixelY, short frame)
{
    QueuedActor a;

    if (gSDL == NULL || frame < 0 || frame >= ART_SHIELD_FRAMES) return;
    if (gSpriteBracket && gQueued > 0 && gQueue[gQueued - 1].x == pixelX &&
        gQueue[gQueued - 1].y == pixelY && gQueue[gQueued - 1].shield < 0) {
        gQueue[gQueued - 1].shield = frame;
        return;
    }
    a.colour = 0;
    a.x = pixelX;
    a.y = pixelY;
    a.pose = -1;
    a.shield = frame;
    a.faint = 0;
    if (gSpriteBracket && gQueued < MAX_QUEUE) gQueue[gQueued++] = a;
    else PaintActor(&a);
}

/* The classic renderer draws actors at their own size, and so does a preview
 * of its layout. */
short Renderer_ActorScale(short times)
{
    /* smaller tiles are previews of the classic layout, which has 2x art */
    if (gGame.tileSize != SRC_T) return (short)(times > 1 ? 2 : 1);
    /* no larger than the big art, so that it stays sharp */
    if (gSheet[SHEET_BIG].src != NULL && times > ART_BIG_SCALE_SDL)
        return ART_BIG_SCALE_SDL;
    return (short)(times > 0 ? times : 1);
}

/* The portrait from the big art, if it has this pose and is wanted large. */
static int BigBlit(short colour, int x, int y, int w, short pose)
{
    short col = Renderer_BigColumn(pose);

    /* at twice the tile and up: the losers on the card too */
    if (col < 0 || w < gGame.tileSize * ART_BIG_SCALE_CLASSIC) return 0;
    return Blit(SHEET_BIG, col, colour & 3, x, y, w, w * 3 / 2);
}

void Renderer_DrawActorBig(short colour, short cx, short bottom, short pose,
                           short times)
{
    int w = gGame.tileSize * Renderer_ActorScale(times);
    int x = cx - w / 2;

    if (gSDL == NULL) return;
    if (pose < 0) pose = 0;
    Shadow(cx, bottom - w / 16, w * 7 / 8, w / 4);
    if (BigBlit(colour, x, bottom - w * 3 / 2, w, pose)) return;
    pose = Renderer_SmallPose(pose);
    if (pose >= ART_POSES) pose = 0;
    if (!Blit(SHEET_PLAYERS, ART_PLAYER_COL(pose),
              ART_PLAYER_ROW(colour & 3, pose), x, bottom - w * 3 / 2, w,
              w * 3 / 2))
        Renderer_DrawActor(colour, (short)(cx - gGame.tileSize / 2),
                           (short)(bottom - gGame.tileSize), pose);
}

/* A rivet for each place of the owner's colour. */
static void PaintRivets(int x, int y, int ts, int colour)
{
    int n = colour + 1, step = ts * 3 / 16, i;
    int left = x + (ts - n * step) / 2;
    const SDL_Color *c = &kBodyColour[colour];

    Fill(left, y + ts - step, n * step, step, 16, 16, 24, 255);
    for (i = 0; i < n; i++)
        Fill(left + i * step + ts / 32, y + ts - step + ts / 32,
             step - ts / 16, step - ts / 16, c->r, c->g, c->b, 255);
}

/* White edged in black: a spike, or the end of a scorch's stroke. */
static void Stud(int x, int y, int size)
{
    SDL_Color black = { 16, 16, 24, 255 };
    SDL_Color white = { 255, 255, 255, 255 };

    Disc(x, y, size, &black);
    Disc(x, y, size / 2, &white);
}

static void PaintBombMarks(int x, int y, int look, int colour)
{
    static const short kBand[ART_MARK_SIZES][2] = {
        { -1, -1 }, { 9, -1 }, { 8, 11 }
    };
    /* sixteenths of a tile */
    static const signed char kSpike[4][2] = {
        { 2, 4 }, { 14, 4 }, { 1, 9 }, { 15, 9 }
    };
    int ts = gGame.tileSize, i;

    for (i = 0; look >= ART_MARK_SIZES && i < 4; i++)
        Stud(x + kSpike[i][0] * ts / 16, y + kSpike[i][1] * ts / 16, ts / 10);
    for (i = 0; i < 2; i++) {
        int at = kBand[look % ART_MARK_SIZES][i];

        if (at < 0) continue;
        Fill(x + ts / 4, y + at * ts / 16 - ts / 32, ts / 2, ts / 8,
             16, 16, 24, 255);
        Fill(x + ts / 4 + ts / 32, y + at * ts / 16, ts / 2 - ts / 16,
             ts / 16, 255, 221, 0, 255);
    }
    PaintRivets(x, y, ts, colour);
}

/* A cross burnt into the floor. */
static void PaintScorch(int x, int y, int ts)
{
    int w = ts / 16, i;

    for (i = ts * 5 / 16; i <= ts * 11 / 16; i++) {
        Fill(x + i - w, y + i - w, w * 2, w * 2, 16, 16, 24, 255);
        Fill(x + ts - i - w, y + i - w, w * 2, w * 2, 16, 16, 24, 255);
    }
    for (i = ts * 5 / 16; i <= ts * 11 / 16; i++) {
        Fill(x + i - w / 2, y + i - w / 2, w, w,
             255, 255, 255, 255);
        Fill(x + ts - i - w / 2, y + i - w / 2, w, w,
             255, 255, 255, 255);
    }
}

/* One who is out: a burst with its owner's rivets. */
static void PaintSpark(int x, int y, int ts, short colour)
{
    SDL_Color gold = { 255, 200, 60, 255 };
    SDL_Color white = { 255, 255, 255, 255 };

    Disc(x + ts / 2, y + ts * 3 / 8, ts * 5 / 16, &gold);
    Disc(x + ts / 2, y + ts * 3 / 8, ts / 8, &white);
    PaintRivets(x, y, ts, colour);
}

/* A crate is about to stand here: its outline. */
static void PaintComing(int x, int y, int ts)
{
    int a = ts / 8, w = ts / 12, d = ts - a * 2;

    Fill(x + a, y + a, d, w, 255, 255, 255, 255);
    Fill(x + a, y + a + d - w, d, w, 255, 255, 255, 255);
    Fill(x + a, y + a, w, d, 255, 255, 255, 255);
    Fill(x + a + d - w, y + a, w, d, 255, 255, 255, 255);
}

void Renderer_DrawMarks(short pixelX, short pixelY, short look, short colour)
{
    int ts = gGame.tileSize;

    if (gSDL == NULL || look < 0 || look >= ART_MARK_COLS) return;
    FlushActors();      /* one drawn after the players lies over them */
    if (Blit(SHEET_MARKS, look, colour & 3, pixelX, pixelY, ts, ts)) return;
    if (look == ART_MARK_SCORCH) {
        PaintScorch(pixelX, pixelY, ts);
    } else if (look == ART_MARK_SPARK) {
        PaintSpark(pixelX, pixelY, ts, (short)(colour & 3));
    } else if (look == ART_MARK_COMING) {
        PaintComing(pixelX, pixelY, ts);
    } else if (look == ART_MARK_PUFF) {
        SDL_Color white = { 235, 235, 240, 255 };

        Disc(pixelX + ts / 5, pixelY + ts * 3 / 4, ts / 5, &white);
        Disc(pixelX + ts * 4 / 5, pixelY + ts * 13 / 16, ts / 5, &white);
        Disc(pixelX + ts / 2, pixelY + ts * 7 / 8, ts / 8, &white);
    } else {
        PaintBombMarks(pixelX, pixelY, look, colour & 3);
    }
}

/* The lower half of a cell again, over what stands on it. */
static void BlitLow(int sheet, int col, int row, int x, int y)
{
    const Sheet *sh = &gSheet[sheet];
    int ts = gGame.tileSize;
    SDL_Rect src, dst;

    if (sh->tex == NULL) return;
    src.x = col * sh->tw;
    src.y = row * sh->th + sh->th / 2;
    src.w = sh->tw;
    src.h = sh->th - sh->th / 2;
    dst = MapRect(x, y + ts / 2, ts, ts - ts / 2);
    SDL_RenderCopy(gSDL, sh->tex, &src, &dst);
}

void Renderer_DrawBombOver(short pixelX, short pixelY, short frame,
                           short look, short colour)
{
    if (gSDL == NULL || frame < 0 || frame >= ART_BOMB_FRAMES || look < 0 ||
        look >= ART_MARK_COLS) return;
    FlushActors();
    BlitLow(SHEET_BOMBS, frame, 0, pixelX, pixelY);
    BlitLow(SHEET_MARKS, look, colour & 3, pixelX, pixelY);
}

static void PaintBomb(short pixelX, short pixelY, short frame)
{
    int ts = gGame.tileSize;
    int x = pixelX, y = pixelY;
    SDL_Color black = { 16, 16, 24, 255 };
    SDL_Color shine = { 120, 130, 160, 255 };
    SDL_Color spark = { 255, 200, 60, 255 };

    if (gSDL == NULL) return;
    if (frame < 0 || frame >= ART_BOMB_FRAMES) frame = 0;
    Shadow(x + ts / 2, y + ts * 7 / 8, ts * 7 / 8, ts * 5 / 16);
    if (Blit(SHEET_BOMBS, frame, 0, x, y, ts, ts)) return;
    {
        /* pulses as it ticks, turns red and white at the end */
        static const signed char kSwell[ART_BOMB_TICK_FRAMES] =
            { 0, 1, 2, 3, 2, 1 };
        SDL_Color red = { 220, 56, 40, 255 };
        int hot = frame >= ART_BOMB_HOT;
        int rad = hot ? ts * 3 / 8 : ts * 5 / 16 + kSwell[frame] * ts / 64;
        const SDL_Color *body = !hot ? &black :
                                frame == ART_BOMB_HOT ? &red : &shine;

        Disc(x + ts / 2, y + ts / 2, rad, body);
        Disc(x + ts * 3 / 8, y + ts * 3 / 8, ts / 12,
             hot ? &spark : &shine);
        Disc(x + ts * 3 / 4, y + ts / 5,
             ts / 16 + (frame % 3) * ts / 48, &spark);
    }
}

void Renderer_DrawBombFrame(short pixelX, short pixelY, short frame,
                            short look, short colour)
{
    if (gSDL == NULL) return;
    PaintBomb(pixelX, pixelY, frame);
    Renderer_DrawMarks(pixelX, pixelY, look, colour);
}

/* One arm of a drawn flame: across or down, `in` pixels in from the sides,
 * shorter at an end piece. */
static void FlameArm(int x, int y, short piece, int in, int down,
                     const SDL_Color *c)
{
    int ts = gGame.tileSize;
    int from = piece == (down ? ART_FLAME_END_U : ART_FLAME_END_L) ? in : 0;
    int to = piece == (down ? ART_FLAME_END_D : ART_FLAME_END_R) ? ts - in : ts;

    if (down) Fill(x + in, y + from, ts - 2 * in, to - from, c->r, c->g,
                   c->b, 255);
    else Fill(x + from, y + in, to - from, ts - 2 * in, c->r, c->g, c->b,
              255);
}

/* How far in from the tile's sides a drawn flame stays. */
static int FlameInset(short frame)
{
    int ts = gGame.tileSize;

    if (frame == 0) return ts / 4;
    if (frame == 1) return ts / 6;
    if (frame >= ART_FLAME_DIE)
        return ts / 6 + (frame - ART_FLAME_DIE) * ts / 16;
    return ts / 10 + ((frame & 1) ? ts / 24 : 0);
}

/* Without art: thin as it bursts out, flickering, thinning to smoke; the
 * tile it kills on stays covered. */
static void ShapeFlame(int x, int y, short piece, short frame)
{
    static const SDL_Color kBurn = { 255, 110, 16, 255 };
    static const SDL_Color kSmoke = { 255, 90, 16, 255 };
    static const SDL_Color kCore = { 255, 230, 90, 255 };
    int across = piece == ART_FLAME_H || piece == ART_FLAME_END_L ||
                 piece == ART_FLAME_END_R || piece == ART_FLAME_CENTRE;
    int down = piece == ART_FLAME_V || piece == ART_FLAME_END_U ||
               piece == ART_FLAME_END_D || piece == ART_FLAME_CENTRE;
    const SDL_Color *outer = frame >= ART_FLAME_DIE ? &kSmoke : &kBurn;
    int in = FlameInset(frame), k;

    for (k = 0; k < 2; k++) {       /* the flame, then its hot core */
        const SDL_Color *c = k ? &kCore : outer;

        if (across) FlameArm(x, y, piece, in, 0, c);
        if (down) FlameArm(x, y, piece, in, 1, c);
        in += gGame.tileSize / 8;
    }
}

void Renderer_DrawTile(short x, short y, short look)
{
    int ts = gGame.tileSize;

    if (gSDL == NULL || Blit(SHEET_TILES, look, 0, x, y, ts, ts)) return;
    Fill(x, y, ts - 1, ts - 1, 90, 120, 90, 255);
}

void Renderer_DrawFire(short x, short y, short piece, short frame)
{
    int ts = gGame.tileSize;

    if (gSDL != NULL && !Blit(SHEET_FLAME, piece, frame, x, y, ts, ts))
        ShapeFlame(x, y, piece, frame);
}

void Renderer_DrawFlame(short col, short row, short piece, short frame)
{
    int ts = gGame.tileSize;
    int x = col * ts, y = row * ts;

    if (gSDL == NULL) return;
    if (piece < 0 || piece >= ART_FLAME_PIECES) piece = ART_FLAME_CENTRE;
    if (frame < 0 || frame >= ART_FLAME_FRAMES) frame = ART_FLAME_BURN;
    if (gGlowTex != NULL) {
        SDL_Rect r = MapRect(x - ts / 3, y - ts / 3,
                             ts + ts * 2 / 3, ts + ts * 2 / 3);
        SDL_RenderCopy(gSDL, gGlowTex, NULL, &r);
    }
    if (!Blit(SHEET_FLAME, piece, frame, x, y, ts, ts))
        ShapeFlame(x, y, piece, frame);
}

/* The mark on a pickup when there is no art: a different shape for each. */
static void PowerupMark(int x, int y, int size, short type)
{
    SDL_Color white = { 255, 255, 255, 255 };
    SDL_Color dark = { 24, 24, 32, 255 };
    int mid = x + size / 2, row = y + size / 2;

    switch (type) {
    case ART_POWER_FLAME:
        Disc(mid, row, size / 6, &white);
        break;
    case ART_POWER_BOMB:
        Fill(x + size * 3 / 10, y + size * 9 / 20, size * 2 / 5, size / 10,
             255, 255, 255, 255);
        Fill(x + size * 9 / 20, y + size * 3 / 10, size / 10, size * 2 / 5,
             255, 255, 255, 255);
        break;
    case ART_POWER_SPEED:
        Fill(x + size * 3 / 10, y + size * 7 / 20, size * 2 / 5, size / 10,
             255, 255, 255, 255);
        Fill(x + size * 3 / 10, y + size * 11 / 20, size * 2 / 5, size / 10,
             255, 255, 255, 255);
        break;
    case ART_POWER_SHIELD:
        Disc(mid, row, size / 4, &white);
        Disc(mid, row, size / 7, &dark);
        break;
    case ART_POWER_KICK:
        Fill(x + size * 7 / 20, y + size / 4, size / 5, size / 2,
             255, 255, 255, 255);
        Fill(x + size * 7 / 20, y + size * 11 / 20, size * 2 / 5, size / 5,
             255, 255, 255, 255);
        break;
    default:        /* pierce */
        Fill(x + size / 5, y + size * 9 / 20, size * 3 / 5, size / 10,
             255, 255, 255, 255);
        Disc(x + size * 7 / 10, row, size / 8, &white);
        break;
    }
}

/* A powerup picture of any size, also used by the panel. */
static void PowerupAt(int x, int y, int size, short type, short frame)
{
    static const SDL_Color kType[ART_POWER_TYPES] = {
        { 240, 96, 40, 255 }, { 48, 48, 64, 255 }, { 60, 180, 240, 255 },
        { 40, 160, 150, 255 }, { 190, 70, 190, 255 },
        { 210, 70, 130, 255 }
    };

    if (Blit(SHEET_POWERUPS, type, frame, x, y, size, size)) return;
    Fill(x + size / 10, y + size / 10, size * 8 / 10, size * 8 / 10,
         255, 255, 255, 255);
    Fill(x + size / 6, y + size / 6, size * 2 / 3, size * 2 / 3,
         kType[type].r, kType[type].g, kType[type].b, 255);
    PowerupMark(x, y, size, type);
}

void Renderer_DrawFlames(short row, const unsigned char *left,
                         const unsigned char *piece,
                         const unsigned char *frames, short fresh)
{
    short c;

    (void)fresh;            /* the Mac SE's */
    for (c = 0; c < MAP_COLS; c++)
        if (left[c]) Renderer_DrawFlame(c, row, piece[c], frames[left[c]]);
}

void Renderer_DrawPowerup(short col, short row, short type, short frame)
{
    static const signed char kBob[ART_POWER_FRAMES] = { 0, 1, 2, 3, 2, 1 };
    int ts = gGame.tileSize;
    int lift = 0;

    if (gSDL == NULL || type < 0 || type >= ART_POWER_TYPES) return;
    /* the art bobs by itself; the shape has to be moved */
    if (gSheet[SHEET_POWERUPS].tex == NULL && frame >= 0)
        lift = kBob[frame % ART_POWER_FRAMES] * ts / 40;
    Shadow(col * ts + ts / 2, row * ts + ts * 7 / 8, ts * 3 / 4, ts / 4);
    PowerupAt(col * ts, row * ts - lift, ts, type,
              (short)(frame < 0 ? 0 : frame % ART_POWER_FRAMES));
}

void Renderer_DrawPowerups(const FloorCell *f, short n, short first)
{
    for (; n > 0; n--, f++) {
        if (f->power)
            Renderer_DrawPowerup(f->c, f->r, (short)(f->power - 1),
                                 (short)(first + f->phase));
    }
}

void Renderer_DrawCrumble(short col, short row, short frame)
{
    int ts = gGame.tileSize;
    int i, piece;

    if (gSDL == NULL) return;
    if (frame < 0) frame = 0;
    if (frame >= ART_CRUMBLE_FRAMES) frame = ART_CRUMBLE_FRAMES - 1;
    if (Blit(SHEET_TILES, ART_TILE_CRUMBLE + frame, gTheme,
             col * ts, row * ts, ts, ts)) return;
    piece = ts * (ART_CRUMBLE_FRAMES - frame) / 10;
    for (i = 0; i < 4; i++) {
        int dx = (i & 1) ? 1 : -1, dy = (i & 2) ? 1 : -1;
        int cx = col * ts + ts / 2 + dx * (ts / 6 + frame * ts / 16);
        int cy = row * ts + ts / 2 + dy * (ts / 6 + frame * ts / 16);
        Fill(cx - piece / 2, cy - piece / 2, piece, piece, 172, 112, 56, 255);
    }
}

int Renderer_StampScorches(const TileBits *want)
{
    (void)want;
    return 0;
}

int Renderer_StampTop(const char *text)
{
    (void)text;
    return 0;
}

void Renderer_DrawLife(short col, short row, short frame)
{
    int ts = gGame.tileSize;

    Blit(SHEET_LIFE, frame, gTheme, col * ts, row * ts, ts, ts);
}

void Renderer_DrawFalling(short col, short row)
{
    int ts = gGame.tileSize;

    if (gSDL == NULL) return;
    if (Blit(SHEET_TILES, ART_TILE_FALLING, gTheme, col * ts, row * ts,
             ts, ts)) return;
    Fill(col * ts + ts / 4, row * ts + ts / 4, ts / 2, ts / 2,
         255, 204, 34, 255);
}

/* Ground dust from the sheet, spread wide and flat and seen through: at cell
 * size its two tall puffs read as legs. */
static int Puff(short x, short y, short frame)
{
    int ts = gGame.tileSize;
    int done;

    FadeSheet(SHEET_FX, 190 - frame * 16);
    done = Blit(SHEET_FX, frame, ART_FX_DUST, x - ts * 3 / 8,
                y + ts * 9 / 32, ts * 7 / 4, ts * 5 / 8);
    FadeSheet(SHEET_FX, 255);
    return done;
}

/* The effects sheet's row: smoke and chips are the map's own (artdefs.h). */
static int FxRow(short kind)
{
    if (kind == ART_FX_CHIPS) return ART_FX_ROW_CHIPS + gTheme;
    if (kind == ART_FX_SMOKE) return ART_FX_ROW_SMOKE + gTheme;
    return kind;
}

void Renderer_DrawEffect(short pixelX, short pixelY, short kind, short frame)
{
    static const signed char kX[4] = { -1, 1, -1, 1 };
    static const signed char kY[4] = { -1, -1, 1, 1 };
    int ts = gGame.tileSize;
    int cx = pixelX + ts / 2, cy = pixelY + ts / 2;
    int i, size;

    if (gSDL == NULL || kind < 0 || kind >= ART_FX_KINDS ||
        frame < 0 || frame >= ART_FX_FRAMES) return;
    FlushActors();      /* an effect drawn after the players lies over them */
    i = FxRow(kind);
    if (kind == ART_FX_DUST ? Puff(pixelX, pixelY, frame)
            : Blit(SHEET_FX, frame, i, pixelX, pixelY, ts, ts)) return;
    size = ts * (ART_FX_FRAMES - frame) / 40 + 1;
    for (i = 0; i < 4; i++) {
        int out = ts / 8 + frame * ts / 16;
        if (kind == ART_FX_CHIPS) {
            int fall = frame * frame * ts / 96 - frame * ts / 16;
            Fill(cx + kX[i] * out - size,
                 cy + kY[i] * out / 2 + fall - size, size * 2, size * 2,
                 150, 94, 44, 255);
        } else if (kind == ART_FX_PICKUP) {
            int x = cx + (i < 2 ? kX[i] * out : 0);
            int y = cy + (i < 2 ? 0 : kX[i] * out);
            Fill(x - size / 2, y - size * 2, size, size * 4,
                 255, 244, 160, 255);
            Fill(x - size * 2, y - size / 2, size * 4, size,
                 255, 244, 160, 255);
        } else {
            /* dust at the feet, smoke rising: soft grey, never flame */
            int up = kind == ART_FX_SMOKE ? frame * ts / 16 : -ts / 4;
            int grey = kind == ART_FX_SMOKE ? 110 : 190;
            SDL_Color c;
            c.r = c.g = c.b = (Uint8)grey;
            c.a = 255;
            Disc(cx + kX[i] * out * 3 / 4, cy - up + kY[i] * ts / 12,
                 size * 2, &c);
        }
    }
}

void Renderer_MarkDirty(short col, short row)
{
    /* Every frame is drawn whole. */
    (void)col; (void)row;
}

/* ==== Text ==== */

static int FallbackScale(short size)
{
    if (size == UI_BIG) return 8;
    return size == UI_NORMAL ? 3 : 2;
}

/* Font metrics are for the 64 px tile; a layout preview at 32 or 24 px
 * (BT_TILE) shrinks them with everything else. */
static int TextPx(int v)
{
    return v * gGame.tileSize / SRC_T;
}

static short SizeIndex(short size)
{
    if (size == UI_STRONG) return UI_SMALL;
    return (size < 0 || size >= SDL_FONT_SIZES) ? UI_NORMAL : size;
}

short Renderer_TextWidth(const char *text, short size)
{
    int w = 0;
    size = SizeIndex(size);
    for (; *text != 0; text++) {
        unsigned char c = (unsigned char)*text;
        if (gFontSrc == NULL) {
            w += 8 * FallbackScale(size);
        } else {
            if (c < SDL_FONT_FIRST || c >= SDL_FONT_FIRST + SDL_FONT_GLYPHS)
                c = '?';
            w += kSdlFont[size][c - SDL_FONT_FIRST].adv;
        }
    }
    return (short)TextPx(w);
}

short Renderer_LineHeight(short size)
{
    size = SizeIndex(size);
    if (gFontSrc == NULL) return (short)(8 * FallbackScale(size) + 8);
    return (short)TextPx(kSdlFontLine[size]);
}

static void TextRun(int x, int y, const char *text, short size,
                    const SDL_Color *c)
{
    int run = 0;        /* advance so far, in the font's own pixels */

    for (; *text != 0; text++) {
        unsigned char ch = (unsigned char)*text;
        if (ch < SDL_FONT_FIRST || ch >= SDL_FONT_FIRST + SDL_FONT_GLYPHS)
            ch = '?';
        if (gFontTex != NULL) {
            const SdlGlyph *g = &kSdlFont[size][ch - SDL_FONT_FIRST];
            const SDL_Rect *src = &gGlyph[size][ch - SDL_FONT_FIRST];
            if (src->w > 0 && src->h > 0) {
                SDL_Rect dst;
                dst.x = gOX + gShakeX + Scale(x + TextPx(run + g->xoff));
                dst.y = gOY + gShakeY + Scale(y + TextPx(g->yoff));
                dst.w = src->w;
                dst.h = src->h;
                SDL_RenderCopy(gSDL, gFontTex, src, &dst);
            }
            run += g->adv;
        } else {
            int k = FallbackScale(size), row, col;
            for (row = 0; row < 8; row++) {
                for (col = 0; col < 8; col++) {
                    if (kGkFont[ch - GK_FONT_FIRST][row] & (0x80 >> col)) {
                        Fill(x + col * k, y + 4 + row * k, k, k,
                             c->r, c->g, c->b, 255);
                    }
                }
            }
            x += 8 * k;
        }
    }
}

/* Titles and counts stand on pictures and the field: outline them. */
static void Outline(short x, short y, const char *text, short size)
{
    static const signed char kX[4] = { -1, 1, 0, 0 };
    static const signed char kY[4] = { 0, 0, -1, 1 };
    SDL_Color black = { 0, 0, 0, 255 };
    int edge = TextPx(3) > 0 ? TextPx(3) : 1;
    int i;

    if (gFontTex != NULL) SDL_SetTextureAlphaMod(gFontTex, 255);
    for (i = 0; i < 4; i++)
        TextRun(x + kX[i] * edge, y + kY[i] * edge, text, size, &black);
}

void Renderer_DrawText(short x, short y, const char *text, short size,
                       short align, short colour)
{
    SDL_Color black = { 0, 0, 0, 255 };
    const SDL_Color *c;
    int w, drop, plain;

    if (gSDL == NULL || text == NULL) return;
    size = SizeIndex(size);
    plain = (colour & UI_PLAIN) != 0 || (colour & ~UI_PLAIN) == UI_INK;
    colour = (short)(colour & ~UI_PLAIN);
    if (colour < 0 || colour >= (short)(sizeof(kUiColour) /
                                        sizeof(kUiColour[0]))) colour = 0;
    c = &kUiColour[colour];
    w = Renderer_TextWidth(text, size);
    if (align == UI_CENTRE) x = (short)(x - w / 2);
    else if (align == UI_RIGHT) x = (short)(x - w);
    drop = TextPx(size == UI_BIG ? 4 : 2);
    if (drop < 1) drop = 1;
    if (gFontTex != NULL) {
        SDL_SetTextureColorMod(gFontTex, 0, 0, 0);
        SDL_SetTextureAlphaMod(gFontTex, 170);
    }
    if (!plain) TextRun(x + drop, y + drop, text, size, &black);
    if (size == UI_BIG && !plain) Outline(x, y, text, size);
    if (gFontTex != NULL) {
        SDL_SetTextureColorMod(gFontTex, c->r, c->g, c->b);
        SDL_SetTextureAlphaMod(gFontTex, 255);
    }
    TextRun(x, y, text, size, c);
}

/* ==== The menus' and the panel's pieces (uiplaces.def) ==== */

typedef struct {
    const char  *file;
    SDL_Surface *src;
    SDL_Texture *tex;
    char         tried;
} Piece;

static Piece gUiPiece[UIS_SHEETS] = {
#define UI_BOX(n, a, b, c, d, e, f, g, h)
#define UI_TEXT(n, al, sz, a, b, c, d, e, f)
#define UI_SHEET(n, f, c, r, sw, sh, sc, how, cw, ch, cc, gr) \
    { "gfx/sdl/" f ".bmp", NULL, NULL, 0 },
#include "uiplaces.def"
#undef UI_BOX
#undef UI_TEXT
#undef UI_SHEET
};

static Piece *UiSheet(short i)
{
    Piece *p = &gUiPiece[i];

    if (!p->tried) {
        p->tried = 1;
        p->src = LoadBmp(p->file);
        if (p->src != NULL) p->tex = Upload(p->src, 1);
        if (p->tex == NULL) CLOG_WARN("No %s", p->file);
    }
    return p->tex != NULL ? p : NULL;
}

static void FreePieces(void)
{
    int i;

    for (i = 0; i < UIS_SHEETS; i++) {
        DropTexture(&gUiPiece[i].tex);
        DropSurface(&gUiPiece[i].src);
        gUiPiece[i].tried = 0;
    }
}

int Renderer_UiPart(short sheet, const UiRect *part, short x, short y,
                    short ink)
{
    const Piece *p = gSDL != NULL ? UiSheet(sheet) : NULL;
    SDL_Rect from, to;

    (void)ink;          /* the colours are in the art */
    if (p == NULL) return 0;
    from.x = part->left;
    from.y = part->top;
    from.w = part->right - part->left;
    from.h = part->bottom - part->top;
    to = MapRect(x, y, from.w, from.h);
    SDL_RenderCopy(gSDL, p->tex, &from, &to);
    return 1;
}

/* SDL loads nothing slowly. */
/* drawing a whole screen costs nothing here */
void Renderer_ShowSoFar(void)
{
}

void Renderer_KeepScreen(void)
{
}

int Renderer_Untouched(short x, short y, short w, short h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    return FALSE;
}

int Renderer_SlipsLoose(void)
{
    return FALSE;
}

short Renderer_Slips(UiRect *slips, short was, short count)
{
    (void)slips;
    (void)was;
    (void)count;
    return 0;
}

int Renderer_RecallScreen(void)
{
    return FALSE;
}

void Renderer_Prepare(void)
{
}

void Renderer_PrepareMarks(void)
{
}

/* SDL draws the pieces fast enough. */
int Renderer_UiRepeats(short sheet)
{
    (void)sheet;
    return 0;
}

void Renderer_UiRepeat(short x, short y, short w, short h, short wide,
                       short high)
{
    (void)x; (void)y; (void)w; (void)h; (void)wide; (void)high;
}

short Renderer_UiInkWidth(short sheet, short sx, short sy, short w, short h)
{
    const Piece *p = gSDL != NULL ? UiSheet(sheet) : NULL;
    int x, y;

    if (p == NULL || sx + w > p->src->w || sy + h > p->src->h) return 0;
    for (x = w - 1; x >= 0; x--) {
        for (y = 0; y < h; y++) {
            const Uint32 *row = (const Uint32 *)
                ((const Uint8 *)p->src->pixels + (sy + y) * p->src->pitch);
            if (row[sx + x] >> 24) return (short)(x + 1);
        }
    }
    return 0;
}

/* ==== Screen pieces ==== */

void Renderer_DrawPaper(short x, short y, short w, short h, short colour)
{
    const SDL_Color *c;

    if (gSDL == NULL || colour < 0 || colour > UI_INK) return;
    c = &kUiColour[colour];
    Fill(x, y, w, h, c->r, c->g, c->b, 255);
}

static void PanelBox(short x, short y, short w, short h)
{
    Fill(x, y, w, h, 92, 108, 150, 255);
    Fill(x + 3, y + 3, w - 6, h - 6, 16, 22, 40, 225);
}

/* A frame of the given thickness, the middle left as it is. */
static void Rim(short x, short y, short w, short h, int t,
                const SDL_Color *c)
{
    Fill(x, y, w, t, c->r, c->g, c->b, 255);
    Fill(x, y + h - t, w, t, c->r, c->g, c->b, 255);
    Fill(x, y + t, t, h - 2 * t, c->r, c->g, c->b, 255);
    Fill(x + w - t, y + t, t, h - 2 * t, c->r, c->g, c->b, 255);
}

void Renderer_DrawBox(short kind, short x, short y, short w, short h,
                      short state)
{
    static const SDL_Color hazard = { 255, 85, 51, 255 };
    static const SDL_Color chosen = { 255, 204, 64, 255 };

    if (gSDL == NULL) return;
    PanelBox(x, y, w, h);
    if (kind == UI_BOX_HAZARD)
        Rim(x, y, w, h, 6, &hazard);
    else if (state == UI_BTN_CHOSEN)
        Rim(x, y, w, h, 5, &chosen);
    else if (state == UI_BTN_PRESSED)
        Fill(x + 6, y + 6, w - 12, h - 12, 52, 66, 108, 255);
    else if (state == UI_BTN_OFF)
        Fill(x, y, w, h, 16, 22, 40, 150);
}

void Renderer_ToGame(int *x, int *y)
{
    int ww = 0, wh = 0, ow = 0, oh = 0;
    int full = Scale(gGame.winWidth);

    if (gSDL == NULL || full <= 0) return;
    /* a dense display has more pixels than the window has points */
    SDL_GetWindowSize(gWindow, &ww, &wh);    /* (SDL 2.0.3 has no SDL_RenderGetWindow) */
    SDL_GetRendererOutputSize(gSDL, &ow, &oh);
    if (ww > 0 && wh > 0) {
        *x = *x * ow / ww;
        *y = *y * oh / wh;
    }
    *x = (*x - gOX) * gGame.winWidth / full;
    *y = (*y - gOY) * gGame.winWidth / full;
}

void Renderer_DrawPicture(short pic)
{
    SDL_Rect r;
    int i, h;

    if (gSDL == NULL || pic < 0 || pic >= ART_PICS) return;
    r = MapRect(0, 0, gGame.winWidth, gGame.winHeight);
    if (gPic[pic].tex != NULL) {
        if (pic == ART_PIC_TITLE)
            TitlePiece(gPic[pic].tex, NULL, 0, 0, gGame.winWidth,
                       gGame.winHeight);
        else
            SDL_RenderCopy(gSDL, gPic[pic].tex, NULL, &r);
        return;
    }
    h = gGame.winHeight / 16;
    for (i = 0; i < 16; i++) {
        Fill(0, i * h, gGame.winWidth, h, 20 + i, 24 + i * 2,
             (pic == ART_PIC_TITLE ? 64 : 48) + i * 4, 255);
    }
}

/* ART_TITLE_LIFE_* are for a picture 1280 wide. */
static const short kLidSDL[ART_COLOURS][2] = {
    { ART_TITLE_LIFE_SDL_X0, ART_TITLE_LIFE_SDL_Y0 },
    { ART_TITLE_LIFE_SDL_X1, ART_TITLE_LIFE_SDL_Y1 },
    { ART_TITLE_LIFE_SDL_X2, ART_TITLE_LIFE_SDL_Y2 },
    { ART_TITLE_LIFE_SDL_X3, ART_TITLE_LIFE_SDL_Y3 }
};

void Renderer_TitleLids(short robot, UiRect *at)
{
    int wide = gGame.winWidth;

    at->left = (short)(kLidSDL[robot][0] * wide / 1280);
    at->top = (short)(kLidSDL[robot][1] * wide / 1280);
    at->right = (short)(at->left + ART_TITLE_LIFE_SDL_W * wide / 1280);
    at->bottom = (short)(at->top + ART_TITLE_LIFE_SDL_H * wide / 1280);
}

void Renderer_DrawTitleLids(short robot)
{
    SDL_Rect from;
    UiRect at;
    int w, h;

    if (gSDL == NULL || gPic[PIC_LIFE].tex == NULL ||
        SDL_QueryTexture(gPic[PIC_LIFE].tex, NULL, NULL, &w, &h) != 0) return;
    Renderer_TitleLids(robot, &at);
    from.x = robot * w / ART_COLOURS;
    from.y = 0;
    from.w = w / ART_COLOURS;
    from.h = h;
    TitlePiece(gPic[PIC_LIFE].tex, &from, at.left, at.top,
               at.right - at.left, at.bottom - at.top);
}

/* Column k of titlewind.bmp, from row y on, at its place in the title. */
static void WindCell(int k, int y, int w, int h, const short *at)
{
    const int wide = gGame.winWidth;
    SDL_Rect from;

    from.x = k * w;
    from.y = y;
    from.w = w;
    from.h = h;
    TitlePiece(gPic[PIC_WIND].tex, &from, at[0] * wide / 1280,
               at[1] * wide / 1280, w * wide / 1280, h * wide / 1280);
}

/* A gust goes over the grass from the left every four seconds, and now one,
 * now two of the stars go bright and then dim.  In between the title itself is
 * there. */
void Renderer_DrawTitleWind(unsigned short beat)
{
    static const short kGrass[ART_TITLE_WIND_SDL_COUNT][2] = {
        { ART_TITLE_WIND_SDL_X0, ART_TITLE_WIND_SDL_Y0 },
        { ART_TITLE_WIND_SDL_X1, ART_TITLE_WIND_SDL_Y1 },
        { ART_TITLE_WIND_SDL_X2, ART_TITLE_WIND_SDL_Y2 },
        { ART_TITLE_WIND_SDL_X3, ART_TITLE_WIND_SDL_Y3 },
        { ART_TITLE_WIND_SDL_X4, ART_TITLE_WIND_SDL_Y4 },
        { ART_TITLE_WIND_SDL_X5, ART_TITLE_WIND_SDL_Y5 }
    };
    static const short kStar[ART_TITLE_STAR_SDL_COUNT][2] = {
        { ART_TITLE_STAR_SDL_X0, ART_TITLE_STAR_SDL_Y0 },
        { ART_TITLE_STAR_SDL_X1, ART_TITLE_STAR_SDL_Y1 },
        { ART_TITLE_STAR_SDL_X2, ART_TITLE_STAR_SDL_Y2 },
        { ART_TITLE_STAR_SDL_X3, ART_TITLE_STAR_SDL_Y3 },
        { ART_TITLE_STAR_SDL_X4, ART_TITLE_STAR_SDL_Y4 },
        { ART_TITLE_STAR_SDL_X5, ART_TITLE_STAR_SDL_Y5 }
    };
    int k, t;

    if (gSDL == NULL || gPic[PIC_WIND].tex == NULL) return;
    for (k = 0; k < ART_TITLE_WIND_SDL_COUNT; k++) {
        t = (beat + 32 - 2 * k) % 32 / 2;       /* leans, further, back */
        if (t < 3)
            WindCell(k, (t & 1) * ART_TITLE_WIND_SDL_H, ART_TITLE_WIND_SDL_W,
                     ART_TITLE_WIND_SDL_H, kGrass[k]);
    }
    for (k = 0; k < ART_TITLE_STAR_SDL_COUNT; k++) {
        t = (beat + 48 - 8 * k) % 48 / 3;       /* bright, itself, dim */
        if (t == 0 || t == 2)
            WindCell(k, 2 * ART_TITLE_WIND_SDL_H + t / 2 * ART_TITLE_STAR_SDL_H,
                     ART_TITLE_STAR_SDL_W, ART_TITLE_STAR_SDL_H, kStar[k]);
    }
}

int Renderer_TitleBreathes(void)
{
    return gGame.winWidth >= 1280 && gPic[PIC_BREATH].tex != NULL;
}

/* The outer cells reach over the picture's edges: only what is in it. */
void Renderer_DrawTitleBreath(short robot, short frame)
{
    static const short kAt[ART_COLOURS][2] = {
        { ART_TITLE_BREATH_SDL_X0, ART_TITLE_BREATH_SDL_Y0 },
        { ART_TITLE_BREATH_SDL_X1, ART_TITLE_BREATH_SDL_Y1 },
        { ART_TITLE_BREATH_SDL_X2, ART_TITLE_BREATH_SDL_Y2 },
        { ART_TITLE_BREATH_SDL_X3, ART_TITLE_BREATH_SDL_Y3 }
    };
    int x = kAt[robot][0], y = kAt[robot][1];
    int cut = x < 0 ? -x : 0, wide = ART_TITLE_BREATH_SDL_W - cut;
    SDL_Rect from;

    if (gSDL == NULL || !Renderer_TitleBreathes()) return;
    if (x + cut + wide > gGame.winWidth) wide = gGame.winWidth - x - cut;
    from.x = robot * ART_TITLE_BREATH_SDL_W + cut;
    from.y = frame * ART_TITLE_BREATH_SDL_H;
    from.w = wide;
    from.h = ART_TITLE_BREATH_SDL_H;
    TitlePiece(gPic[PIC_BREATH].tex, &from, x + cut, y, wide,
               ART_TITLE_BREATH_SDL_H);
}

static void IconAt(int x, int y, int size, short icon)
{
    SDL_Color c = { 200, 200, 210, 255 };
    SDL_Color dark = { 24, 24, 32, 255 };

    if (icon < 0 || icon >= ART_ICONS) return;
    if (Blit(SHEET_ICONS, icon, 0, x, y, size, size)) return;
    if (icon < ART_COLOURS) c = kBodyColour[icon];
    else if (icon == ART_ICON_TROPHY) c = kUiColour[UI_ACCENT];
    Disc(x + size / 2, y + size / 2, size * 7 / 16, &dark);
    Disc(x + size / 2, y + size / 2, size * 3 / 8, &c);
}

void Renderer_DrawIcon(short x, short y, short icon)
{
    if (gSDL != NULL) IconAt(x, y, gGame.tileSize, icon);
}

/* The splash is the title picture. */
void Renderer_DrawSplashBackground(void) { Renderer_DrawPicture(ART_PIC_TITLE); }

/* ==== Side panel ==== */

/* A cell of a sheet of one column, h high in the colour window's pixels. */
static void PanelCell(short sheet, short row, short x, short y, short h,
                      short ink)
{
    LaySheet cell;
    UiRect part;

    Layout_Sheet(LAY_COLOUR, sheet, &cell);
    part.left = 0;
    part.top = (short)(row * cell.ch * 2);
    part.right = (short)(cell.cw * 2);
    part.bottom = (short)(part.top + (h ? h : cell.ch) * 2);
    Renderer_UiPart(sheet, &part, x, y, ink);
}

/* One thing of the panel (panel.c). */
static void DrawPanelItem(const PanelItem *item)
{
    const LayPlace *at = &item->at;
    short x = (short)(gGame.playWidth + at->x * 2);
    short y = (short)(at->y * 2 - item->up);
    short w = (short)(at->w * 2), h = (short)(at->h * 2);

    switch (item->kind) {
    case PANEL_FRAME:
        PanelCell(UIS_PANEL, item->look, x, y, at->h, UI_INK_BLACK);
        break;
    case PANEL_CLEAR: break;            /* all of it is drawn every time */
    case PANEL_WORDS:
        Renderer_DrawText(x, y, item->text, at->size, at->align, item->ink);
        break;
    case PANEL_CELL:
        PanelCell(item->sheet, item->look, x, y, 0, item->ink);
        break;
    case PANEL_ICON: IconAt(x, y, w, item->look); break;
    case PANEL_POWER: PowerupAt(x, y, w, item->look, 0); break;
    case PANEL_GLOW: Fill(x, y, w, h, 85, 102, 170, 255); break;
    }
}

static void PaintPanel(void)
{
    int x = gGame.playWidth, w = gGame.winWidth - gGame.playWidth;
    SDL_Rect clip;
    short i;

    if (w <= 0) return;
    clip = MapRect(x, 0, w, gGame.winHeight);
    SDL_RenderSetClipRect(gSDL, &clip);
    Fill(x, 0, w, gGame.winHeight, 0, 0, 0, 255);
    if (!gHudValid) {
        Renderer_DrawText((short)(x + w / 2), 24, "FuseBots", UI_NORMAL,
                          UI_CENTRE, UI_ACCENT);
        return;
    }
    Panel_Header(LAY_COLOUR, &gHud, PANEL_ALL, DrawPanelItem);
    for (i = 0; i < MAX_PLAYERS; i++)
        Panel_Slot(LAY_COLOUR, &gHud, i, PANEL_ALL, DrawPanelItem);
}

void Renderer_DrawHud(const HudState *hud)
{
    if (hud == NULL) return;
    gHud = *hud;
    gHudValid = 1;
}

/* ==== Present ==== */

int Renderer_SaveScreenshot(const char *path)
{
    gShotPath = path;
    return gSDL != NULL ? 0 : -1;
}

static void CaptureFrame(const char *path)
{
    SDL_Surface *s = SDL_CreateRGBSurface(0, gOutW, gOutH, 32, 0x00FF0000u,
                                          0x0000FF00u, 0x000000FFu, 0);
    if (s == NULL) return;
    if (SDL_RenderReadPixels(gSDL, NULL, SDL_PIXELFORMAT_ARGB8888,
                             s->pixels, s->pitch) != 0 ||
        SDL_SaveBMP(s, path) != 0) {
        CLOG_ERR("Screenshot failed: %s", SDL_GetError());
    } else {
        CLOG_INFO("Saved screenshot to %s", path);
    }
    SDL_FreeSurface(s);
}

static void Present(void)
{
    gShakeX = gShakeY = 0;
    SDL_RenderSetClipRect(gSDL, NULL);
    PaintIris();
    gIris = RENDERER_IRIS_STEPS;
    if (gGame.showFPS && gFps >= 0) {
        char buf[24];
        SDL_snprintf(buf, sizeof(buf), "fps %d", gFps);
        Renderer_DrawText(8, (short)(gGame.winHeight -
                                     Renderer_LineHeight(UI_SMALL)),
                          buf, UI_SMALL, UI_LEFT, UI_WHITE);
    }
    if (gShotPath != NULL) {
        CaptureFrame(gShotPath);
        gShotPath = NULL;
    }
    PROF_BEGIN(PROF_PRESENT);
    SDL_RenderPresent(gSDL);
    PROF_END(PROF_PRESENT);
}

void Renderer_EndFrame(void)
{
    if (gSDL == NULL) return;
    FlushActors();
    gSpriteBracket = 0;
    gShakeX = gShakeY = 0;
    PaintPanel();
    Present();
}

/* Every frame is drawn whole, so there is nothing to copy again. */
void Renderer_BlitToWindow(void) { }

/* The counter is shown by the next presented frame. */
void Renderer_DrawFPS(short fps) { gFps = fps; }

void Renderer_BeginScreenDraw(void)
{
    if (gSDL == NULL) return;
    UpdateLayout();
    gHudValid = 0;
    gShakeX = gShakeY = 0;
    gQueued = 0;
    Clear();
}

/* the whole screen costs little here */
int Renderer_BeginScreenPatch(const UiRect *rects, short count)
{
    (void)rects; (void)count;
    return 0;
}

void Renderer_EndScreenDraw(void)
{
    if (gSDL == NULL) return;
    FlushActors();
    Present();
}
