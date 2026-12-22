/*
 * sound_mac.c -- Sound Manager effects for the classic and Carbon builds
 *
 * System 7 or later on a colour Mac: three effect channels, 22 kHz, plus a
 * channel for the title loop. Mac SE and System 6: one channel, 11 kHz.
 *
 * Everything is asynchronous (bufferCmd through SndDoImmediate) and every
 * sound is loaded and locked at startup, so playing one costs a few traps
 * and never touches the disk. How long a channel stays busy is worked out
 * from the sample length, so no interrupt-time callbacks are needed. With no
 * Sound Manager, no channel or no resource, each call does nothing.
 *
 * Source: Inside Macintosh: Sound, chapter 2.
 */

#include "game.h"
#include "sound.h"
#include "sndres.h"
#include <clog.h>

#ifndef BT_CARBON
#include <Gestalt.h>
#include <Patches.h>
#endif

#define ID_SND_22K      1000    /* + SND_* */
#define ID_SND_11K      1100
#define ID_SND_TITLE    1020
#define MAX_EFFECT_CH   3
#define RETRIGGER_TICKS 4       /* same sound again this soon is dropped */

typedef struct {
    Handle res;
    Ptr    header;              /* SoundHeader inside the locked resource */
    long   ticks;               /* playing time */
} Sample;

typedef struct {
    SndChannelPtr chan;
    unsigned long start;
    unsigned long end;
    short         id;
    short         priority;
} Voice;

static const unsigned char kPriority[SND_COUNT] = {
    3,  /* place */
    5,  /* explode */
    7,  /* death */
    4,  /* pickup */
    1,  /* menu move */
    2,  /* menu ok */
    8,  /* round start */
    9,  /* round win */
    9,  /* draw */
    6,  /* hurry */
    6   /* countdown */
};

static Sample gSample[SND_COUNT];
static Sample gTitle;
static Voice  gVoice[MAX_EFFECT_CH];
static short  gVoices = 0;
static SndChannelPtr gMusicChan = NULL;
static unsigned long gMusicEnd = 0;
static short  gTrack = MUS_NONE;
static int    gEnabled = TRUE;

static int LoadSample(Sample *s, short id)
{
    long offset;

    s->res = GetResource('snd ', id);
    if (s->res == NULL) return FALSE;
    MoveHHi(s->res);
    HLock(s->res);
    HNoPurge(s->res);
    offset = SndRes_Header((const unsigned char *)*s->res,
                           GetHandleSize(s->res), &s->ticks);
    if (offset < 0) {
        CLOG_WARN("'snd ' %d is not 8-bit mono sampled sound", (int)id);
        HUnlock(s->res);
        ReleaseResource(s->res);
        s->res = NULL;
        return FALSE;
    }
    s->header = *s->res + offset;
    return TRUE;
}

static void FreeSample(Sample *s)
{
    if (s->res != NULL) {
        HUnlock(s->res);
        ReleaseResource(s->res);
    }
    s->res = NULL;
    s->header = NULL;
}

static void Command(SndChannelPtr chan, unsigned short cmd, Ptr param2)
{
    SndCommand c;

    c.cmd = cmd;
    c.param1 = 0;
    c.param2 = (long)param2;
    SndDoImmediate(chan, &c);
}

static void Silence(SndChannelPtr chan)
{
    Command(chan, quietCmd, NULL);
    Command(chan, flushCmd, NULL);
}

static SndChannelPtr OpenChannel(void)
{
    SndChannelPtr chan = NULL;

    if (SndNewChannel(&chan, sampledSynth, initMono, NULL) != noErr) {
        return NULL;
    }
    return chan;
}

#ifndef BT_CARBON
static int HaveSoundManager(void)
{
    UniversalProcPtr missing = NGetTrapAddress(0xA89F, ToolTrap);

    return NGetTrapAddress(0xA807, ToolTrap) != missing     /* SndNewChannel */
        && NGetTrapAddress(0xA803, ToolTrap) != missing;    /* SndDoImmediate */
}

static int System7(void)
{
    long version = 0;

    return Gestalt(gestaltSystemVersion, &version) == noErr
        && version >= 0x0700;
}
#endif

void Sound_Init(void)
{
    short want = MAX_EFFECT_CH;
    short base = ID_SND_22K;
    short other = ID_SND_11K;
    short i, loaded = 0;

#ifndef BT_CARBON
    if (!HaveSoundManager()) {
        CLOG_WARN("No Sound Manager: sound off");
        return;
    }
    if (gGame.isMacSE || !System7()) {
        want = 1;
        base = ID_SND_11K;
        other = ID_SND_22K;
    }
#endif

    for (gVoices = 0; gVoices < want; gVoices++) {
        gVoice[gVoices].chan = OpenChannel();
        if (gVoice[gVoices].chan == NULL) break;
        gVoice[gVoices].end = 0;
        gVoice[gVoices].start = 0;
        gVoice[gVoices].id = -1;
        gVoice[gVoices].priority = 0;
    }
    if (gVoices == 0) {
        CLOG_WARN("No sound channel: sound off");
        return;
    }

    for (i = 0; i < SND_COUNT; i++) {
        if (LoadSample(&gSample[i], (short)(base + i))
            || LoadSample(&gSample[i], (short)(other + i))) {
            loaded++;
        }
    }
    if (want > 1 && LoadSample(&gTitle, ID_SND_TITLE)) {
        gMusicChan = OpenChannel();
    }
    CLOG_INFO("Sound: %d channels, %d of %d effects", (int)gVoices,
              (int)loaded, (int)SND_COUNT);
    (void)loaded;   /* only logged: unused in a release build */
}

/* Safe to call twice, and when Sound_Init did nothing. */
void Sound_Shutdown(void)
{
    short i;

    /* channels first: they are reading the sample data */
    for (i = 0; i < gVoices; i++) {
        SndDisposeChannel(gVoice[i].chan, TRUE);
        gVoice[i].chan = NULL;
    }
    gVoices = 0;
    if (gMusicChan != NULL) {
        SndDisposeChannel(gMusicChan, TRUE);
        gMusicChan = NULL;
    }
    for (i = 0; i < SND_COUNT; i++) FreeSample(&gSample[i]);
    FreeSample(&gTitle);
    gTrack = MUS_NONE;
}

static void StartMusic(void)
{
    if (gMusicChan == NULL || !gEnabled || gTrack != MUS_TITLE) return;
    Command(gMusicChan, bufferCmd, gTitle.header);
    gMusicEnd = TickCount() + (unsigned long)gTitle.ticks;
}

void Sound_Idle(void)
{
    if (gMusicChan == NULL || !gEnabled || gTrack != MUS_TITLE) return;
    if (TickCount() >= gMusicEnd) StartMusic();
}

void Sound_Post(short id)
{
    Voice *pick = NULL;
    unsigned long now;
    short i;

    if (!gEnabled || gVoices == 0 || id < 0 || id >= SND_COUNT
        || gSample[id].res == NULL) return;

    now = TickCount();
    for (i = 0; i < gVoices; i++) {
        Voice *v = &gVoice[i];
        if (now >= v->end) {
            if (pick == NULL || now < pick->end) pick = v;
        } else if (v->id == id && now - v->start < RETRIGGER_TICKS) {
            return;
        }
    }
    if (pick == NULL) {     /* all busy: take the least important */
        for (i = 0; i < gVoices; i++) {
            Voice *v = &gVoice[i];
            if (v->priority > kPriority[id]) continue;
            if (pick == NULL || v->priority < pick->priority
                || (v->priority == pick->priority && v->end < pick->end)) {
                pick = v;
            }
        }
        if (pick == NULL) return;
    }

    Silence(pick->chan);
    Command(pick->chan, bufferCmd, gSample[id].header);
    pick->id = id;
    pick->priority = kPriority[id];
    pick->start = now;
    pick->end = now + (unsigned long)gSample[id].ticks;
}

/* The only classic music is the title loop. */
void Sound_Music(short track)
{
    if (track == gTrack) return;
    gTrack = track;
    if (gMusicChan == NULL) return;
    Silence(gMusicChan);
    StartMusic();
}

void Sound_SetEnabled(int on)
{
    short i;

    on = (on != 0);
    if (on == gEnabled) return;
    gEnabled = on;
    if (on) {
        StartMusic();
        return;
    }
    for (i = 0; i < gVoices; i++) {
        Silence(gVoice[i].chan);
        gVoice[i].end = 0;
    }
    if (gMusicChan != NULL) Silence(gMusicChan);
}

int Sound_IsEnabled(void)
{
    return gEnabled;
}
