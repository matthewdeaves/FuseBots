/*
 * screens.c -- Screen state machine: routes Init/Update/Draw, runs the
 * session once per frame, follows its phase, and passes on sounds.
 */
#include "screens.h"
#include "renderer.h"
#include "anim.h"
#include "core.h"
#include "input.h"
#include "sound.h"
#include "bt_profile.h"
#include <clog.h>
#include <stdlib.h>
#include <string.h>

static short gMusic = -1;
static unsigned short gLoggedRound = 0;

void Screens_Init(void)
{
    Anim_Init(gGame.isMacSE ? ANIM_TIER_SE
              : gGame.tileSize >= 64 ? ANIM_TIER_FULL : ANIM_TIER_COLOUR);
    gGame.currentScreen = SCREEN_LOADING;
    Loading_Init();
}

#ifndef CLOG_STRIP
static const char *gScreenNames[] = {"LOADING", "MENU", "LOBBY", "GAME"};
#endif

static void Enter(ScreenState newScreen)
{
    CLOG_INFO("Screen transition: %s -> %s",
              gScreenNames[gGame.currentScreen], gScreenNames[newScreen]);
    gGame.currentScreen = newScreen;

    /* Flush stale key presses so the new screen starts clean. */
    Input_ConsumeFrame();

    switch (newScreen) {
    case SCREEN_LOADING: Loading_Init(); break;
    case SCREEN_MENU:    Menu_Init();    break;
    case SCREEN_LOBBY:   Lobby_Init();   break;
    case SCREEN_GAME:    Game_Init();    break;
    }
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
    switch (gGame.currentScreen) {
    case SCREEN_LOADING: Loading_Redraw(); break;
    case SCREEN_MENU:    Menu_Redraw();    break;
    case SCREEN_LOBBY:   Lobby_Redraw();   break;
    case SCREEN_GAME:    Game_Redraw();    break;
    }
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
    Renderer_DrawPanelBox(x, 2, w, h);
    Renderer_DrawText((short)(x + w / 2), 3, kText, UI_SMALL, UI_CENTRE,
                      UI_DIM);
}

const char *Screens_RobotName(short colour)
{
    static const char *const kName[4] = { "Pip", "Rusty", "Bolt", "Zig" };

    return kName[colour & 3];
}

void Screens_Podium(short cx, short top, short width, short height)
{
    short slab = (short)(gGame.tileSize / 6 + 2);
    short base = (short)(width - width / 10);

    Renderer_DrawPanelBox((short)(cx - base / 2), (short)(top + slab - 1),
                          base, (short)(height - slab + 1));
    Renderer_DrawPanelBox((short)(cx - width / 2), top, width, slab);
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
}

/* What a slot holds, in the order of kPower. */
static void Powers(const Actor *a, unsigned char *v)
{
    v[0] = a->range;
    v[1] = a->bombsMax;
    v[2] = a->speed;
    v[3] = a->shields;
    v[4] = a->pierce;
    v[5] = a->kick;
    v[6] = a->broken;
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
    static unsigned short round;
    unsigned char v[7];
    int slot, i;
    int fresh = gC->round != round;

    round = gC->round;
    for (slot = 0; slot < MAX_PLAYERS; slot++) {
        Powers(&gC->a[slot], v);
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
 * "net=0" as well it stays off the network (net.c). */
static int AutoValue(const char *env, const char *key, int fallback)
{
    const char *p = strstr(env, key);

    if (!p || p[strlen(key)] != '=') return fallback;
    return (int)strtol(p + strlen(key) + 1, NULL, 10);
}

/* The unattended player's way from the menu into the lobby. */
static void AutoEnter(const char *env)
{
    gC->nlocal = (unsigned char)(AutoValue(env, "local", 1) == 2 ? 2 : 1);
    gC->bots = (unsigned char)AutoValue(env, "bots", 0);
    gC->bestOf = (unsigned char)AutoValue(env, "bestof", 3);
    gC->botLevel = (unsigned char)AutoValue(env, "level", 1);
    gC->mapId = (unsigned char)(AutoValue(env, "map", 0) % MAP_COUNT);
    Session_EnterLobby();
    Screens_TransitionTo(SCREEN_LOBBY);
}

/* Ready once enough machines have been in sight for a moment. */
static void AutoReady(const char *env, long lobbyAt)
{
    int i, n = 1;

    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used && gC->peers[i].lobbyAt) n++;
    }
    if (n >= AutoValue(env, "machines", 1) && App_Ticks() - lobbyAt >= 120) {
        gC->ready = 1;
        Session_Changed();
    }
}

/* A while after the match an unattended game ends. */
static void AutoFinish(int played)
{
    static long doneAt = 0;

    if (played && (gC->phase == PHASE_MATCH || gC->phase == PHASE_LOBBY) &&
        !doneAt)
        doneAt = App_Ticks();
    if (doneAt && App_Ticks() - doneAt >= 180) {
        CLOG_INFO("AUTOPLAY done");
        Game_RequestQuit();
    }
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
    AutoFinish(played);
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

/* One per event, in EV_* order. */
static const short kSound[] = { SND_PLACE, SND_EXPLODE, SND_DEATH,
    SND_PICKUP, SND_ROUND_START, SND_ROUND_WIN, SND_DRAW, SND_HURRY,
    SND_COUNTDOWN, SND_SHIELD,
    SND_EXPLODE /* a burnt pickup goes with the bang */,
    SND_KICK };
/* does not compile when a new event has no sound */
typedef char SoundForEveryEvent[
    sizeof(kSound) / sizeof(kSound[0]) == EV_COUNT ? 1 : -1];

/* The sounds heard most have other takes, played in turn. */
static const short kPlaceTake[] = { SND_PLACE, SND_PLACE_B, SND_PLACE_C };

static void Sounds(void)
{
    static unsigned short placed, blasts;
    short i, id, track, blast, bang = FALSE;

    blast = (short)((blasts & 1) ? SND_EXPLODE_B : SND_EXPLODE);
    for (i = 0; i < EV_COUNT; i++) {
        if (!(gC->events & (1 << i))) continue;
        id = kSound[i];
        if (id == SND_PLACE) id = kPlaceTake[placed++ % 3];
        if (id == SND_EXPLODE) {        /* one take for all of one tick */
            id = blast;
            bang = TRUE;
        }
        Sound_Post(id);
    }
    if (bang) blasts++;
    gC->events = 0;
    track = (short)(gGame.currentScreen == SCREEN_LOADING ? MUS_NONE :
                    gC->phase == PHASE_WAIT || gC->phase == PHASE_PLAY
                        ? MUS_GAME : MUS_TITLE);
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

void Screens_Update(void)
{
    switch (gGame.currentScreen) {
    case SCREEN_LOADING: Loading_Update(); break;
    case SCREEN_MENU:    Menu_Update();    break;
    case SCREEN_LOBBY:   Lobby_Update();   break;
    case SCREEN_GAME:    Game_Update();    break;
    }

    Autoplay();
    PROF_SCENE();
    Session_Tick(PROF_TICKS(App_Ticks()), gGame.deltaTicks);
    LogResult();
    LogPowers();
    FollowSession();
    Sounds();
    Anim_Tick(gC, gGame.deltaTicks);
    Anim_Count(Session_Countdown());
}

void Screens_Draw(void)
{
    switch (gGame.currentScreen) {
    case SCREEN_LOADING: Loading_Draw(); break;
    case SCREEN_MENU:    Menu_Draw();    break;
    case SCREEN_LOBBY:   Lobby_Draw();   break;
    case SCREEN_GAME:    Game_Draw();    break;
    }
}
