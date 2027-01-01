/*
 * shot_mac.c -- Pictures of a classic build (FUSEBOTS_SHOTS): the file
 * "FuseBots Shot" beside the program has one line, for instance
 *
 *   SCREEN=lobby PEERS=3 SHOT_FRAMES=20
 *
 * with shot_sdl.c's words.  The game goes to that moment, says READY in its log
 * and stands still there; with HOLD=0 it goes on, for a film.
 */
#include "shot.h"
#include "screens.h"
#include <clog.h>
#include <Files.h>
#include <string.h>

static char gSaid[256];

static void ReadSaid(void)
{
    short ref;
    long n = (long)sizeof(gSaid) - 1;

    if (FSOpen((ConstStr255Param)"\pFuseBots Shot", 0, &ref) != noErr) return;
    (void)FSRead(ref, &n, gSaid + 1);
    FSClose(ref);
    gSaid[0] = ' ';
}

const char *Shot_Word(const char *name)
{
    const char *at = gSaid;
    size_t len = strlen(name);

    while ((at = strchr(at, ' ')) != NULL) {
        at++;
        if (strncmp(at, name, len) == 0 && at[len] == '=') return at + len + 1;
    }
    return NULL;
}

/* The word alone, without what follows it. */
static const char *Screen(void)
{
    static char word[16];
    const char *said = Shot_Word("SCREEN");
    size_t n = said != NULL ? strcspn(said, " \r\n") : 0;

    if (n == 0 || n >= sizeof(word)) return "menu";
    memcpy(word, said, n);
    return word;
}

int Shot_Frame(int *done)
{
    static const char *screen;
    static int ready;
    int frames, frame;

    if (screen == NULL) {
        ReadSaid();
        screen = Screen();
    }
    if (ready) return 1;
    frames = Shot_Number("SHOT_FRAMES", 60);
    frame = Shot_Step(screen, frames);
    if (frame == frames) {
        CLOG_WARN("READY %s", screen);
        ready = Shot_Number("HOLD", 1);
    }
    Screens_Draw();
    *done = 0;
    return 1;
}
