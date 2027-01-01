/* long32.h -- Included before all else: a long of 32 bits, as every Mac has
 * it, so that a host test sees the clock run over. The standard headers must
 * come first. */
#include <ctype.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define long int
