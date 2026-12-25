/*
 * pages.h -- The pages that lie over the title: help, and the keys.  The
 * title (screen_menu.c) opens one, asks its Update and draws it.
 */
#ifndef PAGES_H
#define PAGES_H

enum { PAGE_STAYS, PAGE_CHANGED, PAGE_LEAVE };

int  HelpPage_Update(void);
void HelpPage_Draw(void);
void KeysPage_Open(void);
int  KeysPage_Update(void);
void KeysPage_Draw(void);

#endif /* PAGES_H */
