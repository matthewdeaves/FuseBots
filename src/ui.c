/*
 * ui.c -- The menus' pieces and words at the places of layout.h (ui.h).
 */
#include "ui.h"
#include "screens.h"
#include <string.h>

short Ui_Size(void)
{
    return (short)(gGame.isMacSE ? LAY_SE : LAY_COLOUR);
}

short Ui_Scaled(short v)
{
    return (short)(gGame.winWidth >= LAY_COLOUR_W * 2 ? v * 2 : v);
}

void Ui_Place(short id, short dx, short dy, LayPlace *p)
{
    Layout_At(Ui_Size(), id, dx, dy, p);
    p->x = Ui_Scaled(p->x);
    p->y = Ui_Scaled(p->y);
    p->w = Ui_Scaled(p->w);
    p->h = Ui_Scaled(p->h);
}

void Ui_Box(short id, short dx, short dy, short kind, short state)
{
    LayPlace p;

    Ui_Place(id, dx, dy, &p);
    Renderer_DrawBox(kind, p.x, p.y, p.w, p.h, state);
}

void Ui_Button(short hit, short id, short dx, short dy, short state)
{
    LayPlace p;

    Ui_Place(id, dx, dy, &p);
    Screens_AddHit(hit, p.x, p.y, p.w, p.h);
    Renderer_DrawBox(UI_BOX_BUTTON, p.x, p.y, p.w, p.h, state);
}

void Ui_Words(short id, short dx, short dy, const char *text, short colour)
{
    LayPlace p;
    char cut[UI_WORDS_MAX];
    size_t n;

    Ui_Place(id, dx, dy, &p);
    strncpy(cut, text, sizeof(cut) - 1);
    cut[sizeof(cut) - 1] = '\0';
    n = strlen(cut);
    /* a heading too wide for its sign is set smaller, not cut */
    if (p.size == UI_BIG && Renderer_TextWidth(cut, p.size) > p.w)
        p.size = UI_NORMAL;
    while (n > 3 && Renderer_TextWidth(cut, p.size) > p.w) cut[--n] = '\0';
    Renderer_DrawText(p.x, p.y, cut, p.size, p.align, colour);
}

static void Cap(short x, short y, short w, short h, const char *word)
{
    Renderer_DrawBox(UI_BOX_FRAME, x, y, w, h, UI_BTN_REST);
    Renderer_DrawText((short)(x + w / 2), (short)(y + Ui_Scaled(1)), word,
                      UI_SMALL, UI_CENTRE, UI_WHITE);
}

void Ui_Cap(short id, const char *word)
{
    LayPlace p;

    Ui_Place(id, 0, 0, &p);
    Cap(p.x, p.y, p.w, p.h, word);
}

/* A cap is its word and this; then the gaps to its words and to the next. */
#define CAP_PAD 12

void Ui_Keys(short id, const UiKey *keys, short n)
{
    int se = Ui_Size() == LAY_SE;
    short gap = Ui_Scaled((short)(se ? 4 : 6));
    short apart = Ui_Scaled((short)(se ? 16 : 20));
    short high = Ui_Scaled((short)(se ? 14 : 18));
    short pad = Ui_Scaled(CAP_PAD);
    short wide = 0, x, i, cap, words, ty;
    LayPlace p;

    Ui_Place(id, 0, 0, &p);
    for (i = 0; i < n; i++)
        wide = (short)(wide + Renderer_TextWidth(keys[i].cap, UI_SMALL) + pad +
                       gap + Renderer_TextWidth(keys[i].words, UI_SMALL) +
                       (i ? apart : 0));
    x = (short)(p.x - wide / 2);
    ty = (short)(p.y + Ui_Scaled(1));
    for (i = 0; i < n; i++) {
        cap = (short)(Renderer_TextWidth(keys[i].cap, UI_SMALL) + pad);
        words = Renderer_TextWidth(keys[i].words, UI_SMALL);
        if (keys[i].hit != HIT_NONE)
            Screens_AddHit(keys[i].hit, x, p.y, (short)(cap + gap + words),
                           high);
        Cap(x, p.y, cap, high, keys[i].cap);
        x = (short)(x + cap + gap);
        Renderer_DrawText(x, ty, keys[i].words, UI_SMALL, UI_LEFT, UI_DIM);
        x = (short)(x + words + apart);
    }
}
