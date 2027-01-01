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
enum {
#define OWN_KEY(name, code, what) name = (code),
#include "ownkeys.def"
#undef OWN_KEY
    /* what the players walk and bomb with as long as they choose no others,
     * keys.h; Space is Return's twin outside a match */
    KEY_UP_ARROW = 0x7E, KEY_DOWN_ARROW = 0x7D, KEY_LEFT_ARROW = 0x7B,
    KEY_RIGHT_ARROW = 0x7C, KEY_SPACE = 0x31,
    KEY_W = 0x0D, KEY_A = 0x00, KEY_S = 0x01, KEY_D = 0x02, KEY_TAB = 0x30,
    /* on the title and its pages only: help, keys, and there the usual ones */
    KEY_H = 0x04, KEY_K = 0x28, KEY_DELETE = 0x33
};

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
/* The letter or sign that this computer's keyboard has on a key (a Mac's key
 * code), a capital; 0: not known. */
#define KEY_SIGNS 51            /* the key codes that have one are below */
char App_KeyLetter(int code);
unsigned long App_Hour(void);       /* by the computer's own calendar;
                                     * % 24: what its clock says */
long Game_Clock(void);              /* less those the game stood still: the
                                     * session is told the time by this one */
/* The unattended-play description (BT_AUTOPLAY), or NULL. */
const char *App_Autoplay(void);
/* The free memory of a classic Mac, into an unattended game's log: what a round
 * or a match takes, it must give back. */
void App_LogRoom(const char *after);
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
/* The choices kept between launches, as the game packs them.  Read returns
 * how much it got, 0 if there is nothing kept. */
int  App_ReadChoices(unsigned char *bytes, int len);
int  App_WriteChoices(const unsigned char *bytes, int len);
/* Those of version 2.0.0, which had another place for them. */
int  App_ReadOldChoices(unsigned char *bytes, int len);
void App_DropOldChoices(void);

#endif /* APP_H */
