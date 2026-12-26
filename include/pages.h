/*
 * pages.h -- The pages that lie over the title: help, and the keys.  The
 * title (screen_menu.c) opens one, asks its Update and draws it.
 */
#ifndef PAGES_H
#define PAGES_H

#include "renderer.h"

/* OTHER: from this page to the other */
enum { PAGE_STAYS, PAGE_CHANGED, PAGE_LEAVE, PAGE_OTHER };

/* What a click on the title may hit beside its rows. */
enum { HIT_HELP = 20, HIT_KEYS };

/* Life: the pieces that a beat changes, at most PAGE_PIECES; returns how many.
 * Draw with patch: only they are due. */
#define PAGE_PIECES 11
int  HelpPage_Update(void);
short HelpPage_Life(UiRect *out);
void HelpPage_Draw(int patch, unsigned short beat);
void KeysPage_Open(void);
int  KeysPage_Update(void);
short KeysPage_Life(UiRect *out);
void KeysPage_Draw(int patch, unsigned short beat);

#endif /* PAGES_H */
