/*
 * app.h -- What the screens may know about the application: the screen they
 * are on, the window's measurements, key codes and the clock. Plain C, no
 * Toolbox. The platform main file defines gGame and the App_ functions.
 */
#ifndef APP_H
#define APP_H

#include "coredefs.h"
#include "keys.h"

#ifndef TRUE
#define TRUE    1
#define FALSE   0
#endif

/* ---- Key Codes (hardware scan codes for GetKeys) ---- */
/* Source: Black Art of Macintosh Game Programming, p.87 */
#define KEY_UP_ARROW    0x7E
#define KEY_DOWN_ARROW  0x7D
#define KEY_LEFT_ARROW  0x7B
#define KEY_RIGHT_ARROW 0x7C
#define KEY_SPACE       0x31
#define KEY_RETURN      0x24
#define KEY_ESCAPE      0x35
#define KEY_Q           0x0C
#define KEY_F           0x03
#define KEY_W           0x0D
#define KEY_A           0x00
#define KEY_S           0x01
#define KEY_D           0x02
#define KEY_TAB         0x30
#define KEY_H           0x04    /* help */
#define KEY_K           0x28    /* the page of keys */
#define KEY_DELETE      0x33
#define KEY_1           0x12    /* 1 to 5: a word to the others; 0: none */
#define KEY_2           0x13
#define KEY_3           0x14
#define KEY_4           0x15
#define KEY_5           0x17
#define KEY_0           0x1D
#define KEY_M           0x2E    /* sound on/off */
#define KEY_T           0x11    /* taunt, alone at the keyboard */
#define KEY_PERIOD      0x2F    /* taunt, player 1 */
#define KEY_E           0x0E    /* taunt, player 2 */
#define KEY_MINUS       0x1B    /* quieter */
#define KEY_EQUAL       0x18    /* louder */

typedef enum {
    SCREEN_LOADING,
    SCREEN_MENU,
    SCREEN_LOBBY,
    SCREEN_GAME
} ScreenState;

typedef struct {
    ScreenState     currentScreen;
    short           tileSize;
    short           playWidth;
    short           playHeight;
    short           winWidth;       /* field plus side panel, game pixels */
    short           winHeight;
    int             isMacSE;
    short           deltaTicks;     /* actual elapsed ticks since last frame */
    int             showFPS;
    short           fpsValue;
    long            heapCheckTimer; /* ticks since last periodic heap check */
    void            *window;        /* the platform's window */
} GameState;

extern GameState gGame;

/* Request clean quit (sets main loop flag; do NOT call ExitToShell directly) */
void Game_RequestQuit(void);

long App_Ticks(void);               /* 60ths of a second */
unsigned long App_Hour(void);       /* by the computer's own calendar */
long Game_Clock(void);              /* less those the game stood still: the
                                     * session is told the time by this one */
/* The unattended-play description (BT_AUTOPLAY), or NULL. */
const char *App_Autoplay(void);
/* The choices kept between launches, as the game packs them.  Read returns
 * how much it got, 0 if there is nothing kept. */
/* The choices kept from one launch to the next, and their bytes: a mark and a
 * version, then one byte each.  Old records are shorter. */
typedef struct {
    unsigned char sound, volume, marks;
    unsigned char colour, nlocal, map, bestOf, bots, level, teams;
    unsigned char head, words;      /* words: 1, others' are shown */
    unsigned char keys[KEYS_LEN];
    /* the evening: matches each robot has won, and when the last was */
    unsigned char won[MAX_PLAYERS];
    unsigned long hour;
} Choices;

#define CHOICES_LEN (15 + KEYS_LEN + MAX_PLAYERS + 4)
void Choices_Pack(const Choices *c, unsigned char *bytes);
/* What the n bytes hold laid over c, which keeps what they do not say; 0, c
 * untouched, where they are no record of ours. */
int  Choices_Unpack(const unsigned char *bytes, int n, Choices *c);
int  App_ReadChoices(unsigned char *bytes, int len);
void App_WriteChoices(const unsigned char *bytes, int len);
/* Those of version 2.0.0, which had another place for them. */
int  App_ReadOldChoices(unsigned char *bytes, int len);
void App_DropOldChoices(void);

#endif /* APP_H */
