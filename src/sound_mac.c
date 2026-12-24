/*
 * sound_mac.c -- sound effects for the classic and Carbon builds
 *
 * Sound Manager 3 on a colour Mac: three effect channels, 22 kHz, plus a
 * channel for the title loop. Mac SE and System 6: one voice, 11 kHz.
 *
 * Without Sound Manager 3 the effects go straight to the Sound Driver (the
 * free-form synthesiser: an asynchronous Write to .Sound, KillIO to stop).
 * No channel and no command queue. See OldDriver().
 *
 * Everything is asynchronous and every
 * sound is loaded and locked at startup, so playing one costs a few traps
 * and never touches the disk. How long a channel stays busy is worked out
 * from the sample length, so no interrupt-time callbacks are needed. With no
 * Sound Manager, no channel or no resource, each call does nothing.
 *
 * Source: Inside Macintosh: Sound, chapter 2; volume II,
 * chapter 8 (Sound Driver).
 */

#include "game.h"
#include "sound.h"
#include "sndres.h"
#include <clog.h>
#include <string.h>

#ifndef BT_CARBON
#include <Devices.h>
#include <Gestalt.h>
#include <LowMem.h>
#include <Patches.h>
#endif

#define ID_SND_22K      1000    /* + SND_* */
#define ID_SND_11K      1100
#define ID_SND_TITLE    1020
#define MAX_EFFECT_CH   3
#define RETRIGGER_TICKS 4       /* same sound again this soon is dropped */
#define SOUND_REFNUM    (-4)    /* the .Sound driver */
#define SOUND_SET_LEVEL 2       /* its Control code for the speaker level */
#define FF_OFFSET       16      /* free-form record, over the header's tail */
#define FF_RATE         22255   /* Hz at which the free-form step is 1.0 */

typedef struct {
    Handle res;
    Ptr    header;              /* SoundHeader inside the locked resource */
    long   ticks;               /* playing time */
    long   bytes;               /* Sound Driver: size of the free-form record */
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
    6,  /* countdown */
    7   /* shield breaking */
};

static Sample gSample[SND_COUNT];
static Sample gTitle;
static Voice  gVoice[MAX_EFFECT_CH];
static short  gVoices = 0;
static SndChannelPtr gMusicChan = NULL;
static unsigned long gMusicEnd = 0;
static short  gTrack = MUS_NONE;
static int    gEnabled = TRUE;
static short  gVolume = SND_VOLUME_DEFAULT;
#ifndef BT_CARBON
static int    gDriver = FALSE;  /* play through the Sound Driver */
static ParamBlockRec gWrite;    /* its one outstanding request */
static short  gMacLevel;        /* the speaker level the Mac was set to */
static short  gOurLevel = -1;   /* the one in force, -1 = the Mac's own */
#endif

static int LoadSample(Sample *s, short id)
{
    long offset;

    s->res = GetResource('snd ', id);
    if (s->res == NULL) return FALSE;
    HNoPurge(s->res);           /* first: moving it up may purge others */
    MoveHHi(s->res);
    HLock(s->res);              /* stays locked until FreeSample() */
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

#ifndef BT_CARBON
/*
 * The Sound Driver wants a free-form record: a mode word, a Fixed step and
 * the samples. The six bytes before a SoundHeader's samples (loop end,
 * encoding, base note) are not needed once loaded, so it is built in place.
 */
static int MakeFreeForm(Sample *s)
{
    Ptr ff = s->header + FF_OFFSET;
    long length, rate;

    if (((long)s->header & 1) != 0) return FALSE;   /* 68000: even only */
    length = *(long *)(s->header + 4);
    rate = *(long *)(s->header + 8);                /* Fixed Hz */
    *(short *)ff = 0;                              /* ffMode */
    *(long *)(ff + 2) = rate / FF_RATE;
    s->header = ff;
    s->bytes = (length + 6) & ~1L;
    return TRUE;
}

/* The driver changes it at interrupt level. */
static short DriverResult(void)
{
    return *(volatile short *)&gWrite.ioParam.ioResult;
}

/*
 * StopSound: ends the request in progress, if there is one. gWrite is static
 * and every sample stays locked, so both outlive a request whose ioResult is
 * still positive.
 */
static void DriverStop(void)
{
    if (DriverResult() > 0) KillIO(SOUND_REFNUM);
}

/*
 * Before the samples and gWrite go away with the application. KillIO is
 * synchronous and completes the request before it returns, so this does not
 * loop in practice. There is no way out with a request still queued: the
 * driver would later write into whatever owns this memory, so a driver that
 * never let go would hang the quit instead.
 */
static void DriverDrain(void)
{
    while (DriverResult() > 0) DriverStop();
}

static void DriverPlay(const Sample *s)
{
    DriverStop();
    if (DriverResult() > 0) return;             /* still busy: stay silent */
    gWrite.ioParam.ioCompletion = NULL;
    gWrite.ioParam.ioRefNum = SOUND_REFNUM;
    gWrite.ioParam.ioBuffer = s->header;
    gWrite.ioParam.ioReqCount = s->bytes;
    gWrite.ioParam.ioPosMode = fsAtMark;
    gWrite.ioParam.ioPosOffset = 0;
    PBWriteAsync(&gWrite);
}
#endif

#ifndef BT_CARBON
/*
 * The Sound Driver has no volume of its own, only the speaker level, 0 to 7,
 * which belongs to the whole Mac. So the game takes its share of the level
 * it finds and gives that back when it is muted, suspended or quits, unless
 * somebody has changed it since.
 */
static short SpeakerLevel(void)
{
    return (short)(LMGetSdVolume() & 7);
}

/* Immediate: an ordinary Control call would wait for the sound to end. */
static void SetSpeakerLevel(short level)
{
    ParamBlockRec pb;

    memset(&pb, 0, sizeof(pb));
    pb.cntrlParam.ioCRefNum = SOUND_REFNUM;
    pb.cntrlParam.csCode = SOUND_SET_LEVEL;
    pb.cntrlParam.csParam[0] = level;
    PBControlImmed((ParmBlkPtr)&pb);
}

static void DriverLevelBack(void)
{
    if (gOurLevel >= 0 && SpeakerLevel() == gOurLevel)
        SetSpeakerLevel(gMacLevel);
    gOurLevel = -1;
}

static void DriverLevel(void)
{
    short level;

    DriverLevelBack();
    gMacLevel = SpeakerLevel();
    level = (short)((gMacLevel * gVolume + SND_VOLUME_MAX / 2)
                    / SND_VOLUME_MAX);
    if (level == 0 && gVolume > 0 && gMacLevel > 0) level = 1;
    SetSpeakerLevel(level);
    gOurLevel = level;
    CLOG_INFO("Sound: speaker level %d of the Mac's %d, now %d",
              (int)level, (int)gMacLevel, (int)SpeakerLevel());
}
#endif

/* volumeCmd (Sound Manager 3) takes right and left, 0x0100 being full. It
 * holds for the channel until changed. */
static void ApplyVolume(void)
{
    long side = 0x0100L * gVolume / SND_VOLUME_MAX;
    Ptr both = (Ptr)((side << 16) | side);
    short i;

#ifndef BT_CARBON
    if (gDriver) {
        if (gVoices > 0 && gEnabled) DriverLevel();
        return;
    }
#endif
    for (i = 0; i < gVoices; i++) Command(gVoice[i].chan, volumeCmd, both);
    if (gMusicChan != NULL) Command(gMusicChan, volumeCmd, both);
}

static void StopVoice(const Voice *v)
{
#ifndef BT_CARBON
    if (gDriver) {
        DriverStop();
        return;
    }
#endif
    Silence(v->chan);
}

static void PlayVoice(const Voice *v, const Sample *s)
{
    StopVoice(v);
#ifndef BT_CARBON
    if (gDriver) {
        DriverPlay(s);
        return;
    }
#endif
    Command(v->chan, bufferCmd, s->header);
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

/*
 * The Sound Manager's major version. Not SndSoundManagerVersion() on a 68k
 * Mac: it returns a 4-byte struct, which the trap leaves on the stack, as
 * Pascal does, but which the compiler looks for at an address of its own. It
 * leaves no room, so the trap writes over a register the caller saved, and
 * the version read is whatever was in memory. The same bytes as a long are
 * safe.
 */
#ifdef __m68k__
pascal long SoundVersionLong(void) FOURWORDINLINE(0x203C, 0x000C, 0x0008,
                                                  0xA800);

static short SoundManagerMajor(void)
{
    return (short)((SoundVersionLong() >> 24) & 0xFF);
}
#else
static short SoundManagerMajor(void)
{
    return SndSoundManagerVersion().majorRev;
}
#endif

/*
 * TRUE without Sound Manager 3, where one channel would be interrupted by the
 * next sound. NOT proven to be the cause of the System 6 freeze.
 */
static int OldDriver(void)
{
    if (NGetTrapAddress(0xA800, ToolTrap)           /* _SoundDispatch */
        == NGetTrapAddress(0xA89F, ToolTrap)) return TRUE;
    return SoundManagerMajor() < 3;
}
#endif

/* How many voices to ask for and which sample set to prefer. FALSE when
 * this Mac can make no sound. */
static int ChooseOutput(short *voices, short *base)
{
    *voices = MAX_EFFECT_CH;
    *base = ID_SND_22K;
#ifndef BT_CARBON
    gDriver = OldDriver();
    if (!gDriver && !HaveSoundManager()) return FALSE;
    if (gDriver) CLOG_WARN("Sound: using the Sound Driver");
    if (gGame.isMacSE || gDriver || !System7()) {
        *voices = 1;
        *base = ID_SND_11K;
    }
#endif
    return TRUE;
}

/* A Sound Driver voice has no channel. */
static int OpenVoice(Voice *v)
{
    v->chan = NULL;
    v->start = v->end = 0;
    v->id = -1;
    v->priority = 0;
#ifndef BT_CARBON
    if (gDriver) return TRUE;
#endif
    v->chan = OpenChannel();
    return v->chan != NULL;
}

static int LoadEffect(short i, short base)
{
    short other = (short)(base == ID_SND_22K ? ID_SND_11K : ID_SND_22K);

    if (!LoadSample(&gSample[i], (short)(base + i))
        && !LoadSample(&gSample[i], (short)(other + i))) return FALSE;
#ifndef BT_CARBON
    if (gDriver && !MakeFreeForm(&gSample[i])) {
        FreeSample(&gSample[i]);
        return FALSE;
    }
#endif
    return TRUE;
}

void Sound_Init(void)
{
    short want, base;
    short i, loaded = 0;

    if (!ChooseOutput(&want, &base)) {
        CLOG_WARN("No Sound Manager: sound off");
        return;
    }
    while (gVoices < want && OpenVoice(&gVoice[gVoices])) gVoices++;
    if (gVoices == 0) {
        CLOG_WARN("No sound channel: sound off");
        return;
    }
    for (i = 0; i < SND_COUNT; i++) loaded = (short)(loaded + LoadEffect(i, base));
    if (want > 1 && LoadSample(&gTitle, ID_SND_TITLE)) {
        gMusicChan = OpenChannel();
    }
    ApplyVolume();
    CLOG_WARN("Sound: %d voices, %d of %d effects", (int)gVoices,
              (int)loaded, (int)SND_COUNT);
    (void)loaded;   /* only logged: unused in a release build */
}

/* Safe to call twice, and when Sound_Init did nothing. */
void Sound_Shutdown(void)
{
    short i;

    /* output first: it is reading the sample data */
#ifndef BT_CARBON
    if (gDriver) {
        DriverDrain();
        DriverLevelBack();
    }
#endif
    for (i = 0; i < gVoices; i++) {
        if (gVoice[i].chan == NULL) continue;       /* Sound Driver voice */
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

/* All busy: the least important one that id may interrupt. */
static Voice *StealVoice(short id)
{
    Voice *pick = NULL;
    short i;

    for (i = 0; i < gVoices; i++) {
        Voice *v = &gVoice[i];
        if (v->priority > kPriority[id]) continue;
        if (pick == NULL || v->priority < pick->priority
            || (v->priority == pick->priority && v->end < pick->end)) {
            pick = v;
        }
    }
    return pick;
}

/* The voice to play id on, or NULL to drop it. */
static Voice *PickVoice(short id, unsigned long now)
{
    Voice *pick = NULL;
    short i;

    for (i = 0; i < gVoices; i++) {
        Voice *v = &gVoice[i];
        if (now >= v->end) {
            if (pick == NULL || now < pick->end) pick = v;
        } else if (v->id == id && now - v->start < RETRIGGER_TICKS) {
            return NULL;
        }
    }
    return pick != NULL ? pick : StealVoice(id);
}

void Sound_Post(short id)
{
    Voice *pick = NULL;
    unsigned long now;

    if (!gEnabled || gVoices == 0 || id < 0 || id >= SND_COUNT
        || gSample[id].res == NULL) return;

    now = TickCount();
    pick = PickVoice(id, now);
    if (pick == NULL) return;

    PlayVoice(pick, &gSample[id]);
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
        ApplyVolume();
        StartMusic();
        return;
    }
    for (i = 0; i < gVoices; i++) {
        StopVoice(&gVoice[i]);
        gVoice[i].end = 0;
    }
    if (gMusicChan != NULL) Silence(gMusicChan);
#ifndef BT_CARBON
    if (gDriver) DriverLevelBack();
#endif
}

int Sound_IsEnabled(void)
{
    return gEnabled;
}

void Sound_SetVolume(short level)
{
    if (level < 0) level = 0;
    if (level > SND_VOLUME_MAX) level = SND_VOLUME_MAX;
    if (level == gVolume) return;
    gVolume = level;
    ApplyVolume();
}

short Sound_Volume(void)
{
    return gVolume;
}
