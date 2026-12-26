/*
 * spark.h -- Who is out still plays: its spark runs along the rim, and now and
 * then pushes a crate from there, which slides in until something stops it.
 *
 * The owner moves its spark, as it moved its robot; the referee says whether
 * a crate comes, and whether it lands: never on a robot, and marked for half a
 * second and more before.  It hurts nobody.
 */
#ifndef SPARK_H
#define SPARK_H

#include "coredefs.h"

/* the tiles of the border, clockwise from the top left corner */
#define RIM_CELLS       (2 * (MAP_COLS + MAP_ROWS) - 4)

#define SPARK_TICKS     8       /* from tile to tile */
#define SHOVE_FIRST     120     /* after going out, before the first crate */
#define SHOVE_WAIT      120     /* between crates; half once walls fall */
#define SHOVE_AGAIN     60      /* one that found no room: sooner */
#define SHOVE_MARK      45      /* marked this long on the referee's machine */
#define SHOVE_ASK_TICKS 30      /* no answer yet: ask again */

/* What SHOVE says of a crate. */
enum { SHOVE_ASK = 0, SHOVE_COMES, SHOVE_LANDS, SHOVE_LOST };

/* Does this slot have a spark? */
int  Spark_On(int slot);
/* The border tile at a place on the rim, 0 to RIM_CELLS - 1. */
void Spark_RimCell(int pos, short *col, short *row);
/* The nearest place on the rim to a tile. */
int  Spark_Nearest(int col, int row);
/* Is this tile inside the rim? */
int  Spark_Lands(int c, int r);
/* May a crate from somewhere on the rim come to rest on this tile? */
int  Spark_Reaches(int cell);

void Spark_Begin(int slot);         /* it is out: from where it stood */
/* A tick of a spark of this machine, or of another's. */
void Spark_Tick(int slot, short dt, int dx, int dy, int push);
void Spark_Follow(int slot, short dt);
/* The referee: a crate asked for, and those on their way. */
void Spark_RefShove(int slot, int cell);
void Spark_RefTick(short dt);
/* The referee's word on it. */
void Spark_Shove(int slot, int cell, int what);

#endif /* SPARK_H */
