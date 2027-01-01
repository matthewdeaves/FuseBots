/*
 * shot.h -- The moments that are shown in pictures (shot.c).
 */
#ifndef SHOT_H
#define SHOT_H

/* What is said of the picture under this name (shot_sdl.c has the list, there
 * with BT_ before it), or NULL.  The machine's own file answers. */
const char *Shot_Word(const char *name);

int Shot_Number(const char *name, int fallback);
int Shot_Step(const char *screen, int frames);

/* The frame in place of Screens_Update and Screens_Draw.  0: no picture is
 * asked for, the game runs; *done once an SDL build has written it. */
int Shot_Frame(int *done);

#endif
