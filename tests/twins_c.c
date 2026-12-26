/* twins_c.c -- The C beside the assembler, under names of its own, for
 * test_twins.c and cycles.c. */
#undef __mc68000__
#define Blit1_Pack      C_Blit1_Pack
#define Blit1_DrawList  C_Blit1_DrawList
#define Copy_Tile       C_Copy_Tile
#define Copy_Tiles      C_Copy_Tiles
#define Show_Tiles      C_Show_Tiles
#define Iris_Half       C_Iris_Half
#define Dirty_NextRun   C_Dirty_NextRun
#define Dirty_TakeBlock C_Dirty_TakeBlock
#define Clip_Cell       C_Clip_Cell
#define Band_Sum        C_Band_Sum
#define Blit1_Part      C_Blit1_Part
#define Blit1_Repeat    C_Blit1_Repeat
#define Plan_Reset      C_Plan_Reset
#define Plan_MarkArea   C_Plan_MarkArea
#define Plan_Cover      C_Plan_Cover
#define Plan_Begin      C_Plan_Begin
#define Plan_Resolve    C_Plan_Resolve
#define Plan_Sprites    C_Plan_Sprites
#define Plan_End        C_Plan_End
#define SndRes_Header   C_SndRes_Header
#define SndRes_Ticks    C_SndRes_Ticks
#define SndRes_Stretch  C_SndRes_Stretch
#define SndRes_Tick     C_SndRes_Tick
#include "../src/blit1.c"
#include "../src/frameplan.c"
#include "../src/sndres.c"
