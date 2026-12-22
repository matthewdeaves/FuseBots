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

/* One of the two choices, on the grass below the characters. */
static void Choice(short cx, short y, const char *text, int chosen)
{
    short w = (short)(gGame.winWidth / 5);
    short h = Renderer_LineHeight(UI_BIG);

    Renderer_DrawPanelBox((short)(cx - w / 2), (short)(y - h / 8), w,
                          (short)(h + h / 4));
    Renderer_DrawText(cx, y, text, UI_BIG, UI_CENTRE,
                      chosen ? UI_ACCENT : UI_DIM);
}

void Menu_Draw(void)
{
    short w = gGame.winWidth, h = gGame.winHeight;
    short small = Renderer_LineHeight(UI_SMALL);
    short y = (short)(h - small * 3 / 2 - Renderer_LineHeight(UI_BIG) * 5 / 4);
    short iris = Screens_Iris();

    if (!gDirty && gSoundShown == Sound_IsEnabled() && iris == gIrisShown)
        return;
    gDirty = FALSE;
    gSoundShown = Sound_IsEnabled();
    gIrisShown = iris;

    Renderer_BeginScreenDraw();
    /* the title and the characters are in the picture */
    Renderer_DrawPicture(ART_PIC_TITLE);
    Choice((short)(w * 3 / 8), y, gSelection == 0 ? "> Play <" : "Play",
           gSelection == 0);
    Choice((short)(w * 5 / 8), y, gSelection == 1 ? "> Quit <" : "Quit",
           gSelection == 1);
    Renderer_DrawPanelBox((short)(w * 2 / 5), (short)(h - small * 3 / 2 - 2),
                          (short)(w / 5), (short)(small + 4));
    Renderer_DrawText((short)(w / 2), (short)(h - small * 3 / 2),
                      Sound_IsEnabled() ? "M: sound on" : "M: sound off",
                      UI_SMALL, UI_CENTRE, UI_WHITE);
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
