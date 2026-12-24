/*
 * sound_mac.c -- sound effects for the classic builds
 *
 * Sound Manager 3 on a colour Mac: three effect channels, 22 kHz, plus a
 * channel for the title loop. Mac SE and System 6: one voice, 11 kHz.
 *
 * Without Sound Manager 3 the effects go straight to the Sound Driver (the
 * free-form synthesiser: an asynchronous Write to .Sound, KillIO to stop).
 * No channel and no command queue. See OldDriver(). On a Mac whose ROM has
 * the driver we know, a faster routine fills the hardware's buffer: Fill().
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

#include <Devices.h>
#include <Gestalt.h>
#include <LowMem.h>
#include <Patches.h>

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
    long   bytes;               /* Sound Driver: samples of the record to play */
    Ptr    own;                 /* Sound Driver: record at the hardware's rate */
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
    7,  /* shield breaking */
    3,  /* kick */
    3,  /* place, second take */
    3,  /* place, third take */
    5,  /* explode, second take */
    4   /* a near miss */
};

static Sample gSample[SND_COUNT];
static Sample gTitle;
static Voice  gVoice[MAX_EFFECT_CH];
static short  gVoices = 0;
static SndChannelPtr gMusicChan = NULL;
static unsigned long gMusicEnd = 0;
static short  gTrack = MUS_NONE;
static int    gEnabled = TRUE;
static int    gAway = FALSE;    /* in the background: quiet, choice kept */
static short  gVolume = SND_VOLUME_DEFAULT;
static int    gDriver = FALSE;  /* play through the Sound Driver */
static ParamBlockRec gWrite;    /* its one outstanding request */

static int Audible(void)
{
    return gEnabled && !gAway;
}
static short  gMacLevel;        /* the speaker level the Mac was set to */
static short  gOurLevel = -1;   /* the one in force, -1 = the Mac's own */

/* left free for the game when a sound is read in: it plays without one */
#define SOUND_SPARE (64L * 1024)

static int LoadSample(Sample *s, short id)
{
    long offset;

    if (FreeMem() < SOUND_SPARE) return FALSE;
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
    if (s->own != NULL) DisposePtr(s->own);
    s->own = NULL;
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

#ifdef __m68k__
/* A fixed address, which the compiler would take for a mistake. */
static Ptr LowMem(long address)
{
    __asm__ ("" : "+a" (address));
    return (Ptr)address;
}

/*
 * The filler. While a free-form sound plays, a VBL task of the Sound Driver
 * steps through the record and stores 370 samples one at a time: about 25,000
 * cycles, a fifth of a Mac SE. Fill() takes that task's place. The records
 * are stretched beforehand to the hardware's rate (step 1.0) with the samples
 * the driver would have picked, so what is left is a copy.
 *
 * The driver stays in charge. It starts, ends and kills requests as before
 * and keeps its position in its own variables, so its routine can take over
 * at any tick, and does for the last one and for anything unexpected. If the
 * driver in the ROM is not the one below, nothing is replaced.
 *
 * The hardware plays a word per screen line and is at word 0 when the task
 * runs. So the first FILL_LEAD words belong to the next tick and may only be
 * written once it has passed them. The driver leads by 32, for which it is
 * slow enough; a copy has to wait, and a shorter lead means a shorter wait.
 * Counted on an emulated SE at 7.83 MHz: the interrupt is 1,190 cycles old at
 * the first word, the copy takes 3,560 and the wait of 5/16 ms 2,450, so that
 * the lead is written 7,250 cycles in. It has been played after 6,340. A real
 * SE's memory is slower, which only makes all of this later.
 * The two leads never meet: the driver's tick is the record's last, silence.
 */
#define FILL_LEAD       18      /* words: 16 and 2; the rest is 22 * 16 */
#define DRV_SOUND_BASE  (*(unsigned char **)LowMem(0x0266))
#define DRV_TASK_ADDR   (*(Ptr volatile *)LowMem(0x0270))   /* of its VBLTask */
#define DRV_TASK_COUNT  (*(volatile short *)LowMem(0x0274))
#define DRV_DCE         (*(Ptr *)LowMem(0x027A))
#define DRV_LAST        (*(unsigned char *)LowMem(0x027F))
#define DRV_POSITION    16      /* in the DCE: Fixed, only its fraction */
#define TIME_DBRA       (*(unsigned short *)LowMem(0x0D00)) /* dbra per ms */
#define DRV_FILL_AT     0x02D0  /* from the driver's header to its task */

/* The driver's free-form task in the Mac SE's ROM. */
static const unsigned short kDriverFill[] = {
    0x2278, 0x027A, 0x2029, 0x0008, 0x660A, 0x6100, 0xFD7A, 0x6100, 0xFD88,
    0x4E75, 0x2040, 0x2028, 0x0028, 0xB0A8, 0x0024, 0x6D06, 0x6100, 0xFEA0,
    0x60DA, 0x2629, 0x0010, 0x31FC, 0x0001, 0x0274, 0x2F0C, 0x2268, 0x0020,
    0x5449, 0x2219, 0x2649, 0xD7E8, 0x0024, 0xD3C0, 0x2478, 0x0266, 0xD4FC,
    0x0040, 0x49EA, 0x02A4, 0x4267, 0x343C, 0x0151, 0x7000, 0x1491, 0x544A,
    0xD681, 0x4843, 0xD2C3, 0xD043, 0x4243, 0x4843, 0xB7C9, 0x5FCA, 0xFFEC,
    0xD1A8, 0x0028, 0x4A5F, 0x6736, 0x4A42, 0x6B12, 0x7000, 0x1480, 0x544A,
    0xB9CA, 0x6E04, 0x2478, 0x0266, 0x51CA, 0xFFF2, 0x2278, 0x027A, 0x2343,
    0x0010, 0x11EA, 0xFFFE, 0x027F, 0x285F, 0x2028, 0x0028, 0xB0A8, 0x0024,
    0x6D04, 0x6100, 0xFE24, 0x4E75
};

static Ptr gDriverFill;         /* the driver's own; NULL: never replaced */
static short gFillWait;         /* dbra until the lead has been played */

/* It uses more registers than a C function may. */
static void DriverFill(void)
{
    __asm__ volatile ("jsr (%0)" : : "a" (gDriverFill)
                      : "d0", "d1", "d2", "d3", "a1", "a2", "a3",
                        "cc", "memory");
}

/* VBL task, at interrupt level. */
static void Fill(void)
{
    const Ptr dce = DRV_DCE;
    ParmBlkPtr pb = (ParmBlkPtr)((DCtlPtr)dce)->dCtlQHdr.qHead;
    unsigned char *words = DRV_SOUND_BASE;
    const unsigned char *in;
    short n;

    if (pb == NULL
        || pb->ioParam.ioReqCount - pb->ioParam.ioActCount <= SND_TICK_SAMPLES
        || *(long *)(pb->ioParam.ioBuffer + 2) != 0x00010000L
        || *(long *)(dce + DRV_POSITION) != 0) {
        DriverFill();
        return;
    }
    DRV_TASK_COUNT = 1;                         /* again next tick */
    in = (const unsigned char *)pb->ioParam.ioBuffer + 6
         + pb->ioParam.ioActCount;
    pb->ioParam.ioActCount += SND_TICK_SAMPLES;
    SndRes_Spread(words + 2 * FILL_LEAD, in, 22);
    in += SND_TICK_SAMPLES - FILL_LEAD;
    n = gFillWait;
    __asm__ volatile ("1: dbra %0,1b" : "+d" (n) : : "cc");
    SndRes_Spread(words, in, 1);
    words[32] = in[16];
    words[34] = in[17];
    DRV_LAST = in[17];
}

/* Whether this Mac's driver is the one above. */
static void FindDriverFill(void)
{
    const DCtlHandle dce =
        ((DCtlHandle *)LMGetUTableBase())[-SOUND_REFNUM - 1];
    const Ptr rom = LMGetROMBase();
    Ptr task;

    gDriverFill = NULL;
    if (!gGame.isMacSE || dce == NULL || *dce == NULL) return;
    task = (Ptr)(*dce)->dCtlDriver + DRV_FILL_AT;
    if (task < rom || task >= rom + 0x40000L || ((long)task & 1) != 0
        || memcmp(task, kDriverFill, sizeof(kDriverFill)) != 0) return;
    gDriverFill = task;
    gFillWait = (short)((long)TIME_DBRA * 5 / 16);  /* see FILL_LEAD */
}

/* After every Write: the driver sets its own task for each request. A tick in
 * between is played by the driver, which only costs time. */
static void HookFill(void)
{
    if (gDriverFill != NULL && DRV_TASK_ADDR == gDriverFill)
        DRV_TASK_ADDR = (Ptr)Fill;
}

/* The task may outlive the last request by a tick, but not the application:
 * main.c sees to that however it ends. */
static void UnhookFill(void)
{
    if (DRV_TASK_ADDR == (Ptr)Fill) DRV_TASK_ADDR = gDriverFill;
}
#else
/* A PowerPC never meets the Mac SE's driver. */
#define gDriverFill     ((Ptr)NULL)
#define FindDriverFill()    ((void)0)
#define HookFill()          ((void)0)
#define UnhookFill()        ((void)0)
#endif

/* The record at the hardware's rate, with a silent tick at the end. Without
 * the memory for it the driver plays the original. */
static void StretchFreeForm(Sample *s, long length)
{
    const unsigned long step = *(unsigned long *)(s->header + 2);
    const long ticks = SndRes_Ticks(length, step);
    const long bytes = (ticks + 1) * SND_TICK_SAMPLES;
    Ptr ff = NewPtrClear(6 + bytes);

    if (ff == NULL) return;
    *(long *)(ff + 2) = 0x00010000L;
    SndRes_Stretch((unsigned char *)ff + 6, ticks,
                   (const unsigned char *)s->header + 6, length, step);
    HUnlock(s->res);
    ReleaseResource(s->res);
    s->res = NULL;
    s->own = s->header = ff;
    s->bytes = bytes;
}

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
    if (gDriverFill != NULL) StretchFreeForm(s, length);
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
    UnhookFill();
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
    HookFill();
}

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

/* volumeCmd (Sound Manager 3) takes right and left, 0x0100 being full. It
 * holds for the channel until changed. */
static void ApplyVolume(void)
{
    long side = 0x0100L * gVolume / SND_VOLUME_MAX;
    Ptr both = (Ptr)((side << 16) | side);
    short i;

    if (gDriver) {
        if (gVoices > 0 && Audible()) DriverLevel();
        return;
    }
    for (i = 0; i < gVoices; i++) Command(gVoice[i].chan, volumeCmd, both);
    if (gMusicChan != NULL) Command(gMusicChan, volumeCmd, both);
}

static void StopVoice(const Voice *v)
{
    if (gDriver) {
        DriverStop();
        return;
    }
    Silence(v->chan);
}

static void PlayVoice(const Voice *v, const Sample *s)
{
    StopVoice(v);
    if (gDriver) {
        DriverPlay(s);
        return;
    }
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

/* How many voices to ask for and which sample set to prefer. FALSE when
 * this Mac can make no sound. */
static int ChooseOutput(short *voices, short *base)
{
    *voices = MAX_EFFECT_CH;
    *base = ID_SND_22K;
    gDriver = OldDriver();
    if (!gDriver && !HaveSoundManager()) return FALSE;
    if (gDriver) {
        FindDriverFill();
        CLOG_WARN("Sound: using the Sound Driver%s",
                  gDriverFill != NULL ? ", with our own filler" : "");
    }
    if (gGame.isMacSE || gDriver || !System7()) {
        *voices = 1;
        *base = ID_SND_11K;
    }
    return TRUE;
}

/* A Sound Driver voice has no channel. */
static int OpenVoice(Voice *v)
{
    v->chan = NULL;
    v->start = v->end = 0;
    v->id = -1;
    v->priority = 0;
    if (gDriver) return TRUE;
    v->chan = OpenChannel();
    return v->chan != NULL;
}

static int LoadEffect(short i, short base)
{
    short other = (short)(base == ID_SND_22K ? ID_SND_11K : ID_SND_22K);

    if (!LoadSample(&gSample[i], (short)(base + i))
        && !LoadSample(&gSample[i], (short)(other + i))) return FALSE;
    if (gDriver && !MakeFreeForm(&gSample[i])) {
        FreeSample(&gSample[i]);
        return FALSE;
    }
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
    for (i = 0; i < SND_COUNT; i++) {
        /* a second bang is a long sample: not on a one voice Mac */
        if (i == SND_EXPLODE_B && want == 1) continue;
        loaded = (short)(loaded + LoadEffect(i, base));
    }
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
    if (gDriver) {
        DriverDrain();
        DriverLevelBack();
    }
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
    if (gMusicChan == NULL || !Audible() || gTrack != MUS_TITLE) return;
    Command(gMusicChan, bufferCmd, gTitle.header);
    gMusicEnd = TickCount() + (unsigned long)gTitle.ticks;
}

void Sound_Idle(void)
{
    if (gMusicChan == NULL || !Audible() || gTrack != MUS_TITLE) return;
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

    if (id == SND_EXPLODE_B && gSample[id].header == NULL) id = SND_EXPLODE;
    if (!Audible() || gVoices == 0 || id < 0 || id >= SND_COUNT
        || gSample[id].header == NULL) return;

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

/* Brings the sound up or cuts it off, if Audible() is no longer was. */
static void Follow(int was)
{
    short i;

    if (Audible() == was) return;
    if (!was) {
        ApplyVolume();
        StartMusic();
        return;
    }
    for (i = 0; i < gVoices; i++) {
        StopVoice(&gVoice[i]);
        gVoice[i].end = 0;
    }
    if (gMusicChan != NULL) Silence(gMusicChan);
    if (gDriver) DriverLevelBack();
}

void Sound_SetEnabled(int on)
{
    int was = Audible();

    gEnabled = (on != 0);
    Follow(was);
}

void Sound_Suspend(int away)
{
    int was = Audible();

    gAway = (away != 0);
    Follow(was);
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
