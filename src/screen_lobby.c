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

#define MAX_LINES 6
#define SEATS     MAX_PLAYERS
#define LINE_LEN  40

static const char *const kColour[4] = { "White", "Red", "Blue", "Yellow" };
static const char *const kLevel[3] = { "Easy", "Normal", "Hard" };
static const char *const kLabel[ROWS] = { "Colour", "Players", "Map",
    "Best of", "Bots", "Bot skill", "" };

typedef struct {
    short row;
    unsigned char leader, soundOn, nlines;
    unsigned char mapId, bestOf, bots, level, ready, colour, nlocal;
    char lines[MAX_LINES][LINE_LEN];
    unsigned char lineColour[MAX_LINES];
    const char *status;
    /* the characters along the bottom: who sits where and what they do */
    unsigned char seatUsed[SEATS], seatColour[SEATS], seatReady[SEATS];
    char seatName[SEATS][12];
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

static void Change(int step)
{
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
        gC->bots = (unsigned char)((gC->bots + 4 + step) % 4);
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

void Lobby_Update(void)
{
    if (Input_WasKeyPressed(KEY_ESCAPE)) {
        Session_Quit();
        Screens_TransitionTo(SCREEN_MENU);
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
    if (Input_WasKeyPressed(KEY_RETURN) || Input_WasKeyPressed(KEY_SPACE)) {
        gC->ready = (unsigned char)!gC->ready;
        Sound_Post(SND_MENU_OK);
        Session_Changed();
    }
}

static void Address(char *out, unsigned long ip)
{
    sprintf(out, "%lu.%lu", (ip >> 8) & 255, ip & 255);
}

/* The player's own name where they have one, or the end of their address. */
static void PeerLabel(char *out, const Peer *p)
{
    if (p->name[0] && strcmp(p->name, "BomberTalk") != 0) {
        memcpy(out, p->name, NAME_LEN - 1);
        out[NAME_LEN - 1] = '\0';
    } else {
        Address(out, p->ip);
    }
}

static void Sit(View *v, int colour, int ready, const char *name)
{
    int i, k, taken;

    for (i = 0; i < SEATS && v->seatUsed[i]; i++) { }
    if (i == SEATS) return;
    if (colour < 0) {       /* no colour of their own yet: a free one */
        for (colour = 0; colour < 3; colour++) {
            taken = 0;
            for (k = 0; k < SEATS; k++) {
                if (v->seatUsed[k] && v->seatColour[k] == colour) taken = 1;
            }
            if (!taken) break;
        }
    }
    v->seatUsed[i] = 1;
    v->seatColour[i] = (unsigned char)colour;
    v->seatReady[i] = (unsigned char)ready;
    strcpy(v->seatName[i], name);
}

static void Seats(View *v)
{
    char addr[12];
    int i;

    Sit(v, v->colour & 3, v->ready, "You");
    if (v->nlocal == 2) Sit(v, -1, v->ready, "You 2");
    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];

        if (!p->used || !p->lobbyAt || p->version != BT_PROTOCOL_VERSION ||
            (p->phase & 0x7F) != PHASE_LOBBY)
            continue;
        PeerLabel(addr, p);
        Sit(v, p->colour & 3, p->ready, addr);
        if (p->nlocal == 2) Sit(v, -1, p->ready, addr);
    }
    for (i = 0; i < v->bots; i++) Sit(v, -1, 0, "CPU");
    for (i = 0; i < SEATS; i++) {
        v->seatPose[i] = (short)Anim_SeatPose(i, v->seatUsed[i],
                                              v->seatReady[i],
                                              &v->seatLift[i]);
    }
}

/* A line per other machine; returns how many there are. */
static int PeerLines(View *v)
{
    char addr[12];
    int i, others = 0;

    for (i = 0; i < MAX_PEERS && v->nlines < MAX_LINES; i++) {
        const Peer *p = &gC->peers[i];
        const char *state;

        if (!p->used || !p->lobbyAt) continue;
        if (p->version != BT_PROTOCOL_VERSION) state = "other version";
        else if ((p->phase & 0x7F) == PHASE_OFF) continue;
        else if ((p->phase & 0x7F) != PHASE_LOBBY) state = "in a match";
        else state = p->ready ? "ready" : "choosing";
        PeerLabel(addr, p);
        sprintf(v->lines[v->nlines], "%s: %s", addr, state);
        v->lineColour[v->nlines] = (unsigned char)
            (p->version == BT_PROTOCOL_VERSION ? UI_P0 + (p->colour & 3)
                                               : UI_WARN);
        v->nlines++;
        others++;
    }
    return others;
}

/* Alone, the panel says how the others get here. */
static void JoinLines(View *v)
{
    static const char *const kJoin[5] = { "To play together,",
        "start BomberTalk on", "another computer on",
        "this network. It", "shows up here." };
    int i;

    for (i = 0; i < 5 && v->nlines < MAX_LINES; i++) {
        strcpy(v->lines[v->nlines], kJoin[i]);
        v->lineColour[v->nlines++] = UI_WHITE;
    }
}

static const char *Status(int others)
{
    if (gC->startAt) return "Here we go!";
    if (Session_OtherVersion()) return "Someone runs another version";
    if (Session_MatchElsewhere())
        return gC->ready ? "You join at the next round"
                         : "Match running: ready to join";
    return others ? "Starts when all are ready"
                  : "Alone: ready plays the bots";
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
    v->soundOn = (unsigned char)Sound_IsEnabled();
    Rules(v);
    v->ready = gC->ready;
    v->colour = gC->colour;
    v->nlocal = gC->nlocal;

    sprintf(v->lines[0], "You: %s%s", gC->nlocal == 2 ? "2 players" :
            kColour[gC->colour], gC->ready ? " - ready" : "");
    v->lineColour[0] = (unsigned char)(UI_P0 + gC->colour);
    v->nlines = 1;
    others = PeerLines(v);
    if (!others) JoinLines(v);
    Seats(v);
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
    case ROW_COLOUR:  strcpy(out, kColour[v->colour & 3]); break;
    case ROW_PLAYERS: sprintf(out, "%d here", v->nlocal); break;
    case ROW_MAP:     strcpy(out, Map_Name(v->mapId)); break;
    case ROW_BESTOF:  sprintf(out, "%d", v->bestOf); break;
    case ROW_BOTS:    sprintf(out, "%d", v->bots); break;
    case ROW_LEVEL:   strcpy(out, kLevel[v->level % 3]); break;
    default:          strcpy(out, v->ready ? "Ready!" : "Ready?"); break;
    }
}

/* Text that stands on the picture gets a box, to stay readable. */
static void Backing(short y, short textW, short h)
{
    short w = (short)(textW + gGame.tileSize / 2);

    Renderer_DrawPanelBox((short)((gGame.winWidth - w) / 2), y, w, h);
}

/* The choices, in a panel on the left. */
static void DrawOptions(const View *v, short left, short width, short top,
                        short line)
{
    short margin = (short)(gGame.winWidth / 20);
    short y, i, colour;
    char value[24];

    for (i = 0; i < ROWS; i++) {
        y = (short)(top + i * line);
        colour = (short)(i == v->row ? UI_ACCENT :
                         !v->leader && i >= ROW_MAP && i <= ROW_LEVEL
                             ? UI_DIM : UI_WHITE);
        if (i == v->row)
            Renderer_DrawText((short)(left + margin / 4), y, ">", UI_NORMAL,
                              UI_LEFT, colour);
        Value(v, i, value);
        Renderer_DrawText((short)(left + margin * 3 / 4), y,
                          i == ROW_READY ? value : kLabel[i], UI_NORMAL,
                          UI_LEFT, colour);
        if (i != ROW_READY)
            Renderer_DrawText((short)(left + width - margin / 3), y, value,
                              UI_NORMAL, UI_RIGHT, colour);
    }
}

/* Who is here, in the panel on the right. */
static void DrawRoster(const View *v, short right, short width, short top,
                       short line)
{
    short i;

    Renderer_DrawText((short)(right + width / 2), top, "Players", UI_NORMAL,
                      UI_CENTRE, UI_DIM);
    for (i = 0; i < v->nlines; i++) {
        Renderer_DrawText((short)(right + gGame.winWidth / 60),
                          (short)(top + (i + 1) * line), v->lines[i],
                          UI_SMALL, UI_LEFT, v->lineColour[i]);
    }
}

/* The players along the bottom, inside the field's width: some renderers
 * clip there. */
static void DrawSeats(View *v)
{
    short w = gGame.winWidth, h = gGame.winHeight, ts = gGame.tileSize;
    short floor = (short)(h * 4 / 5);       /* where their feet are */
    short y = (short)(floor + h / 100);
    short i, cx;

    for (i = 0; i < SEATS; i++) {
        if (v->seatPose[i] < 0) continue;
        cx = (short)(w / 2 + (2 * i - (SEATS - 1)) * w / 14);
        Fit(v->seatName[i], (short)(w / 7 - ts / 4));
        Renderer_DrawActorBig(v->seatColour[i], cx,
                              (short)(floor -
                                      (long)v->seatLift[i] * ts * 2 / UNIT),
                              v->seatPose[i], 2);
        Renderer_DrawPanelBox((short)(cx - w / 14 + 2), (short)(y - 2),
                              (short)(w / 7 - 4),
                              (short)(Renderer_LineHeight(UI_SMALL) + 4));
        Renderer_DrawText(cx, y, v->seatName[i], UI_SMALL, UI_CENTRE,
                          (short)(UI_P0 + v->seatColour[i]));
    }
}

/* What happens next, and the keys. */
static void DrawFooter(const View *v)
{
    short small = Renderer_LineHeight(UI_SMALL);
    short y = (short)(gGame.winHeight - small * 2 - gGame.winHeight / 104);
    const char *hint = v->soundOn ? "Return: ready  Esc: back  M: mute"
                                  : "Return: ready  Esc: back  M: sound";
    short widest = Renderer_TextWidth(hint, UI_SMALL);

    if (Renderer_TextWidth(v->status, UI_SMALL) > widest)
        widest = Renderer_TextWidth(v->status, UI_SMALL);
    Backing((short)(y - 3), widest, (short)(small * 2 + 6));
    Renderer_DrawText((short)(gGame.winWidth / 2), y, v->status, UI_SMALL,
                      UI_CENTRE, UI_WHITE);
    Renderer_DrawText((short)(gGame.winWidth / 2), (short)(y + small), hint,
                      UI_SMALL, UI_CENTRE, UI_DIM);
}

/* The options on the left, who is here on the right, equally wide. */
void Lobby_Draw(void)
{
    View v;
    short w = gGame.winWidth, h = gGame.winHeight;
    short margin, line, top, width, left, right;

    Gather(&v);
    /* Gather() clears it first, so the padding compares equal too */
    /* NOLINTNEXTLINE(bugprone-suspicious-memory-comparison,cert-exp42-c,cert-flp37-c) */
    if (!gDirty && memcmp(&v, &gShown, sizeof(v)) == 0) return;
    memcpy(&gShown, &v, sizeof(v));
    gDirty = FALSE;

    margin = (short)(w / 20);
    line = (short)(Renderer_LineHeight(UI_NORMAL) + h / 104);
    top = (short)(Renderer_LineHeight(UI_BIG) + h / 26);
    width = (short)(w / 2 - margin * 3 / 4);
    left = (short)(margin / 2);
    right = (short)(w - margin / 2 - width);

    Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_BACKDROP);
    Backing((short)(h / 104), Renderer_TextWidth("Lobby", UI_BIG),
            Renderer_LineHeight(UI_BIG));
    Renderer_DrawText((short)(w / 2), (short)(h / 52), "Lobby", UI_BIG,
                      UI_CENTRE, UI_ACCENT);
    Renderer_DrawPanelBox(left, (short)(top - h / 70), width,
                          (short)(line * ROWS + h / 35));
    Renderer_DrawPanelBox(right, (short)(top - h / 70), width,
                          (short)(line * ROWS + h / 35));
    DrawOptions(&v, left, width, top, line);
    DrawRoster(&v, right, width, top, line);
    DrawSeats(&v);
    DrawFooter(&v);
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
