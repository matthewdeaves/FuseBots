/*
 * screen_menu.c -- Main menu: Play, Volume or Quit. Redrawn only when it changes.
 */
#include "screens.h"
#include "core.h"
#include "input.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"
#include <stdio.h>
#include <string.h>

enum { ROW_PLAY, ROW_VOLUME, ROW_QUIT, ROWS };

static short gSelection = ROW_PLAY;
static int gDirty = TRUE;
static short gSoundShown = -1;
static short gIrisShown;

void Menu_Init(void)
{
    gSelection = ROW_PLAY;
    gDirty = TRUE;
}

void Menu_Redraw(void)
{
    gDirty = TRUE;
}

static void Select(short step)
{
    gSelection = (short)((gSelection + step) % ROWS);
    gDirty = TRUE;
    Sound_Post(SND_MENU_MOVE);
}

/* What the volume row shows: 0 to SND_VOLUME_MAX, or one more when muted. */
static short SoundShown(void)
{
    return Sound_IsEnabled() ? Sound_Volume() : (short)(SND_VOLUME_MAX + 1);
}

void Menu_Update(void)
{
    if (Input_WasKeyPressed(KEY_UP_ARROW)) Select(ROWS - 1);
    if (Input_WasKeyPressed(KEY_DOWN_ARROW)) Select(1);
    if (gSelection == ROW_VOLUME) {
        if (Input_WasKeyPressed(KEY_LEFT_ARROW)) Screens_StepVolume(-1);
        if (Input_WasKeyPressed(KEY_RIGHT_ARROW)) Screens_StepVolume(1);
    }
    if (Input_WasKeyPressed(KEY_RETURN) || Input_WasKeyPressed(KEY_SPACE)) {
        Sound_Post(SND_MENU_OK);
        if (gSelection == ROW_PLAY) {
            Session_EnterLobby();
            Screens_TransitionTo(SCREEN_LOBBY);
        } else if (gSelection == ROW_QUIT) {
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

/* Play and Quit, with the volume between them. */
static void Choice(short cx, short y, short w, const char *text, int chosen)
{
    short h = Renderer_LineHeight(UI_BIG);

    Renderer_DrawPanelBox((short)(cx - w / 2), (short)(y - h / 8), w,
                          (short)(h + h / 4));
    Renderer_DrawText(cx, y, text, UI_BIG, UI_CENTRE,
                      chosen ? UI_ACCENT : UI_DIM);
}

static void VolumeRow(short cx, short y, short w, int chosen)
{
    char text[32];
    short h = Renderer_LineHeight(UI_NORMAL);

    if (Sound_IsEnabled())
        sprintf(text, chosen ? "< Volume %d%% >" : "Volume %d%%",
                (int)Sound_Volume() * 100 / SND_VOLUME_MAX);
    else
        strcpy(text, "Sound off (M)");
    Renderer_DrawPanelBox((short)(cx - w / 2), (short)(y - 2), w,
                          (short)(h + 4));
    Renderer_DrawText(cx, y, text, UI_NORMAL, UI_CENTRE,
                      chosen ? UI_ACCENT : UI_DIM);
}

void Menu_Draw(void)
{
    short x, y, w, h, cx, boxW;
    short big = Renderer_LineHeight(UI_BIG);
    short normal = Renderer_LineHeight(UI_NORMAL);
    short iris = Screens_Iris();

    if (!gDirty && gSoundShown == SoundShown() && iris == gIrisShown)
        return;
    gDirty = FALSE;
    gSoundShown = SoundShown();
    gIrisShown = iris;

    FreeArea(&x, &y, &w, &h);
    cx = (short)(x + w / 2);
    boxW = (short)(w * 5 / 8);

    Renderer_BeginScreenDraw();
    /* the title and the characters are in the picture */
    Renderer_DrawPicture(ART_PIC_TITLE);
    y = (short)(y + h - big * 3 - normal * 2);
    Choice(cx, y, boxW, gSelection == ROW_PLAY ? "> Play <" : "Play",
           gSelection == ROW_PLAY);
    y = (short)(y + big * 3 / 2);
    VolumeRow(cx, y, boxW, gSelection == ROW_VOLUME);
    y = (short)(y + normal + big / 2);
    Choice(cx, y, boxW, gSelection == ROW_QUIT ? "> Quit <" : "Quit",
           gSelection == ROW_QUIT);
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
