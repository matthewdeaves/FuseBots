/*
 * screen_game.c -- The field during a round, and the score / match screens
 * between rounds. Reads the game state (core.h); decides nothing.
 *
 * Every sprite is drawn every frame: the renderers restore whatever had one.
 * anim.c says which picture; nothing here keeps time.
 */
#include "screens.h"
#include "ui.h"
#include "core.h"
#include "spark.h"
#include "tilemap.h"
#include "renderer.h"
#include "artdefs.h"
#include "anim.h"
#include "tally.h"
#include "tips.h"
#include "evening.h"
#include "keys.h"
#include "input.h"
#include "sound.h"
#include <gk_text.h>
#include <ctype.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    short on, colour, pose, px, py;
} Sprite;

/* what the card on screen shows, to redraw it only when that changes: compared
 * as a whole, for CardNow clears it all first, gaps too */
typedef struct {
    short round, over, matchOver, referee, trophy, iris, confetti, muted;
    short watching, seatFree, asked;
    short beat, hang;           /* the spark's picture, the bunting in the wind */
    short left[MAX_PLAYERS];
    struct {
        const char *said;       /* a word of whoever plays it */
        long pose;              /* long: no gap after it */
    } robot[MAX_PLAYERS];
    struct {
        short score, lift;
    } cups[MAX_PLAYERS];
} Card;

/* What the floor list was made from: it is made again when this changes. */
typedef struct {
    unsigned long seed;
    long round;
    unsigned short taken;       /* gC->takenSeq */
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
static UiRect gPieces[PIECES_MAX];     /* where they are, or the loose ones */

#define ASK_TICKS 180           /* how long a second Esc will do */
enum { HIT_GO_ON = 1, HIT_LEAVE, HIT_STAY };

static long gAskedUntil;        /* 0: not asked */

static int Asked(void)
{
    if (gAskedUntil && gC->now - gAskedUntil >= 0) gAskedUntil = 0;
    return gAskedUntil != 0;
}

/* Nobody is kept waiting by it: then the question stops the game, until it is
 * answered. */
int Game_Stands(void)
{
    return gAskedUntil && gC->phase == PHASE_PLAY && !gC->watching &&
           Session_Alone();
}

void Game_Away(void)
{
    if (gGame.currentScreen == SCREEN_GAME && gC->phase == PHASE_PLAY &&
        !gC->watching && !gC->autopilot && Session_Alone())
        gAskedUntil = gC->now + ASK_TICKS;
}

static void Leave(void)
{
    gAskedUntil = 0;
    Session_LeaveMatch();
}

/* Leaving a match one is playing gives it up, so Esc asks first; a second Esc
 * leaves.  A watcher and a finished match lose nothing. */
static void Escape(void)
{
    if (!gC->watching && !gC->matchOver && !Asked()) {
        gAskedUntil = gC->now + ASK_TICKS;
        Sound_Post(SND_MENU_MOVE);
        return;
    }
    Leave();
}

static void Stay(void)
{
    gAskedUntil = 0;
    Sound_Post(SND_MENU_MOVE);
}

/* The match's card: again with the same, or out to the title. */
static void PlayAgain(void)
{
    Session_Continue();
    gC->ready = 1;
    Session_Changed();
}

static void ToTitle(void)
{
    Session_Quit();
    Screens_TransitionTo(SCREEN_MENU);
}

static void GoOn(void)
{
    if (gC->phase == PHASE_MATCH) PlayAgain();
    else Session_Continue();
}

int Game_CardUp(void)
{
    return gC->phase == PHASE_MATCH ||
           (gC->phase == PHASE_SCORE &&
            gC->now - gC->phaseStart >= ROUND_SETTLE_TICKS);
}

/* A click on the card's buttons.  Returns 1 if that left the match. */
static int CardClick(void)
{
    short part, hit = Screens_Clicked(&part);

    if (hit == HIT_STAY) Stay();
    else if (hit == HIT_GO_ON) GoOn();
    else if (hit == HIT_LEAVE && gC->phase == PHASE_MATCH) ToTitle();
    else if (hit == HIT_LEAVE) Escape();
    else return 0;
    return 1;
}

/* On the card, its buttons; during play, the panel stands for Esc.  Returns 1
 * if the click was taken. */
static int Clicks(void)
{
    short x, y;

    if (Game_CardUp()) return CardClick();
    if (!Screens_ClickAt(&x, &y) || x < gGame.playWidth) return 0;
    Escape();
    return 1;
}

/* Esc, Return and clicks.  Returns 1 if that is all for this frame; a
 * question asked in play holds nothing up. */
static int Commands(void)
{
    if (Input_WasKeyPressed(KEY_ESCAPE)) {
        if (gC->phase == PHASE_MATCH) ToTitle();
        else Escape();
        return !Asked();
    }
    if (gScreensClicked && Clicks()) return 1;
    /* two at one keyboard: T and E are under the second player's hand */
    if (Input_WasKeyPressed(KEY_PERIOD) ||
        (Input_WasKeyPressed(KEY_T) && gC->nlocal < 2)) Session_Taunt(0);
    if (Input_WasKeyPressed(KEY_E) && gC->nlocal > 1) Session_Taunt(1);
    if (Game_CardUp()) Screens_WordKeys();
    if (Input_WasKeyPressed(KEY_RETURN)) {
        if (Asked()) Stay();            /* Stay is what is chosen */
        else GoOn();
    }
    return 0;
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

    if (Commands()) return;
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
    /* a taunt is the winner's dance, on the spot */
    s->pose = (short)pose;
    if (a->tauntAt && a->alive && Session_Taunting(i))
        s->pose = (short)Anim_DancePose();
    s->px = Pixels(a->x);
    s->py = Pixels(a->y);
    pose = Anim_Hop(i);             /* a near miss: mostly 0, and Pixels */
    if (pose) s->py = (short)(s->py - Pixels((short)pose));   /* is dear */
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

/* On the side of whoever plays here, and somebody else?  With two players here
 * on two sides each has an ally of his own: then nobody is called one. */
static int Ally(int i)
{
    int k, ours = 0;

    if (!gC->mTeams || HereAs(&gC->a[i])) return 0;
    for (k = 0; k < MAX_PLAYERS; k++)
        if (HereAs(&gC->a[k])) ours |= 1 << Round_Team(k);
    return ours == 1 << Round_Team(i);
}

/* Everyone goes by their robot's name; those at this computer are marked. */
static void SlotName(int i, char *out, long size)
{
    static const char *const kHere[3] = { "", " (you)", " (you 2)" };
    const Actor *a = &gC->a[i];

    GkText_Form(out, size, "%s%s", Screens_RobotName(a->colour),
              kHere[HereAs(a)]);
}

/* The same for the panel, written again only when it is someone else. */
static void PanelName(int i, char *out, long size)
{
    static short was[MAX_PLAYERS];
    int bot = gC->a[i].kind == KIND_BOT;        /* never one of those here */
    int ally = Ally(i);
    short who = (short)(gC->a[i].colour * 8 + ally * 4
                        + (bot ? 3 : HereAs(&gC->a[i])) + 1);

    if (who == was[i]) return;
    was[i] = who;
    SlotName(i, out, size);
    if (ally) GkText_Add(out, size, " (ally)");
    else if (bot) GkText_Add(out, size, " (bot)");
}

enum { NOTE_PLAY, NOTE_OUT, NOTE_WATCH, NOTE_WAIT, NOTE_ASK, NOTE_KEY,
       NOTE_ALONE };

/* Those at this computer who are out and can push crates: 1 for the first
 * player, 2 for the second. */
static int SparksHere(void)
{
    int i, who = 0;

    if (Round_Decided()) return 0;
    for (i = 0; i < MAX_PLAYERS; i++)
        if (Spark_On(i)) who |= HereAs(&gC->a[i]);
    return who;
}

static const char *BombKey(int player)
{
    return Keys_Name(gKeys[(player == 2 ? ACTS : 0) + ACT_BOMB]);
}

/* Out and on the rim, 1 or 2, or both of this keyboard. */
static void OutNote(HudState *h, int who)
{
    LayPlace room;

    if (who != 3) {
        GkText_Form(GK_FIELD(h->note), "%s: push a crate", BombKey(who));
        return;
    }
    GkText_Form(GK_FIELD(h->note), "%s / %s: push a crate", BombKey(1), BombKey(2));
    Ui_Place(UI_HUD_NOTE, 0, 0, &room);
    if (Renderer_TextWidth(h->note, UI_SMALL) > room.w)
        GkText_Form(GK_FIELD(h->note), "%s / %s: crate", BombKey(1), BombKey(2));
}

static void NoteText(HudState *h, int state, int who)
{
    GkText_Copy(GK_FIELD(h->note), state == NOTE_ASK ? "Esc again: leave"
             : state == NOTE_ALONE ? "Esc: pause" : "Esc: leave");
    if (state == NOTE_OUT) OutNote(h, who);
    if (state == NOTE_WAIT)
        GkText_Form(GK_FIELD(h->note), "Waiting for %s",
                  Screens_RobotName(gC->a[who].colour));
    if (state == NOTE_KEY)
        GkText_Form(GK_FIELD(h->note), "%s: lay a bomb", BombKey(who));
    if (state == NOTE_WATCH) {
        GkText_Copy(GK_FIELD(h->title), "Watching, Esc: leave");
        GkText_Copy(GK_FIELD(h->note), Session_SeatFree() ? "You play next round"
                 : "No free seat yet");
    }
}

/* What the line under the clock is about.  *who: the one waited for, or whose
 * key it is, for NOTE_OUT perhaps both. */
static int NoteState(int asked, int *who)
{
    *who = Session_Awaited();
    if (asked) return NOTE_ASK;
    if (gC->watching) return NOTE_WATCH;
    if (*who >= 0) return NOTE_WAIT;
    *who = SparksHere();
    if (*who) return NOTE_OUT;
    *who = Tips_Key();
    if (*who) return NOTE_KEY;
    return gC->phase == PHASE_PLAY && Session_Alone() ? NOTE_ALONE : NOTE_PLAY;
}

/* The header's lines, written again only when they would differ. */
static void HeaderText(HudState *h)
{
    static long was = -1, next;
    static int wasPhase = -1, wasAsked;
    int asked = gAskedUntil && Asked();
    int state, who;
    long key;

    /* looked at four times a second: an SE has no time to do it each frame */
    if (gC->phase == wasPhase && asked == wasAsked && gC->now - next < 0 &&
        h->muted == !Sound_IsEnabled()) return;     /* now: also when paused */
    wasAsked = asked;
    wasPhase = gC->phase;
    next = gC->now + 15;
    state = NoteState(asked, &who);
    h->muted = (short)!Sound_IsEnabled();
    key = gC->matchRound + 64L * (gC->mBestOf + 16L * (state + 8L *
          (state == NOTE_WAIT ? gC->a[who].colour :
           state == NOTE_WATCH ? Session_SeatFree() :
           state == NOTE_ASK ? Game_Stands() :
           state == NOTE_KEY || state == NOTE_OUT ? who : 0)));
    if (key == was) return;
    was = key;
    h->textSeq++;
    h->ask = (short)(state == NOTE_ASK);
    if (h->ask)
        GkText_Copy(GK_FIELD(h->title), Game_Stands() ? "Paused. Return: play"
                 : "Leave? Play goes on");
    else
        GkText_Form(GK_FIELD(h->title), "Round %d, first to %d", gC->matchRound,
                  Match_WinsNeeded(gC->mBestOf));
    NoteText(h, state, who);
}

/* What the panel shows of an actor comes first in it and changes seldom; the
 * library's memcmp goes byte by byte on a 68000. */
#ifdef __GNUC__
typedef unsigned int __attribute__((may_alias, aligned(2))) SeenLong;
#define SEEN_LONGS ((short)(offsetof(Actor, cls) / sizeof(SeenLong)))

static int SameSeen(const Actor *a, const Actor *b)
{
    const SeenLong *p = (const SeenLong *)a, *q = (const SeenLong *)b;
    short n;

    for (n = SEEN_LONGS; n > 0; n--) if (*p++ != *q++) return 0;
    return 1;
}
#else
#define SameSeen(a, b) (memcmp((a), (b), offsetof(Actor, cls)) == 0)
#endif

/* Is slot i as the panel had it a frame ago?  Not on a new page: the teams may
 * be others there. */
static int SlotStays(int i)
{
    static Actor was[MAX_PLAYERS];
    static unsigned char score[MAX_PLAYERS], moved[MAX_PLAYERS];
    const Actor *a = &gC->a[i];
    int moves = Anim_HudMoves(i);

    if (!(gFull | moves | moved[i]) && score[i] == gC->scores[i] &&
        SameSeen(a, &was[i])) return 1;
    was[i] = *a;
    score[i] = gC->scores[i];
    moved[i] = (unsigned char)moves;
    return 0;
}

/* What the panel's clock shows: seconds to sudden death; -1, it is on; below
 * that, the seconds the walls rest before they take the middle, less one. */
static short SecondsLeft(void)
{
    long left;

    if (gC->phase <= PHASE_PLAY) {   /* full time before play */
        left = SUDDEN_DEATH_TICKS;
        if (gC->phase == PHASE_PLAY) left -= gC->now - gC->playStart;
        left = left > 0 && !gC->closed ? (short)DIV16(left + 59, 60) : -1;
        /* taking the referee's clock never turns ours back: it waits */
        if (gC->phase < PHASE_PLAY || gC->watching || left < gClock)
            gClock = (short)left;
    }
    if (gClock < 0 && gC->closed && gC->closed == Map_CloseField()) {
        short rest = (short)Round_ClosingIn(0);

        if (rest > CLOSE_WARN) return (short)(-1 - (short)DIV16(rest + 59, 60));
    }
    return gClock;
}

static short gSpread;       /* pictures of a blast to come, on a Mac SE */

static void UpdateHud(void)
{
    static HudState h;               /* keeps the names between frames */
    int i;

    if (gSpread && !gFull) return;
    h.changed = 0;
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        HudSlot *s = &h.slot[i];

        if (SlotStays(i)) continue;
        h.changed |= (short)(1 << i);
        s->active = a->kind != KIND_NONE;
        if (!s->active) continue;
        s->alive = a->alive;
        s->left = a->left;
        s->colour = a->colour;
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
        PanelName(i, GK_FIELD(s->name));
    }
    HeaderText(&h);
    h.secondsLeft = SecondsLeft();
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
    const unsigned char *drop = gC->drop;
    int c, r, p;

    for (r = 0; r < MAP_ROWS; r++) {
        const unsigned char *tile = gC->map.tiles[r];
        const unsigned char *crumble = gC->crumbleT[r];

        for (c = 0; c < MAP_COLS; c++, tile++, crumble++, drop++) {
            if (*tile != TILE_FLOOR) continue;
            if (*drop == PW_NONE + 1 && !*crumble) continue; /* known bare */
            p = Round_Powerup(c, r);
            if (p == PW_NONE && !*crumble) continue;
            f->c = (unsigned char)c;
            f->r = (unsigned char)r;
            f->power = (unsigned char)p;
            f->phase = (unsigned char)MOD16(c * 2 + r, ART_POWER_FRAMES);
            f->x = (short)(c * gGame.tileSize);
            f->y = (short)(r * gGame.tileSize);
            f++;
        }
    }
    gFloorCount = (short)(f - gFloor);
    gFloorKey.seed = gC->seed;
    gFloorKey.round = (long)gC->round;
    gFloorKey.taken = gC->takenSeq;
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
    gFloorKey.taken = gC->takenSeq;
}

/* Did the tiles change since the last picture?  A blast on a Mac SE takes four,
 * as all in one took too long: the fire, its arms' ends, what it broke, and
 * the panel (gSpread 3 to 0).  The next waits until that is through. */
static int NewTiles(void)
{
    short was = gSpread;

    if (was) gSpread--;
    if (gC->tileSeq == gTileSeq) return FALSE;
    if (!was && gC->lit && gGame.isMacSE && !gFull) gSpread = 3;
    if (gSpread > 1) return FALSE;
    gTileSeq = gC->tileSeq;
    return TRUE;
}

/* Take the theme and map as they are now; restore what needs restoring. */
static void SyncField(void)
{
    short theme = Map_Theme(gC->mMap);
    int tiles;

    if (theme != gTheme || gFull) {
        gTheme = theme;
        Renderer_SetTheme(theme);
        gFull = TRUE;
    }
    tiles = NewTiles() || gFull;
    /* the renderer finds the tiles that changed and marks them itself */
    if (tiles) Renderer_RequestRebuildBackground();
    if (tiles || gFloorKey.seed != gC->seed
        || gFloorKey.round != (long)gC->round)
        ListFloor();
    else if (gFloorKey.taken != gC->takenSeq)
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

static void ScorchSprite(short col, short row)
{
    Renderer_DrawMarks((short)(col * gGame.tileSize),
                       (short)(row * gGame.tileSize), ART_MARK_SCORCH, 0);
}

/* What the ends of the fire to come hang on: cheap to take, each frame. */
typedef struct {
    unsigned short tiles, bombs, lit, at;   /* lit: in their last second */
} DangerKey;

static DangerKey DangerNow(void)
{
    DangerKey key;
    short k, n = (short)Round_LiveBombs();

    key.tiles = gC->tileSeq;
    key.bombs = gC->bombSeq;
    key.lit = key.at = 0;
    for (k = 0; k < n; k++) {
        const CBomb *b = &gC->bombs[gC->live[k]];

        if (b->fuse <= DANGER_TICKS) key.lit++;
        key.at = (unsigned short)(key.at * 3 + b->col + b->row * MAP_COLS);
    }
    return key;
}

/* Where the fire about to come will end, anybody's bomb.  Where that is
 * stamped into the floor, what lies on it (a power-up, say) would hide one:
 * that tile has it drawn on top as well. */
static TileBits gEnds[MAP_ROWS];     /* where the fire to come will end */
static TileBits gFire[MAP_ROWS];     /* and all it will burn */

/* Finds them; is there one? */
static int FindEnds(const DangerKey *key, short marks)
{
    int any = 0;
    short r;

    memset(gEnds, 0, sizeof(gEnds));
    memset(gFire, 0, sizeof(gFire));
    /* a bomb set off by another flashes with it, marks or none */
    if (key->lit) Round_Danger(gEnds, gFire);
    if (!marks) memset(gEnds, 0, sizeof(gEnds));
    for (r = 0; r < MAP_ROWS; r++) any |= gEnds[r];
    return any;
}

static void DrawScorches(void)
{
    static DangerKey was;
    static int any, shown = -1;
    DangerKey key = DangerNow();
    short r, c, n = (short)Screens_BlastMarks();
    const FloorCell *f = gFloor;
    int had = any;

    /* on a Mac SE a mark stays until the arm's end burns there */
    if (shown != n || (gSpread < 3 && memcmp(&key, &was, sizeof(key)) != 0)) {
        was = key;
        shown = n;
        any = FindEnds(&key, n);
    }
    if (!any && !had) return;   /* most frames */
    if (Renderer_StampScorches(gEnds)) {
        for (n = gFloorCount; n > 0; n--, f++) {
            if (gEnds[f->r] & (1 << f->c)) ScorchSprite(f->c, f->r);
        }
        return;
    }
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; gEnds[r] && c < MAP_COLS; c++) {
            if (gEnds[r] & (1 << c)) ScorchSprite(c, r);
        }
    }
}

/* A robot played here would hide the mark it stands on: draw it again. */
static void DrawUnderFeet(void)
{
    short i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        short c, r;

        if (!a->alive || !HereAs(a)) continue;
        c = (short)((a->x + UNIT / 2) / UNIT);
        r = (short)((a->y + UNIT / 2) / UNIT);
        if (gEnds[r] & (1 << c)) ScorchSprite(c, r);
    }
}

/* Where the crates of those who are out are about to stand. */
static void DrawComing(void)
{
    short ts = gGame.tileSize, i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        const Shove *v = &gC->shove[i];

        if (v->mark > 0)
            Renderer_DrawMarks((short)(v->cell % MAP_COLS * ts),
                               (short)(v->cell / MAP_COLS * ts),
                               ART_MARK_COMING, 0);
    }
}

/* Those who are out, on the rim, between the tile they leave and the next. */
static void DrawRim(void)
{
    short ts = gGame.tileSize, i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        short c, r, nc, nr, part, at, hop;

        if (gC->a[i].alive || !Spark_On(i)) continue;
        at = gC->spark[i].at;
        part = (short)((short)((at % UNIT) * ts) / UNIT);
        at = (short)(at / UNIT);
        Spark_RimCell(at, &c, &r);
        Spark_RimCell((at + 1) % RIM_CELLS, &nc, &nr);
        /* a taunting spark jumps, on the top edge down: the board ends
         * above it */
        hop = (short)(Session_Taunting(i) && (gC->now & 8) ? ts / 4 : 0);
        if (!r) hop = (short)-hop;
        Renderer_DrawMarks((short)(c * ts + (nc - c) * part),
                           (short)(r * ts + (nr - r) * part - hop),
                           ART_MARK_SPARK, gC->a[i].colour);
    }
}

/* The tiles the walls take next, marked: and all through their rest before
 * the middle, where they will start on it. */
static void DrawWallsToCome(void)
{
    short n;
    int rest = gC->closed == Map_CloseField() &&
               Round_ClosingIn(0) > CLOSE_WARN;

    for (n = 0; n < CLOSE_AHEAD; n++) {
        short wc, wr;
        int c, r;

        if (rest) {
            Map_CloseCell(gC->closeFrom, gC->closed + n, &c, &r);
            if (gC->map.tiles[r][c] != TILE_WALL)
                Renderer_DrawFalling((short)c, (short)r);
        } else if (Round_ClosingAt(n, &wc, &wr)) {
            Renderer_DrawFalling(wc, wr);
        }
    }
}

/* What a player here is told (tips.h), at the top of the field. */
static const char *gTipNow;         /* the line to show, or NULL */
static int gTipFlat;        /* it is in the background, not to be drawn */

static void ShowTip(void)
{
    gTipNow = Tips_Step(gGame.deltaTicks);
    gTipFlat = Renderer_StampTop(gTipNow);
}

static void DrawTip(void)
{
    short mid = (short)(gGame.playWidth / 2), w;

    if (gTipNow == NULL || gTipFlat) return;
    /* on a box of its own: words alone are lost on the ice */
    w = (short)(Renderer_TextWidth(gTipNow, UI_NORMAL) + 24);
    Ui_Frame(UIS_TAG, 0, (short)(mid - w / 2), 0, w,
             (short)(Renderer_LineHeight(UI_NORMAL) + 2));
    Renderer_DrawText(mid, 1, gTipNow, UI_NORMAL, UI_CENTRE, UI_WHITE);
}

/* The border's life: what is left of the time, so on a Mac SE it waits while
 * something burns. */
static void DrawLife(void)
{
    LifeCell cell[LIFE_PLACES];
    int n;

    if (gTipNow != NULL || (gGame.isMacSE && gC->lit)) return;
    for (n = Anim_Life(gTheme, cell) - 1; n >= 0; n--)
        Renderer_DrawLife(cell[n].c, cell[n].r, cell[n].frame);
}

static void DrawFloor(void)
{
    const FloorCell *f = gFloor;
    short n;

    DrawLife();
    Renderer_DrawPowerups(gFloor, gFloorCount, (short)Anim_PowerFrame(0, 0));
    for (n = gC->lit ? gFloorCount : 0; n > 0; n--, f++) {
        if (gC->crumbleT[f->r][f->c])
            Renderer_DrawCrumble(f->c, f->r,
                                 (short)Anim_CrumbleFrame(gC, f->c, f->r));
    }
    if (gC->closeFrom != CLOSE_UNSET) DrawWallsToCome();
    DrawComing();
    DrawScorches();
    ShowTip();
}

/* This frame's bombs, listed once: they are drawn, and then every player is
 * held against them. */
typedef struct {
    short px, py, frame;
    short look, colour;         /* ART_MARK_*, and whose it is */
} BombSeen;

static BombSeen gBomb[MAX_BOMBS];
static short gBombCount;

static void DrawBombs(void)
{
    const unsigned char *live = gC->live;
    BombSeen *s = gBomb;
    short n, back, ts = gGame.tileSize;

    for (n = (short)Round_LiveBombs(); n > 0; n--) {
        const CBomb *b = &gC->bombs[*live];

        s->px = (short)(b->col * ts);
        s->py = (short)(b->row * ts);
        if (b->slideT) {
            back = (short)((short)(b->slideT * ts) / (short)SLIDE_TICKS);
            s->px = (short)(s->px - b->slideC * back);
            s->py = (short)(s->py - b->slideR * back);
        }
        s->frame = (short)((gFire[b->row] & (1 << b->col)) != 0
                               ? Anim_BombDue(b) : Anim_BombFrame(b));
        s->look = (short)Anim_BombLook(b);
        s->colour = gC->a[*live++ / BOMBS_PER_SLOT].colour;
        Renderer_DrawBombFrame(s->px, s->py, s->frame, s->look, s->colour);
        s++;
    }
    gBombCount = (short)(s - gBomb);
}

/* What stands on it: bombs, then the flames over them.  On the Mac SE a blast
 * grows: its ends come one picture after the rest (NewTiles). */
static void DrawThings(void)
{
    const short fresh = (short)(gGame.isMacSE ? FLAME_TICKS : 0);
    unsigned short rows = gC->lit;
    short r;

    DrawBombs();
    for (r = 0; rows; r++, rows >>= 1) {
        if (rows & 1)
            Renderer_DrawFlames(r, gC->flameT[r], gC->flamePiece[r],
                                Anim_FlameFrames(), fresh);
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
        Renderer_DrawBombOver(b->px, b->py, b->frame, b->look, b->colour);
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

/* Until play starts, each player at this computer and an ally has a tag over
 * their robot, or under it on the top row.  Nothing is drawn once play starts. */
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

        if (!(here && a->kind == KIND_HUMAN) && !Ally(i)) continue;
        y = (short)(Pixels(a->y) - ts / 2 - line);
        if (y < 0) y = (short)(Pixels(a->y) + ts + 1);
        tag = !here ? "ALLY" : gC->nlocal < 2 ? "YOU" : here == 2 ? "2" : "1";
        x = (short)(Pixels(a->x) + ts / 2);
        w = (short)(Renderer_TextWidth(tag, UI_NORMAL) + 14);
        Ui_Frame(UIS_TAG, 1, (short)(x - w / 2), (short)(y - 1), w,
                 (short)(line + 2));
        Renderer_DrawText(x, y, tag, UI_NORMAL, UI_CENTRE, UI_WHITE);
    }
}

static void DrawPuff(void)
{
    short x, y;

    if (Anim_Puff(&x, &y))
        Renderer_DrawMarks(Pixels(x), Pixels(y), ART_MARK_PUFF, 0);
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
    DrawUnderFeet();
    DrawEffects(FALSE);
    DrawPuff();
    DrawRim();
    Renderer_EndSpriteDraw();
    DrawBanner(banner, lift);
    DrawTags();
    DrawTip();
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

    if (!gC->matchOver || gC->matchRound >= Match_RoundsMost(gC->mBestOf)) return 0;
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->scores[i] >= Match_WinsNeeded(gC->mBestOf)) return 0;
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

/* The winner, or on the winner's side. */
static int Won(int i, short winner)
{
    return winner < MAX_PLAYERS && Round_Team(i) == Round_Team(winner);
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
        } else if (gC->scores[i] == best &&
                   !(gC->mTeams && over && Won(i, winner))) {
            leaders++;
        }
    }
    *players = n;
    if (stayed >= 0) return stayed;
    return (short)(over && (leaders != 1 || !best) ? WINNER_DRAW : winner);
}

/* What keeps this computer from going on, or NULL. */
static const char *Waiting(void)
{
    if (gC->phase == PHASE_MATCH || gC->matchOver) return NULL;
    if (gC->watching)
        return Session_SeatFree() ? "You play next round" : "No free seat yet";
    return Session_IsReferee() ? NULL : "Next round in a moment";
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
        if (gC->a[i].kind == KIND_HUMAN && !gC->a[i].localIdx)
            now->robot[i].said = Screens_Word(gC->a[i].ip);
        now->robot[i].pose = (Won(i, winner)
            ? Anim_DancePose() : Anim_LoserPose(i, winner < MAX_PLAYERS));
    }
    now->trophy = over ? (short)Anim_TrophyLift() : 0;
    now->iris = Screens_Iris();
    now->asked = (short)Asked();
    now->confetti = (short)Anim_ConfettiStep();
    if (now->asked || !Waiting()) now->beat = Ui_SparkBeat();
    if (over && Anim_Full()) now->hang = (short)(gC->now / 6 & 15);
    for (i = 0; i < MAX_PLAYERS; i++)
        now->cups[i].score = (short)Anim_Score(gC, i, &now->cups[i].lift);
}

/* What the winner did to the match: how it was won is in the words. */
static const char *Feat(void)
{
    static const char *const kFeat[3] = {
        "WINS THE MATCH!", "SWEEPS THE MATCH!", "WINS BY A WHISKER!"
    };

    return kFeat[Match_How()];
}

/* The heading, on a sign as wide as its words. */
static void CardSign(short id, short words, const char *text)
{
    LayPlace sign, at;
    short w;

    Ui_Place(id, 0, 0, &sign);
    Ui_Place(words, 0, 0, &at);
    w = (short)(Ui_HeadWidth(text) + sign.w);
    Ui_Frame(UIS_BOARD, 0, (short)(at.x - w / 2), sign.y, w, sign.h);
    Ui_Head(at.x, at.y, text);
}

/* The robot's name in capitals, as headings are written. */
static void Shout(short i, char *out, long size)
{
    GkText_Copy(out, size, Screens_RobotName(gC->a[i].colour));
    for (; *out; out++) *out = (char)toupper((unsigned char)*out);
}

/* Why the round went as it did, from the counts END carried.  Returns the
 * reason's mark in the sheet of marks, or -1. */
static short Reason(short winner, char *out, long size)
{
    const Tally *t = &gC->tally;
    const char *name, *rival;

    if (WonByLeaving()) {
        GkText_Copy(out, size, "The others left.");
        return -1;
    }
    if (winner >= MAX_PLAYERS) {
        GkText_Form(out, size, "Round %d, first to %d", gC->matchRound,
                  Match_WinsNeeded(gC->mBestOf));
        return -1;
    }
    name = Screens_RobotName(gC->a[winner].colour);
    rival = Screens_RobotName(gC->a[t->rival].colour);
    if (t->why == WHY_KNOCKS) {
        GkText_Form(out, size,
                  "The stones fell. %s beat %s on knockouts, %d to %d.",
                  name, rival, t->knocks[winner], t->than);
        return 3;
    }
    if (t->why == WHY_CRATES) {
        GkText_Form(out, size,
                  "The stones fell. %s beat %s on crates, %d to %d.",
                  name, rival, t->crates[winner], t->than);
        return 4;
    }
    if (t->why == WHY_LOT) {
        GkText_Form(out, size, "The stones fell, all even. %s won by luck.",
                  name);
        return 6;
    }
    GkText_Copy(out, size, "Last one standing");
    return 7;
}

/* The reason on its strip, its mark before the words and both centred. */
static void CardReason(short winner)
{
    char text[UI_WORDS_MAX];
    int se = Ui_Size() == LAY_SE;
    short mark = Reason(winner, GK_FIELD(text));
    short pad = Ui_Scaled((short)(se ? 18 : 22));
    short shift = (short)(mark < 0 ? 0 : se ? 9 : 11);
    LayPlace at;
    short w;

    Ui_Box(UI_CARD_REASON, 0, 0, UIS_STEEL, 0);
    Ui_Place(UI_CARD_REASON_T, 0, 0, &at);
    if (mark >= 0) {
        w = Renderer_TextWidth(text, at.size);
        if (w > at.w) w = at.w;
        Ui_Cell(UIS_MARK, 0, mark, (short)(at.x - (w + pad) / 2),
                (short)(at.y - (se ? 1 : 0)), UI_INK_WHITE);
    }
    Ui_Words(UI_CARD_REASON_T, shift, 0, text, UI_WHITE | UI_PLAIN);
}

/* Who won, in capitals. */
static void WonWords(int over, short winner, char *out, int size)
{
    char name[24], mate[24];

    if (winner >= MAX_PLAYERS) {
        GkText_Copy(out, size, over ? "THE MATCH IS DRAWN" : "THE ROUND IS DRAWN");
    } else if (gC->mTeams) {
        Shout((short)(winner & ~1), GK_FIELD(name));
        Shout((short)(winner | 1), GK_FIELD(mate));
        GkText_Form(out, size, "%s AND %s WIN THE %s", name, mate,
                  over ? "MATCH!" : "ROUND");
    } else {
        Shout(winner, GK_FIELD(name));
        GkText_Form(out, size, "%s %s", name, over ? Feat() : "WINS THE ROUND");
    }
}

static void CardTitle(int over, short winner)
{
    char text[UI_WORDS_MAX];

    WonWords(over, winner, GK_FIELD(text));
    if (over) {
        CardSign(UI_MATCH_SIGN, UI_MATCH_SIGN_T, text);
        Evening_Say(GK_FIELD(text));
        if (text[0]) {
            Ui_Box(UI_MATCH_TONIGHT, 0, 0, UIS_STEEL, 0);
            Ui_Words(UI_MATCH_TONIGHT_T, 0, 0, text, UI_WHITE | UI_PLAIN);
        }
        return;
    }
    CardSign(UI_CARD_SIGN, UI_CARD_SIGN_T, text);
    CardReason(winner);
}

/* Paper strips and squares that tumble, behind the characters. */
__attribute__((cold))           /* small, not quick */
static void CardConfetti(void)
{
    static short loose;         /* slips shown outside the card's picture */
    const short was = loose;
    short x, y, turn, i;
    short unit = (short)(gGame.tileSize / 8);

    for (i = 0; Anim_Confetti(i, &x, &y, &turn); i++) {
        short full = (short)(i % 3 ? unit : unit * 2);      /* strip, square */
        short w = (short)(full * turn / 4), colour = (short)((i + i / 4) % 4);
        short h = (short)(unit * 2 + unit / 2 * (i % 2));

        x = (short)((long)x * gGame.winWidth / 1000);
        y = (short)((long)y * gGame.winHeight / 1000);
        /* cut from paper; the SE has black and white slips instead */
        if (Ui_Size() == LAY_COLOUR &&
            Ui_Cell(UIS_PAPER, (short)((i % 3 ? 4 : 0) + 4 - turn), colour,
                    (short)(x - unit * 3 / 2), y, UI_INK_BLACK)) continue;
        if (w < 1) w = 1;
        x = (short)(x - w / 2);
        if (Renderer_SlipsLoose()) {
            UiRect *to = &gPieces[was + i];

            to->left = x;
            to->top = y;
            to->right = (short)(x + w);
            to->bottom = (short)(y + h);
        } else {
            Renderer_DrawPaper(x, y, w, h, (short)(UI_P0 + colour));
        }
    }
    if (Renderer_SlipsLoose()) loose = Renderer_Slips(gPieces, was, i);
}

/* Where the players stand on the card: their slots from the left, the
 * winner of a match in the middle.  Returns how many. */
static short CardOrder(short winner, int over, short *slot)
{
    short i, n = 0, k, mid;

    for (i = 0; i < MAX_PLAYERS; i++)
        if (gC->a[i].kind != KIND_NONE) slot[n++] = i;
    mid = (short)((n - 1) / 2);
    for (k = 0; over && k < n; k++) {
        if (slot[k] != winner) continue;
        slot[k] = slot[mid];
        slot[mid] = winner;
        break;
    }
    return n;
}

/* The k-th player's middle, from the window's, in the table's pixels. */
static short CardMiddle(short k, short n)
{
    return Layout_Column(Ui_Size(), k, n);
}

/* One that was won, on a white card: on the Mac SE dark, as the icon is white. */
static void Trophy(short x, short y)
{
    if (!Ui_Cell(UIS_CUP, 0, 1, x, y, UI_INK_BLACK))
        Renderer_DrawIcon(x, y, ART_ICON_TROPHY);
}

/* A trophy for each win the match takes, those not yet won as places. */
static void CardCups(int i, short mid, short top, const Card *now)
{
    short need = (short)(Match_WinsNeeded(gC->mBestOf));
    short k, x;
    LayPlace cup;

    Ui_Place(UI_CARD_CUP, 0, top, &cup);
    x = (short)(Ui_Scaled(mid) - need * cup.w / 2 + Ui_Scaled(1));
    for (k = 0; k < need; k++, x = (short)(x + cup.w)) {
        short won = (short)(k < now->cups[i].score), y = cup.y;

        if (k == now->cups[i].score - 1) y = (short)(y - Pixels(now->cups[i].lift));
        if (won) Trophy(x, y);
        else (void)Ui_Cell(UIS_CUP, 0, 0, x, y, UI_INK_BLACK);
    }
}

/* One of the two counts, after its mark; the one that decided the round is
 * lit. */
typedef struct {
    short lit, mark, words, icon;
} Count;

static const Count kOut = { UI_CARD_OUT_LIT, UI_CARD_OUT_MARK, UI_CARD_OUT,
                            3 };
static const Count kCrates = { UI_CARD_BOX_LIT, UI_CARD_BOX_MARK, UI_CARD_BOX,
                               4 };

static void CardCount(const Count *c, short mid, short top, unsigned count,
                      int decided)
{
    char text[8];
    int se = Ui_Size() == LAY_SE;
    LayPlace lit;

    if (decided) {
        Ui_Place(c->lit, mid, top, &lit);
        Renderer_DrawPaper(lit.x, lit.y, lit.w, lit.h,
                           (short)(se ? UI_INK : UI_ACCENT));
    }
    Ui_Piece(c->mark, mid, top, UIS_MARK, 0, c->icon, UI_INK_BLACK);
    GkText_Form(GK_FIELD(text), "%d", count);
    Ui_Words(c->words, mid, top, text,
             (short)(decided && se ? UI_WHITE | UI_PLAIN : UI_INK));
}

/* Whose robot it is: the person's name, or the computer's level. */
static const char *CardWho(int i, int left)
{
    static const char *const kBot[3] = {
        "Bot, easy", "Bot, normal", "Bot, hard"
    };
    const Actor *a = &gC->a[i];
    const char *name;

    if (left) return "Left the match";
    if (a->kind == KIND_BOT) return kBot[gC->mBotLevel % 3];
    if (a->ip == gC->myIp) return a->localIdx ? "You, player 2" : "You";
    name = Peer_NameAt(a->ip);
    return name ? name : "Another player";
}

/* Who or what put them out, or NULL. */
static const char *CaughtBy(int i)
{
    static char text[UI_WORDS_MAX];
    int by = gC->tally.by[i], chain = gC->tally.chain[i];

    if (by == CAUGHT_WALL) return "Caught by a stone";
    if (by >= MAX_PLAYERS) return NULL;
    if (chain < MAX_PLAYERS && chain != by) {
        GkText_Form(GK_FIELD(text), "%s set it off",
                  Screens_RobotName(gC->a[chain].colour));
    } else if (by == i) {
        return gC->a[i].ip == gC->myIp && gC->a[i].kind == KIND_HUMAN
               ? "By your own bomb" : "By its own bomb";
    } else {
        GkText_Form(GK_FIELD(text), "Caught by %s",
                  Screens_RobotName(gC->a[by].colour));
    }
    return text;
}

/* The match's award of slot i, or NULL. */
static const char *Award(int i)
{
    static const char *const kText[] = {
        NULL, "Top blaster", "Crate king", "First blood", "Own worst enemy",
        "Gentle soul"
    };

    return kText[Tally_Award(i)];
}

/* The crate a player stands on, the winner's higher, and on its front their
 * name, wins and counts.  `top` is the crate's, in the table's pixels. */
static void CardPlate(int i, short mid, short top, int won, const Card *now)
{
    int why = won ? gC->tally.why : WHY_NONE;
    int over = now->over;
    const char *who = CardWho(i, now->left[i]);
    /* on that line: how they went, or at the end their award */
    const char *caught = now->left[i] ? NULL : over ? Award(i) : CaughtBy(i);
    char name[UI_WORDS_MAX];
    const Actor *a = &gC->a[i];

    /* which takes the line of who plays: that goes by the name */
    GkText_Copy(GK_FIELD(name), Screens_RobotName(a->colour));
    if (caught) {
        if (HereAs(a)) GkText_Add(GK_FIELD(name), HereAs(a) == 2 ? " (you 2)"
                                : " (you)");
        who = caught;
    }
    if (now->robot[i].said) who = now->robot[i].said;

    Ui_Box(UI_CARD_PLATE, mid, top, UIS_PLATE, 0);
    Ui_Name(UI_CARD_NAME, mid, top, name, UI_INK);
    Ui_Name(UI_CARD_WHO, mid, top, who, UI_INK);
    CardCups(i, mid, top, now);
    CardCount(&kOut, mid, top,
              over ? gC->tally.matchKnocks[i] : gC->tally.knocks[i],
              !over && why == WHY_KNOCKS);
    CardCount(&kCrates, mid, top,
              over ? gC->tally.matchCrates[i] : gC->tally.crates[i],
              !over && why == WHY_CRATES);
}

/* A player face on, on their crate: the winner cheering, the others slumped
 * or applauding. */
static void CardPlayer(int i, short mid, int won, const Card *now)
{
    LayPlace crate, foot, cup;
    short id = won ? UI_CARD_WON : UI_CARD_LOST;
    short size = Ui_Size();
    LayPlace at, step;

    Ui_Place(UI_CARD_STEP, 0, 0, &step);
    if (Renderer_Untouched((short)(Ui_Scaled(mid) - step.x / 2), 0, step.x,
                           gGame.winHeight)) return;
    Layout_Get(size, id, &at);
    Ui_Box(id, mid, 0, UIS_CRATE, 0);
    Ui_Place(id, mid, 0, &crate);
    Ui_Place(UI_CARD_FOOT, 0, 0, &foot);
    Renderer_DrawActorBig(gC->a[i].colour, Ui_Scaled(mid),
                          (short)(crate.y + foot.y), (short)now->robot[i].pose, 2);
    CardPlate(i, mid, at.y, won, now);
    if (won && now->over) {     /* the match: a trophy drops in */
        Ui_Place(UI_MATCH_TROPHY, mid, 0, &cup);
        /* half before the light, half before the dark wall: with its rim */
        Renderer_DrawIcon(cup.x, (short)(cup.y - Pixels(now->trophy)),
                          ART_ICON_TROPHY);
    }
}

/* Light behind the winner. */
static void CardLight(short mid)
{
    Ui_Piece(UI_CARD_RAYS, mid, 0, UIS_RAYS, 0, 0, UI_INK_WHITE);
}

/* Everyone who played, side by side. */
static void CardTable(short winner, const Card *now)
{
    short slot[MAX_PLAYERS];
    short n = CardOrder(winner, now->over, slot), k;

    if (now->over)
    {
        if (Anim_Full()) Ui_Hang(UI_MATCH_BUNTING, UIS_BUNTING);
        else Ui_Piece(UI_MATCH_BUNTING, 0, 0, UIS_BUNTING, 0, 0, UI_INK_BLACK);
    }
    for (k = 0; k < n; k++)
        if (Won(slot[k], winner)) CardLight(CardMiddle(k, n));  /* two, in teams */
    if (winner < MAX_PLAYERS && !Renderer_SlipsLoose()) CardConfetti();
    CardTitle(now->over, winner);
    for (k = 0; k < n; k++)
        CardPlayer(slot[k], CardMiddle(k, n), Won(slot[k], winner), now);
}

static void Chosen(short id)
{
    LayPlace p;

    Ui_Place(id, 0, 0, &p);
    Ui_Spark(&p);
}

/* Under the buttons: what one can say to the others. */
static void Say(void)
{
    char text[UI_WORDS_MAX];

    Screens_SayWords(GK_FIELD(text));
    Ui_Words(UI_CARD_SAY, 0, 0, text, UI_WHITE);
}

static void CardButtons(int over)
{
    const char *wait = Waiting();
    const char *next = over ? "Play again" : gC->matchOver ? "Go on"
                                                           : "Next round";
    short state = (short)(wait ? UI_BTN_OFF : UI_BTN_CHOSEN);

    Ui_Button(HIT_GO_ON, UI_CARD_GO, 0, 0, state);
    if (wait) {
        Ui_Words(UI_CARD_WAIT, 0, 0, wait, Ui_Ink(state));
    } else {
        Chosen(UI_CARD_GO);
        Ui_Cap(UI_CARD_GO_CAP, "Return");
        Ui_Words(UI_CARD_GO_T, 0, 0, next, UI_INK);
    }
    Ui_Button(HIT_LEAVE, UI_CARD_LEAVE, 0, 0, UI_BTN_REST);
    Ui_Cap(UI_CARD_LEAVE_CAP, "Esc");
    Ui_Words(UI_CARD_LEAVE_T, 0, 0, over ? "Title" : "Leave", UI_INK);
    if (!Session_Alone())
        Say();
}

/* The question, in the buttons' place. */
static void CardAsk(void)
{
    Ui_Box(UI_CARD_ASK, 0, 0, UIS_HAZARD, 0);
    Ui_Words(UI_CARD_ASK_T, 0, 0, "Leave the match?",
             (short)((Ui_Size() == LAY_SE ? UI_WHITE : UI_ACCENT) | UI_PLAIN));
    Ui_Words(UI_CARD_ASK_T2, 0, 0, Session_Alone() ? "You give up the match." : "The others play on.",
             UI_WHITE | UI_PLAIN);
    Ui_Button(HIT_LEAVE, UI_ASK_LEAVE, 0, 0, UI_BTN_REST);
    Ui_Cap(UI_ASK_LEAVE_CAP, "Esc");
    Ui_Words(UI_ASK_LEAVE_T, 0, 0, "Leave", UI_INK);
    Ui_Button(HIT_STAY, UI_ASK_STAY, 0, 0, UI_BTN_CHOSEN);
    Chosen(UI_ASK_STAY);
    Ui_Words(UI_ASK_STAY_T, 0, 0, "Stay", UI_INK);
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
        out[i].left = (short)(x - unit * 3 / 2 - 1);
        out[i].right = (short)(x + unit * 3 / 2 + 1);
        out[i].top = y;
        out[i].bottom = (short)(y + unit * 3);
    }
    return i;
}

/* What of player i's column a pose, or the cups, take. */
static void RobotRect(short mid, int won, UiRect *out)
{
    LayPlace crate, foot;
    short t = gGame.tileSize;

    Ui_Place(won ? UI_CARD_WON : UI_CARD_LOST, mid, 0, &crate);
    Ui_Place(UI_CARD_FOOT, 0, 0, &foot);
    out->left = (short)(Ui_Scaled(mid) - t);
    out->right = (short)(Ui_Scaled(mid) + t);
    out->bottom = (short)(crate.y + foot.y);
    out->top = (short)(out->bottom - 3 * t);
}

static void CupsRect(short i, short mid, int won, const Card *now,
                     UiRect *out)
{
    LayPlace at, cup;
    short need = (short)(Match_WinsNeeded(gC->mBestOf));
    short lift = now->cups[i].lift > gCard.cups[i].lift ? now->cups[i].lift : gCard.cups[i].lift;

    Layout_Get(Ui_Size(), won ? UI_CARD_WON : UI_CARD_LOST, &at);
    Ui_Place(UI_CARD_CUP, 0, at.y, &cup);
    out->left = (short)(Ui_Scaled(mid) - need * cup.w / 2);
    out->right = (short)(Ui_Scaled(mid) + need * cup.w / 2 + Ui_Scaled(2));
    out->top = (short)(cup.y - Pixels(lift));
    out->bottom = (short)(cup.y + cup.h);
}

/* The line a word is said on. */
static void WordRect(short mid, int won, UiRect *out)
{
    LayPlace at, who;

    Layout_Get(Ui_Size(), won ? UI_CARD_WON : UI_CARD_LOST, &at);
    Ui_Place(UI_CARD_WHO, mid, at.y, &who);
    out->left = (short)(who.x - who.w / 2);
    out->right = (short)(who.x + who.w / 2);
    out->top = who.y;
    out->bottom = (short)(who.y + Renderer_LineHeight(UI_SMALL));
}

/* The players' columns that differ from the card shown, as rects. */
/* The cup of a match, where it was and where it has dropped to. */
static void TrophyRect(short mid, short lift, UiRect *out)
{
    LayPlace cup;
    short high = lift > gCard.trophy ? lift : gCard.trophy;
    short low = lift > gCard.trophy ? gCard.trophy : lift;

    Ui_Place(UI_MATCH_TROPHY, mid, 0, &cup);
    out->left = cup.x;
    out->right = (short)(cup.x + gGame.tileSize);
    out->top = (short)(cup.y - Pixels(high));
    out->bottom = (short)(cup.y - Pixels(low) + gGame.tileSize);
}

static short ColumnChanges(const Card *now, short winner, UiRect *out)
{
    short slot[MAX_PLAYERS];
    short players = CardOrder(winner, now->over, slot), k, n = 0;

    for (k = 0; k < players; k++) {
        short i = slot[k];
        short mid = CardMiddle(k, players);
        int won = Won(i, winner);       /* two, with two against two */

        if (won && now->trophy != gCard.trophy)
            TrophyRect(mid, now->trophy, &out[n++]);
        if (now->robot[i].pose != gCard.robot[i].pose)
            RobotRect(mid, won, &out[n++]);
        if (now->robot[i].said != gCard.robot[i].said)
            WordRect(mid, won, &out[n++]);
        if (now->cups[i].score != gCard.cups[i].score ||
            now->cups[i].lift != gCard.cups[i].lift)
            CupsRect(i, mid, won, now, &out[n++]);
    }
    return n;
}

/*
 * What of the card shown has changed, as rects: confetti, the players moving,
 * a trophy. 0 if it is something else, and the whole card is due.
 */
static short CardChanges(const Card *now, short winner, UiRect *out)
{
    UiRect *const was = gPieces;
    static short wasCount = -1;
    Card same = *now;
    short i, n = 0, pieces;
    int confetti = !gCardShown || now->confetti != gCard.confetti;

    memcpy(same.robot, gCard.robot, sizeof(same.robot));
    same.trophy = gCard.trophy;
    same.beat = gCard.beat;
    same.confetti = gCard.confetti;
    memcpy(same.cups, gCard.cups, sizeof(same.cups));
    pieces = wasCount;
    if (confetti) {
        for (i = 0; i < pieces; i++) out[n++] = was[i];
        wasCount = winner < MAX_PLAYERS ? PieceRects(was) : 0;
        for (i = 0; i < wasCount; i++) out[n++] = was[i];
    }
    if (!gCardShown || pieces < 0 || wasCount < 0 ||
        /* NOLINTNEXTLINE(bugprone-suspicious-memory-comparison,cert-exp42-c,cert-flp37-c) */
        memcmp(&same, &gCard, sizeof(same)) != 0) return 0;
    n = (short)(n + ColumnChanges(now, winner, &out[n]));
    if (now->beat != gCard.beat) {
        LayPlace p;

        Ui_Place(now->asked ? UI_ASK_STAY : UI_CARD_GO, 0, 0, &p);
        Ui_SparkRect(&p, &out[n++]);
    }
    return n;
}

static void PaintCard(const Card *now)
{
    static UiRect changed[PIECES_MAX * 2 + MAX_PLAYERS * 4];
    short count;
    short players, winner = CardWinner(now->over, &players);

    count = CardChanges(now, winner, changed);
    gCard = *now;
    gCardShown = 1;

    Renderer_SetShake(0, 0);
    if (!Renderer_BeginScreenPatch(changed, count))
        Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_BACKDROP);
    Screens_ClearHits();
    CardTable(winner, now);
    if (now->asked) CardAsk();
    else CardButtons(now->over);
    Screens_SoundOff();
    Screens_DrawIris();
    /* from the field to the card: only now that the card is drawn, so that
     * the black does not last as long as the drawing (a second on an SE) */
    if (!gFull) Renderer_Wipe();
    Renderer_EndScreenDraw();
}

/* What moves on a card: each robot, each one's cups, the button's spark. */
#define TURNS   (2 * MAX_PLAYERS + 1)

static void *Part(Card *c, short what, size_t *size)
{
    if (what == TURNS - 1) {
        *size = sizeof(c->beat);
        return &c->beat;
    }
    if (what < MAX_PLAYERS) {
        *size = sizeof(c->robot[0]);
        return &c->robot[what];
    }
    *size = sizeof(c->cups[0]);
    return &c->cups[what - MAX_PLAYERS];
}

/* A Mac SE has the time for one of them a picture, a match's trophy first: the
 * others take their turns in the next ones, and stay as they are till then. */
static void OneATime(Card *now)
{
    static short turn;
    short k, first = turn;
    int done = now->trophy != gCard.trophy;

    for (k = 0; k < TURNS; k++) {
        short what = (short)((first + k) % TURNS);
        size_t size;
        void *is = Part(now, what, &size);
        const void *was = Part(&gCard, what, &size);

        if (memcmp(is, was, size) == 0) continue;
        if (done) memcpy(is, was, size);    /* it waits */
        else turn = (short)((what + 1) % TURNS);
        done = 1;
    }
}

static void DrawCard(void)
{
    static short slipped = -1;          /* the step its loose confetti is at */
    const int loose = Renderer_SlipsLoose();
    short players, step;
    Card now;

    CardNow(&now);
    step = now.confetti;
    if (loose) {
        now.confetti = 0;
        if (gCardShown) OneATime(&now);
    }
    /* NOLINTNEXTLINE(bugprone-suspicious-memory-comparison,cert-exp42-c,cert-flp37-c) */
    if (!gCardShown || memcmp(&now, &gCard, sizeof(now)) != 0) {
        PaintCard(&now);
        if (now.iris >= RENDERER_IRIS_STEPS) Session_CardSeen(Game_Clock());
    } else if (step == slipped) return;
    slipped = step;
    if (loose && CardWinner(now.over, &players) < MAX_PLAYERS) CardConfetti();
}

void Game_Draw(void)
{
    /* the field stays up for the winner's pose, then the card */
    if (gC->phase > PHASE_PLAY && Game_CardUp()) {
        DrawCard();
        gFull = TRUE;
    } else if (gC->phase >= PHASE_WAIT) {
        gCardShown = 0;
        DrawField();
        if (gC->phase == PHASE_WAIT) Renderer_PrepareMarks();
        /* the card's art comes in under the winner's pose, not in the black
         * before the card (a colour Mac lets it go for a round) */
        if (gC->phase > PHASE_PLAY) {
            Session_CardSeen(gC->now + STALL_TICKS);    /* some time */
            Renderer_Prepare();
        }
    }
}
