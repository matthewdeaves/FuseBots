/*
 * sound_mac.c -- Sound Manager backend for sound.h. Stub until the sounds land.
 */
#include "sound.h"

static int gEnabled = 1;

void Sound_Init(void) { }
void Sound_Shutdown(void) { }
void Sound_Idle(void) { }
void Sound_Post(short id) { (void)id; }
void Sound_Music(short track) { (void)track; }
void Sound_SetEnabled(int on) { gEnabled = on; }
int  Sound_IsEnabled(void) { return gEnabled; }
