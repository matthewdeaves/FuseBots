/* Made by compose from the game's scores. Do not edit. */
#ifndef FUSEBOTS_MUSIC_H
#define FUSEBOTS_MUSIC_H
#include "studio.h"

enum {
    MUSIC_CHAIN,
    MUSIC_CHEER,
    MUSIC_DRAW,
    MUSIC_DRAWCARD,
    MUSIC_GAIN,
    MUSIC_GO,
    MUSIC_HURRY,
    MUSIC_LOBBY,
    MUSIC_LOSE,
    MUSIC_MATCH,
    MUSIC_OUT,
    MUSIC_PLAY,
    MUSIC_STUMBLE,
    MUSIC_SUDDEN,
    MUSIC_TITLE,
    MUSIC_WIN,
    MUSIC_WINCARD,
    MUSIC_PIECES
};

extern const StudioBand kBand;
extern const StudioPiece kPiece[MUSIC_PIECES];

#endif
