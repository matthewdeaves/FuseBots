/*
 * shot.c -- The moments that are shown in pictures: a page, the lobby with
 * machines that are not there, a match pushed on to what is to be seen.  For
 * the SDL build (shot_sdl.c, where the words are listed) and a classic one
 * built with FUSEBOTS_SHOTS (shot_mac.c).  The screens draw as in the game.
 */
#include "shot.h"
#include "screens.h"
#include "renderer.h"
#include "app.h"
#include "core.h"
#include "evening.h"
#include "spark.h"
#include <gk_text.h>
#include <stdlib.h>
#include <string.h>

int Shot_Number(const char *name, int fallback)
{
    const char *v = Shot_Word(name);

    return v != NULL ? (int)strtol(v, NULL, 10) : fallback;
}

/* Machines that are not there, for the lobby and a match against them. */
static void Pretend(int count, int ready)
{
    static const char *const kName[3] = {
        "Bartholomew", "WWWWWWWWWWW", "FuseBots"
    };
    int i;

    for (i = 0; i < count && i < 3; i++) {
        Peer *p = &gC->peers[i];

        p->used = 1;
        gC->peerEnd = MAX_PEERS;
        p->ip = 0xC0000215UL + (unsigned long)i;   /* documentation range */
        p->lastHeard = p->lobbyAt = gC->now ? gC->now : 1;
        p->version = BT_PROTOCOL_VERSION;
        p->colour = (unsigned char)((gC->colour + 1 + i) & 3);
        p->nlocal = 1;
        p->ready = (unsigned char)ready;
        p->phase = PHASE_LOBBY;
        p->head = (unsigned char)i;
        gC->talk[i].word = (unsigned char)(3 + i);  /* and each says a word */
        gC->talk[i].at = p->lobbyAt;
        GkText_Copy(GK_FIELD(p->name), kName[i]);
    }
}

static int Is(const char *screen, const char *list)
{
    const char *at = strstr(list, screen);

    return at != NULL && at > list && at[-1] == ' ' && at[strlen(screen)] == ' ';
}

/* Choose what the lobby shows, or start the match behind it. */
static void SetUp(const char *screen)
{
    gC->rng = 0x5EED;       /* the same maps and bots every time */
    gC->nlocal = (unsigned char)(Shot_Number("LOCAL", 1) == 2 ? 2 : 1);
    gC->mapId = (unsigned char)Shot_Number("MAP", 0);
    Session_EnterLobby();
    gC->teams = (unsigned char)(Shot_Number("TEAMS", 0) == 1);
    Screens_TransitionTo(SCREEN_LOBBY);
    if (strcmp(screen, "lobby") == 0) {
        if (Shot_Number("PEERS", 0) == 0) gC->bots = (unsigned char)
            (Shot_Number("BOTS", 3));
        return;
    }
    if (strcmp(screen, "lost") == 0) {
        gC->bots = 0;
        gC->dropped = 1;
        Session_Changed();
        return;
    }
    if (Is(screen, " starting ready ")) {
        gC->ready = 1;
    } else {
        gC->bots = 3;
        gC->bestOf = (unsigned char)(strcmp(screen, "match") == 0 ? 1 : 3);
        gC->ready = 1;
        gC->autopilot = 1;
    }
    Session_Changed();
}

/* Push the match on to the moment to be shown. */
static void Stage(const char *screen, int frame, int frames)
{
    static int done = 0;

    if (done || gC->phase != PHASE_PLAY) return;
    if (strcmp(screen, "end") == 0) {
        if (frame < frames) return;
        Session_EndRound(0);
    } else if (strcmp(screen, "rim") == 0) {
        if (frame < 2) return;
        gC->a[2].kind = gC->a[3].kind = KIND_HUMAN;    /* bots have none */
        Round_Kill(2);
        Round_Kill(3);
        Spark_Begin(2);
        Spark_Begin(3);
        gC->shove[2].cell = 5 * MAP_COLS + 3;
        gC->shove[2].mark = SCORE_TICKS;
    } else if (Is(screen, " score match draw loss ")) {
        /* how the others went, for the card's lines */
        static const unsigned char kWon[MAX_PLAYERS] = { 1, 3, 0, 2 };

        Evening_Set(kWon, App_Hour());
        gC->by[0] = gC->chain[0] = 1;
        gC->by[1] = gC->chain[1] = 0;
        gC->by[2] = gC->chain[2] = CAUGHT_WALL;
        gC->by[3] = gC->chain[3] = 3;
        Session_EndRound(strcmp(screen, "draw") == 0 ? WINNER_DRAW
                         : strcmp(screen, "loss") == 0 ? 1 : 0);
        gC->phaseStart = gC->now - ROUND_SETTLE_TICKS;
        if (strcmp(screen, "match") == 0) {     /* the round's card is read */
            gC->phaseStart = gC->now - SCORE_TICKS;
            gC->seenAt = gC->now - READ_TICKS;
        }
    } else if (strcmp(screen, "sudden") == 0) {
        static const unsigned char kAt[MAX_PLAYERS][2] = {
            { 5, 5 }, { 9, 5 }, { 5, 7 }, { 9, 7 }
        };
        int i;

        /* out of the way of the ring that has already closed */
        for (i = 0; i < MAX_PLAYERS; i++) {
            gC->map.tiles[kAt[i][1]][kAt[i][0]] = TILE_FLOOR;
            gC->tileSeq++;
            gC->a[i].x = gC->a[i].tx = (short)(kAt[i][0] * UNIT);
            gC->a[i].y = gC->a[i].ty = (short)(kAt[i][1] * UNIT);
        }
        gC->playStart = gC->now - SUDDEN_DEATH_TICKS;
        Round_SetClosed(40);
    }
    done = 1;
}

/* Hand out the newer power-ups once the round is on, and break a shield. */
static void StageShield(const char *screen, int frame)
{
    static int given = 0;
    int i;

    if (strcmp(screen, "shields") != 0 || gC->phase != PHASE_PLAY) return;
    if (!given) {
        given = 1;
        for (i = 0; i < MAX_PLAYERS; i++)
            gC->a[i].shields = (unsigned char)(gC->a[i].broken + 1);
        gC->a[0].pierce = 1;
    }
    if (frame == 4) Round_ShieldBroke(3, gC->a[3].broken + 1, 1);
    if (frame == 20) Round_ShieldBroke(0, gC->a[0].broken + 1, 1);
}

/* Whether a crate was here with something in it, now open. */
static int OpenCrate(int col, int row)
{
    if (!Round_Destroy(col, row)) return 0;
    gC->crumbleT[row][col] = 0;
    if (Round_Powerup(col, row) == PW_NONE) return 0;
    Renderer_RequestRebuildBackground();
    return 1;
}

static int BurnPickup(int col, int row)
{
    if (gC->map.tiles[row][col] == TILE_WALL ||
        Round_Powerup(col, row) == PW_NONE) return 0;
    gC->flameT[row][col] = FLAME_TICKS;
    gC->lit |= (unsigned short)(1 << row);
    Round_Burn(col, row);
    return 1;
}

/* Four pickups a blast destroys: opened up, then burnt with flame on them. */
static void StageBurn(const char *screen, int frame)
{
    int col, row, n = 0;

    if (strcmp(screen, "burn") != 0 || gC->phase != PHASE_PLAY) return;
    if (frame != 2 && frame != 10) return;
    for (row = 5; row < MAP_ROWS - 1; row++)
        for (col = 3; col < MAP_COLS - 1 && n < 4; col += 2)
            n += frame == 2 ? OpenCrate(col, row) : BurnPickup(col, row);
}

/* A match that has yet to start: draw it, but do not count the frame. */
static int Waiting(const char *screen)
{
    return gC->ready && gC->phase < PHASE_PLAY &&
           !Is(screen, " starting ready lobby ") &&
           !(strcmp(screen, "count") == 0 && Session_Countdown());
}

/* The fullest the field gets: all shielded, a bomb laid every sixth frame. */
static void StageBusy(const char *screen, int frame)
{
    static int cell = 0;
    int i, id;

    if (strcmp(screen, "busy") != 0 || gC->phase != PHASE_PLAY) return;
    for (i = 0; i < MAX_PLAYERS; i++)
        if (gC->a[i].alive)
            gC->a[i].shields = (unsigned char)(gC->a[i].broken + 1);
    if (frame % 6 != 0) return;
    for (id = 0; id < MAX_BOMBS && gC->bombs[id].on; id++) {}
    for (i = 0; id < MAX_BOMBS && i < MAP_COLS * MAP_ROWS; i++) {
        cell = (cell + 47) % (MAP_COLS * MAP_ROWS);
        if (gC->map.tiles[cell / MAP_COLS][cell % MAP_COLS] != TILE_FLOOR ||
            gC->bombGrid[cell / MAP_COLS][cell % MAP_COLS]) continue;
        Round_AddBomb(id, cell % MAP_COLS, cell / MAP_COLS, 6, 1);
        return;
    }
}

/* A card stays until its picture is taken: an SE draws it in a fifth of the
 * time a Mac II needs, and both are to show the same moment of it. */
static void StayOnCard(const char *screen, int frame, int frames)
{
    if (frame >= frames || !Is(screen, " score match draw loss ")) return;
    if (gC->phase == PHASE_SCORE && !gC->matchOver && Game_CardUp())
        gC->phaseStart = gC->now - ROUND_SETTLE_TICKS;
    else if (gC->phase == PHASE_MATCH)
        gC->phaseStart = gC->now;
}

/* A step of the game towards the moment: the frame it is in, from 1; 0 while
 * the round has yet to start. */
int Shot_Step(const char *screen, int frames)
{
    static int frame = 0;
    static int entered = 0;

    if (entered)
        Pretend(Shot_Number("PEERS", strcmp(screen, "ready") == 0 ? 1 : 0),
                Is(screen, " starting ready "));
    Screens_Update();
    if (!entered && gGame.currentScreen == SCREEN_MENU) {
        entered = 1;
        if (Is(screen, " help keys "))
            Menu_OpenPage(strcmp(screen, "keys") == 0);
        else if (strcmp(screen, "menu") != 0) SetUp(screen);
    }
    if (!entered || Waiting(screen)) return 0;
    Stage(screen, frame, frames);
    StageShield(screen, frame);
    StageBurn(screen, frame);
    StageBusy(screen, frame);
    StayOnCard(screen, frame, frames);
    return ++frame;
}
