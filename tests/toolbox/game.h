/* Stands in for include/game.h where a test compiles a classic file as it is:
 * the few Toolbox names it uses, which the test then supplies. */
#ifndef TOOLBOX_GAME_H
#define TOOLBOX_GAME_H

#include "coredefs.h"
#include "app.h"
#ifdef TOOLBOX_SOUND
#include "toolbox.h"                /* GameKit's pretended Toolbox */

/* what sound_mac.c uses beyond it; long here has more bits than on a Mac */
#define fsAtMark 0
#define gestaltSystemVersion 'sysv'
typedef struct {
    struct {
        void *ioCompletion;
        volatile short ioResult;
        short ioRefNum;
        Ptr ioBuffer;
        long ioReqCount;
        short ioPosMode;
        long ioPosOffset;
    } ioParam;
    struct { short ioCRefNum, csCode, csParam[11]; } cntrlParam;
} DriverRequest;
typedef DriverRequest *ParmBlkPtr;
#define ParamBlockRec DriverRequest
#define PBWriteAsync  DriverWrite
OSErr DriverWrite(ParmBlkPtr p);
void HookFill(void);
void UnhookFill(void);
#define HookFill    HookFill
OSErr PBControlImmed(ParmBlkPtr p);
long Mac_Version(OSType what);
UInt8 LMGetSdVolume(void);
long FreeMem(void);
#elif defined(TOOLBOX_MAIN)
#include "toolbox.h"

/* what main.c uses beyond it; its strings begin with a p for their length */
#define windowKind portBits.rowBytes    /* the pretended window has none */
#define randSeed   screenBits.rowBytes  /* nor QuickDraw a seed */
#define rMenuApple 128
#define rMenuFile  129
#define LOW_HEAP_WARNING_BYTES 262144L
#define HEAP_CHECK_INTERVAL_TICKS 1800
enum { ok = 1, plainDBox = 2, srcOr = 1, srcBic = 3, watchCursor = 4 };
enum { smScriptKeys = 1, smKeyScript = 2 };
typedef WindowPtr DialogPtr;
typedef Boolean (*ModalFilterUPP)(DialogPtr box, EventRecord *event, short *item);
typedef const Cursor **CursHandle;
ModalFilterUPP NewModalFilterUPP(ModalFilterUPP f);
void DisposeModalFilterUPP(ModalFilterUPP f);
short NoteAlert(short id, ModalFilterUPP f);
Ptr  ApplicationZone(void);
void PurgeSpace(long *total, long *contig);
void SysBeep(short ticks);
MenuHandle NewMenu(short id, ConstStr255Param title);
void AppendMenu(MenuHandle m, ConstStr255Param items);
CursHandle GetCursor(short id);
void TextFont(short font);
void TextSize(short size);
void TextMode(short mode);
short StringWidth(ConstStr255Param s);
void MoveTo(short h, short v);
void DrawString(ConstStr255Param s);
void GetDateTime(unsigned long *secs);
long GetScriptManagerVariable(short what);
long GetScriptVariable(short script, short what);
long KeyTranslate(const void *layout, unsigned short code, unsigned long *state);
void LoadResource(Handle h);
OSErr FSOpen(ConstStr255Param name, short volume, short *f);
OSErr FSDelete(ConstStr255Param name, short volume);
long Mac_Version(OSType what);
#else
typedef unsigned int KeyMap[4];     /* 128 bits */

void GetKeys(KeyMap keys);
#endif
unsigned long TickCount(void);

#endif
