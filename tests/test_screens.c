/*
 * test_screens.c -- The screens as a player meets them: keys and clicks in,
 * and what is asked of the renderer out.  The renderer here keeps the words
 * and the bombs it was given, and which parts of the picture may change.
 */
#include "evening.h"
#include "app.h"
#include "artdefs.h"
#include "core.h"
#include "anim.h"
#include "input.h"
#include "layout.h"
#include "panel.h"
#include "letters.h"
#include "renderer.h"
#include "screens.h"
#include "sound.h"
#include "keys.h"
#include <gk_text.h>
#include "../src/sdl_font.h"
#include "test_util.h"
#include "tilemap.h"
#include "ui.h"
#include <stdlib.h>
#include <string.h>

/* I, she and he: three machines on one network */
#define MACHINES 3
#define IP(i) (0x0A000002UL + (unsigned long)(i))

GameState gGame;

/* ==== What was drawn ==== */

typedef struct { char text[UI_WORDS_MAX]; short x, y; } Word;

static Word word[200];
static int words;
/* every sentence there ever was, on the panel too */
static char ever[400][UI_WORDS_MAX];
static int evers;
static UiRect patch[64];
static int patches;             /* 0: all of it */
static short bombLook[MAX_BOMBS];
static int bombsDrawn;

/* The places where life was drawn, and in how many pictures there each. */
static struct { short x, y, last; int changes; } place[16];
static int places;

static void Lives(short x, short y, short pose)
{
    int i;

    for (i = 0; i < places && (place[i].x != x || place[i].y != y); i++) { }
    if (i == 16) return;
    if (i == places) {
        place[places].x = x;
        place[places].y = y;
        place[places].last = pose;
        place[places++].changes = 0;
    }
    if (place[i].last != pose) place[i].changes++;
    place[i].last = pose;
}

static void Remember(const char *text)
{
    int i;

    for (i = 0; i < evers && strcmp(ever[i], text) != 0; i++) { }
    if (i < evers) return;
    CHECK(evers < 400 && strlen(text) < UI_WORDS_MAX, "room for it");
    if (evers < 400) GkText_Copy(GK_FIELD(ever[evers++]), text);
}

static int InPatch(short x, short y)
{
    int i;

    for (i = 0; i < patches; i++)
        if (x >= patch[i].left && x < patch[i].right && y >= patch[i].top &&
            y < patch[i].bottom) return 1;
    return !patches;
}

int Renderer_BeginScreenPatch(const UiRect *rects, short count)
{
    int i, n;

    if (count < 1) return 0;
    CHECK(count <= 64, "no more parts than there is room for");
    memcpy(patch, rects, (size_t)count * sizeof(*rects));
    patches = count;
    for (i = n = 0; i < words; i++)     /* what stood there goes */
        if (!InPatch(word[i].x, word[i].y)) word[n++] = word[i];
    words = n;
    return 1;
}
void Renderer_BeginScreenDraw(void) { patches = 0; words = 0; }
void Renderer_DrawText(short x, short y, const char *text, short size,
                       short align, short colour)
{
    (void)size; (void)align; (void)colour;
    Remember(text);
    if (words == 200 || !InPatch(x, y)) return;
    GkText_Copy(GK_FIELD(word[words].text), text);
    word[words].x = x;
    word[words++].y = y;
}
void Renderer_DrawBombFrame(short x, short y, short frame, short look,
                            short colour)
{
    (void)look; (void)colour;
    Lives(x, y, frame);
    if (bombsDrawn < MAX_BOMBS) bombLook[bombsDrawn] = frame;
    bombsDrawn++;
}
void Renderer_DrawActor(short colour, short x, short y, short pose)
{
    (void)colour;
    Lives(x, y, pose);
}
void Renderer_DrawEffect(short x, short y, short kind, short frame)
{
    (void)kind;
    Lives(x, y, frame);
}
static int breathes, breaths[ART_COLOURS], early[ART_COLOURS];
int Renderer_TitleBreathes(void) { return breathes; }
void Renderer_DrawTitleBreath(short robot, short frame)
{
    breaths[robot]++;
    if (frame == 0) early[robot]++;
}
static HudState hud;            /* as the panel last had it */
/* What the panel writes has room there. */
static void PanelFits(const PanelItem *item)
{
    if (item->kind == PANEL_WORDS &&
        Renderer_TextWidth(item->text, item->at.size) > Ui_Scaled(item->at.w)) {
        printf("    %s\n", item->text);
        CHECK(0, "words wider than their place on the panel");
    }
}

void Renderer_DrawHud(const HudState *h)
{
    int i;

    Panel_Header(Ui_Size(), h, PANEL_ALL, PanelFits);
    for (i = 0; i < MAX_PLAYERS; i++)
        Panel_Slot(Ui_Size(), h, i, PANEL_ALL, PanelFits);

    hud = *h;
    Remember(h->title);
    Remember(h->note);
    for (i = 0; i < MAX_PLAYERS; i++) Remember(h->slot[i].name);
}
void Renderer_TitleLids(short robot, UiRect *at)
{
    (void)robot;
    memset(at, 0, sizeof(*at));
}
short Renderer_TextWidth(const char *text, short size)
{
    static const char kRow[] = { 0, 2, 3, 1 };      /* UI_SMALL, _NORMAL, ... */
    int i, w = 0;

    for (; *text; text++) {
        i = *text < ' ' || *text > '~' ? '?' - ' ' : *text - ' ';
        w += gGame.tileSize < 64 ? kLetters[!gGame.isMacSE][(int)kRow[size]][i]
                                 : kSdlFont[size == UI_STRONG ? 0 : size][i].adv;
    }
    return (short)w;
}

/* The rest draws nothing.  Kept to one line each: there is no more to say. */
#define NOTHING(name, args) void name args {}
#define ALWAYS(type, name, args, value) type name args { return value; }
/* NOLINTBEGIN(misc-unused-parameters) */
NOTHING(Renderer_BeginFrame, (void))
NOTHING(Renderer_EndFrame, (void))
NOTHING(Renderer_BeginSpriteDraw, (void))
NOTHING(Renderer_EndSpriteDraw, (void))
static int drawing;             /* so many ticks still, until it is shown */
static void Meanwhile(void);
void Renderer_EndScreenDraw(void) { Meanwhile(); }
NOTHING(Renderer_KeepScreen, (void))
static int loading;             /* ... and so many, once, to read in the art */
void Renderer_Prepare(void)
{
    drawing += loading;
    loading = 0;
    Meanwhile();
}
NOTHING(Renderer_PrepareMarks, (void))
static int rebuilds;
void Renderer_RequestRebuildBackground(void) { rebuilds++; }
NOTHING(Renderer_ShowSoFar, (void))
NOTHING(Renderer_Wipe, (void))
NOTHING(Renderer_DrawSplashBackground, (void))
NOTHING(Renderer_SetTheme, (short t))
NOTHING(Renderer_DrawTitleLids, (short r))
NOTHING(Renderer_DrawTitleWind, (unsigned short b))
NOTHING(Renderer_DrawPicture, (short p))
NOTHING(Renderer_SetShake, (short x, short y))
NOTHING(Renderer_MarkDirty, (short c, short r))
NOTHING(Renderer_DrawFalling, (short c, short r))
NOTHING(Renderer_DrawTile, (short x, short y, short l))
NOTHING(Renderer_DrawFire, (short x, short y, short p, short f))
NOTHING(Renderer_DrawLife, (short c, short r, short f))
NOTHING(Renderer_DrawCrumble, (short c, short r, short f))
static int circles;
void Renderer_DrawIris(short x, short y, short s) { circles++; }
NOTHING(Renderer_DrawIcon, (short x, short y, short i))
NOTHING(Renderer_DrawShield, (short x, short y, short f))
NOTHING(Renderer_DrawActorBlink, (short c, short x, short y, short p))
NOTHING(Renderer_DrawMarks, (short x, short y, short l, short c))
NOTHING(Renderer_DrawPowerup, (short c, short r, short t, short f))
NOTHING(Renderer_DrawPowerups, (const FloorCell *c, short n, short f))
NOTHING(Renderer_DrawActorBig, (short c, short x, short b, short p, short t))
NOTHING(Renderer_DrawBombOver, (short x, short y, short f, short l, short c))
NOTHING(Renderer_DrawPaper, (short x, short y, short w, short h, short c))
NOTHING(Renderer_DrawBox, (short k, short x, short y, short w, short h, short s))
NOTHING(Renderer_UiRepeat, (short x, short y, short w, short h, short a, short b))
static int rowsLit, freshFire;
void Renderer_DrawFlames(short r, const unsigned char *l,
                         const unsigned char *p, const unsigned char *f,
                         short fresh)
{
    (void)r; (void)l; (void)p; (void)f;
    rowsLit++;
    freshFire = fresh;
}
ALWAYS(int, Renderer_RecallScreen, (void), 0)
ALWAYS(int, Renderer_Untouched, (short x, short y, short w, short h), 0)
ALWAYS(int, Renderer_SlipsLoose, (void), gGame.isMacSE)
ALWAYS(short, Renderer_Slips, (UiRect *slips, short was, short n), n)
ALWAYS(int, Renderer_StampScorches, (const TileBits *w), 1)
ALWAYS(int, Renderer_StampTop, (const char *t), 0)
ALWAYS(int, Renderer_UiRepeats, (short s), 0)
ALWAYS(short, Renderer_LineHeight, (short s), 12)
static int noPieces;            /* memory is short: the sheets do not come */
ALWAYS(int, Renderer_UiPart, (short s, const UiRect *p, short x, short y, short i), !noPieces)
ALWAYS(short, Renderer_UiInkWidth, (short s, short x, short y, short w, short h), w)

NOTHING(Sound_Music, (short t))
static int soundOn = 1;
ALWAYS(int, Sound_IsEnabled, (void), soundOn)
ALWAYS(short, Sound_Volume, (void), 5)

NOTHING(Input_SetLocalPlayers, (short n))
NOTHING(Input_GetIntent, (short i, InputIntent *out))
NOTHING(Game_RequestQuit, (void))
ALWAYS(const char *, App_Autoplay, (void), 0)
NOTHING(App_LogRoom, (const char *s))
ALWAYS(unsigned long, App_Hour, (void), 1000)
ALWAYS(char, App_KeyLetter, (int k), 0)
static int diskFull, writes;
int App_WriteChoices(const unsigned char *b, int n)
{
    writes++;
    return !diskFull;
}

void Choices_Pack(const Choices *c, unsigned char *b)
{
    memset(b, 0, CHOICES_LEN);
    b[0] = c->map;
    memcpy(b + 1, c->won, sizeof(c->won));
}

/* NOLINTEND(misc-unused-parameters) */

static const Choices *kept;     /* from the last launch; 0: none */
static int posted, soundVolume = 5;

int App_ReadChoices(unsigned char *b, int n)
{
    memset(b, 0, (size_t)n);
    return kept ? n : 0;
}

int Choices_Unpack(const unsigned char *b, int n, Choices *c)
{
    (void)b;
    if (n) *c = *kept;
    return n != 0;
}

void Sound_Post(short id) { posted |= 1 << id; }
void Sound_SetEnabled(int on) { soundOn = on; }
void Sound_SetVolume(short v) { soundVolume = v; }

/* ==== The machines ==== */

static Core cores[MACHINES];
static long now = 10000;
static int key = -1;            /* pressed since the last picture */

static int cut;                 /* no message arrives */

long App_Ticks(void) { return now; }
int  Input_WasKeyPressed(unsigned char k) { return k == key; }
void Input_ConsumeFrame(void) { key = -1; }

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    Core *was = gC;
    int i;

    if (cut) return;
    for (i = 0; i < MACHINES; i++) {
        gC = &cores[i];
        if (gC != was && (!ip || ip == IP(i)))
            Session_Message(was->myIp, type, data, len, now);
    }
    gC = was;
}

/* One picture of my machine, dt ticks after the last; theirs go on too. */
static void Picture(int dt)
{
    int i;

    now += dt;
    for (i = 1; i < MACHINES; i++) {
        gC = &cores[i];
        Session_Tick(now, (short)dt);
    }
    gC = &cores[0];
    gGame.deltaTicks = (short)dt;
    bombsDrawn = 0;
    Screens_Update();
    Screens_Draw();
    key = -1;
}

/* They go on while I draw. */
static void Meanwhile(void)
{
    Core *was = gC;
    int i;

    for (; drawing > 0; drawing -= 2) {
        now += 2;
        for (i = 1; i < MACHINES; i++) {
            gC = &cores[i];
            Session_Tick(now, 2);
        }
    }
    gC = was;
}

static void Press(int k)
{
    key = k;
    Picture(2);
}

static const Word *Said(const char *start)
{
    int i;

    for (i = 0; i < words; i++)
        if (strncmp(word[i].text, start, strlen(start)) == 0) return &word[i];
    return 0;
}

static void OthersReady(void)
{
    int i;

    for (i = 1; i < MACHINES; i++) {
        gC = &cores[i];
        gC->ready = 1;
        Session_Changed();
    }
    gC = &cores[0];
}

enum { COLOUR, SE, MODERN };
static int leading;             /* mine is the fastest: the referee */

static void Together(int tier)
{
    int i, k;

    cut = 0;
    gGame.isMacSE = tier == SE;
    gGame.tileSize = (short)(tier == SE ? 24 : tier == COLOUR ? 32 : 64);
    gGame.playWidth = (short)(MAP_COLS * gGame.tileSize);
    gGame.playHeight = (short)(MAP_ROWS * gGame.tileSize);
    gGame.winWidth = (short)(tier == SE ? 512 : gGame.tileSize * 20);
    gGame.winHeight = gGame.playHeight;
    memset(cores, 0, sizeof(cores));
    for (i = 0; i < MACHINES; i++) {
        gC = &cores[i];
        Session_Init(IP(i), "one", leading ? MACHINES - i : i + 1, 7);
    }
    for (i = 0; i < MACHINES; i++) {
        gC = &cores[i];
        for (k = 0; k < MACHINES; k++) Session_PeerUp(IP(k), "one", now);
        Session_EnterLobby();
    }
    gC = &cores[0];
    Screens_Init();
    Screens_TransitionTo(SCREEN_LOBBY);
    Picture(2);
    Picture(200);               /* the iris is open */
}

/* ==== The tests ==== */

/* They are ready and I am not: the seconds until it starts without me go down
 * on the screen. */
static void TestCountdown(int se)
{
    char first[64];
    const Word *w = 0;
    int i;

    Together(se);
    OthersReady();
    for (i = 0; i < 400 && !w; i++) {
        Picture(2);
        w = Said("Starting in ");
    }
    CHECK(w != 0, "it says when it starts");
    if (!w) return;
    strcpy(first, w->text);
    for (i = 0; i < 100; i++) Picture(2);
    w = Said("Starting in ");
    CHECK(w && strcmp(w->text, first) != 0, "and counts");
}

/* The caps under the lobby move when the words of the others are shown again:
 * where one was, nothing is left to be clicked. */
static void TestOldPlace(int se)
{
    const Word *w;
    short x, y;

    Together(se);
    Press(KEY_0);
    Picture(2);
    w = Said("title");
    CHECK(w != 0, "a cap to leave, and its word");
    if (!w) return;
    x = (short)(w->x + Renderer_TextWidth(w->text, 0) - 2); /* its last */
    y = w->y;
    Press(KEY_0);
    Picture(2);
    w = Said("title");
    CHECK(w && w->x + Renderer_TextWidth(w->text, 0) <= x, "it has moved");
    Screens_Click(x, (short)(y + 2));
    Picture(2);
    CHECK_EQ(gGame.currentScreen, SCREEN_LOBBY, "its old place does nothing");
    CHECK(!gC->ready, "nor what lay beside it");
    if (!w) return;
    Screens_Click((short)(w->x + 2), (short)(w->y + 2));
    Picture(2);
    CHECK_EQ(gGame.currentScreen, SCREEN_MENU, "its new one leaves");
}

static int WordUp(const char *text)
{
    const Word *w = Said(text);

    return w && strcmp(w->text, text) == 0;
}

/* Others' words: shown, switched off with 0 so that nobody is pestered, and
 * back; my own I always see. */
static void TestWords(int se)
{
    int i;

    Together(se);
    gC = &cores[1];
    CHECK(Session_Say(1), "she says it");
    gC = &cores[0];
    Picture(2);
    CHECK(WordUp("Ready!"), "her word is shown");
    Press(KEY_0);
    Picture(2);
    CHECK(!Screens_WordsShown() && !WordUp("Ready!"), "0 takes it away");
    for (i = 0; i < 100; i++) Picture(2);
    gC = &cores[1];
    CHECK(Session_Say(3), "she says more");
    gC = &cores[0];
    Picture(2);
    CHECK(Session_Said(IP(1)) == 3 && !WordUp("Well played!"),
          "which is not shown either");
    Press(KEY_2);
    Picture(2);
    CHECK(WordUp("Again!"), "my own is");
    Press(KEY_0);
    Picture(2);
    CHECK(Screens_WordsShown() && WordUp("Well played!"), "0 brings them back");
}

/* A match of mine against bots, `local` of us at this keyboard. */
static void AloneInPlay(int se, int local)
{
    int i;

    Together(se);
    cut = 1;
    for (i = 1; i < MACHINES; i++) Session_PeerDown(IP(i));
    Picture(2);
    CHECK(Session_Alone(), "alone");
    gC->nlocal = (unsigned char)local;
    gC->bots = 2;
    Session_Changed();
    Picture(2);
    for (i = 0; i < 3 && gC->phase != PHASE_WAIT && gC->phase != PHASE_PLAY; i++)
        Press(KEY_RETURN);
    for (i = 0; i < 1000 && gC->phase != PHASE_PLAY; i++) Picture(2);
    CHECK_EQ(gC->phase, PHASE_PLAY, "in play");
}

static int Mine(int second)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++)
        if (gC->a[i].kind == KIND_HUMAN && gC->a[i].ip == gC->myIp
            && gC->a[i].localIdx == second) return i;
    return -1;
}

/* The panel's line, half a second later: it is looked at now and then. */
static const char *Note(void)
{
    int i;

    for (i = 0; i < 10; i++) Picture(2);
    return hud.note;
}

/* It names the key that pushes crates: of each who is out, and only while the
 * round is open, for afterwards the key does nothing. */
static void TestNotes(int se)
{
    int i, k;

    AloneInPlay(se, 2);
    CHECK(Mine(0) >= 0 && Mine(1) >= 0, "two of us");
    CHECK(strstr(Note(), "crate") == 0, "both in: no crates");
    gC->a[Mine(1)].alive = 0;
    CHECK(strcmp(Note(), "Tab: push a crate") == 0, "the second player's key");
    gC->a[Mine(0)].alive = 0;
    CHECK(strcmp(Note(), "Space / Tab: push a crate") == 0 ||
          strcmp(hud.note, "Space / Tab: crate") == 0, "both keys");
    AloneInPlay(se, 1);
    gC->a[Mine(0)].alive = 0;
    CHECK(strcmp(Note(), "Space: push a crate") == 0, "my own key");
    AloneInPlay(se, 1);
    for (i = 0, k = Mine(0); i < MAX_PLAYERS; i++)      /* one bot is left */
        gC->a[i].alive = i == (k + 1) % MAX_PLAYERS;
    CHECK(strcmp(Note(), "Esc: pause") == 0 && gC->phase == PHASE_PLAY,
          "decided: no key that does nothing");
}

/* Paused, the game's time stands still: the sign for no sound comes all the
 * same. */
static void TestMutedPaused(int se)
{
    AloneInPlay(se, 1);
    Press(KEY_ESCAPE);
    Picture(2);
    CHECK(Game_Stands() && !hud.muted, "paused, with sound");
    soundOn = 0;
    Picture(2);
    CHECK(hud.muted, "it is off");
    soundOn = 1;
    Picture(2);
    CHECK(!hud.muted, "and on");
}

/* The same seats, and now two against two: the panel says who is with me. */
static void TestNewTeams(int se)
{
    int teams, i, allies;

    for (teams = 0; teams < 3; teams++) {
        AloneInPlay(se, 1);
        Session_LeaveMatch();
        Picture(2);
        gC->bots = 3;
        gC->teams = (unsigned char)(teams & 1);
        gC->ready = 1;
        Session_Changed();
        for (i = 0; i < 1000 && gC->phase != PHASE_PLAY; i++) Picture(2);
        CHECK_EQ(gC->mTeams, teams & 1, "the match");
        for (i = allies = 0; i < MAX_PLAYERS; i++)
            allies += strstr(hud.slot[i].name, "(ally)") != 0;
        CHECK_EQ(allies, teams & 1, "the panel says so");
    }
}

/* What the round card says when leaving is asked. */
static void TestLeaveAsked(int se)
{
    int others, i;

    for (others = 0; others < 2; others++) {
        if (others) {
            Together(se);
            OthersReady();
            Press(KEY_RETURN);
            for (i = 0; i < 1000 && gC->phase != PHASE_PLAY; i++) Picture(2);
        } else {
            AloneInPlay(se, 1);
        }
        gC->phase = PHASE_SCORE;
        gC->phaseStart = now;
        gC->winner = 0;
        Picture(2);
        for (i = 0; i < 100 && !Game_CardUp(); i++) Picture(2);
        Picture(2);
        Press(KEY_ESCAPE);
        Picture(2);
        CHECK(WordUp("Leave the match?"), "it asks");
        CHECK_EQ(WordUp("The others play on."), others, "only where there are any");
        CHECK_EQ(WordUp("You give up the match."), !others, "alone: what it is");
    }
}

/* Two bombs in a row, the first about to go: the second flashes with it, with
 * marks on the floor or without. */
static void TestFlash(int se)
{
    short with[2];
    int i;

    Together(se);
    OthersReady();
    Press(KEY_RETURN);
    for (i = 0; i < 1000 && gC->phase != PHASE_PLAY; i++) Picture(2);
    CHECK_EQ(gC->phase, PHASE_PLAY, "in play");
    memset(gC->map.tiles, TILE_FLOOR, sizeof(gC->map.tiles));
    gC->tileSeq++;
    memset(gC->bombs, 0, sizeof(gC->bombs));
    for (i = 0; i < 2; i++) {
        CBomb *b = &gC->bombs[i];

        b->on = 1;
        b->col = (unsigned char)(5 + i);
        b->row = 5;
        b->range = 2;
        b->fuse = (short)(i ? 150 : 20);
    }
    gC->liveOk = 0;
    gC->bombSeq++;
    CHECK_EQ(Screens_BlastMarks(), 1, "marks are on");
    bombsDrawn = 0;
    Game_Redraw();
    Game_Draw();
    CHECK_EQ(bombsDrawn, 2, "two bombs");
    memcpy(with, bombLook, sizeof(with));
    CHECK(with[1] >= ART_BOMB_HOT, "the one it takes along is as hot");
    Screens_ToggleBlastMarks();
    bombsDrawn = 0;
    Game_Redraw();
    Game_Draw();
    CHECK_EQ(bombLook[0], with[0], "the first as before");
    CHECK_EQ(bombLook[1], with[1], "and the one it takes along");
    Screens_ToggleBlastMarks();
}

/* A crate blows up.  A Mac SE shows the fire at once and the arms' ends and
 * the broken crate in the two pictures after, as all in one takes it too long. */
static void TestBlastInTwo(int se)
{
    int i;

    Together(se);
    OthersReady();
    Press(KEY_RETURN);
    for (i = 0; i < 1000 && gC->phase != PHASE_PLAY; i++) Picture(2);
    gC->lit = 0;
    gC->map.tiles[5][5] = TILE_FLOOR;
    gC->tileSeq++;
    Game_Draw();
    rebuilds = rowsLit = 0;
    Game_Draw();
    CHECK_EQ(rebuilds, 0, "nothing new");
    gC->map.tiles[5][5] = TILE_BLOCK;
    gC->tileSeq++;
    Game_Draw();
    CHECK_EQ(rebuilds, 1, "a wall that falls is there at once");
    rebuilds = 0;
    gC->flameT[5][4] = FLAME_TICKS;
    gC->lit = 1 << 5;
    gC->map.tiles[5][5] = TILE_FLOOR;
    gC->tileSeq++;
    Game_Draw();
    CHECK_EQ(rowsLit, 1, "the fire is");
    CHECK_EQ(freshFire, se ? FLAME_TICKS : 0, "its ends follow on a Mac SE");
    CHECK_EQ(rebuilds, !se, "and the broken crate");
    Game_Draw();
    CHECK_EQ(rebuilds, !se, "which stands there for one picture more");
    Game_Draw();
    CHECK_EQ(rebuilds, 1, "and is gone in the third");
    Game_Draw();
    CHECK_EQ(rebuilds, 1, "once");
    gC->lit = 0;
    memset(gC->flameT, 0, sizeof(gC->flameT));
}

/* Two against two: both who have won have a trophy that drops in, so both
 * columns are drawn again from the top. */
static void TestTrophies(int se)
{
    int i, k, n, most = 0;

    Together(se);
    gC->bestOf = 1;
    for (i = 0; i < MAX_PLAYERS; i++) {
        gC->a[i].kind = KIND_BOT;
        gC->a[i].colour = (unsigned char)i;
        gC->a[i].alive = (unsigned char)(i < 2);
    }
    gC->mTeams = 1;
    gC->winner = 0;
    gC->scores[0] = gC->scores[1] = 1;
    gC->matchOver = 1;
    gC->phase = PHASE_PLAY;
    Screens_TransitionTo(SCREEN_GAME);
    Anim_Tick(gC, 2);
    gC->phase = PHASE_MATCH;
    gC->phaseStart = now;
    for (i = 0; i < 40; i++) {
        gC->now = now += 2;
        Anim_Tick(gC, 2);
        Screens_Draw();
        for (n = k = 0; k < patches; k++)
            n += patch[k].right - patch[k].left == gGame.tileSize;
        if (n > most) most = n;
        /* the trophies, or one robot's pose and word */
        if (gGame.isMacSE) CHECK(patches <= 2, "an SE has the time for so many");
    }
    CHECK_EQ(most, 2, "a trophy for each of the two");
}

/* My machine takes so many ticks for a picture; theirs are quick. */
static void SlowPicture(int ticks)
{
    now += 2;
    gC = &cores[0];
    gGame.deltaTicks = (short)(ticks > 30 ? 30 : ticks);
    Screens_Update();
    drawing = ticks - 2;
    Screens_Draw();
    Meanwhile();
}

/* A Mac II takes 60 to 111 ticks for a picture of a card.  The card is there
 * long enough to be read all the same, no circle opens on it, and the next
 * round begins for everyone within one of my pictures. */
static void TestSlowCard(int lead, int play, int ticks, int load)
{
    long seen = 0, gone = 0, began[MACHINES] = { 0 };
    int i, n;

    leading = lead;
    Together(COLOUR);
    leading = 0;
    for (i = 0; i < MACHINES; i++) cores[i].bestOf = 5;
    gC->ready = 1;
    Session_Changed();
    OthersReady();
    for (n = 0; n < 900 && gC->phase != PHASE_PLAY; n++) Picture(2);
    CHECK_EQ(gC->phase, PHASE_PLAY, "a round");
    for (n = 0; n < 40; n++) SlowPicture(play);
    for (i = 0; i < MACHINES; i++) {
        gC = &cores[i];
        if (Session_IsReferee()) break;
    }
    Session_EndRound(0);
    gC = &cores[0];
    CHECK_EQ(gC->phase, PHASE_SCORE, "the round is over here too");
    circles = 0;
    loading = load;
    for (n = 0; n < 400 && !began[0]; n++) {
        int before = circles;

        SlowPicture(Game_CardUp() ? ticks : play);
        if (!seen && Game_CardUp() && circles == before) seen = now;
        if (seen && !gone && gC->phase != PHASE_SCORE) gone = now;
        for (i = 0; i < MACHINES; i++)
            if (!began[i] && gone && cores[i].phase == PHASE_PLAY)
                began[i] = cores[i].playStart;
    }
    CHECK(seen && gone, "the card comes and goes");
    CHECK(gone - seen >= 170, "it stands there whole, nearly three seconds");
    CHECK_EQ(circles > 0, play < 4, "no circle on a slow machine");
    for (i = 1; i < MACHINES; i++)
        CHECK(began[i] && labs(began[i] - began[0]) <= ticks + 10,
              "the others begin with me, but for one picture");
}

/* Ten seconds of a page of the title: its words stay, and as many places move
 * as ART.md asks. */
static void TestPageLives(int se, int keys)
{
    int i, n, before;

    Together(se);
    Screens_TransitionTo(SCREEN_MENU);
    for (i = 0; i < 60; i++) Picture(2);        /* the iris opens */
    Press(keys ? KEY_K : KEY_H);
    before = words;
    CHECK(before > 8, "the page is up");
    if (keys) CHECK(Said("Delete brings back the usual keys.") != 0, "the way back");
    else CHECK(WordUp("back"), "the way back");
    places = 0;
    for (i = 0; i < 300; i++) Picture(2);
    CHECK(patches > 0, "only the small pieces are drawn again");
    CHECK_EQ(words, before, "and no word goes");
    for (i = n = 0; i < places; i++) n += place[i].changes > 0;
    CHECK(n >= 3, "the page lives");
    Press(KEY_ESCAPE);
}

/* Each robot of the title breathes at his own time. */
static void TestBreath(void)
{
    int i, k, together = 0, before[ART_COLOURS], now4;

    Together(0);
    breathes = 1;
    Screens_TransitionTo(SCREEN_MENU);
    memset(breaths, 0, sizeof(breaths));
    for (i = 0; i < 600; i++) {
        memcpy(before, breaths, sizeof(before));
        Picture(2);
        for (k = now4 = 0; k < ART_COLOURS; k++) now4 += breaths[k] > before[k];
        together += now4 == ART_COLOURS;
    }
    for (k = 0; k < ART_COLOURS; k++) {
        CHECK(breaths[k] > 20, "he breathes");
        CHECK(early[k] > 0 && early[k] < breaths[k], "half way and all the way");
    }
    CHECK(together < 60, "not all four as one");
    breathes = 0;
}

/* ==== Every sentence at its longest ==== */

/* The peers with the longest names there are, and for that player the keys
 * with the longest. */
static void LongNames(int player)
{
    unsigned char keys[KEYS_LEN];
    int i, k, n = 0;

    for (i = 0; i < MAX_PEERS; i++)
        if (gC->peers[i].used)
            memset(gC->peers[i].name, 'W', NAME_LEN - 1);
    for (k = 7; k > 0; k--)
        for (i = 0; i < 128 && n < KEYS_LEN; i++)
            if (Keys_Free(i) && (int)strlen(Keys_Name(i)) == k)
                keys[(player * ACTS + n++) % KEYS_LEN] = (unsigned char)i;
    CHECK(n == KEYS_LEN && Keys_Take(keys), "keys with long names");
}

/* The lobby as it is now, drawn anew. */
static void LobbyNow(void)
{
    Lobby_Init();
    Screens_Draw();
}

/* The lobby in every state of `peer` and of ours that it has words for: one
 * bit of `how` each. */
static void LobbyStates(Peer *peer)
{
    Core was = *gC;
    int how, row;

    for (how = 0; how < 1 << 13; how++) {
        *gC = was;
        gC->ready = (unsigned char)(how & 1);
        gC->botLevel = peer->botLevel = (unsigned char)(how % 3);
        gC->nlocal = (unsigned char)(1 + (how >> 1 & 1));
        gC->teams = peer->teams = (unsigned char)(how >> 2 & 1);
        gC->bots = peer->bots = (unsigned char)(how >> 3 & 1 ? 3 : 1);
        gC->head = peer->head = (unsigned char)(how >> 4 & 1 ? HEAD_MOST << (how >> 2 & 2)
                                                             : 0);
        peer->phase = (unsigned char)(how >> 5 & 1 ? PHASE_PLAY : PHASE_LOBBY);
        peer->version = (unsigned char)(BT_PROTOCOL_VERSION + (how >> 6 & 1));
        peer->startsIn = (unsigned char)(how >> 7 & 1 ? 20 : 0);
        peer->ready = (unsigned char)(how >> 8 & 1);
        if (how >> 7 & 1) peer->ip = 1;         /* below ours: it leads */
        peer->colour = (unsigned char)(how >> 9 & 1 ? gC->colour : 3);
        switch (how >> 10) {
        case 1: peer->cls = CLASS_SERVER; gC->serverHere = 1; break;
        case 2: gC->serverFull = (unsigned char)(1 + how % 3); break;
        case 3: gC->dropped = 1; break;
        case 4: gC->netPending = 1; break;
        case 5: memset(gC->peers, 0, sizeof(gC->peers)); gC->noNet = 1; break;
        case 6: memset(gC->peers, 0, sizeof(gC->peers)); break;
        case 7: memset(peer->name, 0, NAME_LEN); break;
        default: break;
        }
        peer->lobbyAt = gC->now;
        LobbyNow();
    }
    *gC = was;
    memset(gC->peers, 0, sizeof(gC->peers));
    for (row = 0; row < ROWS * 2; row++) {      /* each choice has its own note */
        gC->head = (unsigned char)(row < ROWS ? 0 : HEAD_MOST);
        gC->noNet = (unsigned char)(row >= ROWS);
        LobbyNow();
        for (how = 0; how < row % ROWS; how++) {
            key = KEY_DOWN_ARROW;
            Lobby_Update();
        }
        key = -1;
        Screens_Draw();
    }
    *gC = was;
}

/* A round's card or the match's, for each way it can have ended. */
static void Cards(void)
{
    int how, i;

    for (how = 0; how < 256; how++) {
        gC->phase = PHASE_PLAY;
        Anim_Tick(gC, 2);
        gC->matchOver = (unsigned char)(how & 1);
        gC->phase = (unsigned char)(how & 1 ? PHASE_MATCH : PHASE_SCORE);
        gC->phaseStart = now;
        gC->mTeams = (unsigned char)(how >> 1 & 1);
        gC->winner = (unsigned char)(how >> 2 & 1 ? MAX_PLAYERS : 1);
        gC->matchRound = 10;
        gC->mBestOf = 5;
        gC->tally.why = (unsigned char)(how >> 3 & 3);
        gC->tally.rival = 1;
        gC->tally.than = (unsigned char)(gC->tally.why == WHY_CRATES ? 188 : 3);
        gC->watching = (unsigned char)(how >> 5 & 1);
        gC->scores[1] = 3;
        gC->scores[0] = (unsigned char)(how >> 6 & 1 ? 2 : 0);
        for (i = 0; i < MAX_PLAYERS; i++) {
            gC->a[i].colour = 1;            /* Rusty, the longest */
            gC->a[i].kind = (unsigned char)(i < 2 || how >> 7 ? KIND_HUMAN
                                                              : KIND_BOT);
            gC->a[i].left = (unsigned char)(i == 2 && how >> 7);
            gC->a[i].ip = i < 2 ? gC->myIp : IP(1);
            gC->a[i].localIdx = (unsigned char)(i & 1);
            gC->tally.knocks[i] = 3;
            gC->tally.matchKnocks[i] = 15;
            gC->tally.crates[i] = gC->tally.matchCrates[i] = 188;
            gC->tally.matchOwn[i] = 2;
            gC->tally.by[i] = (unsigned char)(i == 3 ? CAUGHT_WALL : 1);
            gC->tally.chain[i] = (unsigned char)(i == 2 ? 0 : 1);
        }
        for (i = 0; i < 150; i++) {
            gC->now = now += 2;
            Anim_Tick(gC, 2);
            if (i % 30 == 29) Screens_Draw();
        }
    }
}

static int Seen(const char *start)
{
    int i;

    for (i = 0; i < evers; i++)
        if (strncmp(ever[i], start, strlen(start)) == 0) return 1;
    printf("    not seen: %s\n", start);
    return 0;
}

/* Nothing is left out of any, and they have all been there; but for the words
 * on the cards' signs, which are drawn a letter at a time. */
static void TestLongest(int se)
{
    static const char *const kAll[] = {
        "Starting in 20 s. Are", "Starting in 20 s without WWWWWWWWWWW.",
        "Another player has", "A match is running", "You will join",
        "The network is busy", "The server is full", "Press Return to start",
        "Press Return to play against the", "Press Return to play against a ",
        "The match starts when", "WWWWWWWWWWW has a different version.",
        "WWWWWWWWWWW is in a match.", "WWWWWWWWWWW runs the match.",
        "A player on the network has a", "You get the next free seat",
        "One other waits before you", "2 others wait before you",
        "You lost contact", "There is no network", "Start FuseBots on",
        "The left pair", "Choose up to three", "A head start",
        "The stones fell. Rusty beat Rusty on knockouts, 3 to 3.",
        "The stones fell. Rusty beat Rusty on crates",
        "The stones fell, all", "Round 10, first to 3",
        "Play again", "Rusty (you 2)", "Normal", "2: +",
        "Caught by Rusty", "Rusty set it off", "Caught by a stone",
        "By your own bomb", "No free seat yet",
        "Left the match", "1: ", "WWWWWWWWWWW sets the",
        "Another computer sets the", "1 Ready!   2 Again!   3 Well played!"
    };
    int i;

    AloneInPlay(se, 2);
    LongNames(0);
    for (i = 0; i < 2; i++) gC->a[Mine(i)].alive = 0;
    (void)Note();
    Together(se);
    LongNames(1);
    gC->colour = 1;
    LobbyStates(&gC->peers[0]);
    AloneInPlay(se, 1);
    Session_PeerUp(IP(1), "WWWWWWWWWWW", now);
    Cards();
    for (i = 0; i < 2; i++) {
        LongNames(i);
        TestPageLives(se, 0);
    }
    for (i = 0; i < (int)(sizeof(kAll) / sizeof(kAll[0])); i++)
        CHECK(Seen(kAll[i]), "among them");
    CHECK_EQ(GkText_Cut(), 0, "every sentence whole");
    CHECK_EQ(gUiTooWide, 0, "and no wider than its place");
    Keys_Usual();
}

/* A menu is held down for 15 seconds in a round: nobody takes this machine for
 * gone, and if it leads, the bombs of the others burn down.  Alone, the time
 * stands still instead. */
static void TestHeld(void)
{
    int i, k;
    long at;

    for (leading = 0; leading < 2; leading++) {
        Together(COLOUR);
        OthersReady();
        Press(KEY_RETURN);
        for (i = 0; i < 1000 && gC->phase != PHASE_PLAY; i++) Picture(2);
        CHECK_EQ(Session_IsReferee(), leading, "who leads");
        for (i = 0; i < 450; i++) {
            now += 2;
            for (k = 1; k < MACHINES; k++) {
                gC = &cores[k];
                gC->inBomb[0] = (unsigned char)(i == 9 && k == 1);
                Session_Tick(now, 2);
            }
            gC = &cores[0];
            gGame.deltaTicks = 2;
            Screens_Held();
        }
        for (k = 0; k < MACHINES; k++) {
            CHECK(cores[k].phase >= PHASE_PLAY, "the match goes on");
            CHECK_EQ(cores[k].refIdx, 0, "with the same referee");
            for (i = 0; i < MAX_PLAYERS; i++)
                CHECK(!cores[k].a[i].left, "nobody has left");
        }
        for (i = 0; i < MAX_BOMBS; i++) CHECK(!gC->bombs[i].on, "it blew up");
    }
    leading = 0;
    AloneInPlay(COLOUR, 1);
    Screens_Held();
    at = Game_Clock();
    for (i = 0; i < 450; i++) {
        now += 2;
        Screens_Held();
    }
    CHECK_EQ(Game_Clock(), at, "alone, it waits");
    Picture(2);
    CHECK_EQ(Game_Clock(), at, "and goes on from there");
    Picture(2);
    CHECK_EQ(Game_Clock(), at + 2, "at its usual pace");
}

/* The key held when the menu opened does nothing behind it. */
static void TestHeldKeys(void)
{
    AloneInPlay(COLOUR, 2);
    gC->inDx[0] = gC->inDy[1] = 1;
    gC->inBomb[0] = gC->inBomb[1] = 1;
    Screens_Held();
    CHECK(!gC->inDx[0] && !gC->inDy[1], "nobody walks on");
    CHECK(!gC->inBomb[0] && !gC->inBomb[1], "nor drops a bomb");
    Picture(2);
}

/* All that was chosen the last time is there at the next start. */
static void TestLoaded(void)
{
    static Choices was;
    unsigned char won[MAX_PLAYERS];
    unsigned long hour;

    Together(COLOUR);
    CHECK_EQ(gC->botLevel, 0, "a first evening: Easy robots");
    CHECK(Screens_WordsShown(), "and the others' words");

    Keys_Usual();
    was.volume = 3;
    was.marks = 1;
    was.colour = 2;
    was.nlocal = 2;
    was.map = 1;
    was.bestOf = 5;
    was.bots = 1;
    was.level = 2;
    was.teams = 1;
    was.head = 2 << 2;
    memcpy(was.keys, gKeys, KEYS_LEN);
    was.keys[ACT_BOMB] = 6;       /* Z */
    was.won[3] = 4;
    was.hour = 999;
    kept = &was;
    Together(COLOUR);
    CHECK(!soundOn && soundVolume == 3, "sound");
    CHECK(gC->colour == 2 && gC->nlocal == 2 && gC->head == 2 << 2, "who plays");
    CHECK(gC->mapId == 1 && gC->bestOf == 5, "the match");
    CHECK(gC->bots == 1 && gC->botLevel == 2 && gC->teams == 1, "the robots");
    CHECK_EQ(gKeys[ACT_BOMB], 6, "the keys");
    Evening_Get(won, &hour);
    CHECK(won[3] == 4 && hour == 999, "the evening's wins");
    CHECK(!Screens_WordsShown(), "no words of others");
    posted = 0;
    gC->events |= 1 << EV_SAY;
    Picture(2);
    CHECK(!(posted & 1 << Sound_OfEvent(EV_SAY)), "nor their sound");

    was.nlocal = 1;
    was.words = 1;
    Together(COLOUR);
    CHECK_EQ(gC->head, 0, "the second player's head start goes with him");
    posted = 0;
    gC->events |= 1 << EV_SAY;
    Picture(2);
    CHECK(posted & 1 << Sound_OfEvent(EV_SAY), "words are heard");
    kept = 0;
    Keys_Usual();
    soundOn = 1;
}

/* A match that ends counts for the evening once, at once, and only for those
 * who play in it. */
static void TestEvening(void)
{
    unsigned char won[MAX_PLAYERS];
    unsigned long hour;
    int watched;

    for (watched = 1; watched >= 0; watched--) {
        memset(won, 0, sizeof(won));
        Evening_Set(won, 1000);
        AloneInPlay(COLOUR, 1);
        gC->watching = (unsigned char)watched;
        gC->scores[0] = 2;
        gC->matchOver = 1;
        gC->phase = PHASE_MATCH;
        gC->phaseStart = gC->now;
        writes = 0;
        Picture(2);
        Picture(2);
        Evening_Get(won, &hour);
        CHECK_EQ(won[gC->a[0].colour], !watched, "a win");
        CHECK_EQ(writes, !watched, "kept before anybody can quit");
        gC->watching = 0;
    }
}

/* The letters of a heading do not come back into a full memory: then it is
 * plain text, though their widths are known. */
static void TestHeadPlain(void)
{
    Together(1);
    words = patches = 0;
    Ui_Head(200, 100, "Ready");
    CHECK_EQ(words, 0, "drawn with its own letters");
    noPieces = 1;
    Ui_Head(200, 100, "Ready");
    noPieces = 0;
    CHECK(words == 1 && strcmp(word[0].text, "Ready") == 0, "as text");
}

/* What a full disk did not take is written once there is room. */
static void TestKept(void)
{
    Together(1);
    gC->mapId = 2;
    diskFull = 1;
    writes = 0;
    Screens_KeepChoices();
    CHECK_EQ(writes, 1, "tried");
    diskFull = 0;
    Screens_KeepChoices();
    CHECK_EQ(writes, 2, "and again");
    Screens_KeepChoices();
    CHECK_EQ(writes, 2, "but not what is there");
}

int main(void)
{
    int se;

    for (se = 0; se < 2; se++) {
        TestSlowCard(se, 9, 60, 0);
        TestSlowCard(se, 4, 111, 0);
        TestSlowCard(se, 2, 111, 0);
        TestSlowCard(se, 9, 111, se ? 280 : 100);
    }
    for (se = 0; se < 2; se++) {
        TestCountdown(se);
        TestOldPlace(se);
        TestFlash(se);
        TestBlastInTwo(se);
        TestTrophies(se);
        TestWords(se);
        TestNotes(se);
        TestMutedPaused(se);
        TestNewTeams(se);
        TestLeaveAsked(se);
        TestPageLives(se, 0);
        TestPageLives(se, 1);
    }
    TestBreath();
    TestHeld();
    TestHeldKeys();
    TestLoaded();
    TestEvening();
    TestHeadPlain();
    TestKept();
    for (se = 0; se < 3; se++) TestLongest(se);
    return TEST_RESULT();
}
