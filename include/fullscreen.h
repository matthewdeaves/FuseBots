/*
 * fullscreen.h -- The game owns the whole screen on classic Mac OS.
 *
 * Enter sets a bigger colour screen to 640 x 480 when the monitor can do it
 * without asking, and hides the menu bar. Leave puts both back. While another
 * application is in front the menu bar is back. Nothing here on Carbon: the
 * OS X game is the SDL one, which does its own.
 */
#ifndef FULLSCREEN_H
#define FULLSCREEN_H

void Fullscreen_Enter(int colour);      /* before the first window; the
                                           1-bit tier keeps its menu bar */
void Fullscreen_Keep(void);             /* on a new screen: a game opened as
                                           the Mac starts is there before the
                                           Control Strip */
void Fullscreen_Leave(void);            /* after the last one */
void Fullscreen_ShowMenuBar(int show);

#endif /* FULLSCREEN_H */
