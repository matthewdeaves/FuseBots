/*
 * test_sdl_order.c -- the SDL renderer keeps the players and paints them last:
 * what the game draws after them must still lie over them.  Each case is drawn
 * by the real renderer without a screen and compared with the robot alone.
 */
#define main Game_Main
#include "../src/main_posix.c"
#undef main

#include "artdefs.h"
#include "renderer.h"
#include "test_util.h"

#define AT_X  (4 * 64)
#define AT_Y  (4 * 64)

enum { ALONE, MARKED, UNDER, PUFFED, BOMBED, SHIELDED, BOTH, CASES };

static void Draw(int what)
{
    Renderer_BeginFrame();
    Renderer_BeginSpriteDraw();
    if (what == UNDER) Renderer_DrawMarks(AT_X, AT_Y, ART_MARK_SCORCH, 0);
    Renderer_DrawActor(0, AT_X, AT_Y, ART_POSE_IDLE);
    if (what == BOMBED || what == BOTH)
        Renderer_DrawBombOver(AT_X, AT_Y, 0, 0, 0);
    if (what == SHIELDED || what == BOTH) Renderer_DrawShield(AT_X, AT_Y, 0);
    if (what == MARKED) Renderer_DrawMarks(AT_X, AT_Y, ART_MARK_SCORCH, 0);
    if (what == PUFFED) Renderer_DrawMarks(AT_X, AT_Y, ART_MARK_PUFF, 0);
    Renderer_EndSpriteDraw();
}

static SDL_Surface *Picture(int what)
{
    static const char kPath[] = "sdl_order.bmp";
    SDL_Surface *s;

    remove(kPath);
    CHECK(Renderer_SaveScreenshot(kPath) == 0, "a picture is asked for");
    Draw(what);
    Renderer_EndFrame();
    s = SDL_LoadBMP(kPath);
    CHECK(s != NULL, "and there");
    remove(kPath);
    return s;
}

/* How many dots of the tile, from row `from` of it on, differ. */
static int Differ(const SDL_Surface *a, const SDL_Surface *b, int from)
{
    int x, y, n = 0, each = a->format->BytesPerPixel;

    for (y = AT_Y + from; y < AT_Y + 64; y++) {
        for (x = AT_X; x < AT_X + 64; x++) {
            const Uint8 *p = (const Uint8 *)a->pixels + y * a->pitch + x * each;
            const Uint8 *q = (const Uint8 *)b->pixels + y * b->pitch + x * each;

            n += memcmp(p, q, 3) != 0;
        }
    }
    return n;
}

int main(void)
{
    SDL_Surface *s[CASES];
    int i;

    SDL_Init(SDL_INIT_VIDEO);
    Shot_Sizes();
    Renderer_Init(NULL);
    Renderer_SetWindowSize(1280, 832);
    for (i = 0; i < CASES; i++) {
        s[i] = Picture(i);
        if (s[i] == NULL || s[i]->w != 1280) return 1;
    }
    CHECK(Differ(s[ALONE], s[MARKED], 0) > 300, "the cross under his feet shows");
    CHECK(Differ(s[MARKED], s[UNDER], 0) > 200, "over him, not behind him");
    CHECK(Differ(s[ALONE], s[PUFFED], 0) > 50, "so does the puff of a near miss");
    CHECK(Differ(s[ALONE], s[BOMBED], 32) > 300, "his bomb stands before him");
    CHECK(Differ(s[ALONE], s[BOMBED], 0) == Differ(s[ALONE], s[BOMBED], 32),
          "and leaves his face free");
    CHECK(Differ(s[BOMBED], s[BOTH], 0) > 50, "a shield lies over both");
    CHECK(Differ(s[SHIELDED], s[BOTH], 32) > 100, "with the bomb seen");
    for (i = 0; i < CASES; i++) SDL_FreeSurface(s[i]);
    Renderer_Shutdown();
    SDL_Quit();
    return TEST_RESULT();
}
