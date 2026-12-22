/*
 * input.h -- Keyboard polling via GetKeys()
 *
 * Source: Black Art of Macintosh Game Programming (1996) Ch. 4,
 *         Mac Game Programming (2002) Ch. 7.
 */

#ifndef INPUT_H
#define INPUT_H

void Input_Init(void);
void Input_Poll(void);
void Input_ConsumeFrame(void);
void Input_KeyDown(unsigned char keyCode);    /* classic: from the event queue */
int  Input_IsKeyDown(unsigned char keyCode);
int  Input_WasKeyPressed(unsigned char keyCode);

/*
 * What one local human wants this frame. localIdx 0 is the main player
 * (arrows + Space; with one local human WASD works too), 1 is the second
 * (WASD + Tab). Backends may also map gamepads. bomb is an edge: TRUE once per
 * press, consumed by Input_ConsumeFrame. dx/dy: -1, 0 or 1, never both set.
void Input_KeyDown(unsigned char keyCode);    /* classic: from the event queue */
 */
typedef struct {
    short dx;
    short dy;
    int   bomb;
} InputIntent;

void Input_SetLocalPlayers(short count);    /* 1 or 2 */
void Input_GetIntent(short localIdx, InputIntent *out);

#endif /* INPUT_H */
