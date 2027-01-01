/* twins.h -- What twins_c.c has: each routine written for the 68000, in C. */
#ifndef TWINS_H
#define TWINS_H

#include "blit1.h"
#include "frameplan.h"
#include "sndres.h"

extern __typeof__(Blit1_DrawList) C_Blit1_DrawList;
extern __typeof__(Copy_Tiles) C_Copy_Tiles;
extern __typeof__(Show_Tiles) C_Show_Tiles;
/* a plan is one or the other's from its Reset on */
extern __typeof__(Plan_Reset) C_Plan_Reset;
extern __typeof__(Plan_Begin) C_Plan_Begin;
extern __typeof__(Plan_MarkArea) C_Plan_MarkArea;
extern __typeof__(Plan_Resolve) C_Plan_Resolve;
extern __typeof__(Plan_End) C_Plan_End;
extern __typeof__(SndRes_Tick) C_SndRes_Tick;

#endif
