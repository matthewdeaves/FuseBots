/* Sound on a Mac that lacks something: channels, sounds, memory or the Sound
 * Manager. The game then plays on, with what is left or in silence. */
#include "game.h"
#include "sound.h"
#include "test_util.h"
#include <gk_tune.h>
#include "music.h"
#include <string.h>

GameState gGame;

struct SndChannel { int open, plays, sounds; long volume; };

static struct SndChannel gChan[4];
static int gChannels, gChannelsMost, gManager, gHeld, gWrites;
static int gHas22, gHas11, gBroken;     /* the sounds in the file */
static long gFree, gNow;

/* A format 1 resource: one bufferCmd, then a header and 370 samples. */
static union { long align; char b[20 + 22 + 370]; } gRes;
static Ptr gMaster = gRes.b;

static void MakeResource(void)
{
    static const unsigned char kStart[20] = {
        0, 1, 0, 1, 0, 5, 0, 0, 0, 0x80, 0, 1, 0x80, 0x51, 0, 0, 0, 0, 0, 20
    };

    memset(&gRes, 0, sizeof(gRes));
    memcpy(gRes.b, kStart, sizeof(kStart));
    gRes.b[20 + 6] = 1;                 /* 370 = 0x172 samples */
    gRes.b[20 + 7] = 0x72;
    gRes.b[20 + 8] = 0x56;              /* 22 kHz */
    gRes.b[20 + 9] = (char)0xEE;
    gRes.b[20 + 21] = 60;
}

Handle GetResource(ResType type, short id)
{
    CHECK_EQ(type, 'snd ', "a sound");
    CHECK(gFree >= 64L * 1024, "none is read when memory is short");
    if (id >= 1000 && id < 1100 ? !gHas22 : !gHas11) return NULL;
    gHeld++;
    gFree -= 8 * 1024;
    return &gMaster;
}

void ReleaseResource(Handle h) { (void)h; gHeld--; gFree += 8 * 1024; }
void HNoPurge(Handle h) { (void)h; }
void MoveHHi(Handle h) { (void)h; }
void HLock(Handle h) { (void)h; }
void HUnlock(Handle h) { (void)h; }
long GetHandleSize(Handle h) { (void)h; return gBroken ? 30 : (long)sizeof(gRes); }
long FreeMem(void) { return gFree; }
Ptr NewPtrClear(long size) { (void)size; return NULL; }
void DisposePtr(Ptr p) { (void)p; }
unsigned long TickCount(void) { return (unsigned long)gNow; }

OSErr SndNewChannel(SndChannelPtr *c, short synth, long init, SndCallBackUPP call)
{
    (void)synth; (void)init; (void)call;
    if (gChannels == gChannelsMost) return -204;
    *c = &gChan[gChannels++];
    (*c)->open = 1;
    return noErr;
}

OSErr SndDisposeChannel(SndChannelPtr c, Boolean now)
{
    CHECK(c->open && now, "open until now");
    c->open = 0;
    gChannels--;
    return noErr;
}

OSErr SndDoImmediate(SndChannelPtr c, const SndCommand *what)
{
    CHECK(c != NULL && c->open, "a channel that is open");
    if (what->cmd == bufferCmd) {
        c->plays++;
        CHECK((Ptr)what->param2 == gRes.b + 20, "the header of a sound that is here");
        c->sounds = 1;
    }
    if (what->cmd == quietCmd) c->sounds = 0;
    if (what->cmd == volumeCmd) c->volume = what->param2;
    return noErr;
}

/* No Sound Manager at all, version 2 of it, or 3. */
UniversalProcPtr NGetTrapAddress(unsigned short trap, int type)
{
    static char here, missing;

    (void)type;
    return trap == 0xA89F || gManager == 0 ? &missing : &here;
}

NumVersion SndSoundManagerVersion(void)
{
    NumVersion v = { 0, 0 };

    v.majorRev = (unsigned char)gManager;
    return v;
}

long Mac_Version(OSType what)
{
    CHECK_EQ(what, gestaltSystemVersion, "asked for");
    return gManager == 3 ? 0x0755 : 0x0607;
}

/* GameKit's music */
static int gTune, gTuneOn = 1, gPiece = GK_SILENCE, gPercent = 100;

int GkTune_Open(void)
{
    CHECK_EQ(gManager, 3, "only beside the Sound Manager: our filler has the driver");
    return gTune = gHas22 ? GK_TUNE_FREE : GK_TUNE_NONE;
}

void GkTune_Close(void) { CHECK(gTune, "once"); gTune = 0; gPiece = GK_SILENCE; }
void GkTune_On(int on) { gTuneOn = on; }
void GkTune_Volume(short percent) { gPercent = percent; }
void GkTune_Play(short piece, short fade)
{
    CHECK(gTune, "it is open");
    CHECK(fade > 0 && fade < 60, "a short fade");
    gPiece = piece;
}

/* The Sound Driver: busy with what it was given until it is told to stop,
 * which it does at the second time of asking. */
static ParmBlkPtr gBusy;
static short gLevel, gLevels;       /* the speaker's, for the whole Mac */
static int gKills, gHooks;          /* our routine stands in for the driver's */

OSErr DriverWrite(ParmBlkPtr p)
{
    CHECK(gBusy == NULL, "one sound at a time");
    CHECK(p->ioParam.ioBuffer != NULL && p->ioParam.ioReqCount > 0, "a sound");
    gBusy = p;
    p->ioParam.ioResult = 1;
    gKills = 0;
    gWrites++;
    return noErr;
}

void HookFill(void)
{
    CHECK(gBusy != NULL, "after the driver has set its own");
    gHooks = 1;
}

void UnhookFill(void)
{
    CHECK(gBusy == NULL, "while it plays nothing");
    gHooks = 0;
}

OSErr PBControlImmed(ParmBlkPtr p)
{
    CHECK_EQ(p->cntrlParam.ioCRefNum, -4, "the Sound Driver");
    CHECK_EQ(p->cntrlParam.csCode, 2, "its level");
    gLevel = p->cntrlParam.csParam[0];
    gLevels++;
    return noErr;
}
OSErr KillIO(short driver)
{
    CHECK_EQ(driver, -4, "the Sound Driver");
    if (gBusy != NULL && ++gKills == 2) {
        gBusy->ioParam.ioResult = -27;
        gBusy = NULL;
    }
    return noErr;
}
UInt8 LMGetSdVolume(void) { return (UInt8)gLevel; }

static void Start(int manager, int channels, long memory)
{
    memset(gChan, 0, sizeof(gChan));
    gManager = manager;
    gChannelsMost = channels;
    gFree = memory;
    gWrites = 0;
    gLevel = 6;
    gNow += 1000;
    Sound_Init();
}

/* What a match does with it, every sound included; how many were played. */
static int Plays(void)
{
    int i, plays = 0;

    for (i = 0; i < 4; i++) plays += gChan[i].plays;
    return plays;
}

static int Use(void)
{
    int i;

    Sound_Music(MUS_TITLE);
    for (i = 0; i < SND_COUNT; i++) {
        Sound_Post((short)i);
        gNow += 200;
    }
    Sound_Suspend(1);
    Sound_Post(0);
    Sound_Suspend(0);
    Sound_SetVolume(3);
    Sound_SetVolume(SND_VOLUME_DEFAULT);
    Sound_SetEnabled(0);
    Sound_SetEnabled(1);
    Sound_Music(MUS_NONE);
    return Plays();
}

static void End(void)
{
    Sound_Shutdown();
    Sound_Shutdown();                   /* safe twice */
    CHECK_EQ(gChannels, 0, "every channel closed");
    CHECK(!gTune, "the music too");
    CHECK_EQ(gHeld, 0, "every sound given back");
    CHECK(gBusy == NULL, "the driver has let go of our memory");
    CHECK(!gHooks, "and nothing of ours runs any more");
    CHECK_EQ(gLevel, 6, "the speaker's level is the Mac's own again");
}

/* Is anything still heard? */
static int Sounds(void)
{
    int i, any = 0;

    for (i = 0; i < 4; i++) any += gChan[i].sounds;
    return any;
}

/* Another program is in front, or the player wants no sound: silence at once,
 * the title too, and it is there again afterwards. */
static void Test_Away(void)
{
    Start(3, 4, 4000L * 1024);
    Sound_Music(MUS_TITLE);
    Sound_Post(SND_EXPLODE);
    Sound_Post(SND_PICKUP);
    CHECK_EQ(Sounds(), 2, "two effects");
    Sound_Suspend(1);
    CHECK(Sounds() == 0 && !gTuneOn, "all silent behind another program");
    Sound_Music(MUS_SUDDEN);
    Sound_Suspend(0);
    CHECK(gTuneOn && gPiece == MUSIC_SUDDEN, "the music goes on, where the game is");
    Sound_SetEnabled(0);
    CHECK(!gTuneOn, "and off is off");
    Sound_SetEnabled(1);
    End();
}

/* Three voices: a fourth sound takes the least important, never a higher one. */
static void Test_Voices(void)
{
    const long half = 0x00800080L;

    Start(3, 4, 4000L * 1024);
    CHECK_EQ(gChan[0].volume, half, "5 of 10");
    CHECK_EQ(gChan[2].volume, half, "on all three");
    CHECK_EQ(gPercent, 27, "the music lies under them");
    Sound_SetVolume(SND_VOLUME_MAX + 5);
    CHECK_EQ(Sound_Volume(), SND_VOLUME_MAX, "no more than all");
    CHECK_EQ(gChan[1].volume, 0x01000100L, "full");
    CHECK_EQ(gPercent, 55, "and still under them");
    Sound_SetVolume(-1);
    CHECK_EQ(Sound_Volume(), 0, "nor less than none");
    Sound_SetVolume(SND_VOLUME_DEFAULT);

    Sound_Post(SND_EXPLODE);            /* 5 */
    Sound_Post(SND_EXPLODE);
    CHECK_EQ(Plays(), 1, "twice at once is one");
    Sound_Post(SND_DEATH);              /* 7 */
    Sound_Post(SND_COUNTDOWN);          /* 6 */
    CHECK(gChan[0].plays == 1 && gChan[1].plays == 1 && gChan[2].plays == 1, "a voice each");
    Sound_Post(SND_MENU_MOVE);          /* 1 */
    CHECK_EQ(Plays(), 3, "a click cuts nothing off");
    Sound_Post(SND_COUNTDOWN);
    CHECK_EQ(Plays(), 3, "nor does the same again");
    Sound_Post(SND_ROUND_WIN);          /* 9 */
    CHECK_EQ(gChan[0].plays, 2, "the win takes the bang's place");
    Sound_Post(SND_SHIELD);             /* 7 */
    CHECK_EQ(gChan[2].plays, 2, "a shield the count's");
    gNow += 200;
    Sound_Post(SND_MENU_MOVE);
    CHECK_EQ(gChan[0].plays, 3, "all are free again");
    CHECK_EQ(Sound_IsEnabled(), 1, "it is on");
    End();
}

/* Each moment of the game has a piece of its own. */
static void Test_Music(void)
{
    static const short kPiece[] = {
        GK_SILENCE, MUSIC_TITLE, MUSIC_PLAY, MUSIC_SUDDEN, MUSIC_MATCH
    };
    short i;

    Start(3, 4, 4000L * 1024);
    for (i = MUS_MATCH; i >= MUS_NONE; i--) {
        Sound_Music(i);
        CHECK_EQ(gPiece, kPiece[i], "the piece of the moment");
    }
    Sound_Music(MUS_TITLE);
    gPiece = -9;
    Sound_Music(MUS_TITLE);
    Sound_Music(MUS_MATCH + 1);
    Sound_Music(-1);
    CHECK_EQ(gPiece, -9, "not begun again, nor what there is not");
    End();

    Start(3, 4, 400L * 1024);
    CHECK(!gTune, "nor where the sounds left too little memory");
    End();
}

/* Without Sound Manager 3: the Sound Driver, and the volume is the speaker's. */
static void Test_Driver(void)
{
    Start(2, 0, 4000L * 1024);
    CHECK_EQ(gLevel, 3, "half of what the Mac was set to");
    Sound_Post(SND_PLACE);
    CHECK(gBusy != NULL, "it plays");
    Sound_Suspend(1);
    Sound_Suspend(1);
    CHECK_EQ(gKills, 1, "told to stop when another program is in front");
    CHECK_EQ(gLevel, 6, "which hears the Mac's own level");
    Sound_Post(SND_PLACE);
    CHECK_EQ(gWrites, 1, "nothing is begun there");
    Sound_Suspend(0);
    CHECK_EQ(gLevel, 3, "ours again");
    Sound_SetVolume(0);
    CHECK_EQ(gLevel, 0, "none");
    Sound_SetVolume(SND_VOLUME_MAX);
    CHECK_EQ(gLevel, 6, "all there is");
    Sound_SetVolume(0);
    gLevel = 2;                         /* by the control panel */
    Sound_SetVolume(1);
    CHECK_EQ(gLevel, 1, "a little is heard, not nothing");
    Sound_SetVolume(SND_VOLUME_DEFAULT);
    gLevel = 2;
    gLevels = 0;
    Sound_Shutdown();
    CHECK_EQ(gLevels, 0, "what somebody else has set stays");
}

int main(void)
{
    int all;

    MakeResource();
    gHas22 = gHas11 = 1;
    Start(3, 4, 4000L * 1024);
    CHECK_EQ(gChannels, 3, "three for the effects");
    CHECK(gTune, "and the music");
    all = Use();
    CHECK(all >= SND_COUNT, "every sound is heard");
    End();

    Start(3, 0, 4000L * 1024);
    CHECK_EQ(gHeld, 0, "no channel: nothing is read in");
    CHECK_EQ(Use(), 0, "and nothing played");
    End();

    Start(3, 1, 4000L * 1024);          /* others have the rest */
    CHECK_EQ(Use(), SND_COUNT, "one channel plays them all, no title");
    End();

    gHas22 = 0;                         /* the other rate stands in */
    Start(3, 4, 4000L * 1024);
    CHECK(Use() >= SND_COUNT, "from the 11 kHz set");
    End();

    gHas11 = 0;
    Start(3, 4, 4000L * 1024);
    CHECK_EQ(Use(), 0, "no sounds in the file");
    End();

    gHas22 = gHas11 = gBroken = 1;
    Start(3, 4, 4000L * 1024);
    CHECK_EQ(gHeld, 0, "a sound cut short is given back");
    CHECK_EQ(Use(), 0, "and not played");
    End();
    gBroken = 0;

    Start(3, 4, 100L * 1024);           /* room for a few */
    CHECK(gHeld > 0 && gHeld < 8, "some were read");
    all = Use();
    CHECK(all > 0 && all < SND_COUNT, "those are heard, the rest left out");
    End();

    Start(3, 4, 10L * 1024);
    CHECK_EQ(Use(), 0, "no memory: silence");
    End();

    gHas22 = gHas11 = 0;
    Start(0, 0, 4000L * 1024);          /* System 6: the Sound Driver */
    Use();
    CHECK_EQ(gWrites, 0, "nothing for the driver");
    End();

    gHas11 = 1;                         /* and quit while one is heard */
    Start(0, 0, 4000L * 1024);
    Sound_Post(0);
    CHECK_EQ(gWrites, 1, "the driver plays it");
    CHECK(gHooks, "with our filler");
    End();
    gHas22 = 1;
    Test_Voices();
    Test_Away();
    Test_Music();
    Test_Driver();
    return TEST_RESULT();
}
