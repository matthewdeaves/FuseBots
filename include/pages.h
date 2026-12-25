/*
 * pages.h -- The pages that lie over the title: help, and the keys.  The
 * title (screen_menu.c) opens one, asks its Update and draws it.
 */
#ifndef PAGES_H
#define PAGES_H

#include "renderer.h"

enum { PAGE_STAYS, PAGE_CHANGED, PAGE_LEAVE };

/* Life: the pieces that a beat changes, at most PAGE_PIECES; returns how many.
 * Draw with patch: only they are due. */
#define PAGE_PIECES 8
int  HelpPage_Update(void);
short HelpPage_Life(UiRect *out);
void HelpPage_Draw(int patch, unsigned short beat);
void KeysPage_Open(void);
int  KeysPage_Update(void);
short KeysPage_Life(UiRect *out);
void KeysPage_Draw(int patch, unsigned short beat);

#endif /* PAGES_H */
