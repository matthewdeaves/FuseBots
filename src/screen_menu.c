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

void Menu_Init(void)
{
    gSelection = 0;
    gDirty = TRUE;
}

void Menu_Update(void)
{
    if (Input_WasKeyPressed(KEY_UP_ARROW) ||
        Input_WasKeyPressed(KEY_DOWN_ARROW)) {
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

void Menu_Draw(void)
{
    short cx = (short)(gGame.winWidth / 2);
    short h = gGame.winHeight;
    short line = Renderer_LineHeight(UI_BIG);

    if (!gDirty && gSoundShown == Sound_IsEnabled()) return;
    gDirty = FALSE;
    gSoundShown = Sound_IsEnabled();

    Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_TITLE);
    Renderer_DrawText(cx, (short)(h / 6), "BomberTalk", UI_BIG, UI_CENTRE,
                      UI_ACCENT);
    Renderer_DrawText(cx, (short)(h / 2),
                      gSelection == 0 ? "> Play <" : "Play", UI_BIG,
                      UI_CENTRE, gSelection == 0 ? UI_WHITE : UI_DIM);
    Renderer_DrawText(cx, (short)(h / 2 + line + line / 4),
                      gSelection == 1 ? "> Quit <" : "Quit", UI_BIG,
                      UI_CENTRE, gSelection == 1 ? UI_WHITE : UI_DIM);
    Renderer_DrawText(cx,
                      (short)(h - Renderer_LineHeight(UI_SMALL) * 2),
                      Sound_IsEnabled() ? "M: sound on" : "M: sound off",
                      UI_SMALL, UI_CENTRE, UI_DIM);
    Renderer_EndScreenDraw();
}
