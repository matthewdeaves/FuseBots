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
/* In place of Update while the system has the Mac, for a menu or a box: the
 * match goes on for the others; nothing is read or drawn. */
void Screens_Held(void);
/* The picture was lost (window resized or uncovered): the current screen
 * draws itself whole at its next Screens_Draw. Nothing else changes. */
void Screens_Redraw(void);

/* The mouse.  The platform reports a click in game pixels; a screen that is
 * drawing itself whole names what can be clicked, and asks in its Update
 * what was: HIT_NONE, or the name with the third of its width in *part. */
#define HIT_NONE  (-1)
#define HIT_SOUND 100           /* the sound-off sign: turns it on */
void Screens_Click(short x, short y);
void Screens_ClearHits(void);
void Screens_KeepHits(void);        /* with Renderer_KeepScreen */
void Screens_RecallHits(void);
void Screens_AddHit(short id, short x, short y, short w, short h);
/* What begins in there goes, before that part is drawn with others. */
void Screens_DropHits(short x, short y, short w, short h);
short Screens_Clicked(short *part);
/* The raw click, for the field; 0 if there was none. */
extern int gScreensClicked;   /* asked each frame, so no call */
int  Screens_ClickAt(short *x, short *y);
/* TRUE while a click waits to be taken by either of these. */
int  Screens_HasClick(void);
/* Is there anything to click: the arrow is hidden while a round is played. */
int  Screens_WantsPointer(void);
int  Game_CardUp(void);
/* Another program comes to the front: whoever plays alone finds the game as
 * he left it. */
void Game_Away(void);
int  Game_Stands(void);             /* the time does not go on */
/* Keep the choices for the next launch, if they changed. */
void Screens_KeepChoices(void);

/* The iris transition as it stands: the step (RENDERER_IRIS_STEPS when
 * there is none). A screen redraws when this changes, and calls
 * Screens_DrawIris as the last thing it draws. */
short Screens_Iris(void);
void Screens_DrawIris(void);

/* M: sound on or off; - and +: volume. Called once a frame, any screen. */
void Screens_SoundKeys(void);
/* Louder (+1) or quieter (-1), with a sound to judge it by. Turns muted
 * sound back on. */
void Screens_StepVolume(short step);

/* "Sound off" in the top right corner while it is; nothing otherwise. */
void Screens_SoundOff(void);

/* Whether the end of your own blast is marked on the floor: a choice on the
 * title, kept with the others. */
int  Screens_BlastMarks(void);
void Screens_ToggleBlastMarks(void);

/* What the computer at this address says now, or NULL; 1 to 5 say something
 * and 0 stops showing what others say (lobby and cards ask for the keys). */
const char *Screens_Word(unsigned long ip);
/* The words there are, each with its key, and what key 0 does. */
void Screens_SayWords(char *out, size_t size);
void Screens_WordKeys(void);
int  Screens_WordsShown(void);

/* What the game calls the computer player of a colour. */
const char *Screens_RobotName(short colour);

/* Per-screen interfaces (called by screens.c dispatcher) */
void Loading_Init(void);
void Loading_Update(void);
void Loading_Draw(void);
void Loading_Redraw(void);

void Menu_Init(void);
void Menu_Update(void);
void Menu_Draw(void);
void Menu_Redraw(void);
void Menu_OpenPage(int keys);       /* the page of help, or that of keys */

void Lobby_Init(void);
void Lobby_Update(void);
void Lobby_Draw(void);
void Lobby_Redraw(void);

void Game_Init(void);
void Game_Update(void);
void Game_Draw(void);
void Game_Redraw(void);

#endif /* SCREENS_H */
