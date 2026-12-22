/*
 * screen_menu.c -- Main menu: Play or Quit. Redrawn only when it changes.
 */
#include "screens.h"
#include "core.h"
#include "input.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"

static short gSelection = 0;  /* 0 Play, 1 Quit */
static int gDirty = TRUE;
static int gSoundShown = -1;
static short gIrisShown;

void Menu_Init(void)
{
    gSelection = 0;
    gDirty = TRUE;
}

void Menu_Redraw(void)
{
    gDirty = TRUE;
}

void Menu_Update(void)
{
    if (Input_WasKeyPressed(KEY_UP_ARROW) ||
        Input_WasKeyPressed(KEY_DOWN_ARROW) ||
        Input_WasKeyPressed(KEY_LEFT_ARROW) ||
        Input_WasKeyPressed(KEY_RIGHT_ARROW)) {
        gSelection = (short)(1 - gSelection);
        gDirty = TRUE;
        Sound_Post(SND_MENU_MOVE);
    }
    if (Input_WasKeyPressed(KEY_RETURN) || Input_WasKeyPressed(KEY_SPACE)) {
        Sound_Post(SND_MENU_OK);
        if (gSelection == 0) {
            Session_EnterLobby();
            Screens_TransitionTo(SCREEN_LOBBY);
        } else {
            Game_RequestQuit();
        }
    }
}

/* The part of the title picture left clear for the menu, at this size. */
static void FreeArea(short *x, short *y, short *w, short *h)
{
    if (gGame.winWidth >= 1280) {
        *x = ART_TITLE_FREE_SDL_X;    *y = ART_TITLE_FREE_SDL_Y;
        *w = ART_TITLE_FREE_SDL_W;    *h = ART_TITLE_FREE_SDL_H;
    } else if (gGame.winWidth >= 640) {
        *x = ART_TITLE_FREE_COLOUR_X; *y = ART_TITLE_FREE_COLOUR_Y;
        *w = ART_TITLE_FREE_COLOUR_W; *h = ART_TITLE_FREE_COLOUR_H;
    } else {
        *x = ART_TITLE_FREE_SE_X;     *y = ART_TITLE_FREE_SE_Y;
        *w = ART_TITLE_FREE_SE_W;     *h = ART_TITLE_FREE_SE_H;
    }
}

/* One of the two choices, one above the other. */
static void Choice(short cx, short y, short w, const char *text, int chosen)
{
    short h = Renderer_LineHeight(UI_BIG);

    Renderer_DrawPanelBox((short)(cx - w / 2), (short)(y - h / 8), w,
                          (short)(h + h / 4));
    Renderer_DrawText(cx, y, text, UI_BIG, UI_CENTRE,
                      chosen ? UI_ACCENT : UI_DIM);
}

void Menu_Draw(void)
{
    short x, y, w, h, cx, boxW;
    short big = Renderer_LineHeight(UI_BIG);
    short small = Renderer_LineHeight(UI_SMALL);
    short iris = Screens_Iris();

    if (!gDirty && gSoundShown == Sound_IsEnabled() && iris == gIrisShown)
        return;
    gDirty = FALSE;
    gSoundShown = Sound_IsEnabled();
    gIrisShown = iris;

    FreeArea(&x, &y, &w, &h);
    cx = (short)(x + w / 2);
    boxW = (short)(w * 5 / 8);

    Renderer_BeginScreenDraw();
    /* the title and the characters are in the picture */
    Renderer_DrawPicture(ART_PIC_TITLE);
    y = (short)(y + h - big * 3 - small * 2);
    Choice(cx, y, boxW, gSelection == 0 ? "> Play <" : "Play",
           gSelection == 0);
    y = (short)(y + big * 3 / 2);
    Choice(cx, y, boxW, gSelection == 1 ? "> Quit <" : "Quit",
           gSelection == 1);
    y = (short)(y + big * 3 / 2);
    Renderer_DrawPanelBox((short)(cx - boxW / 2), (short)(y - 2), boxW,
                          (short)(small + 4));
    Renderer_DrawText(cx, y, Sound_IsEnabled() ? "M: sound on"
                                               : "M: sound off",
                      UI_SMALL, UI_CENTRE, UI_WHITE);
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
