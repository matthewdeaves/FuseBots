/*
 * matchstat.c -- The timed match (FUSEBOTS_PROFILE with FUSEBOTS_AUTOPLAY):
 * bench.c's place in a build that plays one real network match by itself. It
 * times play only, counts what the network brings, and at the end writes the
 * figures and the game's log into "out", the file LaunchAPPL's server sends
 * back to whoever started the program.
 */
#include "bt_profile.h"
#include "game.h"
#include "core.h"
#include <gk_text.h>
#include <stdio.h>
#include <string.h>

#define BANDS    7
#define MSG_TYPES (MSG_LAST - MSG_FIRST + 1)
#define LINE_LEN 96
#define LOG_TAIL 24576L         /* the end of the log, if it is longer */

/* The upper end of each band of frame times, in ticks. */
static const short kBand[BANDS] = { 2, 4, 6, 10, 20, 30, 32767 };

static const char *const kPhase[PROF_PHASES] = {
    "net", "keys, sound", "update", "  robots", "draw, all", "  to screen",
    "  restore", "  sprites", "  side panel", "events"
};

static unsigned long gStart[PROF_PHASES];
static unsigned long gNow[PROF_PHASES];     /* since the last frame */
static unsigned long gTotal[PROF_PHASES];
static unsigned long gWorst[PROF_PHASES];
static long gFrames, gTicks, gWorstTicks, gLastFrame;
static long gInBand[BANDS];
static long gIn[MSG_TYPES], gOut[MSG_TYPES], gBytesIn, gBytesOut;
static long gLastIn, gQuiet;                /* longest wait for a message */
static long gThisFrame, gMostInFrame;       /* messages */
static int gPlaying;

void Prof_Begin(short phase)
{
    gStart[phase] = Prof_Clock();
}

void Prof_End(short phase)
{
    gNow[phase] += Prof_Clock() - gStart[phase];
}

void Prof_Scene(void)
{
}

long Prof_Ticks(long ticks)
{
    return ticks;
}

void Prof_Message(short out, unsigned char type, long len)
{
    long now;

    if (!gPlaying || type < MSG_FIRST || type > MSG_LAST) return;
    if (out) {
        gOut[type - MSG_FIRST]++;
        gBytesOut += len;
        return;
    }
    gIn[type - MSG_FIRST]++;
    gBytesIn += len;
    gThisFrame++;
    now = (long)TickCount();
    if (gLastIn && now - gLastIn > gQuiet) gQuiet = now - gLastIn;
    gLastIn = now;
}

static void KeepFrame(long took)
{
    short i;

    gFrames++;
    gTicks += took;
    if (took > gWorstTicks) gWorstTicks = took;
    for (i = 0; took > kBand[i]; i++) {}
    gInBand[i]++;
    if (gThisFrame > gMostInFrame) gMostInFrame = gThisFrame;
    for (i = 0; i < PROF_PHASES; i++) {
        gTotal[i] += gNow[i];
        if (gNow[i] > gWorst[i]) gWorst[i] = gNow[i];
    }
}

void Prof_Frame(void)
{
    long now = (long)TickCount();
    short i;

    if (gPlaying && gC->phase == PHASE_PLAY) KeepFrame(now - gLastFrame);
    gPlaying = gC->phase == PHASE_PLAY;
    if (!gPlaying) gLastIn = 0;
    gLastFrame = now;
    gThisFrame = 0;
    for (i = 0; i < PROF_PHASES; i++) gNow[i] = 0;
}

/* ---- The report ---- */

static void Put(short ref, const char *text)
{
    long n = (long)strlen(text);
    long one = 1;
    char cr = '\r';

    FSWrite(ref, &n, text);
    FSWrite(ref, &one, &cr);
}

static void PutTimes(short ref)
{
    char text[LINE_LEN];
    short i;

    GkText_Form(GK_FIELD(text),
              "play: %ld frames in %ld ticks, %ld.%ld fps, slowest %ld",
              gFrames, gTicks, gFrames * 60 / gTicks,
              gFrames * 600 / gTicks % 10, gWorstTicks);
    Put(ref, text);
    for (i = 0; i < BANDS; i++) {
        GkText_Form(GK_FIELD(text), "frames of up to %d ticks: %ld", kBand[i],
                  gInBand[i]);
        Put(ref, text);
    }
    Put(ref, "ms a frame: average / worst");
    for (i = 0; i < PROF_PHASES; i++) {
        long mean = (long)(gTotal[i] / (unsigned long)gFrames);
        long worst = (long)gWorst[i];

        GkText_Form(GK_FIELD(text), "%s: %ld.%ld / %ld.%ld", kPhase[i], mean / 1000,
                  mean / 100 % 10, worst / 1000, worst / 100 % 10);
        Put(ref, text);
    }
}

static void PutNetwork(short ref)
{
    char text[LINE_LEN];
    short i;

    for (i = 0; i < MSG_TYPES; i++) {
        if (!gIn[i] && !gOut[i]) continue;
        GkText_Form(GK_FIELD(text), "message %d: in %ld, out %ld",
                  MSG_FIRST + i, gIn[i], gOut[i]);
        Put(ref, text);
    }
    GkText_Form(GK_FIELD(text), "bytes in %ld, out %ld; most messages in a frame %ld; "
            "longest quiet %ld ticks", gBytesIn, gBytesOut, gMostInFrame,
            gQuiet);
    Put(ref, text);
}

static void PutLog(short ref)
{
    static char buf[1024];
    short log;
    long size = 0, n;
    OSErr err;

    if (FSOpen((ConstStr255Param)"\pFuseBots Log", 0, &log) != noErr) return;
    GetEOF(log, &size);
    if (size > LOG_TAIL) SetFPos(log, fsFromStart, size - LOG_TAIL);
    do {
        n = (long)sizeof(buf);
        err = FSRead(log, &n, buf);
        if (n > 0) FSWrite(ref, &n, buf);
    } while (err == noErr && n > 0);
    FSClose(log);
}

/* Last thing in main, once the log is closed. "out" is only there when
 * LaunchAPPL started us. */
void Prof_Finish(void)
{
    char text[LINE_LEN];
    long total, contig;
    short ref;

    if (FSOpen((ConstStr255Param)"\pout", 0, &ref) != noErr) return;
    SetEOF(ref, 0);
    PurgeSpace(&total, &contig);
    GkText_Form(GK_FIELD(text),
              "FuseBots match, %d x %d, %ld bytes free at the end",
              (int)gGame.winWidth, (int)gGame.winHeight, total);
    Put(ref, text);
    if (gFrames > 0 && gTicks > 0) PutTimes(ref);
    else Put(ref, "no play");
    PutNetwork(ref);
    Put(ref, "---- log");
    PutLog(ref);
    FSClose(ref);
    FlushVol(NULL, 0);
}
