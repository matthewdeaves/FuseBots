/*
 * screen_game.c -- The field during a round, and the score / match screens
 * between rounds. Reads the game state (core.h); decides nothing.
 *
 * Every sprite is drawn every frame: the renderers restore whatever had one.
 * anim.c says which picture; nothing here keeps time.
 */
#include "screens.h"
#include "core.h"
#include "tilemap.h"
#include "renderer.h"
#include "artdefs.h"
#include "anim.h"
#include "input.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    short on, colour, pose, px, py;
} Sprite;

/* what the card on screen shows, to redraw it only when that changes */
typedef struct {
    short round, over, matchOver, referee, dance, trophy, iris;
    short score[MAX_PLAYERS], lift[MAX_PLAYERS];
} Card;

static unsigned char gBack[MAP_ROWS][MAP_COLS];
static Sprite gSprite[MAX_PLAYERS];
static short gTheme;
static int gFull;                /* redraw the whole field */
static int gCovered;             /* last frame had a banner or an iris */
static Card gCard;
static int gCardShown;

void Game_Init(void)
{
    gFull = TRUE;
    gCardShown = 0;
    gCovered = FALSE;
    Input_SetLocalPlayers(gC->nlocal);
}

void Game_Redraw(void)
{
    gFull = TRUE;
    gCardShown = 0;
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

static void SetSprite(int i)
{
    const Actor *a = &gC->a[i];
    Sprite *s = &gSprite[i];
    int pose = Anim_PlayerPose(gC, i);

    s->on = pose >= 0;
    if (!s->on) return;
    s->colour = a->colour;
    s->pose = (short)pose;
    s->px = Pixels(a->x);
    s->py = Pixels(a->y);
}

/* Dust lies under the players' feet, everything else flies above them. */
static void DrawEffects(int under)
{
    AnimFx fx;
    int i;

    for (i = 0; i < ANIM_FX_MAX; i++) {
        if (!Anim_Effect(i, &fx) || (fx.kind == ART_FX_DUST) != under)
            continue;
        Renderer_DrawEffect(Pixels(fx.x), Pixels(fx.y), fx.kind, fx.frame);
    }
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
        s->lift[0] = Pixels((short)Anim_HudLift(i, 0));
        s->lift[1] = Pixels((short)Anim_HudLift(i, 1));
        s->lift[2] = Pixels((short)Anim_HudLift(i, 2));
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
    /* the renderer works out what of it changed */
    Renderer_DrawHud(&h);
}

/* "READY" while the machines get together, the count, "GO!" as the round
 * starts. */
static void DrawBanner(int banner, short lift)
{
    static const char *const kText[] = { "", "READY", "GO!", "1", "2", "3" };

    if (banner == ANIM_BANNER_NONE) return;
    Renderer_DrawText((short)(gGame.playWidth / 2),
                      (short)((gGame.playHeight -
                               Renderer_LineHeight(UI_BIG)) / 2 -
                              Pixels(lift)),
                      kText[banner], UI_BIG, UI_CENTRE, UI_ACCENT);
}

/* Take the theme and map as they are now; restore what needs restoring. */
static void SyncField(void)
{
    int c, r;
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
}

static void MarkAll(void)
{
    int c, r;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++)
            Renderer_MarkDirty((short)c, (short)r);
    }
}

/* Everything that lies on the floor: power-ups, crumbling blocks, bombs,
 * then the flames over them. */
static void DrawThings(void)
{
    int c, r, i, p;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            p = Round_Powerup(c, r);
            if (p != PW_NONE)
                Renderer_DrawPowerup((short)c, (short)r, (short)(p - 1),
                                     (short)Anim_PowerFrame(c, r));
            if (gC->crumbleT[r][c])
                Renderer_DrawCrumble((short)c, (short)r,
                                     (short)Anim_CrumbleFrame(gC, c, r));
        }
    }
    for (i = 0; i < MAX_BOMBS; i++) {
        const CBomb *b = &gC->bombs[i];
        if (b->on)
            Renderer_DrawBombFrame(b->col, b->row, (short)Anim_BombFrame(b));
    }
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (gC->flameT[r][c])
                Renderer_DrawFlame((short)c, (short)r, gC->flamePiece[r][c],
                                   (short)Anim_FlameFrame(gC, c, r));
        }
    }
}

/* Back to front. */
static void DrawPlayers(void)
{
    int i, j, n = 0;
    int order[MAX_PLAYERS] = { 0 };

    for (i = 0; i < MAX_PLAYERS; i++) {
        SetSprite(i);
        if (!gSprite[i].on) continue;
        for (j = n; j > 0 && gSprite[order[j - 1]].py > gSprite[i].py; j--)
            order[j] = order[j - 1];
        order[j] = i;
        n++;
    }
    for (i = 0; i < n; i++) {
        const Sprite *s = &gSprite[order[i]];
        Renderer_DrawActor(s->colour, s->px, s->py, s->pose);
    }
}

static void DrawField(void)
{
    int covered, banner;
    short lift, dx, dy;

    SyncField();
    /* text or an iris lies over tiles: restore them all while it is there
     * and once more when it has gone */
    banner = Anim_Banner(&lift);
    covered = banner != ANIM_BANNER_NONE ||
              Screens_Iris() < RENDERER_IRIS_STEPS;
    if (gFull || covered || gCovered) MarkAll();
    gCovered = covered;

    Anim_Shake(&dx, &dy);
    Renderer_SetShake(Pixels(dx), Pixels(dy));
    Renderer_BeginFrame();
    Renderer_BeginSpriteDraw();
    DrawThings();
    DrawEffects(TRUE);
    DrawPlayers();
    DrawEffects(FALSE);
    Renderer_EndSpriteDraw();
    DrawBanner(banner, lift);
    UpdateHud();
    Screens_DrawIris();
    Renderer_EndFrame();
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

static void CardNow(Card *now)
{
    int over = gC->phase == PHASE_MATCH;
    int i;

    memset(now, 0, sizeof(*now));
    now->round = (short)gC->round;
    now->over = (short)over;
    now->matchOver = gC->matchOver;
    now->referee = (short)Session_IsReferee();
    now->dance = (short)Anim_DancePose();
    now->trophy = over ? (short)Anim_TrophyLift() : 0;
    now->iris = Screens_Iris();
    for (i = 0; i < MAX_PLAYERS; i++)
        now->score[i] = (short)Anim_Score(gC, i, &now->lift[i]);
}

/* How many play, and who the card calls the winner: of the round, or, once
 * the match is over, whoever alone has the most. */
static short CardWinner(int over, short *players)
{
    short i, n = 0, best = 0, leaders = 0, winner = gC->winner;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE) continue;
        n++;
        if (gC->scores[i] > best) {
            best = gC->scores[i];
            leaders = 1;
            if (over) winner = i;
        } else if (gC->scores[i] == best) {
            leaders++;
        }
    }
    *players = n;
    return (short)(over && (leaders != 1 || !best) ? WINNER_DRAW : winner);
}

static void CardTitle(int over, short winner)
{
    short w = gGame.winWidth, h = gGame.winHeight;
    short small = Renderer_LineHeight(UI_SMALL);
    char text[48], name[24];

    if (winner < MAX_PLAYERS) {
        SlotName(winner, name);
        sprintf(text, "%s wins%s", name, over ? " the match!" : "");
    } else {
        strcpy(text, over ? "The match is drawn" : "Draw");
    }
    Renderer_DrawPanelBox((short)(w / 8), (short)(h / 16),
                          (short)(w * 3 / 4),
                          (short)(Renderer_LineHeight(UI_BIG) + small +
                                  h / 26));
    Renderer_DrawText((short)(w / 2), (short)(h / 12), text, UI_BIG,
                      UI_CENTRE, UI_ACCENT);
    sprintf(text, "Round %d, best of %d", gC->matchRound, gC->mBestOf);
    Renderer_DrawText((short)(w / 2),
                      (short)(h / 12 + Renderer_LineHeight(UI_BIG)), text,
                      UI_SMALL, UI_CENTRE, UI_DIM);
}

/* A player's line of the table, from `row` down. */
static void CardRow(int i, short row, int winner, const Card *now)
{
    short w = gGame.winWidth, ts = gGame.tileSize;
    short room = (short)(ts * 3 / 2);       /* a character's height */
    short y = (short)(row + (room - Renderer_LineHeight(UI_NORMAL)) / 2);
    char name[24], score[8];

    SlotName(i, name);
    Renderer_DrawActor(gC->a[i].colour, (short)(w / 4 - ts * 5 / 4),
                       (short)(row + ts / 2),
                       winner == i ? now->dance
                                   : (short)ART_POSE_STAND(DIR_DOWN));
    Renderer_DrawText((short)(w / 4), y, name, UI_NORMAL, UI_LEFT,
                      (short)(UI_P0 + (gC->a[i].colour & 3)));
    sprintf(score, "%d", now->score[i]);
    Renderer_DrawText((short)(w * 3 / 4), (short)(y - Pixels(now->lift[i])),
                      score, UI_NORMAL, UI_RIGHT, UI_WHITE);
    if (winner == i && now->over)
        Renderer_DrawIcon((short)(w * 5 / 8),
                          (short)(row + (room - ts) / 2 -
                                  Pixels(now->trophy)),
                          ART_ICON_TROPHY);
}

/* The table of scores, and the winner large beside it: on both sides for the
 * match. */
static void CardTable(short players, short winner, const Card *now)
{
    short w = gGame.winWidth, h = gGame.winHeight, ts = gGame.tileSize;
    /* a row each, as tall as a character, so that none overlaps another */
    short line = (short)(ts * 3 / 2 + ts / 8);
    short top = (short)(h * 3 / 10);
    short row = top, i, bottom;

    Renderer_DrawPanelBox((short)(w / 6), (short)(top - ts / 8),
                          (short)(w * 2 / 3),
                          (short)(line * players + ts / 8));
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE) continue;
        CardRow(i, row, winner, now);
        row = (short)(row + line);
    }
    if (winner >= MAX_PLAYERS) return;
    bottom = (short)(top + line * players / 2 + ts * 3 / 2);
    Renderer_DrawActorBig(gC->a[winner].colour, (short)(w / 12), bottom,
                          now->dance, 3);
    if (now->over)
        Renderer_DrawActorBig(gC->a[winner].colour, (short)(w - w / 12),
                              bottom, now->dance, 3);
}

static void CardFooter(int over)
{
    short w = gGame.winWidth, h = gGame.winHeight;
    short small = Renderer_LineHeight(UI_SMALL);
    const char *next = "Next round in a moment";

    if (over) next = "Return: back to the lobby";
    else if (gC->matchOver) next = "";
    else if (Session_IsReferee()) next = "Return: next round";
    Renderer_DrawPanelBox((short)(w / 6), (short)(h - small * 13 / 4),
                          (short)(w * 2 / 3), (short)(small * 5 / 2));
    Renderer_DrawText((short)(w / 2), (short)(h - small * 3), next,
                      UI_SMALL, UI_CENTRE, UI_WHITE);
    Renderer_DrawText((short)(w / 2), (short)(h - small * 2),
                      "Esc: leave", UI_SMALL, UI_CENTRE, UI_DIM);
}

static void DrawCard(void)
{
    short players, winner;
    Card now;

    CardNow(&now);
    if (gCardShown && memcmp(&now, &gCard, sizeof(now)) == 0) return;
    gCard = now;
    gCardShown = 1;

    winner = CardWinner(now.over, &players);
    Renderer_SetShake(0, 0);
    Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_BACKDROP);
    CardTitle(now.over, winner);
    CardTable(players, winner, &now);
    CardFooter(now.over);
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}

void Game_Draw(void)
{
    /* the field stays up for the winner's pose, then the card */
    if (gC->phase == PHASE_MATCH ||
        (gC->phase == PHASE_SCORE &&
         gC->now - gC->phaseStart >= ROUND_SETTLE_TICKS)) {
        DrawCard();
        gFull = TRUE;
    } else if (gC->phase >= PHASE_WAIT) {
        gCardShown = 0;
        DrawField();
    }
}
