/*
 * screens.c -- Screen state machine: routes Init/Update/Draw, runs the
 * session once per frame, follows its phase, and passes on sounds.
 */
#include "screens.h"
#include "renderer.h"
#include "anim.h"
#include "core.h"
#include "tally.h"
#include "evening.h"
#include "input.h"
#include "sound.h"
#include <gk_text.h>
#include "bt_profile.h"
#include <clog.h>
#include <stdlib.h>
#include <string.h>

static short gMusic = -1;
static unsigned short gLoggedRound = 0;

#define HITS_MAX 20

typedef struct {
    UiRect r;
    short id;
} Hit;

static Hit gHit[HITS_MAX];
static short gHits;
static Hit gKeptHit[HITS_MAX];      /* of a screen put by */
static short gKeptHits;
static short gClickX, gClickY;
int gScreensClicked;

void Screens_Click(short x, short y)
{
    gClickX = x;
    gClickY = y;
    gScreensClicked = TRUE;
}

void Screens_ClearHits(void)
{
    gHits = 0;
}

void Screens_KeepHits(void)
{
    memcpy(gKeptHit, gHit, sizeof(gHit));
    gKeptHits = gHits;
}

void Screens_RecallHits(void)
{
    memcpy(gHit, gKeptHit, sizeof(gHit));
    gHits = gKeptHits;
}

void Screens_AddHit(short id, short x, short y, short w, short h)
{
    Hit *t;
    short i;

    /* drawn again in part, a screen adds what it has: once is enough */
    for (i = 0; i < gHits; i++)
        if (gHit[i].id == id && gHit[i].r.left == x && gHit[i].r.top == y)
            break;
    if (i >= HITS_MAX) return;
    t = &gHit[i];
    if (i == gHits) gHits++;
    t->id = id;
    t->r.left = x;
    t->r.top = y;
    t->r.right = (short)(x + w);
    t->r.bottom = (short)(y + h);
}

void Screens_DropHits(short x, short y, short w, short h)
{
    short i, n = 0;

    for (i = 0; i < gHits; i++) {
        const UiRect *r = &gHit[i].r;

        if (r->left < x || r->left >= x + w || r->top < y || r->top >= y + h)
            gHit[n++] = gHit[i];
    }
    gHits = n;
}

int Screens_HasClick(void)
{
    return gScreensClicked;
}

int Screens_ClickAt(short *x, short *y)
{
    if (!gScreensClicked) return 0;
    gScreensClicked = FALSE;
    *x = gClickX;
    *y = gClickY;
    return 1;
}

short Screens_Clicked(short *part)
{
    short x, y, i;

    if (!Screens_ClickAt(&x, &y)) return HIT_NONE;
    for (i = 0; i < gHits; i++) {
        const UiRect *r = &gHit[i].r;

        if (x < r->left || x >= r->right || y < r->top || y >= r->bottom)
            continue;
        if (gHit[i].id == HIT_SOUND) {
            Sound_SetEnabled(TRUE);
            return HIT_NONE;
        }
        *part = (short)((long)(x - r->left) * 3 / (r->right - r->left));
        return gHit[i].id;
    }
    return HIT_NONE;
}

int Screens_WantsPointer(void)
{
    return gGame.currentScreen != SCREEN_GAME ||
           (gC->phase > PHASE_PLAY && Game_CardUp());
}

static unsigned char gKept[CHOICES_LEN];
static unsigned char gMarks = 1;
static unsigned char gWords = 1;    /* those of others are shown */

int Screens_BlastMarks(void)
{
    return gMarks;
}

void Screens_ToggleBlastMarks(void)
{
    gMarks = (unsigned char)!gMarks;
}

static void NowChosen(Choices *c)
{
    c->sound = (unsigned char)Sound_IsEnabled();
    c->volume = (unsigned char)Sound_Volume();
    c->marks = gMarks;
    c->colour = gC->colour;
    c->nlocal = gC->nlocal;
    c->map = gC->mapId;
    c->bestOf = gC->bestOf;
    c->bots = gC->bots;
    c->level = gC->botLevel;
    c->teams = gC->teams;
    c->head = gC->head;
    c->words = gWords;
    memcpy(c->keys, gKeys, KEYS_LEN);
    Evening_Get(c->won, &c->hour);
}

static void PackChoices(unsigned char *b)
{
    Choices c;

    NowChosen(&c);
    Choices_Pack(&c, b);
}

/* Unattended and timed runs start the same every time: nothing is read or
 * written for them. */
static int Unattended(void)
{
#ifdef BT_PROFILE
    return 1;
#else
    return App_Autoplay() != NULL;
#endif
}

static void LoadChoices(void)
{
    unsigned char b[CHOICES_LEN];
    Choices c;
    int n;

    /* cppcheck-suppress knownConditionTrueFalse; so in some builds */
    if (Unattended()) return;
    NowChosen(&c);
    n = App_ReadChoices(b, CHOICES_LEN);
    if (!Choices_Unpack(b, n, &c)) {
        gC->botLevel = 0;       /* a first evening: Easy robots */
        return;
    }
    gMarks = c.marks;
    Sound_SetVolume(c.volume);
    Sound_SetEnabled(c.sound);
    gC->colour = c.colour;
    gC->nlocal = c.nlocal;
    gC->mapId = c.map;
    gC->bestOf = c.bestOf;
    gC->bots = c.bots;
    gC->botLevel = c.level;
    gC->teams = c.teams;
    gC->head = (unsigned char)Head_Allowed(c.nlocal > 1 ? c.head
                                                        : c.head & HEAD_MASK);
    gWords = c.words;
    (void)Keys_Take(c.keys);
    Evening_Set(c.won, c.hour);
    PackChoices(gKept);
}

void Screens_KeepChoices(void)
{
    unsigned char b[CHOICES_LEN];

    /* cppcheck-suppress knownConditionTrueFalse; so in some builds */
    if (Unattended()) return;
    PackChoices(b);
    if (memcmp(b, gKept, CHOICES_LEN) == 0) return;
    /* what a full disk did not take is tried again at the next screen */
    if (App_WriteChoices(b, CHOICES_LEN)) memcpy(gKept, b, CHOICES_LEN);
}

void Screens_Init(void)
{
    LoadChoices();
    Anim_Init(gGame.isMacSE ? ANIM_TIER_SE
              : gGame.tileSize >= 64 ? ANIM_TIER_FULL : ANIM_TIER_COLOUR);
    gGame.currentScreen = SCREEN_LOADING;
    Loading_Init();
}

/* Indexed by ScreenState. */
static const struct {
    const char *name;
    void (*init)(void), (*update)(void), (*draw)(void), (*redraw)(void);
} kScreens[] = {
    { "LOADING", Loading_Init, Loading_Update, Loading_Draw, Loading_Redraw },
    { "MENU",    Menu_Init,    Menu_Update,    Menu_Draw,    Menu_Redraw },
    { "LOBBY",   Lobby_Init,   Lobby_Update,   Lobby_Draw,   Lobby_Redraw },
    { "GAME",    Game_Init,    Game_Update,    Game_Draw,    Game_Redraw }
};

static void Enter(ScreenState newScreen)
{
    CLOG_INFO("Screen transition: %s -> %s",
              kScreens[gGame.currentScreen].name, kScreens[newScreen].name);
    gGame.currentScreen = newScreen;

    /* Flush stale key presses so the new screen starts clean. */
    Input_ConsumeFrame();
    gScreensClicked = FALSE;
    Screens_ClearHits();
    /* a menu is left: what was chosen there is worth keeping */
    if (newScreen != SCREEN_GAME) Screens_KeepChoices();

    kScreens[newScreen].init();
}

void Screens_TransitionTo(ScreenState newScreen)
{
    /* the Mac SE's wipe; a round starts without one */
    if (newScreen != SCREEN_GAME) Renderer_Wipe();
    Enter(newScreen);
    Anim_OpenScreen();
}

void Screens_Redraw(void)
{
    kScreens[gGame.currentScreen].redraw();
}

short Screens_Iris(void)
{
    short x, y, step;

    /* the Mac SE has no iris (renderer.h), so nothing redraws for one */
    if (gGame.isMacSE || Anim_Iris(&x, &y, &step) == ANIM_IRIS_NONE)
        return RENDERER_IRIS_STEPS;
    return step;
}

void Screens_DrawIris(void)
{
    short x, y, step;
    int kind = Anim_Iris(&x, &y, &step);

    if (kind == ANIM_IRIS_NONE || step >= RENDERER_IRIS_STEPS) return;
    if (kind == ANIM_IRIS_CENTRE) {
        x = (short)(gGame.winWidth / 2);
        y = (short)(gGame.winHeight / 2);
    } else {
        x = (short)((long)x * gGame.tileSize / UNIT);
        y = (short)((long)y * gGame.tileSize / UNIT);
    }
    Renderer_DrawIris(x, y, step);
}

void Screens_SoundOff(void)
{
    static const char kText[] = "Sound off";
    short w, x, h;

    if (Sound_IsEnabled()) return;
    w = (short)(Renderer_TextWidth(kText, UI_SMALL) + 8);
    x = (short)(gGame.winWidth - w - 2);
    h = (short)(Renderer_LineHeight(UI_SMALL) + 2);
    Screens_AddHit(HIT_SOUND, x, 2, w, h);
    Renderer_DrawBox(UI_BOX_FRAME, x, 2, w, h,
                     UI_BTN_REST);
    Renderer_DrawText((short)(x + w / 2), 3, kText, UI_SMALL, UI_CENTRE,
                      UI_DIM);
}

const char *Screens_RobotName(short colour)
{
    static const char *const kName[4] = { "Pip", "Rusty", "Bolt", "Zig" };

    return kName[colour & 3];
}

static const char *const kWord[SAY_WORDS] = {
    "Ready!", "Again!", "Well played!", "Nice one!", "Oops!"
};

const char *Screens_Word(unsigned long ip)
{
    int word = Session_Said(ip);

    return word && (gWords || ip == gC->myIp) ? kWord[word - 1] : NULL;
}

void Screens_SayWords(char *out, long size)
{
    int i;

    GkText_Copy(out, size, "");
    for (i = 0; i < SAY_WORDS; i++) {
        const char number[3] = { (char)('1' + i), ' ', '\0' };

        GkText_Add(out, size, number);
        GkText_Add(out, size, kWord[i]);
        GkText_Add(out, size, "   ");
    }
    GkText_Add(out, size, gWords ? "0: hide words" : "0: show words");
}

void Screens_WordKeys(void)
{
    static const unsigned char kKey[SAY_WORDS] = {
        KEY_1, KEY_2, KEY_3, KEY_4, KEY_5
    };
    int i;

    if (Session_Alone()) return;
    for (i = 0; i < SAY_WORDS; i++)
        if (Input_WasKeyPressed(kKey[i])) (void)Session_Say(i + 1);
    if (Input_WasKeyPressed(KEY_0)) gWords = (unsigned char)!gWords;
}

int Screens_WordsShown(void)
{
    return gWords;
}

/* A match has ended: once each, it counts for the evening. */
static void KeepEvening(void)
{
    static int counted;
    int over = gC->phase >= PHASE_SCORE && gC->matchOver;
    int who, i, colours = 0;

    if (over == counted) return;
    counted = over;
    if (!over || gC->watching) return;
    who = Match_Winners();
    for (i = 0; i < MAX_PLAYERS; i++)
        if (who & (1 << i)) colours |= 1 << gC->a[i].colour;
    Evening_Won(colours, App_Hour());
    Screens_KeepChoices();
}

/* One line per finished round: what every machine must agree on. */
static void LogResult(void)
{
    unsigned long blocks = 0;
    int c, r;

    if (gC->phase < PHASE_SCORE || gC->round == gLoggedRound) return;
    gLoggedRound = gC->round;
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++)
            blocks = (blocks * 31 + gC->map.tiles[r][c]) & 0xFFFFFFFFUL;
    }
    CLOG_INFO("RESULT round=%u match=%d winner=%d scores=%d,%d,%d,%d "
              "over=%d blocks=%lu kinds=%d%d%d%d",
              (unsigned)gC->round, gC->matchRound, (int)gC->winner,
              gC->scores[0], gC->scores[1], gC->scores[2], gC->scores[3],
              gC->matchOver, blocks, gC->a[0].kind, gC->a[1].kind,
              gC->a[2].kind, gC->a[3].kind);
    App_LogRoom("round");
}

/* One line per pickup and per shield break, so that a match between real
 * machines shows they happened.  A new round starts from nothing. */
static void LogPowers(void)
{
    static const char *const kPower[7] = { "PICKUP flame", "PICKUP bomb",
        "PICKUP speed", "PICKUP shield", "PICKUP pierce",
        "PICKUP kick",
        "SHIELD_BREAK" };
    static unsigned char had[MAX_PLAYERS][7];
    static short sum[MAX_PLAYERS];  /* of had: none of them falls in a round */
    static unsigned short round;
    unsigned char v[7];
    int slot, i;
    int fresh = gC->round != round;

    round = gC->round;
    for (slot = 0; slot < MAX_PLAYERS; slot++) {
        const Actor *a = &gC->a[slot];
        short now = (short)(a->range + a->bombsMax + a->speed + a->shields +
                            a->pierce + a->kick + a->broken);

        if (!fresh && now == sum[slot]) continue;       /* nearly always */
        sum[slot] = now;
        Tally_Holds(slot, v);
        v[6] = a->broken;
        for (i = 0; i < 7; i++) {
            if (!fresh && v[i] > had[slot][i])
                CLOG_INFO("%s round=%u slot=%d", kPower[i],
                          (unsigned)gC->round, slot);
            had[slot][i] = v[i];
        }
    }
    (void)kPower;
}

/* BT_AUTOPLAY="machines=3,bots=1,bestof=3,level=1,map=0,local=1": play one
 * match unattended with the bot brain at the controls, then quit. With
 * "net=0" as well it stays off the network (net.c), and with "rounds=12" match
 * follows match until that many rounds are played. */
static int AutoValue(const char *env, const char *key, int fallback)
{
    const char *p = strstr(env, key);

    if (!p || p[strlen(key)] != '=') return fallback;
    return (int)strtol(p + strlen(key) + 1, NULL, 10);
}

/* The same from 0 to most; what is beyond is not said. */
static int AutoUpTo(const char *env, const char *key, int fallback, int most)
{
    int v = AutoValue(env, key, fallback);

    return v < 0 || v > most ? fallback : v;
}

/* The unattended player's way from the menu into the lobby. */
static void AutoEnter(const char *env)
{
    gC->nlocal = (unsigned char)(AutoValue(env, "local", 1) == 2 ? 2 : 1);
    gC->bots = (unsigned char)AutoUpTo(env, "bots", 0, MAX_PLAYERS - 1);
    gC->bestOf = (unsigned char)(AutoUpTo(env, "bestof", 3, 5) | 1);
    gC->botLevel = (unsigned char)AutoUpTo(env, "level", 1, 2);
    gC->mapId = (unsigned char)AutoUpTo(env, "map", 0, MAP_ALL);
    Session_EnterLobby();
    Screens_TransitionTo(SCREEN_LOBBY);
}

/* Ready once enough machines have been in sight for a moment. */
static void AutoReady(const char *env, long lobbyAt)
{
    int i, n = 1;

    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];

        if (p->used && p->lobbyAt && p->cls != CLASS_SERVER) n++;
    }
    if (n >= AutoValue(env, "machines", 1) && App_Ticks() - lobbyAt >= 120) {
        gC->ready = 1;
        Session_Changed();
    }
}

/* A while after the match an unattended game goes on to the next one, 1, or
 * ends. */
static int AutoFinish(const char *env, int played)
{
    static long doneAt = 0;

    if (played && (gC->phase == PHASE_MATCH || gC->phase == PHASE_LOBBY) &&
        !doneAt)
        doneAt = App_Ticks();
    if (!doneAt || App_Ticks() - doneAt < 180) return 0;
    if (gC->round < AutoValue(env, "rounds", 1)) {
        doneAt = 0;
        Session_Continue();     /* from the card to the lobby */
        App_LogRoom("lobby");
        return 1;
    }
    CLOG_INFO("AUTOPLAY done");
    Game_RequestQuit();
    return 0;
}

static void Autoplay(void)
{
    static const char *env;
    static int looked = 0, played = 0;
    static long lobbyAt = 0;

    if (!looked) {
        env = App_Autoplay();
        looked = 1;
    }
    if (!env || gGame.currentScreen == SCREEN_LOADING) return;
    gC->autopilot = 1;
    if (gGame.currentScreen == SCREEN_MENU && !played) {
        AutoEnter(env);
        lobbyAt = App_Ticks();
    }
    if (gC->phase == PHASE_LOBBY && !played && !gC->ready)
        AutoReady(env, lobbyAt);
    if (gC->phase >= PHASE_WAIT) played = 1;
    if (AutoFinish(env, played)) {
        played = 0;
        lobbyAt = App_Ticks();
    }
}

/* The session decides which of lobby and field we are looking at. */
static void FollowSession(void)
{
    ScreenState s = gGame.currentScreen;

    if (s == SCREEN_LOBBY && gC->phase >= PHASE_WAIT)
        Screens_TransitionTo(SCREEN_GAME);
    else if (s == SCREEN_GAME && gC->phase < PHASE_WAIT)
        Screens_TransitionTo(gC->phase == PHASE_OFF ? SCREEN_MENU
                                                    : SCREEN_LOBBY);
}

static unsigned long gHurryAt, gOverAt;     /* 0: not in this round */

/* The event does not say who: the one who began last, in his own voice. */
static short TaunterVoice(void)
{
    short i, who = 0;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (Session_Taunting(i) && (!Session_Taunting(who) ||
                                    gC->a[i].tauntAt - gC->a[who].tauntAt > 0))
            who = i;
    }
    return gC->a[who].colour;
}

static void EventSounds(void)
{
    int i;

    for (i = 0; i < EV_COUNT; i++) {
        short id = Sound_OfEvent((short)i);

        if (!(gC->events & (1 << i))) continue;
        if (i == EV_TAUNT) id = (short)(id + TaunterVoice());
        if (i == EV_SAY && !gWords) continue;
        if (i == EV_HURRY) gHurryAt = (unsigned long)App_Ticks();
        Sound_Post(id);
    }
    gC->events = 0;
}

/* The music of the moment.  The round's tune waits for "go" to end, the card
 * for the jingle of the win or draw. */
static short Track(void)
{
    unsigned long now = (unsigned long)App_Ticks();

    if (gC->phase != PHASE_PLAY) gHurryAt = 0;
    if (gC->phase <= PHASE_PLAY) gOverAt = 0;
    if (gGame.currentScreen == SCREEN_LOADING) return MUS_NONE;
    if (gC->phase <= PHASE_LOBBY) return MUS_TITLE;
    if (gC->phase == PHASE_WAIT) return MUS_NONE;
    if (gC->phase == PHASE_PLAY) {
        if (gHurryAt)       /* after the alarm */
            return now - gHurryAt >= 39 ? MUS_SUDDEN : MUS_GAME;
        return gC->now - gC->playStart >= 36 ? MUS_GAME : MUS_NONE;
    }
    if (gC->matchOver) return MUS_MATCH;
    if (!gOverAt) gOverAt = now;
    return now - gOverAt >= 240 ? MUS_TITLE : MUS_NONE;
}

static void Sounds(void)
{
    short track;

    if (gC->events) EventSounds();      /* in few frames */
    if (Anim_NearMiss()) Sound_Post(SND_WHISTLE);
    track = Track();
    if (track != gMusic) {
        gMusic = track;
        Sound_Music(track);
    }
}

void Screens_StepVolume(short step)
{
    Sound_SetVolume((short)(Sound_Volume() + step));
    if (!Sound_IsEnabled()) Sound_SetEnabled(TRUE);
    Sound_Post(SND_MENU_MOVE);
}

void Screens_SoundKeys(void)
{
    if (Input_WasKeyPressed(KEY_M)) Sound_SetEnabled(!Sound_IsEnabled());
    if (Input_WasKeyPressed(KEY_MINUS)) Screens_StepVolume(-1);
    if (Input_WasKeyPressed(KEY_EQUAL)) Screens_StepVolume(1);
}

static long gStood;                 /* ticks the game has stood still in all */
static long gStandsAt;              /* it does, since then: */
static int gStands;

long Game_Clock(void)
{
    return (gStands ? gStandsAt : App_Ticks()) - gStood;
}

static int gHeld;       /* the system has the Mac: a menu, a box */

/* Lets the time go on or stops it, as it should be now. */
static int Standing(void)
{
    int stands = gGame.currentScreen == SCREEN_GAME &&
                 (Game_Stands() || (gHeld && Session_Alone()));

    if (stands != gStands) {
        if (stands) gStandsAt = App_Ticks();
        else gStood += App_Ticks() - gStandsAt;
        gStands = stands;
    }
    return stands;
}

void Screens_Update(void)
{
    kScreens[gGame.currentScreen].update();

    gScreensClicked = FALSE;           /* a click nothing took is gone */
    if (Standing()) return;
    Autoplay();
    PROF_SCENE();
    Session_Tick(PROF_TICKS(Game_Clock()), gGame.deltaTicks);
    LogResult();
    KeepEvening();
    LogPowers();
    FollowSession();
    Sounds();
    Anim_Tick(gC, gGame.deltaTicks);
    Anim_Count(Session_Countdown());
}

void Screens_Held(void)
{
    gHeld = TRUE;
    memset(gC->inDx, 0, sizeof(gC->inDx));
    memset(gC->inDy, 0, sizeof(gC->inDy));
    memset(gC->inBomb, 0, sizeof(gC->inBomb));
    if (!Standing()) Session_Tick(Game_Clock(), gGame.deltaTicks);
    gHeld = FALSE;
}

void Screens_Draw(void)
{
    kScreens[gGame.currentScreen].draw();
}
