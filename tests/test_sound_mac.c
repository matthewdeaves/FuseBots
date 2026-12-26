/* Sound on a Mac that lacks something: channels, sounds, memory or the Sound
 * Manager. The game then plays on, with what is left or in silence. */
#include "game.h"
#include "sound.h"
#include "test_util.h"
#include <string.h>

GameState gGame;

struct SndChannel { int open, plays; Ptr last; };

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
    if (id >= 1000 && id < 1090 ? !gHas22 : !gHas11) return NULL;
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
        c->last = (Ptr)what->param2;
        CHECK(c->last == gRes.b + 20, "the header of a sound that is here");
    }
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

/* The Sound Driver: busy with what it was given until it is told to stop,
 * which it does at the second time of asking. */
static ParmBlkPtr gBusy;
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

OSErr PBControlImmed(ParmBlkPtr p) { (void)p; return noErr; }
OSErr KillIO(short driver)
{
    CHECK_EQ(driver, -4, "the Sound Driver");
    if (gBusy != NULL && ++gKills == 2) {
        gBusy->ioParam.ioResult = -27;
        gBusy = NULL;
    }
    return noErr;
}
UInt8 LMGetSdVolume(void) { return 5; }

static void Start(int manager, int channels, long memory)
{
    memset(gChan, 0, sizeof(gChan));
    gManager = manager;
    gChannelsMost = channels;
    gFree = memory;
    gWrites = 0;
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
        Sound_Idle();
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
    CHECK_EQ(gHeld, 0, "every sound given back");
    CHECK(gBusy == NULL, "the driver has let go of our memory");
    CHECK(!gHooks, "and nothing of ours runs any more");
}

int main(void)
{
    int all;

    MakeResource();
    gHas22 = gHas11 = 1;
    Start(3, 4, 4000L * 1024);
    CHECK_EQ(gChannels, 4, "three effects and the title");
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

    /* the Mac's clock begins anew while the title is played: it is not begun
     * at every turn until then */
    Start(3, 4, 4000L * 1024);
    gNow = -1;
    Sound_Music(MUS_TITLE);
    all = Plays();
    Sound_Idle();
    CHECK_EQ(Plays(), all, "it goes on");
    gNow = 1000;
    Sound_Idle();
    CHECK_EQ(Plays(), all + 1, "and again at its end");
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
    Sound_Idle();
    CHECK_EQ(gWrites, 1, "the driver plays it");
    CHECK(gHooks, "with our filler");
    End();
    return TEST_RESULT();
}
