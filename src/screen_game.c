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
#include "sound.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    short on, colour, pose, px, py;
} Sprite;

/* what the card on screen shows, to redraw it only when that changes */
typedef struct {
    short round, over, matchOver, referee, trophy, iris, confetti, muted;
    short watching, seatFree, asked;
    short score[MAX_PLAYERS], lift[MAX_PLAYERS];
    short pose[MAX_PLAYERS], left[MAX_PLAYERS];
} Card;

/* a cell of the floor with something to draw in it */
typedef struct {
    unsigned char c, r, power;   /* PW_*, PW_NONE if it only crumbles */
} FloorCell;

/* What the floor list was made from: it is made again when this changes. */
typedef struct {
    unsigned long seed;
    long round;
    unsigned char taken[MASK_BYTES];
} FloorKey;

static unsigned short gTileSeq;  /* gC->tileSeq the field was drawn from */
static FloorCell gFloor[MAP_ROWS * MAP_COLS];
static short gFloorCount;
static FloorKey gFloorKey;
static Sprite gSprite[MAX_PLAYERS];
static short gTheme;
static int gFull;                /* redraw the whole field */
static Card gCard;
static int gCardShown;
static short gClock;             /* on the panel; held once play is over */
#define PIECES_MAX 30          /* confetti pieces tracked for redrawing */

#define ASK_TICKS 180           /* how long a second Esc will do */
enum { HIT_GO_ON = 1, HIT_LEAVE };

static long gAskedUntil;        /* 0: not asked */

static int Asked(void)
{
    if (gAskedUntil && gC->now - gAskedUntil >= 0) gAskedUntil = 0;
    return gAskedUntil != 0;
}

/* Leaving a match one is playing gives it up, so it is asked twice.  A
 * watcher and a finished match lose nothing. */
static void Leave(void)
{
    if (!gC->watching && !gC->matchOver && !Asked()) {
        gAskedUntil = gC->now + ASK_TICKS;
        Sound_Post(SND_MENU_MOVE);
        return;
    }
    gAskedUntil = 0;
    Session_LeaveMatch();
}

int Game_CardUp(void)
{
    return gC->phase == PHASE_MATCH ||
           (gC->phase == PHASE_SCORE &&
            gC->now - gC->phaseStart >= ROUND_SETTLE_TICKS);
}

/* On the card, the footer's two lines; during play, the panel stands for
 * Esc.  Returns 1 if the match is to be left or the click was that. */
static int Clicks(void)
{
    short x, y, part, hit;

    if (!Game_CardUp()) {
        if (!Screens_ClickAt(&x, &y) || x < gGame.playWidth) return 0;
        Leave();
        return 1;
    }
    hit = Screens_Clicked(&part);
    if (hit == HIT_GO_ON) Session_Continue();
    if (hit == HIT_LEAVE) Leave();
    return hit == HIT_LEAVE;
}

void Game_Init(void)
{
    gAskedUntil = 0;
    gFull = TRUE;
    gCardShown = 0;
    gClock = (SUDDEN_DEATH_TICKS + 59) / 60;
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
        Leave();
        return;
    }
    if (gScreensClicked && Clicks()) return;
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

/* The item blinks over the flames that destroy it, then only pieces fly. */
static void DrawBurn(const AnimFx *fx)
{
    if (fx->frame < 4 && fx->frame != 2)
        Renderer_DrawPowerup((short)(fx->x / UNIT), (short)(fx->y / UNIT),
                             fx->item, 0);
    Renderer_DrawEffect(Pixels(fx->x), Pixels(fx->y), ART_FX_CHIPS,
                        fx->frame);
}

/* Dust lies under the players' feet, everything else flies above them. */
static void DrawEffects(int under)
{
    AnimFx fx;
    int i, over, n = Anim_EffectSlots();

    for (i = 0; i < n; i++) {
        if (!Anim_Effect(i, &fx)) continue;
        over = fx.kind != ART_FX_DUST && fx.kind != ART_FX_SMOKE;
        if (over == under) continue;
        if (fx.kind == ANIM_FX_BURN) {
            DrawBurn(&fx);
            continue;
        }
        Renderer_DrawEffect(Pixels(fx.x), Pixels(fx.y), fx.kind, fx.frame);
    }
}

/* What the panel marks as held. */
static short Marks(int slot)
{
    const Actor *a = &gC->a[slot];

    /* read straight off the actor where that is all an asking would do: an
     * SE has no time for the calls, four players a frame */
    if (!(a->shields | a->pierce | a->kick)) return 0;
    return (short)((ACTOR_SHIELDED(a) ? HUD_MARK_SHIELD : 0) |
                   (a->pierce ? HUD_MARK_PIERCE : 0) |
                   (a->kick ? HUD_MARK_KICK : 0));
}

/* Which player at this computer has the slot: 1 or 2, 0 for anyone else. */
static short HereAs(const Actor *a)
{
    if (a->kind == KIND_BOT || a->ip != gC->myIp) return 0;
    return (short)(a->localIdx ? 2 : 1);
}

/* Everyone goes by their robot's name; those at this computer are marked. */
static void SlotName(int i, char *out)
{
    static const char *const kHere[3] = { "", " (you)", " (you 2)" };
    const Actor *a = &gC->a[i];

    sprintf(out, "%s%s", Screens_RobotName(a->colour), kHere[HereAs(a)]);
}

/* The same for the panel, written again only when it is someone else. */
static void PanelName(int i, char *out)
{
    static short was[MAX_PLAYERS];
    short who = (short)(gC->a[i].colour * 3 + HereAs(&gC->a[i]) + 1);

    if (who == was[i]) return;
    was[i] = who;
    SlotName(i, out);
}

enum { NOTE_PLAY, NOTE_OUT, NOTE_WATCH, NOTE_WAIT, NOTE_ASK };

/* Nobody at this computer is still in the round. */
static int OutHere(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (HereAs(&gC->a[i]) && gC->a[i].kind == KIND_HUMAN && gC->a[i].alive)
            return 0;
    }
    return 1;
}

static void NoteText(HudState *h, int state, int who)
{
    strcpy(h->note, state == NOTE_OUT ? "Out.  Esc: leave" :
                    state == NOTE_ASK ? "Again to leave" : "Esc: leave");
    if (state == NOTE_WAIT)
        sprintf(h->note, "Waiting for %s",
                Screens_RobotName(gC->a[who].colour));
    if (state == NOTE_WATCH) {
        strcpy(h->title, "Watching, Esc: leave");
        strcpy(h->note, Session_SeatFree() ? "You play next round"
                                           : "No free seat yet");
    }
}

/* The header's lines, written again only when they would differ. */
static void HeaderText(HudState *h)
{
    static long was = -1, next;
    static int wasPhase = -1, wasAsked;
    int asked = gAskedUntil && Asked();
    int state = NOTE_PLAY, who;
    long key;

    /* looked at four times a second: an SE has no time to do it each frame */
    if (gC->phase == wasPhase && asked == wasAsked && gC->now - next < 0)
        return;
    wasAsked = asked;
    wasPhase = gC->phase;
    next = gC->now + 15;
    who = Session_Awaited();
    if (gC->watching) state = NOTE_WATCH;
    else if (who >= 0) state = NOTE_WAIT;
    else if (gC->phase >= PHASE_PLAY && OutHere()) state = NOTE_OUT;
    if (asked) state = NOTE_ASK;
    h->muted = (short)!Sound_IsEnabled();
    key = gC->matchRound + 64L * (gC->mBestOf + 16L * (state + 8L *
          (state == NOTE_WAIT ? gC->a[who].colour :
           state == NOTE_WATCH ? Session_SeatFree() : 0)));
    if (key == was) return;
    was = key;
    h->textSeq++;
    sprintf(h->title, "Round %d, first to %d", gC->matchRound,
            gC->mBestOf / 2 + 1);
    NoteText(h, state, who);
}

static void UpdateHud(void)
{
    static HudState h;               /* keeps the names between frames */
    long left;
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        HudSlot *s = &h.slot[i];
        s->active = a->kind != KIND_NONE;
        if (!s->active) continue;
        s->alive = a->alive;
        s->left = a->left;
        s->colour = a->colour;
        s->isBot = a->kind == KIND_BOT;
        s->score = gC->scores[i];
        s->bombs = a->bombsMax;
        s->range = a->range;
        s->speed = a->speed;
        s->marks = Marks(i);
        s->pop = s->lift[0] = s->lift[1] = s->lift[2] = 0;
        if (Anim_HudMoves(i)) {
            s->pop = Pixels((short)Anim_HudPop(i));
            s->lift[0] = Pixels((short)Anim_HudLift(i, 0));
            s->lift[1] = Pixels((short)Anim_HudLift(i, 1));
            s->lift[2] = Pixels((short)Anim_HudLift(i, 2));
        }
        PanelName(i, s->name);
    }
    HeaderText(&h);
    if (gC->phase <= PHASE_PLAY) {   /* full time before play */
        left = SUDDEN_DEATH_TICKS;
        if (gC->phase == PHASE_PLAY) left -= gC->now - gC->playStart;
        /* a 16-bit divide: the clock is short, a long one costs an SE dear */
        left = left > 0 && !gC->closed
                   ? (short)((unsigned short)(left + 59) / 60U) : -1;
        /* taking the referee's clock never turns ours back: it waits */
        if (gC->phase < PHASE_PLAY || gC->watching || left < gClock)
            gClock = (short)left;
    }
    h.secondsLeft = gClock;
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

/* Lists the cells with a power-up or a crumbling block. A block starts to
 * crumble as its tile turns to floor, so no cell joins without a change that
 * SyncField sees. */
static void ListFloor(void)
{
    FloorCell *f = gFloor;
    int c, r, p;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (gC->map.tiles[r][c] != TILE_FLOOR) continue;
            p = Round_Powerup(c, r);
            if (p == PW_NONE && !gC->crumbleT[r][c]) continue;
            f->c = (unsigned char)c;
            f->r = (unsigned char)r;
            f->power = (unsigned char)p;
            f++;
        }
    }
    gFloorCount = (short)(f - gFloor);
    gFloorKey.seed = gC->seed;
    gFloorKey.round = (long)gC->round;
    memcpy(gFloorKey.taken, gC->taken, sizeof(gC->taken));
}

/* The same when only power-ups have gone: nothing can join the list. */
static void ThinFloor(void)
{
    const FloorCell *f = gFloor;
    FloorCell *to = gFloor;
    short n;

    for (n = gFloorCount; n > 0; n--, f++) {
        *to = *f;
        to->power = (unsigned char)Round_Powerup(f->c, f->r);
        if (to->power != PW_NONE || gC->crumbleT[f->r][f->c]) to++;
    }
    gFloorCount = (short)(to - gFloor);
    memcpy(gFloorKey.taken, gC->taken, sizeof(gC->taken));
}

/* Take the theme and map as they are now; restore what needs restoring. */
static void SyncField(void)
{
    short theme = Map_Theme(gC->mMap);
    int tiles = gC->tileSeq != gTileSeq;

    if (theme != gTheme || gFull) {
        gTheme = theme;
        Renderer_SetTheme(theme);
        gFull = TRUE;
    }
    gTileSeq = gC->tileSeq;
    /* the renderer finds the tiles that changed and marks them itself */
    if (tiles || gFull) Renderer_RequestRebuildBackground();
    if (tiles || gFull || gFloorKey.seed != gC->seed
        || gFloorKey.round != (long)gC->round)
        ListFloor();
    else if (memcmp(gFloorKey.taken, gC->taken, sizeof(gC->taken)) != 0)
        ThinFloor();
}

static void MarkAll(void)
{
    int c, r;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++)
            Renderer_MarkDirty((short)c, (short)r);
    }
}

#define CLOSING_FRAME 3     /* of a breaking block: scattered pieces */

/* What is set into the floor: power-ups, crumbling blocks and the mark of
 * the next wall. */
static void DrawFloor(void)
{
    const FloorCell *f = gFloor;
    short n, col, row;

    for (n = gFloorCount; n > 0; n--, f++) {
        if (f->power != PW_NONE)
            Renderer_DrawPowerup(f->c, f->r, (short)(f->power - 1),
                                 (short)Anim_PowerFrame(f->c, f->r));
        if (gC->crumbleT[f->r][f->c])
            Renderer_DrawCrumble(f->c, f->r,
                                 (short)Anim_CrumbleFrame(gC, f->c, f->r));
    }
    /* grit where sudden death's next wall comes down */
    if (Round_Closing(&col, &row))
        Renderer_DrawCrumble(col, row, CLOSING_FRAME);
}

/* This frame's bombs, listed once: they are drawn, and then every player is
 * held against them. */
typedef struct {
    short px, py, frame;
} BombSeen;

static BombSeen gBomb[MAX_BOMBS];
static short gBombCount;

static void DrawBombs(void)
{
    const CBomb *b = gC->bombs;
    BombSeen *s = gBomb;
    short i, back, ts = gGame.tileSize;

    for (i = MAX_BOMBS; i > 0; i--, b++) {
        if (!b->on) continue;
        s->px = (short)(b->col * ts);
        s->py = (short)(b->row * ts);
        if (b->slideT) {
            back = (short)((short)(b->slideT * ts) / (short)SLIDE_TICKS);
            s->px = (short)(s->px - b->slideC * back);
            s->py = (short)(s->py - b->slideR * back);
        }
        s->frame = (short)Anim_BombFrame(b);
        Renderer_DrawBombFrame(s->px, s->py, s->frame);
        s++;
    }
    gBombCount = (short)(s - gBomb);
}

/* What stands on it: bombs, then the flames over them. */
static void DrawThings(void)
{
    const unsigned char *left;
    unsigned short rows = gC->lit;
    int c, r;

    DrawBombs();
    for (r = 0; rows; r++, rows >>= 1) {
        if (!(rows & 1)) continue;
        for (c = 0, left = gC->flameT[r]; c < MAP_COLS; c++, left++) {
            if (*left)
                Renderer_DrawFlame((short)c, (short)r, gC->flamePiece[r][c],
                                   (short)Anim_FlameFrame(*left));
        }
    }
}

/* A player hides the bomb underfoot: put its lower part back in front. */
static void DrawBombUnder(const Sprite *s)
{
    const BombSeen *b = gBomb;
    short half = (short)(gGame.tileSize / 2), i, d;

    for (i = gBombCount; i > 0; i--, b++) {
        d = (short)(s->px - b->px);
        if (d >= half || d <= -half) continue;
        d = (short)(s->py - b->py);
        if (d >= half || d <= -half) continue;
        Renderer_DrawBombOver(b->px, b->py, b->frame);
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
        int shield = Anim_ShieldFrame(gC, order[i]);

        if (Anim_Blink(gC, order[i]))
            Renderer_DrawActorBlink(s->colour, s->px, s->py, s->pose);
        else Renderer_DrawActor(s->colour, s->px, s->py, s->pose);
        DrawBombUnder(s);
        if (shield >= 0) Renderer_DrawShield(s->px, s->py, (short)shield);
    }
}

/* Until play starts, each player at this computer has a tag over their
 * robot, or under it on the top row.  Nothing is drawn once play starts. */
static void DrawTags(void)
{
    short ts, line;
    int i;

    if (gC->phase != PHASE_WAIT) return;    /* play pays nothing */
    ts = gGame.tileSize;
    line = Renderer_LineHeight(UI_NORMAL);
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        short here = HereAs(a), x, y, w;
        const char *tag;

        if (!here || a->kind != KIND_HUMAN) continue;
        y = (short)(Pixels(a->y) - ts / 2 - line);
        if (y < 0) y = (short)(Pixels(a->y) + ts + 1);
        tag = gC->nlocal < 2 ? "YOU" : here == 2 ? "2" : "1";
        x = (short)(Pixels(a->x) + ts / 2);
        w = (short)(Renderer_TextWidth(tag, UI_NORMAL) + 10);
        Renderer_DrawPanelBox((short)(x - w / 2), (short)(y - 1), w,
                              (short)(line + 2));
        Renderer_DrawText(x, y, tag, UI_NORMAL, UI_CENTRE, UI_WHITE);
    }
}

static void DrawField(void)
{
    int banner;
    short lift, dx, dy;

    SyncField();
    banner = Anim_Banner(&lift);
    /* the banner and the iris mark what they paint: the renderer's job */
    if (gFull) MarkAll();

    Anim_Shake(&dx, &dy);
    Renderer_SetShake(Pixels(dx), Pixels(dy));
    Renderer_BeginFrame();
    Renderer_BeginSpriteDraw();
    DrawFloor();
    DrawEffects(TRUE);
    DrawThings();
    DrawPlayers();
    DrawEffects(FALSE);
    Renderer_EndSpriteDraw();
    DrawBanner(banner, lift);
    DrawTags();
    UpdateHud();
    Screens_DrawIris();
    Renderer_EndFrame();
    gFull = FALSE;
}

/* ---- Score and match-over cards ---- */

/* The match ended with nobody at the wins it takes, nor out of rounds: the
 * others left. */
static int WonByLeaving(void)
{
    int i;

    if (!gC->matchOver || gC->matchRound >= gC->mBestOf + 4) return 0;
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->scores[i] >= gC->mBestOf / 2 + 1) return 0;
    }
    return 1;
}

/* The only player still here, or -1. */
static short TheOneLeft(void)
{
    short i, one = -1;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE || Session_SlotLeft(i)) continue;
        if (one >= 0) return -1;
        one = i;
    }
    return one;
}

/* How many play, and who the card calls the winner: of the round, or, once
 * the match is over, whoever alone has the most. */
static short CardWinner(int over, short *players)
{
    short i, n = 0, best = 0, leaders = 0, winner = gC->winner;
    short stayed = over && WonByLeaving() ? TheOneLeft() : -1;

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
    if (stayed >= 0) return stayed;
    return (short)(over && (leaders != 1 || !best) ? WINNER_DRAW : winner);
}

static void CardNow(Card *now)
{
    int over = gC->phase == PHASE_MATCH;
    short players, winner;
    int i;

    memset(now, 0, sizeof(*now));
    now->round = (short)gC->round;
    now->over = (short)over;
    now->matchOver = gC->matchOver;
    now->muted = (short)!Sound_IsEnabled();
    now->referee = (short)Session_IsReferee();
    winner = CardWinner(over, &players);
    now->watching = gC->watching;
    now->seatFree = (short)Session_SeatFree();
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE) continue;
        now->left[i] = (short)Session_SlotLeft(i);
        now->pose[i] = (short)(winner == i
            ? Anim_DancePose() : Anim_LoserPose(i, winner < MAX_PLAYERS));
    }
    now->trophy = over ? (short)Anim_TrophyLift() : 0;
    now->iris = Screens_Iris();
    now->asked = (short)Asked();
    now->confetti = (short)Anim_ConfettiStep();
    for (i = 0; i < MAX_PLAYERS; i++)
        now->score[i] = (short)Anim_Score(gC, i, &now->lift[i]);
}

static void CardTitle(int over, short winner)
{
    static const char *const kWhy[3] = {
        "Walled in: more knocked out", "Walled in: more crates",
        "Walled in: by lot"
    };
    short w = gGame.winWidth, h = gGame.winHeight;
    short small = Renderer_LineHeight(UI_SMALL);
    char text[48], name[24];

    if (winner < MAX_PLAYERS) {
        SlotName(winner, name);
        /* no second line here to say what it is */
        sprintf(text, "%s%s wins%s", name,
                gC->a[winner].kind == KIND_BOT ? " (bot)" : "",
                over ? " the match!" : "");
    } else {
        strcpy(text, over ? "The match is drawn" : "Draw");
    }
    Renderer_DrawPanelBox((short)(w / 8), (short)(h / 16),
                          (short)(w * 3 / 4),
                          (short)(Renderer_LineHeight(UI_BIG) + small +
                                  h / 26));
    Renderer_DrawText((short)(w / 2), (short)(h / 12), text, UI_BIG,
                      UI_CENTRE, UI_ACCENT);
    if (WonByLeaving()) strcpy(text, "The others left");
    else if (Round_Why(winner) != WHY_NONE)
        strcpy(text, kWhy[Round_Why(winner) - 1]);
    else sprintf(text, "Round %d, first to %d", gC->matchRound,
                 gC->mBestOf / 2 + 1);
    Renderer_DrawText((short)(w / 2),
                      (short)(h / 12 + Renderer_LineHeight(UI_BIG)), text,
                      UI_SMALL, UI_CENTRE, UI_DIM);
}

/* Paper strips and squares that tumble, behind the characters. */
static void CardConfetti(void)
{
    short x, y, turn, i;
    short unit = (short)(gGame.tileSize / 8);

    for (i = 0; Anim_Confetti(i, &x, &y, &turn); i++) {
        short full = (short)(i % 3 ? unit : unit * 2);      /* strip, square */
        short w = (short)(full * turn / 4);

        if (w < 1) w = 1;
        Renderer_DrawPaper((short)((long)x * gGame.winWidth / 1000 - w / 2),
                           (short)((long)y * gGame.winHeight / 1000),
                           w, (short)(unit * 2 + unit / 2 * (i % 2)),
                           (short)(UI_P0 + (i + i / 4) % 4));
    }
}

/* A place for each round it takes to win the match, filled by those won. */
static void CardTrophies(int i, short cx, short y, const Card *now)
{
    short ts = gGame.tileSize;
    short need = (short)(gC->mBestOf / 2 + 1);
    short x = (short)(cx - need * ts / 2);
    short k;

    for (k = 0; k < need; k++, x = (short)(x + ts)) {
        if (k < now->score[i])
            Renderer_DrawIcon(x, (short)(k == now->score[i] - 1
                                             ? y - Pixels(now->lift[i]) : y),
                              ART_ICON_TROPHY);
        else
            Renderer_DrawPanelBox((short)(x + ts / 4), (short)(y + ts / 4),
                                  (short)(ts / 2), (short)(ts / 2));
    }
}

/* A player on their podium, face on: the winner large, higher and cheering,
 * the others slumped or applauding. */
static void CardPlayer(int i, short cx, short top, int won, const Card *now)
{
    short ts = gGame.tileSize, column = (short)(gGame.winWidth / MAX_PLAYERS);
    short small = Renderer_LineHeight(UI_SMALL);
    short times = (short)(won ? 4 : 2);
    short height = (short)(small * 2 + ts + ts / 6 + 8);
    short text, bottom;
    char name[24];

    if (Renderer_ActorScale(times) == 1) {
        /* characters at their own size: tall podiums lift them into view */
        short lift = (short)(top - gGame.winHeight / 2);

        top = (short)(top - lift);
        height = (short)(height + lift);
    }
    if (won) {
        top = (short)(top - ts / 2);
        height = (short)(height + ts / 2);
    }
    text = (short)(top + ts / 6 + 3);
    /* the soles just into the slab's top face */
    bottom = (short)(top + Renderer_ActorScale(times) * ts / 16);
    SlotName(i, name);
    Screens_Podium(cx, top, (short)(column - gGame.winWidth / 40), height);
    Renderer_DrawActorBig(gC->a[i].colour, cx, bottom, now->pose[i], times);
    Renderer_DrawText(cx, text, name, UI_SMALL, UI_CENTRE,
                      (short)(UI_P0 + (gC->a[i].colour & 3)));
    if (gC->a[i].kind == KIND_BOT || now->left[i])
        Renderer_DrawText(cx, (short)(text + small),
                          now->left[i] ? "Left" : "Bot", UI_SMALL,
                          UI_CENTRE, UI_DIM);
    CardTrophies(i, cx, (short)(text + small * 2), now);
    if (won && now->over)       /* the match: a trophy drops in, clear of
                                 * the head and its fuse */
        Renderer_DrawIcon((short)(cx - ts / 2),
                          (short)(bottom - ts * 3 / 2 *
                                      Renderer_ActorScale(times) -
                                  Pixels(now->trophy) - ts - 2),
                          ART_ICON_TROPHY);
}

/* Light on the winner's place in the row, whose first is at cx. */
static void CardLight(short winner, short cx, short top)
{
    short ts = gGame.tileSize;
    short i;

    for (i = 0; i < winner; i++)
        if (gC->a[i].kind != KIND_NONE)
            cx = (short)(cx + gGame.winWidth / MAX_PLAYERS);
    Renderer_DrawSpotlight(cx, (short)(top - ts * 2), (short)(ts * 8),
                           (short)(ts * 8));
}

/* Everyone who played, side by side, on a common floor. */
static void CardTable(short players, short winner, const Card *now)
{
    short w = gGame.winWidth, h = gGame.winHeight;
    short small = Renderer_LineHeight(UI_SMALL);
    short column = (short)(w / MAX_PLAYERS);
    short cx = (short)(w / 2 - (players - 1) * column / 2);
    short top = (short)(h - small * 7 / 2 - small * 2 - gGame.tileSize * 7 / 6 -
                        h / 40);
    short i;

    if (winner < MAX_PLAYERS) {
        CardLight(winner, cx, top);
        CardConfetti();
    }
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind == KIND_NONE) continue;
        CardPlayer(i, cx, top, winner == i, now);
        cx = (short)(cx + column);
    }
}

static void CardFooter(int over)
{
    short w = gGame.winWidth, h = gGame.winHeight;
    short small = Renderer_LineHeight(UI_SMALL);
    short x = (short)(w / 6), top = (short)(h - small * 13 / 4);
    short wide = (short)(w * 2 / 3);
    const char *next = "Next round in a moment";
    int asked = Asked();

    if (over) next = "Return or Esc: to the lobby";
    else if (gC->matchOver) next = "Return: go on";
    else if (gC->watching)
        next = Session_SeatFree() ? "You play next round"
                                  : "No free seat yet";
    else if (Session_IsReferee()) next = "Return: next round";
    Renderer_DrawPanelBox(x, top, wide, (short)(small * 5 / 2));
    Screens_AddHit(HIT_GO_ON, x, top, wide, (short)(small * 5 / 4));
    Renderer_DrawText((short)(w / 2), (short)(h - small * 3), next,
                      UI_SMALL, UI_CENTRE, UI_WHITE);
    if (over) return;   /* at the end there is one way out, named above */
    Screens_AddHit(HIT_LEAVE, x, (short)(h - small * 2), wide,
                   (short)(small * 3 / 2));
    Renderer_DrawText((short)(w / 2), (short)(h - small * 2),
                      asked ? "Again to leave the match" : "Esc: leave",
                      UI_SMALL, UI_CENTRE, asked ? UI_WARN : UI_DIM);
}

/* Where the confetti is now; -1 if there is too much to track. */
static short PieceRects(UiRect *out)
{
    short x, y, turn, i, unit = (short)(gGame.tileSize / 8);

    for (i = 0; Anim_Confetti(i, &x, &y, &turn); i++) {
        if (i == PIECES_MAX) return -1;
        x = (short)((long)x * gGame.winWidth / 1000);
        y = (short)((long)y * gGame.winHeight / 1000);
        /* the largest slip CardConfetti draws there */
        out[i].left = (short)(x - unit - 1);
        out[i].right = (short)(x + unit + 1);
        out[i].top = y;
        out[i].bottom = (short)(y + unit * 3);
    }
    return i;
}

/* A player's column of the card, from the jumping winner's head down. */
static void ColumnRect(short i, short players, UiRect *out)
{
    short column = (short)(gGame.winWidth / MAX_PLAYERS);
    short left = (short)(gGame.winWidth / 2 - players * column / 2);
    short k;

    for (k = 0; k < i; k++)
        if (gC->a[k].kind != KIND_NONE) left = (short)(left + column);
    out->left = left;
    out->right = (short)(left + column);
    out->top = (short)(gGame.winHeight / 4);
    out->bottom = gGame.winHeight;
}

/* The players' columns that differ from the card shown, as rects. */
static short ColumnChanges(const Card *now, short players, short winner,
                           UiRect *out)
{
    short i, n = 0;

    for (i = 0; i < MAX_PLAYERS; i++) {
        int mine = winner == i && now->trophy != gCard.trophy;

        if (gC->a[i].kind == KIND_NONE) continue;
        if (mine || now->pose[i] != gCard.pose[i] ||
            now->score[i] != gCard.score[i] ||
            now->lift[i] != gCard.lift[i]) {
            ColumnRect(i, players, &out[n]);
            if (mine)
                out[n].top = 0;         /* it drops from the very top */
            n++;
        }
    }
    return n;
}

/*
 * What of the card shown has changed, as rects: confetti, the players moving,
 * a trophy. 0 if it is something else, and the whole card is due.
 */
static short CardChanges(const Card *now, short players, short winner,
                         UiRect *out)
{
    static UiRect was[PIECES_MAX];
    static short wasCount = -1;
    Card same = *now;
    short i, n = 0, pieces;
    int confetti = !gCardShown || now->confetti != gCard.confetti;

    memcpy(same.pose, gCard.pose, sizeof(same.pose));
    same.trophy = gCard.trophy;
    same.confetti = gCard.confetti;
    memcpy(same.score, gCard.score, sizeof(same.score));
    memcpy(same.lift, gCard.lift, sizeof(same.lift));
    pieces = wasCount;
    if (confetti) {
        for (i = 0; i < pieces; i++) out[n++] = was[i];
        wasCount = winner < MAX_PLAYERS ? PieceRects(was) : 0;
        for (i = 0; i < wasCount; i++) out[n++] = was[i];
    }
    if (!gCardShown || pieces < 0 || wasCount < 0 ||
        memcmp(&same, &gCard, sizeof(same)) != 0) return 0;
    return (short)(n + ColumnChanges(now, players, winner, &out[n]));
}

static void DrawCard(void)
{
    static UiRect changed[PIECES_MAX * 2 + MAX_PLAYERS];
    short count;
    short players, winner;
    Card now;

    CardNow(&now);
    if (gCardShown && memcmp(&now, &gCard, sizeof(now)) == 0) return;
    winner = CardWinner(now.over, &players);
    count = CardChanges(&now, players, winner, changed);
    gCard = now;
    gCardShown = 1;

    Renderer_SetShake(0, 0);
    if (!Renderer_BeginScreenPatch(changed, count))
        Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_BACKDROP);
    Screens_ClearHits();
    CardTable(players, winner, &now);
    CardTitle(now.over, winner);
    CardFooter(now.over);
    Screens_SoundOff();
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}

void Game_Draw(void)
{
    /* the field stays up for the winner's pose, then the card */
    if (gC->phase > PHASE_PLAY && Game_CardUp()) {
        if (!gFull) Renderer_Wipe();   /* from the field to the card */
        DrawCard();
        gFull = TRUE;
    } else if (gC->phase >= PHASE_WAIT) {
        gCardShown = 0;
        DrawField();
    }
}
