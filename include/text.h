/*
 * text.h -- Words into a buffer of fixed size, never past its end: what does
 * not fit is left out.  Nothing else in the game copies or puts together
 * strings (the test no_bare_copies looks).  The buffer comes as ROOM(array).
 */
#ifndef TEXT_H
#define TEXT_H

#include <stddef.h>

#ifdef __GNUC__
#define TEXT_FORM __attribute__((format(printf, 3, 4)))
#else
#define TEXT_FORM
#endif

/* An array and its size, two arguments in one; never a pointer. */
#define ROOM(array) (array), sizeof(array)

void Text_Put(char *to, size_t size, const char *from);
void Text_Add(char *to, size_t size, const char *from);
void Text_Form(char *to, size_t size, const char *form, ...) TEXT_FORM;

/* How often something was left out since the start: the tests ask for 0. */
extern short gTextCut;

#endif /* TEXT_H */
