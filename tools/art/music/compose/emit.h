/* emit.h -- Scores as the studio wants them: to play now, and as C for a game. */
#ifndef EMIT_H
#define EMIT_H
#include "score.h"

void Band_Of(const Band *b, StudioBand *out);           /* points into b */
void Piece_Of(const Score *s, StudioPiece *out);        /* what it points to stays */
/* FOLDER/music.h and music.c. */
void Emit(const char *folder, const char *game, const StudioBand *b, const StudioPiece *piece, int pieces);

#endif
