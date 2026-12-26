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
#else
typedef unsigned int KeyMap[4];     /* 128 bits */

void GetKeys(KeyMap keys);
#endif
unsigned long TickCount(void);

#endif
