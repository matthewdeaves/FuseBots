/*
 * text.c -- Bounded strings.  See text.h.
 */
#define _GNU_SOURCE             /* vsnprintf, where C89 is asked for */
#include "text.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

short gTextCut;

void Text_Put(char *to, size_t size, const char *from)
{
    size_t n = strlen(from);

    if (n >= size) {
        n = size - 1;
        gTextCut++;
    }
    memcpy(to, from, n);
    to[n] = '\0';
}

void Text_Add(char *to, size_t size, const char *from)
{
    size_t n = strlen(to);

    Text_Put(to + n, size - n, from);
}

void Text_Form(char *to, size_t size, const char *form, ...)
{
    va_list args;
    int n;

    va_start(args, form);
    n = vsnprintf(to, size, form, args);
    va_end(args);
    if (n < 0) to[0] = '\0';
    if (n < 0 || (size_t)n >= size) gTextCut++;
}
