/*
 * screen_lobby.c -- Lobby: who is here, my colour and players, the leader's
 * map / best-of / bots, and ready. Redrawn only when what it shows changes.
 */
#include "screens.h"
#include "core.h"
#include "tilemap.h"
#include "input.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"
#include "anim.h"
#include <stdio.h>
#include <string.h>

enum { ROW_COLOUR = 0, ROW_PLAYERS, ROW_MAP, ROW_BESTOF, ROW_BOTS,
       ROW_LEVEL, ROW_READY, ROWS };
#define HIT_BACK ROWS

#define SEATS     MAX_PLAYERS
#define NAME_ROOM 16
#define LINE_LEN  56

static const char *const kLevel[3] = { "Easy", "Normal", "Hard" };
static const char *const kLabel[ROWS] = { "Robot", "At this computer",
    "Map", "First to", "Bots", "Bot skill", "" };

typedef struct {
    short row;
    unsigned char leader;
    unsigned char mapId, bestOf, bots, level, ready, colour, nlocal, muted;
    unsigned char given;        /* the robot the seat really is */
    const char *status;
    char note[LINE_LEN];        /* who else is about but not seated */
    /* the characters on their podiums: who sits where and what they do */
    unsigned char seatUsed[SEATS], seatColour[SEATS], seatReady[SEATS];
    unsigned char seatBot[SEATS];
    char seatName[SEATS][NAME_ROOM];
    short seatPose[SEATS], seatLift[SEATS];
    short iris;
} View;

static short gRow = ROW_READY;
static View gShown;
static int gDirty = TRUE;

void Lobby_Init(void)
{
    gRow = ROW_READY;
    gDirty = TRUE;
    Input_SetLocalPlayers(gC->nlocal);
}

void Lobby_Redraw(void)
{
    gDirty = TRUE;
}

/* The bot count to choose after the one seated: never fewer than a match
 * needs or more than there are seats, so the row agrees with the podiums. */
static int NextBots(int step)
{
    Seat s[MAX_PLAYERS];
    int i, bots = 0, humans = 0, least, most;

    if (Session_MatchElsewhere())       /* none are seated: the choice */
        return (gC->bots + 4 + step) % 4;
    Session_LobbySeats(s);
    for (i = 0; i < MAX_PLAYERS; i++) {
        if (s[i].kind == KIND_BOT) bots++;
        else if (s[i].kind != KIND_NONE) humans++;
    }
    least = humans < 2 ? 2 - humans : 0;
    most = MAX_PLAYERS - humans;
    if (most > 3) most = 3;             /* all that START can carry */
    if (most <= least) return gC->bots; /* no choice to make */
    bots += step;
    return bots > most ? least : bots < least ? most : bots;
}

static void Change(int step)
{
    int bots;

    if (gRow >= ROW_MAP && gRow <= ROW_LEVEL && !Session_Leader()) return;
    switch (gRow) {
    case ROW_COLOUR:
        gC->colour = (unsigned char)((gC->colour + 4 + step) % 4);
        break;
    case ROW_PLAYERS:
        gC->nlocal = (unsigned char)(3 - gC->nlocal);
        Input_SetLocalPlayers(gC->nlocal);
        break;
    case ROW_MAP:
        gC->mapId = (unsigned char)((gC->mapId + MAP_COUNT + step) %
                                    MAP_COUNT);
        break;
    case ROW_BESTOF:       /* 1, 3, 5 */
        gC->bestOf = (unsigned char)((gC->bestOf / 2 + 3 + step) % 3 * 2 + 1);
        break;
    case ROW_BOTS:
        bots = NextBots(step);
        if (bots == gC->bots) return;
        gC->bots = (unsigned char)bots;
        break;
    case ROW_LEVEL:
        gC->botLevel = (unsigned char)((gC->botLevel + 3 + step) % 3);
        break;
    default:
        return;
    }
    Sound_Post(SND_MENU_MOVE);
    Session_Changed();
}

static void Back(void)
{
    Session_Quit();
    Screens_TransitionTo(SCREEN_MENU);
}

static void ToggleReady(void)
{
    gC->ready = (unsigned char)!gC->ready;
    Sound_Post(SND_MENU_OK);
    Session_Changed();
}

/* A click on a choice takes it on one step, on its left third back one. */
static void Clicks(void)
{
    short part, row = Screens_Clicked(&part);

    if (row == HIT_NONE) return;
    gC->dropped = 0;
    if (row == HIT_BACK) {
        Back();
        return;
    }
    gRow = row;
    if (row == ROW_READY) ToggleReady();
    else Change(part == 0 ? -1 : 1);
}

void Lobby_Update(void)
{
    static const unsigned char kKeys[] = {
        KEY_ESCAPE, KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW,
        KEY_RIGHT_ARROW, KEY_RETURN, KEY_SPACE
    };
    short k;

    /* why they are back here: said until they do something */
    for (k = 0; k < (short)sizeof(kKeys); k++)
        if (Input_WasKeyPressed(kKeys[k])) gC->dropped = 0;

    if (Input_WasKeyPressed(KEY_ESCAPE)) {
        Back();
        return;
    }
    if (Input_WasKeyPressed(KEY_UP_ARROW)) {
        gRow = (short)((gRow + ROWS - 1) % ROWS);
        Sound_Post(SND_MENU_MOVE);
    }
    if (Input_WasKeyPressed(KEY_DOWN_ARROW)) {
        gRow = (short)((gRow + 1) % ROWS);
        Sound_Post(SND_MENU_MOVE);
    }
    if (Input_WasKeyPressed(KEY_LEFT_ARROW)) Change(-1);
    if (Input_WasKeyPressed(KEY_RIGHT_ARROW)) Change(1);
    if (Input_WasKeyPressed(KEY_RETURN) || Input_WasKeyPressed(KEY_SPACE))
        ToggleReady();
    Clicks();
}

/* The name they chose; most leave the game's own, which tells nothing. */
static const char *PeerName(const Peer *p, const char *otherwise)
{
    return p->name[0] && strcmp(p->name, "FuseBots") != 0 ? p->name
                                                           : otherwise;
}

static int MachineReady(unsigned long ip)
{
    int i;

    if (ip == gC->myIp) return gC->ready;
    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used && gC->peers[i].ip == ip)
            return gC->peers[i].ready;
    }
    return 0;
}

/* One podium: the robot's name, and which player at this computer. */
static void Sit(View *v, int i, const Seat *s)
{
    const char *who = "";

    if (s->kind == KIND_BOT) v->seatBot[i] = 1;
    else {
        v->seatReady[i] = (unsigned char)MachineReady(s->ip);
        if (s->ip == gC->myIp) who = s->localIdx ? " (you 2)" : " (you)";
        if (s->ip == gC->myIp && !s->localIdx) v->given = s->colour;
    }
    v->seatUsed[i] = 1;
    v->seatColour[i] = s->colour;
    sprintf(v->seatName[i], "%s%s", Screens_RobotName((short)s->colour), who);
}

/* The seats and colours START will give. */
static void Seats(View *v)
{
    Seat s[MAX_PLAYERS];
    int i;

    Session_LobbySeats(s);
    for (i = 0; i < SEATS; i++) {
        if (s[i].kind != KIND_NONE) Sit(v, i, &s[i]);
        v->seatPose[i] = (short)Anim_SeatPose(i, v->seatUsed[i],
                                              v->seatReady[i],
                                              &v->seatLift[i]);
    }
}

/* Another machine that has no podium: say why. Returns 0 if it has one. */
static int Aside(View *v, const Peer *p)
{
    const char *what;

    if (p->version != BT_PROTOCOL_VERSION) what = "has another version";
    else if ((p->phase & 0x7F) == PHASE_LOBBY) return 0;
    else what = "is in a match";
    sprintf(v->note, "%s %s", PeerName(p, "A player on the network"), what);
    return 1;
}

/* The line under the status: someone not seated, or, alone, how others
 * get here. */
static int Others(View *v)
{
    int i, others = 0;

    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];

        if (!p->used || !p->lobbyAt) continue;
        if (p->version == BT_PROTOCOL_VERSION &&
            (p->phase & 0x7F) == PHASE_OFF)
            continue;
        others++;
        if (!v->note[0]) Aside(v, p);
    }
    if (!others)
        strcpy(v->note, "Run FuseBots on another computer to join in");
    else if (!v->leader && !v->note[0])
        strcpy(v->note, "Grey choices: the leading computer makes them");
    if (gC->dropped)
        strcpy(v->note, "You lost contact with the match");
    return others;
}

static const char *Status(int others)
{
    if (gC->startAt) return "Here we go!";
    if (gC->netPending) return "Network busy, retrying";
    if (Session_OtherVersion()) return "Someone runs another version";
    if (Session_MatchElsewhere())
        return gC->ready ? "You join at the next round"
                         : "Match running: ready to join";
    if (gC->ready && Session_AtCard()) return "Waiting for the others";
    if (others) return "Starts when all are ready";
    /* two at this keyboard are not alone */
    if (gC->nlocal > 1) return "Ready starts the match";
    /* one player never plays alone: Session_LobbySeats adds a bot */
    return gC->bots > 1 ? "Alone: ready plays the bots"
                        : "Alone: ready plays one bot";
}

/* The match settings are the leader's. */
static void Rules(View *v)
{
    const Peer *lead = Session_LeaderPeer();

    v->leader = (unsigned char)(lead == 0);
    v->mapId = lead ? lead->mapId : gC->mapId;
    v->bestOf = lead ? lead->bestOf : gC->bestOf;
    v->bots = lead ? lead->bots : gC->bots;
    v->level = lead ? lead->botLevel : gC->botLevel;
}

static void Gather(View *v)
{
    int others;

    memset(v, 0, sizeof(*v));
    v->row = gRow;
    Rules(v);
    v->ready = gC->ready;
    v->colour = v->given = gC->colour;
    v->nlocal = gC->nlocal;
    others = Others(v);
    Seats(v);
    if (!Session_MatchElsewhere()) {    /* the Bots row counts the seated */
        int i;

        for (v->bots = 0, i = 0; i < SEATS; i++) v->bots += v->seatBot[i];
    }
    v->muted = (unsigned char)!Sound_IsEnabled();
    v->iris = Screens_Iris();
    v->status = Status(others);
}

/* Cut a name from the end until it is no wider than `width`. */
static void Fit(char *name, short width)
{
    size_t n = strlen(name);

    while (n > 3 && Renderer_TextWidth(name, UI_SMALL) > width)
        name[--n] = '\0';
}

static void Value(const View *v, int row, char *out)
{
    switch (row) {
    case ROW_COLOUR:
        strcpy(out, Screens_RobotName(v->given));
        if (v->given != v->colour)  /* someone else sat there first */
            sprintf(out + strlen(out), " (%s taken)",
                    Screens_RobotName(v->colour));
        break;
    case ROW_PLAYERS:
        strcpy(out, v->nlocal == 2 ? "2 players" : "1 player");
        break;
    case ROW_MAP:     strcpy(out, Map_Name(v->mapId)); break;
    case ROW_BESTOF:  sprintf(out, "%d", v->bestOf / 2 + 1); break;
    case ROW_BOTS:    sprintf(out, "%d", v->bots); break;
    case ROW_LEVEL:
        strcpy(out, v->bots ? kLevel[v->level % 3] : "no bots");
        break;
    default:          strcpy(out, v->ready ? "Ready!" : "Ready?"); break;
    }
}

/* Text that stands on the picture gets a box, to stay readable. */
static void Backing(short y, short textW, short h)
{
    short w = (short)(textW + gGame.tileSize / 2);

    Renderer_DrawPanelBox((short)((gGame.winWidth - w) / 2), y, w, h);
}

/* One choice: its label from `left`, its value up to `right`. */
static void DrawOption(const View *v, int row, short left, short right,
                       short y)
{
    short pad = (short)(gGame.winWidth / 40);
    int off = (!v->leader && row >= ROW_MAP && row <= ROW_LEVEL) ||
              (row == ROW_LEVEL && !v->bots);
    short colour = (short)(row == v->row ? UI_ACCENT :
                           off ? UI_DIM : UI_WHITE);
    char value[24];

    Value(v, row, value);
    Screens_AddHit((short)row, left, y, (short)(right - left),
                   Renderer_LineHeight(UI_NORMAL));
    if (row == v->row)
        Renderer_DrawText((short)(left + pad / 3), y, ">", UI_NORMAL,
                          UI_LEFT, colour);
    Renderer_DrawText((short)(left + pad), y, kLabel[row], UI_NORMAL,
                      UI_LEFT, colour);
    Renderer_DrawText((short)(right - pad / 2), y, value, UI_NORMAL,
                      UI_RIGHT, colour);
}

/* Ready is a button: pressed once it has been. */
static void DrawReady(const View *v, char *value, short y)
{
    short h = Renderer_LineHeight(UI_NORMAL);
    short w = (short)(gGame.winWidth / 4), x = (short)(gGame.winWidth * 3 / 8);
    int chosen = v->row == ROW_READY;

    Value(v, ROW_READY, value);
    Screens_AddHit(ROW_READY, x, (short)(y - 2), w, (short)(h + 4));
    Renderer_DrawButton(x, (short)(y - 2), w, (short)(h + 4),
                        (short)(chosen ? UI_BTN_CHOSEN :
                                v->ready ? UI_BTN_PRESSED : UI_BTN_REST));
    Renderer_DrawText((short)(gGame.winWidth / 2), y, value, UI_NORMAL,
                      UI_CENTRE, chosen ? UI_ACCENT : UI_WHITE);
}

/* The way back to the menu, for the mouse. */
static void DrawBack(void)
{
    static const char kText[] = "< Menu";
    short w = (short)(Renderer_TextWidth(kText, UI_SMALL) + 12);
    short h = (short)(Renderer_LineHeight(UI_SMALL) + 4);

    Screens_AddHit(HIT_BACK, 2, 2, w, h);
    Renderer_DrawButton(2, 2, w, h, UI_BTN_REST);
    Renderer_DrawText((short)(2 + w / 2), 4, kText, UI_SMALL, UI_CENTRE,
                      UI_WHITE);
}

/* The choices in two columns, read down then across, and Ready under them. */
static void DrawOptions(const View *v, short top, short line)
{
    short w = gGame.winWidth, margin = (short)(w / 32);
    short half = (short)(w / 2 - margin);
    short i, left;
    char value[24];

    Renderer_DrawPanelBox(margin, (short)(top - gGame.winHeight / 104),
                          (short)(half * 2),
                          (short)(line * 4 + gGame.winHeight / 52));
    for (i = 0; i < ROW_READY; i++) {
        left = (short)(i < 3 ? margin : w / 2);
        DrawOption(v, i, left, (short)(left + half),
                   (short)(top + i % 3 * line));
    }
    DrawReady(v, value, (short)(top + 3 * line));
}

/* A seat: the podium, and on it the player, their name and whether they are
 * ready. An empty one says so. */
static void DrawSeat(View *v, int i, short top, short height)
{
    short w = gGame.winWidth, ts = gGame.tileSize;
    short column = (short)(w / SEATS);
    short cx = (short)(column * i + column / 2);
    short text = (short)(top + ts / 6 + 3);
    short colour = (short)(UI_P0 + v->seatColour[i]);
    const char *state = v->seatBot[i] ? "Bot" :
                        v->seatReady[i] ? "Ready!" : "choosing";

    Screens_Podium(cx, top, (short)(column - w / 40), height);
    if (v->seatPose[i] < 0) {
        Renderer_DrawText(cx, text, "Free seat", UI_SMALL, UI_CENTRE, UI_DIM);
        return;
    }
    /* the soles just into the slab's top face, as on the score card */
    Renderer_DrawActorBig(v->seatColour[i], cx,
                          (short)(top + Renderer_ActorScale(4) * ts / 16 -
                                  (long)v->seatLift[i] * ts * 3 / UNIT),
                          v->seatPose[i], 4);
    Fit(v->seatName[i], (short)(column - w / 20));
    Renderer_DrawText(cx, text, v->seatName[i], UI_SMALL, UI_CENTRE, colour);
    Renderer_DrawText(cx, (short)(text + Renderer_LineHeight(UI_SMALL)),
                      state, UI_SMALL, UI_CENTRE,
                      (short)(v->seatReady[i] ? UI_ACCENT : UI_DIM));
    if (v->seatReady[i])
        Renderer_DrawIcon((short)(cx + column / 2 - ts - w / 80),
                          (short)(top - ts), ART_ICON_READY);
}

/* What happens next, who else is about, and the keys. */
static void DrawFooter(const View *v, short y)
{
    short small = Renderer_LineHeight(UI_SMALL);
    short mid = (short)(gGame.winWidth / 2);
    /* nothing else tells a new player how to play */
    const char *hint = v->nlocal == 2
        ? "1: arrows, Space   2: WASD, Tab   Return: ready   Esc: menu"
        : "Arrows: move   Space: bomb   Return: ready   Esc: menu";
    const char *line[3];
    short widest = 0, i, n = 0;

    line[n++] = v->status;
    if (v->note[0]) line[n++] = v->note;
    line[n++] = hint;
    for (i = 0; i < n; i++) {
        short width = Renderer_TextWidth(line[i], UI_SMALL);

        if (width > widest) widest = width;
    }
    Backing((short)(y - 3), widest, (short)(small * n + 6));
    for (i = 0; i < n; i++) {
        Renderer_DrawText(mid, (short)(y + small * i), line[i], UI_SMALL,
                          UI_CENTRE,
                          (short)(i == n - 1 ? UI_DIM : UI_WHITE));
    }
}

/* If only the characters have moved, their seats; else 0. */
static short Moved(const View *v, short podium, short height, UiRect *seats)
{
    View was;
    short column = (short)(gGame.winWidth / SEATS);
    /* a seated robot's cell, hop included, is under this high */
    short top = (short)(podium - gGame.tileSize * 9 / 2);
    short i, n = 0;

    memcpy(&was, v, sizeof(was));
    memcpy(was.seatPose, gShown.seatPose, sizeof(was.seatPose));
    memcpy(was.seatLift, gShown.seatLift, sizeof(was.seatLift));
    /* NOLINTNEXTLINE(bugprone-suspicious-memory-comparison,cert-exp42-c,cert-flp37-c) */
    if (memcmp(&was, &gShown, sizeof(was)) != 0) return 0;
    for (i = 0; i < SEATS; i++) {
        if (v->seatPose[i] == gShown.seatPose[i] &&
            v->seatLift[i] == gShown.seatLift[i]) continue;
        seats[n].left = (short)(column * i);
        seats[n].right = (short)(column * (i + 1));
        seats[n].top = top;
        seats[n].bottom = (short)(podium + height);
        n++;
    }
    return n;
}

/* The players on their podiums, the choices under them. */
void Lobby_Draw(void)
{
    View v;
    short w = gGame.winWidth, h = gGame.winHeight;
    short small, line, footer, options, podium, height, i, moved;
    UiRect seats[SEATS];

    Gather(&v);
    /* Gather() clears it first, so the padding compares equal too */
    /* NOLINTNEXTLINE(bugprone-suspicious-memory-comparison,cert-exp42-c,cert-flp37-c) */
    if (!gDirty && memcmp(&v, &gShown, sizeof(v)) == 0) return;
    /* laid out from the bottom: the characters get what is left */
    small = Renderer_LineHeight(UI_SMALL);
    line = (short)(Renderer_LineHeight(UI_NORMAL) + h / 104);
    footer = (short)(h - small * 3 - h / 104);
    options = (short)(footer - line * 4 - h / 52);
    height = (short)(small * 2 + gGame.tileSize / 6 + 8);
    podium = (short)(options - height - h / 60);
    if (Renderer_ActorScale(4) == 1) {
        /* characters at their own size: tall podiums lift them into view */
        podium = (short)(h * 2 / 5);
        height = (short)(options - podium - h / 60);
    }

    moved = gDirty ? 0 : Moved(&v, podium, height, seats);
    memcpy(&gShown, &v, sizeof(v));
    gDirty = FALSE;

    if (!Renderer_BeginScreenPatch(seats, moved))
        Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_BACKDROP);
    Screens_ClearHits();
    DrawBack();
    Backing((short)(h / 104), Renderer_TextWidth("Lobby", UI_BIG),
            Renderer_LineHeight(UI_BIG));
    Renderer_DrawText((short)(w / 2), (short)(h / 104), "Lobby", UI_BIG,
                      UI_CENTRE, UI_ACCENT);
    for (i = 0; i < SEATS; i++) DrawSeat(&v, i, podium, height);
    DrawOptions(&v, options, line);
    DrawFooter(&v, footer);
    Screens_SoundOff();
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
