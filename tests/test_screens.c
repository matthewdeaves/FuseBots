/*
 * test_screens.c -- The screens as a player meets them: keys and clicks in,
 * and what is asked of the renderer out.  The renderer here keeps the words
 * and the bombs it was given, and which parts of the picture may change.
 */
#include "app.h"
#include "artdefs.h"
#include "core.h"
#include "anim.h"
#include "input.h"
#include "layout.h"
#include "renderer.h"
#include "screens.h"
#include "sound.h"
#include "test_util.h"
#include "tilemap.h"
#include <string.h>

/* I, she and he: three machines on one network */
#define MACHINES 3
#define IP(i) (0x0A000002UL + (unsigned long)(i))

GameState gGame;

/* ==== What was drawn ==== */

typedef struct { char text[64]; short x, y; } Word;

static Word word[200];
static int words;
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
    if (words == 200 || !InPatch(x, y)) return;
    strncpy(word[words].text, text, sizeof(word[0].text) - 1);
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
void Renderer_DrawHud(const HudState *h) { hud = *h; }
void Renderer_TitleLids(short robot, UiRect *at)
{
    (void)robot;
    memset(at, 0, sizeof(*at));
}
short Renderer_TextWidth(const char *text, short size)
{
    (void)size;
    return (short)(6 * strlen(text));
}

/* The rest draws nothing.  Kept to one line each: there is no more to say. */
#define NOTHING(name, args) void name args {}
#define ALWAYS(type, name, args, value) type name args { return value; }
/* NOLINTBEGIN(misc-unused-parameters) */
NOTHING(Renderer_BeginFrame, (void))
NOTHING(Renderer_EndFrame, (void))
NOTHING(Renderer_BeginSpriteDraw, (void))
NOTHING(Renderer_EndSpriteDraw, (void))
NOTHING(Renderer_EndScreenDraw, (void))
NOTHING(Renderer_KeepScreen, (void))
NOTHING(Renderer_Prepare, (void))
NOTHING(Renderer_PrepareMarks, (void))
NOTHING(Renderer_RequestRebuildBackground, (void))
NOTHING(Renderer_ShowSoFar, (void))
NOTHING(Renderer_Wipe, (void))
NOTHING(Renderer_DrawSplashBackground, (void))
NOTHING(Renderer_SetTheme, (short t))
NOTHING(Renderer_DrawTitleLids, (short r))
NOTHING(Renderer_DrawPicture, (short p))
NOTHING(Renderer_SetShake, (short x, short y))
NOTHING(Renderer_MarkDirty, (short c, short r))
NOTHING(Renderer_DrawFalling, (short c, short r))
NOTHING(Renderer_DrawLife, (short c, short r, short f))
NOTHING(Renderer_DrawCrumble, (short c, short r, short f))
NOTHING(Renderer_DrawIris, (short x, short y, short s))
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
NOTHING(Renderer_DrawFlames, (short r, const unsigned char *l,
                              const unsigned char *p, const unsigned char *f))
ALWAYS(int, Renderer_RecallScreen, (void), 0)
ALWAYS(int, Renderer_StampScorches, (const TileBits *w), 1)
ALWAYS(int, Renderer_StampTop, (const char *t), 0)
ALWAYS(int, Renderer_UiRepeats, (short s), 0)
ALWAYS(short, Renderer_LineHeight, (short s), 12)
ALWAYS(int, Renderer_UiPart, (short s, const UiRect *p, short x, short y, short i), 1)
ALWAYS(short, Renderer_UiInkWidth, (short s, short x, short y, short w, short h), w)

NOTHING(Sound_Post, (short id))
NOTHING(Sound_Music, (short t))
NOTHING(Sound_SetEnabled, (int on))
NOTHING(Sound_SetVolume, (short v))
ALWAYS(int, Sound_IsEnabled, (void), 1)
ALWAYS(short, Sound_Volume, (void), 5)

NOTHING(Input_SetLocalPlayers, (short n))
NOTHING(Input_GetIntent, (short i, InputIntent *out))
NOTHING(Game_RequestQuit, (void))
ALWAYS(const char *, App_Autoplay, (void), 0)
ALWAYS(unsigned long, App_Hour, (void), 1000)
ALWAYS(int, App_ReadChoices, (unsigned char *b, int n), 0)
NOTHING(App_WriteChoices, (const unsigned char *b, int n))
NOTHING(Choices_Pack, (const Choices *c, unsigned char *b))
ALWAYS(int, Choices_Unpack, (const unsigned char *b, int n, Choices *c), 0)
/* NOLINTEND(misc-unused-parameters) */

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

static void Together(int se)
{
    int i, k;

    cut = 0;
    gGame.isMacSE = se;
    gGame.tileSize = (short)(se ? 24 : 32);
    gGame.playWidth = (short)(MAP_COLS * gGame.tileSize);
    gGame.playHeight = (short)(MAP_ROWS * gGame.tileSize);
    gGame.winWidth = (short)(se ? 512 : 640);
    gGame.winHeight = gGame.playHeight;
    memset(cores, 0, sizeof(cores));
    for (i = 0; i < MACHINES; i++) {
        gC = &cores[i];
        Session_Init(IP(i), "one", i + 1, 7);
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

/* The caps under the lobby move when a second player joins at this keyboard:
 * where one was, nothing is left to be clicked. */
static void TestOldPlace(int se)
{
    const Word *w;
    short x, y, i;

    Together(se);
    w = Said("Title");
    CHECK(w != 0, "a cap to leave, and its word");
    if (!w) return;
    x = (short)(w->x + Renderer_TextWidth(w->text, 0) - 2); /* its last */
    y = w->y;
    for (i = ROW_READY; i % ROWS != ROW_PLAYERS; i++) Press(KEY_DOWN_ARROW);
    Press(KEY_RIGHT_ARROW);
    CHECK_EQ(gC->nlocal, 2, "two at this keyboard");
    Picture(2);
    w = Said("Title");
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
    CHECK(strcmp(Note(), "Tab: push crate") == 0, "the second player's key");
    gC->a[Mine(0)].alive = 0;
    CHECK(strcmp(Note(), "Space / Tab: push crate") == 0 ||
          strcmp(hud.note, "Space / Tab: crate") == 0, "both keys");
    AloneInPlay(se, 1);
    gC->a[Mine(0)].alive = 0;
    CHECK(strcmp(Note(), "Space: push crate") == 0, "my own key");
    AloneInPlay(se, 1);
    for (i = 0, k = Mine(0); i < MAX_PLAYERS; i++)      /* one bot is left */
        gC->a[i].alive = i == (k + 1) % MAX_PLAYERS;
    CHECK(strcmp(Note(), "Esc: leave") == 0 && gC->phase == PHASE_PLAY,
          "decided: no key that does nothing");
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
    Screens_ToggleBlastMarks();
    bombsDrawn = 0;
    Game_Redraw();
    Game_Draw();
    CHECK_EQ(bombLook[0], with[0], "the first as before");
    CHECK_EQ(bombLook[1], with[1], "and the one it takes along");
    Screens_ToggleBlastMarks();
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
            n += patch[k].top == 0 && patch[k].bottom - patch[k].top > 100;
        if (n > most) most = n;
    }
    CHECK_EQ(most, 2, "a column for each of the two");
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
    if (keys) CHECK(Said("Delete: the usual keys     Esc: back") != 0, "the way back");
    else CHECK(WordUp("Esc: back"), "the way back");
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

int main(void)
{
    int se;

    for (se = 0; se < 2; se++) {
        TestCountdown(se);
        TestOldPlace(se);
        TestFlash(se);
        TestTrophies(se);
        TestWords(se);
        TestNotes(se);
        TestLeaveAsked(se);
        TestPageLives(se, 0);
        TestPageLives(se, 1);
    }
    TestBreath();
    return TEST_RESULT();
}
