/*
 * screen_loading.c -- The splash picture and "Loading...", then the menu.
 */
#include "screens.h"
#include "renderer.h"
#include "artdefs.h"
#include <clog.h>

static long gLoadingStartTick;
static int gDrawn;

void Loading_Init(void)
{
    gLoadingStartTick = App_Ticks();
    gDrawn = FALSE;
    CLOG_INFO("Loading screen started");
}

void Loading_Redraw(void)
{
    gDrawn = FALSE;
}

void Loading_Update(void)
{
    if (App_Ticks() - gLoadingStartTick >= 120) {
        Renderer_ReleaseSplash();
        Screens_TransitionTo(SCREEN_MENU);
    }
}

void Loading_Draw(void)
{
    if (gDrawn) return;
    gDrawn = TRUE;
    Renderer_BeginScreenDraw();
    /* the splash has the title in its artwork */
    Renderer_DrawSplashBackground();
    Renderer_DrawText((short)(gGame.winWidth / 2),
                      (short)(gGame.winHeight -
                              Renderer_LineHeight(UI_NORMAL) * 2),
                      "Loading...", UI_NORMAL, UI_CENTRE, UI_WHITE);
    Renderer_EndScreenDraw();
    /* the big bombers now, while the splash is up and being waited out */
    (void)Renderer_ActorScale(ART_BIG_SCALE_CLASSIC);
}
