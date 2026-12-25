/*
 * panel.h -- What the side panel shows, said once for every renderer: a list
 * of frames, words, pictures and dots with their places and colours, made from
 * HudState (renderer.h) and uiplaces.def.  The renderer is handed one item
 * after the other and only draws it.
 */
#ifndef PANEL_H
#define PANEL_H

#include "renderer.h"
#include "layout.h"

/* What of the panel is due.  Header: PANEL_ALL, PANEL_CLOCK.  Slot: PANEL_ALL,
 * PANEL_TOP, a PANEL_MARK for each mark and a PANEL_COUNT for each number. */
#define PANEL_COUNT(i) (1 << (i))       /* i: the icon's order */
#define PANEL_TOP      8                /* all above the icons */
#define PANEL_CLOCK    8
#define PANEL_ALL      16
#define PANEL_MARK(i)  (32 << (i))      /* of the top, only that mark */
#define PANEL_MARKS    (PANEL_MARK(HUD_MARKS) - PANEL_MARK(0))

typedef enum {
    PANEL_FRAME,        /* row `look` of the panel's sheet, h high */
    PANEL_CLEAR,        /* the inside of a frame, bare */
    PANEL_WORDS,        /* text in the colour `ink` */
    PANEL_CELL,         /* row `look` of `sheet`, in `ink` */
    PANEL_ICON,         /* ART_ICON_* `look` */
    PANEL_POWER,        /* the still picture of the power-up `look` */
    PANEL_GLOW,         /* light behind a mark; what is on it is dark */
    PANEL_DOT           /* a mark not held; `ink` as for a cell */
} PanelKind;

/* Places are in the pixels of `size` (LAY_SE, LAY_COLOUR), from the panel's
 * top left; up: so many pixels of the window higher. */
typedef struct {
    PanelKind kind;
    LayPlace at;
    short sheet, look, ink, up;
    const char *text;           /* as long as the item is handed over */
} PanelItem;

typedef void (*PanelDraw)(const PanelItem *item);

void Panel_Header(short size, const HudState *hud, int parts, PanelDraw draw);
void Panel_Slot(short size, const HudState *hud, short slot, int parts,
                PanelDraw draw);
/* The places of what is due, for a renderer that shows no more than that: at
 * most PANEL_PLACES in `at`; returns how many. Slot PANEL_HEAD: the header. */
#define PANEL_PLACES   (1 + HUD_MARKS + 3)
#define PANEL_HEAD     (-1)
short Panel_Due(short size, short slot, int parts, LayPlace *at);

#endif /* PANEL_H */
