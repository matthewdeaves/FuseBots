/*
 * screens.h -- Screen state machine
 *
 * Each screen implements Init/Update/Draw. The dispatcher
 * routes to the current screen.
 */

#ifndef SCREENS_H
#define SCREENS_H

#include "app.h"

void Screens_Init(void);
void Screens_TransitionTo(ScreenState newScreen);
void Screens_Update(void);
void Screens_Draw(void);
/* Per-screen interfaces (called by screens.c dispatcher) */
void Loading_Init(void);
void Loading_Update(void);
void Loading_Draw(void);

void Menu_Init(void);
void Menu_Update(void);
void Menu_Draw(void);

void Lobby_Init(void);
void Lobby_Update(void);
void Lobby_Draw(void);

void Game_Init(void);
void Game_Update(void);
void Game_Draw(void);

#endif /* SCREENS_H */
