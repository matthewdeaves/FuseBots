/*
 * screen_game.c -- The field during a round, and the score / match screens
 * between rounds. Reads the game state (core.h); decides nothing.
 *
 * Dirty tiles: every frame each cell gets a signature of everything drawn on
 * it (an actor also covers the row above its feet). A cell whose signature
 * changed is marked dirty, and whatever touches a dirty cell is drawn again.
 */
#include "screens.h"
#include "core.h"
#include "tilemap.h"
#include "renderer.h"
#include "artdefs.h"
#include "input.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    short on, colour, pose, px, py;
    short c0, c1, r0, r1;        /* cells covered */
} Sprite;

static unsigned short gSig[MAP_ROWS][MAP_COLS], gOldSig[MAP_ROWS][MAP_COLS];
static unsigned char gDirtyCell[MAP_ROWS][MAP_COLS];
static unsigned char gBack[MAP_ROWS][MAP_COLS];
static Sprite gSprite[MAX_PLAYERS];
static HudState gHud;
static short gTheme;
static int gFull;                /* redraw the whole field */
static long gCardShown;          /* signature of the score card on screen */

void Game_Init(void)
{
    gFull = TRUE;
    gCardShown = -1;
    memset(&gHud, 0, sizeof(gHud));
    Input_SetLocalPlayers(gC->nlocal);
}

void Game_Update(void)
{
    short i;
    InputIntent in;

    if (Input_WasKeyPressed(KEY_ESCAPE)) {
        Session_LeaveMatch();
        return;
    }
    if (Input_WasKeyPressed(KEY_RETURN)) Session_Continue();
    for (i = 0; i < 2; i++) {
        gC->inDx[i] = 0;
        gC->inDy[i] = 0;
        gC->inBomb[i] = 0;
        if (i >= gC->nlocal) continue;
        Input_GetIntent(i, &in);
        gC->inDx[i] = (signed char)in.dx;
        gC->inDy[i] = (signed char)in.dy;
        gC->inBomb[i] = (unsigned char)(in.bomb != 0);
    }
}

/* ---- The field ---- */

static short Pixels(short units)
{
    return (short)((long)units * gGame.tileSize / UNIT);
}

static short BombFrame(const CBomb *b)
{
    static const short kPulse[4] = { 0, 1, 2, 1 };

    /* the last second ends on the lit frame */
    if (b->fuse < 30) return 3;
    return kPulse[(b->fuse / (b->fuse < 60 ? 5 : 12)) & 3];
}

static short FlameFrame(int c, int r)
{
    short f = (short)((FLAME_TICKS - gC->flameT[r][c]) * ART_FLAME_FRAMES /
                      FLAME_TICKS);

    return f >= ART_FLAME_FRAMES ? ART_FLAME_FRAMES - 1 : f;
}

static short CrumbleFrame(int c, int r)
{
    short f = (short)((CRUMBLE_TICKS - gC->crumbleT[r][c]) *
                      ART_CRUMBLE_FRAMES / CRUMBLE_TICKS);

    return f >= ART_CRUMBLE_FRAMES ? ART_CRUMBLE_FRAMES - 1 : f;
}

static short PowerFrame(void)
{
    return (short)((gC->now / 20) & 1);
}

static void SetSprite(int i)
{
    static const short kStep[4] = { 0, 1, 0, 2 };
    const Actor *a = &gC->a[i];
    Sprite *s = &gSprite[i];

    s->on = 0;
    if (a->kind == KIND_NONE || a->left || (!a->alive && a->deathT == 0))
        return;
    s->on = 1;
    s->colour = a->colour;
    if (!a->alive) {
        s->pose = (short)(ART_POSE_DEATH +
                          (DEATH_TICKS - a->deathT) * ART_DEATH_FRAMES /
                          DEATH_TICKS);
        if (s->pose >= ART_POSE_DEATH + ART_DEATH_FRAMES)
            s->pose = ART_POSE_DEATH + ART_DEATH_FRAMES - 1;
    } else if (gC->phase >= PHASE_SCORE && gC->winner == i) {
        s->pose = (short)(ART_POSE_WIN + ((gC->now / 12) & 1));
    } else {
        s->pose = (short)ART_POSE_WALK(a->facing,
                                       a->moving ? kStep[(a->animT / 6) & 3]
                                                 : 0);
    }
    s->px = Pixels(a->x);
    s->py = Pixels(a->y);
    s->c0 = (short)(a->x / UNIT);
    s->c1 = (short)((a->x + UNIT - 1) / UNIT);
    /* the sprite is one and a half tiles tall */
    s->r0 = (short)(a->y < UNIT / 2 ? 0 : (a->y - UNIT / 2) / UNIT);
    s->r1 = (short)((a->y + UNIT - 1) / UNIT);
    if (s->c1 >= MAP_COLS) s->c1 = MAP_COLS - 1;
    if (s->r1 >= MAP_ROWS) s->r1 = MAP_ROWS - 1;
}

static void Mix(int c, int r, unsigned short v)
{
    gSig[r][c] = (unsigned short)(gSig[r][c] * 31 + v);
}

static void Signatures(void)
{
    int c, r, i, p;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            unsigned short v = 0;
            if (gC->flameT[r][c])
                v = (unsigned short)(0x100 | (gC->flamePiece[r][c] << 4) |
                                     FlameFrame(c, r));
            if (gC->crumbleT[r][c])
                v ^= (unsigned short)(0x200 | (CrumbleFrame(c, r) << 10));
            p = Round_Powerup(c, r);
            if (p != PW_NONE)
                v ^= (unsigned short)(0x1000 | (p << 13) | PowerFrame());
            gSig[r][c] = v;
        }
    }
    for (i = 0; i < MAX_BOMBS; i++) {
        const CBomb *b = &gC->bombs[i];
        if (b->on) Mix(b->col, b->row, (unsigned short)(0x40 + BombFrame(b)));
    }
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Sprite *s = &gSprite[i];
        SetSprite(i);
        if (!s->on) continue;
        for (r = s->r0; r <= s->r1; r++) {
            for (c = s->c0; c <= s->c1; c++) {
                Mix(c, r, (unsigned short)(s->px * 67 + s->py));
                Mix(c, r, (unsigned short)(s->pose * 8 + s->colour + 1));
            }
        }
    }
}

static int Touches(const Sprite *s)
{
    int c, r;

    for (r = s->r0; r <= s->r1; r++) {
        for (c = s->c0; c <= s->c1; c++) {
            if (gDirtyCell[r][c]) return 1;
        }
    }
    return 0;
}

static void UpdateHud(void)
{
    HudState h;
    long left;
    int i;

    memset(&h, 0, sizeof(h));
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        HudSlot *s = &h.slot[i];
        if (a->kind == KIND_NONE) continue;
        s->active = 1;
        s->alive = a->alive;
        s->colour = a->colour;
        s->isBot = a->kind == KIND_BOT;
        s->score = gC->scores[i];
        s->bombs = a->bombsMax;
        s->range = a->range;
        s->speed = a->speed;
        if (a->kind == KIND_BOT) strcpy(s->name, "CPU");
        else if (a->ip == gC->myIp)
            strcpy(s->name, a->localIdx ? "You 2" : "You");
        else sprintf(s->name, "Player %d", i + 1);
    }
    h.round = gC->matchRound;
    h.bestOf = gC->mBestOf;
    left = gC->phase == PHASE_PLAY
               ? SUDDEN_DEATH_TICKS - (gC->now - gC->playStart)
               : SUDDEN_DEATH_TICKS;
    h.secondsLeft = (short)(left > 0 && !gC->closed ? (left + 59) / 60 : -1);
    if (gFull || memcmp(&h, &gHud, sizeof(h)) != 0) {
        gHud = h;
        Renderer_DrawHud(&gHud);
    }
}

static void DrawField(WindowPtr window)
{
    int c, r, i, j, p, order[MAX_PLAYERS], n = 0;
    short theme = Map_Theme(gC->mMap);

    if (theme != gTheme || gFull) {
        gTheme = theme;
        Renderer_SetTheme(theme);
        gFull = TRUE;
    }
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (gBack[r][c] != gC->map.tiles[r][c]) gFull = TRUE;
            gBack[r][c] = gC->map.tiles[r][c];
        }
    }
    if (gFull) Renderer_RequestRebuildBackground();

    Signatures();
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            gDirtyCell[r][c] = (unsigned char)
                (gFull || gSig[r][c] != gOldSig[r][c]);
            gOldSig[r][c] = gSig[r][c];
            if (gDirtyCell[r][c]) Renderer_MarkDirty((short)c, (short)r);
        }
    }

    Renderer_BeginFrame();
    Renderer_BeginSpriteDraw();
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (!gDirtyCell[r][c]) continue;
            p = Round_Powerup(c, r);
            if (p != PW_NONE)
                Renderer_DrawPowerup((short)c, (short)r, (short)(p - 1),
                                     PowerFrame());
            if (gC->crumbleT[r][c])
                Renderer_DrawCrumble((short)c, (short)r, CrumbleFrame(c, r));
        }
    }
    for (i = 0; i < MAX_BOMBS; i++) {
        const CBomb *b = &gC->bombs[i];
        if (b->on && gDirtyCell[b->row][b->col])
            Renderer_DrawBombFrame(b->col, b->row, BombFrame(b));
    }
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (gC->flameT[r][c] && gDirtyCell[r][c])
                Renderer_DrawFlame((short)c, (short)r, gC->flamePiece[r][c],
                                   FlameFrame(c, r));
        }
    }
    /* back to front */
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (!gSprite[i].on || !Touches(&gSprite[i])) continue;
        for (j = n; j > 0 && gSprite[order[j - 1]].py > gSprite[i].py; j--)
            order[j] = order[j - 1];
        order[j] = i;
        n++;
    }
    for (i = 0; i < n; i++) {
        const Sprite *s = &gSprite[order[i]];
        Renderer_DrawActor(s->colour, s->px, s->py, s->pose);
    }
    Renderer_EndSpriteDraw();
    UpdateHud();
    Renderer_EndFrame(window);
    gFull = FALSE;
}

/* ---- Score and match-over cards ---- */

static const char *const kColour[4] = { "White", "Red", "Blue", "Yellow" };

static void SlotName(int i, char *out)
{
    const Actor *a = &gC->a[i];

    sprintf(out, "%s%s", kColour[a->colour & 3],
            a->kind == KIND_BOT ? " (CPU)" :
            a->ip != gC->myIp ? "" : a->localIdx ? " (you 2)" : " (you)");
}

static void DrawCard(WindowPtr window)
{
    int over = gC->phase == PHASE_MATCH;
    short w = gGame.winWidth, h = gGame.winHeight;
    short line = (short)(Renderer_LineHeight(UI_NORMAL) + h / 52);
    short y, i, best = 0, leaders = 0, winner;
    char text[48], name[24], score[8];
    long sig;

    sig = ((long)gC->round << 8) + over * 4 + gC->matchOver * 2 +
          Session_IsReferee() + gC->scores[0] * 16 + gC->scores[1] * 32 +
          gC->scores[2] * 64 + gC->scores[3] * 128;
    if (sig == gCardShown) return;
    gCardShown = sig;

    winner = gC->winner;
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE) continue;
        if (gC->scores[i] > best) {
            best = gC->scores[i];
            leaders = 1;
            if (over) winner = i;
        } else if (gC->scores[i] == best) {
            leaders++;
        }
    }
    if (over && (leaders != 1 || !best)) winner = WINNER_DRAW;

    Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_BACKDROP);
    if (winner < MAX_PLAYERS) {
        SlotName(winner, name);
        sprintf(text, "%s wins%s", name, over ? " the match!" : "");
    } else {
        strcpy(text, over ? "The match is drawn" : "Draw");
    }
    Renderer_DrawText((short)(w / 2), (short)(h / 12), text, UI_BIG,
                      UI_CENTRE, UI_ACCENT);
    sprintf(text, "Round %d, best of %d", gC->matchRound, gC->mBestOf);
    Renderer_DrawText((short)(w / 2),
                      (short)(h / 12 + Renderer_LineHeight(UI_BIG)), text,
                      UI_SMALL, UI_CENTRE, UI_DIM);
    Renderer_DrawPanelBox((short)(w / 6), (short)(h / 3 - h / 40),
                          (short)(w * 2 / 3), (short)(line * 4 + h / 30));
    y = (short)(h / 3);
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE) continue;
        SlotName(i, name);
        Renderer_DrawText((short)(w / 4), y, name, UI_NORMAL, UI_LEFT,
                          (short)(UI_P0 + (gC->a[i].colour & 3)));
        sprintf(score, "%d", gC->scores[i]);
        Renderer_DrawText((short)(w * 3 / 4), y, score, UI_NORMAL, UI_RIGHT,
                          UI_WHITE);
        if (winner == i && over)
            Renderer_DrawIcon((short)(w / 4 - gGame.tileSize * 3 / 2), y,
                              ART_ICON_TROPHY);
        y = (short)(y + line);
    }
    Renderer_DrawText((short)(w / 2),
                      (short)(h - Renderer_LineHeight(UI_SMALL) * 3),
                      over ? "Return: back to the lobby" :
                      gC->matchOver ? "" :
                      Session_IsReferee() ? "Return: next round"
                                          : "Next round in a moment",
                      UI_SMALL, UI_CENTRE, UI_WHITE);
    Renderer_DrawText((short)(w / 2),
                      (short)(h - Renderer_LineHeight(UI_SMALL) * 2),
                      "Esc: leave", UI_SMALL, UI_CENTRE, UI_DIM);
    Renderer_EndScreenDraw(window);
}

void Game_Draw(WindowPtr window)
{
    /* the field stays up for the winner's pose, then the card */
    if (gC->phase == PHASE_MATCH ||
        (gC->phase == PHASE_SCORE &&
         gC->now - gC->phaseStart >= ROUND_SETTLE_TICKS)) {
        DrawCard(window);
        gFull = TRUE;
    } else if (gC->phase >= PHASE_WAIT) {
        gCardShown = -1;
        DrawField(window);
    }
}
