/*
 * screen_lobby.c -- Lobby: who is here, my colour and players, the leader's
 * map / best-of / bots, and ready. Redrawn only when what it shows changes.
 */
#include "screens.h"
#include "ui.h"
#include "core.h"
#include "tilemap.h"
#include "input.h"
#include "keys.h"
#include "sound.h"
#include "renderer.h"
#include "artdefs.h"
#include "anim.h"
#include <gk_text.h>
#include <ctype.h>
#include <string.h>

#define HIT_BACK ROWS
#define HIT_LESS (ROWS + 1)      /* + a row: the arrow back on it */

#define SEATS     MAX_PLAYERS
#define NAME_ROOM 16
#define LINE_LEN  UI_WORDS_MAX

static const char *const kLevel[3] = { "Easy", "Normal", "Hard" };
static const char *const kLabel[ROWS] = { "Robot", "Players",
    "Head start", "Map", "", "Bots", "Bot skill", "First to" };

#define STATUS_LEN 48

typedef struct {
    short row;
    unsigned char leader;
    unsigned char mapId, bestOf, bots, level, ready, colour, nlocal, head;
    unsigned char teams;        /* two against two */
    unsigned char given;        /* the robot the seat really is */
    unsigned char say;          /* words: 0 nobody to hear, 1 off, 2 on */
    char status[STATUS_LEN];    /* the words themselves: they count seconds */
    char note[LINE_LEN];        /* who else is about but not seated */
    /* the characters on their podiums: who sits where and what they do */
    unsigned char seatUsed[SEATS], seatColour[SEATS], seatReady[SEATS];
    unsigned char seatBot[SEATS];
    unsigned char seatHead[SEATS];      /* the head start, behind the name */
    char seatWho[SEATS][NAME_ROOM];
    short seatPose[SEATS], seatLift[SEATS];
    short iris;
    short beat;                         /* the spark's picture */
} View;

static short gRow = ROW_READY;
static View gShown;
static int gDirty = TRUE;
static View gKept;                  /* what the screen put by shows */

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
 * needs or more than there are seats, so the row agrees with the podiums.
 * -1: past them all, two against two. */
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
    if (gC->teams) return step > 0 || most < least ? least : most;
    if (most <= least) return -1;       /* no count to choose */
    bots += step;
    return bots > most || bots < least ? -1 : bots;
}

/* The next of the Bots row.  Two against two asks for all the bots there
 * can be: START fills the seats, and so does the lobby's picture of them. */
static void ChangeBots(int step)
{
    int bots = NextBots(step);

    if (bots < 0) {
        gC->teams = 1;
        gC->bots = 3;
    } else {
        gC->teams = 0;
        gC->bots = (unsigned char)bots;
    }
}

/* The match settings, which the leading computer makes for everyone. */
static int LeadersRow(int row)
{
    return row == ROW_MAP || row >= ROW_BOTS;
}

/* The choices of the head start's row: none, then what the first player here
 * may have, then the second; of two at one computer only one needs one. */
static int NextHead(int head, int step)
{
    static const unsigned char kHead[5] = { 0, 1, 2, 1 << 2, 2 << 2 };
    int n = gC->nlocal > 1 ? 5 : 3, i;

    for (i = 0; i < n && kHead[i] != head; i++) { }
    return kHead[(i + n + step) % n];
}

static void Change(int step)
{
    if (LeadersRow(gRow) && !Session_Leader()) return;
    switch (gRow) {
    case ROW_HEAD:
        gC->head = (unsigned char)NextHead(gC->head, step);
        break;
    case ROW_ROBOT:
        gC->colour = (unsigned char)((gC->colour + 4 + step) % 4);
        break;
    case ROW_PLAYERS:
        gC->nlocal = (unsigned char)(3 - gC->nlocal);
        if (gC->nlocal < 2) gC->head &= HEAD_MASK;
        Input_SetLocalPlayers(gC->nlocal);
        break;
    case ROW_MAP:
        gC->mapId = (unsigned char)((gC->mapId + MAP_ALL + 1 + step) %
                                    (MAP_ALL + 1));
        break;
    case ROW_BESTOF:       /* 1, 3, 5 */
        gC->bestOf = (unsigned char)((gC->bestOf / 2 + 3 + step) % 3 * 2 + 1);
        break;
    case ROW_BOTS:
        ChangeBots(step);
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

/* A click on a choice takes it on one step, on its left arrow back one. */
static void Clicks(void)
{
    short part, row = Screens_Clicked(&part);
    int back = row >= HIT_LESS;

    if (row == HIT_NONE) return;
    if (back) row = (short)(row - HIT_LESS);
    if (row == HIT_BACK) {
        Back();
        return;
    }
    gRow = row;
    if (row == ROW_READY) ToggleReady();
    else Change(back ? -1 : 1);
}

/* Why they are back here is said until they do something: any key, any
 * click. */
static void ForgetDropped(void)
{
    short k;

    if (!gC->dropped) return;
    if (Screens_HasClick()) gC->dropped = 0;
    for (k = 0; k < 128; k++)
        if (Input_WasKeyPressed((unsigned char)k)) gC->dropped = 0;
}

void Lobby_Update(void)
{
    ForgetDropped();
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
    Screens_WordKeys();
    Clicks();
}

static const char *PeerName(const Peer *p, const char *otherwise)
{
    const char *name = Peer_OwnName(p);

    return name ? name : otherwise;
}

/* What the server's owner called it. */
static const char *ServerName(void)
{
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        if (gC->peers[i].used && gC->peers[i].cls == CLASS_SERVER)
            return PeerName(&gC->peers[i], "A server");
    }
    return "A server";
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

/* What stands under a robot: its name, and its head start if it has one. */
static void SeatName(const View *v, int i, char *out, long size)
{
    char head[8];

    GkText_Copy(out, size, Screens_RobotName(v->seatColour[i]));
    if (v->seatHead[i]) {
        GkText_Form(GK_FIELD(head), " +%d", v->seatHead[i]);
        GkText_Add(out, size, head);
    }
}

/* One seat: the robot's name, and who it is: me, another by their name, or
 * the computer. */
static void Sit(View *v, int i, const Seat *s)
{
    char *who = v->seatWho[i];

    if (s->kind == KIND_BOT) {
        v->seatReady[i] = 1;
        GkText_Form(GK_FIELD(v->seatWho[i]), "Bot, %s", kLevel[v->level % 3]);
        who[5] = (char)tolower((unsigned char)who[5]);
    } else {
        v->seatReady[i] = (unsigned char)MachineReady(s->ip);
        if (s->ip == gC->myIp)
            GkText_Copy(GK_FIELD(v->seatWho[i]), s->localIdx ? "You, player 2"
                     : "You");
        else
            GkText_Copy(GK_FIELD(v->seatWho[i]), Peer_NameAt(s->ip)
                     ? Peer_NameAt(s->ip) : "Another player");
        if (s->ip == gC->myIp && !s->localIdx) v->given = s->colour;
    }
    v->seatUsed[i] = 1;
    v->seatColour[i] = s->colour;
    if (s->kind == KIND_HUMAN && !s->localIdx && Screens_Word(s->ip))
        GkText_Copy(GK_FIELD(v->seatWho[i]), Screens_Word(s->ip));
    v->seatHead[i] = (unsigned char)s->head;
}

/* The seats and colours START will give. */
static void Seats(View *v)
{
    Seat s[MAX_PLAYERS];
    int i;

    Session_LobbySeats(s);
    for (i = 0; i < SEATS; i++) {
        v->seatBot[i] = (unsigned char)(s[i].kind == KIND_BOT);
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

    if (p->version != BT_PROTOCOL_VERSION) what = "has a different version.";
    else if ((p->phase & 0x7F) == PHASE_LOBBY) return 0;
    else what = "is in a match.";
    GkText_Form(GK_FIELD(v->note), "%s %s", PeerName(p, "A player on the network"),
              what);
    return 1;
}

/* What a drawer's choice means, where its label does not say. */
static void About(View *v)
{
    static const char *const kHead[2][3] = {
        { "A head start helps the weaker player.",
          "Your blasts reach one tile farther.",
          "You get longer blasts and one more bomb." },
        { "A head start helps the weaker player.",
          "Player 2's blasts reach one tile farther.",
          "Player 2 gets longer blasts and one more bomb." }
    };
    static const char *const kFirst[2] = {
        "Player 1's blasts reach one tile farther.",
        "Player 1 gets longer blasts and one more bomb."
    };
    short first = (short)(v->head & HEAD_MASK), second = (short)(v->head >> 2);

    if (v->row == ROW_HEAD)
        GkText_Copy(GK_FIELD(v->note), first && v->nlocal > 1
                    ? kFirst[first - 1] : kHead[second > 0][first + second]);
    else if (v->row == ROW_PLAYERS && v->nlocal < 2)
        GkText_Copy(GK_FIELD(v->note), "Two can play at this computer.");
    else if (v->row == ROW_BESTOF && Match_WinsNeeded(v->bestOf) > 1)
        GkText_Form(GK_FIELD(v->note),
                    "The first to win %d rounds wins the match.",
                    Match_WinsNeeded(v->bestOf));
    else if (v->row == ROW_BOTS && v->leader && !v->teams)
        GkText_Copy(GK_FIELD(v->note),
                 "Choose up to three bots, or play two against two.");
}

/* Alone, how others get here; and what matters more than anything else. */
static void Alone(View *v, int others)
{
    /* two against two says who is with whom; a server says itself */
    if (!others && !v->teams && !gC->serverHere && v->row != ROW_READY)
        GkText_Copy(GK_FIELD(v->note), gC->noNet
                 ? "There is no network. Check the network settings."
                 : "Start FuseBots on another computer to play together.");
    if (!v->note[0] || !others) About(v);
    if (gC->serverFull == 1)
        GkText_Copy(GK_FIELD(v->note), "You get the next free seat.");
    else if (gC->serverFull == 2)
        GkText_Copy(GK_FIELD(v->note), "One other waits before you for a free seat.");
    else if (gC->serverFull)
        GkText_Form(GK_FIELD(v->note), "%d others wait before you for a free seat.",
                  gC->serverFull - 1);
    if (gC->dropped)
        GkText_Copy(GK_FIELD(v->note), "You lost contact with the match.");
}

/* The line under the status: someone not seated, or, alone, how others
 * get here. */
static int Others(View *v)
{
    int i, others = 0;

    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];

        if (!p->used || !p->lobbyAt || p->cls == CLASS_SERVER) continue;
        if (p->version == BT_PROTOCOL_VERSION &&
            (p->phase & 0x7F) == PHASE_OFF)
            continue;
        others++;
        if (!v->note[0]) Aside(v, p);
    }
    Alone(v, others);
    return others;
}

/* It starts without those who are not ready: when, and who. */
static void Leaving(char *out, long size, int left)
{
    const Peer *idle = 0;
    int i, n = 0;

    if (!gC->ready) {
        GkText_Form(out, size, "Starting in %d s. Are you ready?", left);
        return;
    }
    for (i = 0; i < MAX_PEERS; i++) {
        const Peer *p = &gC->peers[i];

        if (!p->used || p->ready || p->cls == CLASS_SERVER ||
            p->phase != PHASE_LOBBY)
            continue;
        idle = p;
        n++;
    }
    if (n == 1)
        GkText_Form(out, size, "Starting in %d s without %s.", left,
                  PeerName(idle, "another"));
    else
        GkText_Form(out, size, "Starting in %d s without %d players.", left, n);
}

static const char *Status(int others, int left)
{
    if (gC->startAt) return "Here we go!";
    if (gC->netPending) return "The network is busy. Trying again.";
    if (gC->serverFull) return "The server is full.";
    if (Session_OtherVersion()) return "Another player has a different version.";
    if (Session_MatchElsewhere())
        return gC->ready ? "You will join at the next round."
                         : "A match is running. Press Return to join.";
    if (left) return 0;
    if (gC->ready && Session_AtCard()) return "Waiting for the others.";
    if (others) return "The match starts when everyone is ready.";
    /* two at this keyboard are not alone */
    if (gC->nlocal > 1) return "Press Return to start the match.";
    /* one player never plays alone: Session_LobbySeats adds a bot */
    return gC->bots > 1 ? "Press Return to play against the bots."
                        : "Press Return to play against a bot.";
}

/* Why the robot is not the one asked for, or why settings are dim. */
static void Explain(View *v)
{
    const Peer *lead = Session_LeaderPeer();

    if (v->note[0]) return;
    if (gC->serverHere && !v->teams) {
        GkText_Form(GK_FIELD(v->note), "%s runs the match.", ServerName());
        return;
    }
    if (v->teams) {             /* the seats pair off, left and right */
        if (v->seatUsed[0] && v->seatUsed[1] && v->seatUsed[2] &&
            v->seatUsed[3]) {
            char name[SEATS][NAME_ROOM];
            int i;

            for (i = 0; i < SEATS; i++) {
                SeatName(v, i, GK_FIELD(name[i]));
                name[i][9] = 0;         /* four and the words fill the line */
            }
            GkText_Form(GK_FIELD(v->note), "%s and %s against %s and %s.",
                      name[0], name[1], name[2], name[3]);
        } else
            GkText_Copy(GK_FIELD(v->note),
                     "The left pair plays against the right pair.");
        return;
    }
    if (v->given != v->colour)  /* someone else sat there first */
        GkText_Form(GK_FIELD(v->note), "%s is taken, so you play %s.",
                  Screens_RobotName(v->colour), Screens_RobotName(v->given));
    else if (lead)
        GkText_Form(GK_FIELD(v->note), "%s sets the %s choices.",
                  PeerName(lead, "Another computer"), gGame.isMacSE
                  ? "dotted" : "dim");
}

/* If there is nothing else to say: the keys of the match, or what may be said
 * to the others. */
static void Keyboard(View *v)
{
    char walk[KEYS_WALK_MAX];

    if (v->nlocal == 2 && (!v->note[0] || v->row == ROW_PLAYERS)) {
        Keys_Walk(0, GK_FIELD(walk));
        GkText_Form(GK_FIELD(v->note), "1: %s, %s.  2: ", walk,
                    Keys_Name(gKeys[ACT_BOMB]));
        Keys_Walk(1, GK_FIELD(walk));
        GkText_Add(GK_FIELD(v->note), walk);
        GkText_Add(GK_FIELD(v->note), ", ");
        GkText_Add(GK_FIELD(v->note), Keys_Name(gKeys[ACTS + ACT_BOMB]));
        GkText_Add(GK_FIELD(v->note), ".");
    } else if (!v->note[0] && v->say > 1) {
        Screens_SayWords(GK_FIELD(v->note));
    } else if (!v->note[0]) {
        Keys_Walk(0, GK_FIELD(walk));
        GkText_Form(GK_FIELD(v->note), "In the match: %s to walk, %s for a bomb.",
                  walk, Keys_Name(gKeys[ACT_BOMB]));
    }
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
    v->teams = lead ? lead->teams : gC->teams;
}

static void Gather(View *v)
{
    int others, left = Session_StartsIn();
    const char *status;

    memset(v, 0, sizeof(*v));
    v->row = gRow;
    Rules(v);
    v->ready = gC->ready;
    v->colour = v->given = gC->colour;
    v->nlocal = gC->nlocal;
    v->head = gC->head;
    others = Others(v);
    Seats(v);
    if (!Session_MatchElsewhere()) {    /* the Bots row counts the seated */
        int i;

        for (v->bots = 0, i = 0; i < SEATS; i++) v->bots += v->seatBot[i];
    }
    Explain(v);
    v->say = (unsigned char)(Session_Alone() ? 0 : 1 + Screens_WordsShown());
    Keyboard(v);
    v->iris = Screens_Iris();
    v->beat = Ui_SparkBeat();
    status = Status(others, left);
    if (status) GkText_Copy(GK_FIELD(v->status), status);
    else Leaving(GK_FIELD(v->status), left);
}

static void Value(const View *v, int row, char *out, long size)
{
    switch (row) {
    case ROW_ROBOT:   GkText_Copy(out, size, Screens_RobotName(v->given)); break;
    case ROW_PLAYERS: GkText_Form(out, size, "%d", v->nlocal); break;
    case ROW_HEAD:
        if (!v->head) GkText_Copy(out, size, "None");
        else if (v->nlocal < 2) GkText_Form(out, size, "+%d", v->head);
        else if (v->head > HEAD_MASK)
            GkText_Form(out, size, "2: +%d", v->head >> 2);
        else GkText_Form(out, size, "1: +%d", v->head);
        break;
    case ROW_BOTS:
        if (v->teams) GkText_Copy(out, size, "2 v 2");
        else GkText_Form(out, size, "%d", v->bots);
        break;
    case ROW_LEVEL:   GkText_Copy(out, size, kLevel[v->level % 3]); break;
    default:          /* First to: the wins it takes */
        GkText_Form(out, size, "%d", Match_WinsNeeded(v->bestOf));
        break;
    }
}

static int Off(const View *v, int row)
{
    return (LeadersRow(row) && !v->leader) || (row == ROW_LEVEL && !v->bots);
}

static short RowState(const View *v, int row)
{
    return (short)(row == v->row ? UI_BTN_CHOSEN :
                   Off(v, row) ? UI_BTN_OFF : UI_BTN_REST);
}

/* Where a row's two arrows stand. */
static short ArrowsOf(int row)
{
    return row == ROW_MAP ? UI_MAP_ARROWS : UI_DRAWER_ARROWS;
}

/* A click on the arrow back, or short of the value's middle, is that. */
static void Less(const View *v, int row, short dx, short dy)
{
    LayPlace p;

    if (Off(v, row)) return;
    Ui_Place(ArrowsOf(row), dx, dy, &p);
    Screens_AddHit((short)(HIT_LESS + row), (short)(p.x - Ui_Scaled(3)), p.y,
                   (short)(p.w / 2), p.h);
}

/* A drawer with its sign and label, its row of the sheet of signs; returns
 * the colour of the words on it. */
static short Drawer(const View *v, int row, short dx, short dy)
{
    static const signed char kSign[ROWS] = { 0, 1, 7, 6, 0, 3, 4, 5 };
    short state = RowState(v, row);
    short ink = Ui_Ink(state);
    LayPlace d;

    Layout_Row(Ui_Size(), (short)row, &d);
    d.x = Ui_Scaled(d.x);
    d.y = Ui_Scaled(d.y);
    d.w = Ui_Scaled(d.w);
    d.h = Ui_Scaled(d.h);
    Less(v, row, dx, dy);
    Screens_AddHit((short)row, d.x, d.y, d.w, d.h);
    Ui_Frame(UIS_DRAWER, state, d.x, d.y, d.w, d.h);
    if (state == UI_BTN_CHOSEN) Ui_Spark(&d);
    Ui_Piece(row == ROW_MAP ? UI_MAP_SIGN : UI_DRAWER_SIGN, dx, dy, UIS_SIGN,
             (short)(state == UI_BTN_OFF), kSign[row],
             (short)(state == UI_BTN_OFF ? UI_INK_WHITE : UI_INK_BLACK));
    Ui_Words(row == ROW_MAP ? UI_MAP_LABEL : UI_DRAWER_LABEL, dx, dy,
             kLabel[row], ink);
    return ink;
}

/* A choice: its drawer, label and value. */
static void DrawDrawer(const View *v, int row)
{
    LayPlace d, value;
    char text[24];
    short dx, dy, ink;

    Layout_Row(Ui_Size(), (short)row, &d);
    dx = d.x;
    dy = d.y;
    ink = Drawer(v, row, dx, dy);
    /* a line on the SE, a box for the value in colour */
    Ui_Place(UI_DRAWER_VALUE, dx, dy, &value);
    if (Ui_Size() == LAY_SE)
        Renderer_DrawPaper(value.x, value.y, value.w, value.h,
                           (short)(ink & ~UI_PLAIN));
    else
        Ui_Frame(UIS_VALUE, (short)Off(v, row), value.x, value.y, value.w,
                 value.h);
    Value(v, row, GK_FIELD(text));
    Ui_Words(UI_DRAWER_VALUE_T, dx, dy, text, ink);
    if (!Off(v, row)) Ui_Arrows(UI_DRAWER_ARROWS, dx, dy, ink);
}

/* "All in turn": an arrow from each map to the next. */
static void Arrow(short dx, short ink)
{
    LayPlace p;

    Ui_Place(UI_MAP_ARROW, dx, 0, &p);
    if (Ui_Size() != LAY_SE) {
        Ui_Cell(UIS_MARK, 0, 1, p.x, p.y, UI_INK_BLACK);
        return;
    }
    Ui_Arrow(p.x, (short)(p.y + 2), 3, FALSE, ink);
}

/* The three maps in small: lit is played, all of them when in turn. */
static void DrawMaps(const View *v, short ink)
{
    LayPlace step, frame;
    int m, lit, off = RowState(v, ROW_MAP) == UI_BTN_OFF;

    Layout_Get(Ui_Size(), UI_MAP_STEP, &step);
    for (m = 0; m < MAP_COUNT; m++) {
        short dx = (short)(m * step.x);

        lit = !off && (v->mapId == MAP_ALL || v->mapId == m);
        Ui_Place(UI_MAP_FRAME, dx, 0, &frame);
        Renderer_DrawPaper(frame.x, frame.y, frame.w, frame.h, UI_INK);
        Ui_Piece(UI_MAP_PICTURE, dx, 0, UIS_MAP, (short)!lit, (short)m,
                 UI_INK_BLACK);
    }
    if (v->mapId != MAP_ALL) return;
    for (m = 0; m < MAP_COUNT - 1; m++)
        Arrow((short)(m * step.x), ink);
}

static void DrawMap(const View *v)
{
    LayPlace p;
    short ink = Drawer(v, ROW_MAP, 0, 0);

    Ui_Place(UI_MAP_VALUE, 0, 0, &p);
    if (p.w) Ui_Frame(UIS_VALUE, (short)Off(v, ROW_MAP), p.x, p.y, p.w, p.h);
    Ui_Words(UI_MAP_VALUE_T, 0, 0, Map_Name(v->mapId), ink);
    if (!Off(v, ROW_MAP)) Ui_Arrows(UI_MAP_ARROWS, 0, 0, ink);
    DrawMaps(v, ink);
}

static void DrawReady(const View *v)
{
    short state = v->ready ? UI_BTN_PRESSED :
                  v->row == ROW_READY ? UI_BTN_CHOSEN : UI_BTN_REST;
    short down = (short)(state == UI_BTN_PRESSED);
    LayPlace p;

    Ui_Button(ROW_READY, UI_LOBBY_READY, 0, 0, state);
    if (v->row == ROW_READY) {
        Ui_Place(UI_LOBBY_READY, 0, 0, &p);
        Ui_Spark(&p);
    }
    Ui_Words(UI_LOBBY_READY_T, down, down, v->ready ? "Ready!" : "Ready?",
             Ui_Ink(state));
}


/* A robot on its crate. */
static void DrawFigure(const View *v, int i)
{
    LayPlace step, foot;
    short dx, lift;

    Layout_Get(Ui_Size(), UI_LOBBY_STEP, &step);
    dx = (short)(i * step.x);
    Ui_Box(UI_LOBBY_CRATE, dx, 0, UIS_CRATE, 0);
    if (v->seatPose[i] < 0) return;
    Ui_Place(UI_LOBBY_ROBOT, dx, 0, &foot);
    lift = (short)((long)v->seatLift[i] * gGame.tileSize * 3 / 2 / UNIT);
    Renderer_DrawActorBig(v->seatColour[i], foot.x, (short)(foot.y - lift),
                          v->seatPose[i], 2);
}

/* Its plate with the names and whether it is ready.  A free seat says so. */
static void DrawSeat(const View *v, int i)
{
    char name[NAME_ROOM];
    LayPlace step;
    short dx;

    Layout_Get(Ui_Size(), UI_LOBBY_STEP, &step);
    dx = (short)(i * step.x);
    DrawFigure(v, i);
    Ui_Box(UI_LOBBY_PLATE, dx, 0, UIS_PLATE, 0);
    if (v->seatPose[i] < 0) {
        Ui_Words(UI_LOBBY_FREE, dx, 0, "Free seat", UI_INK);
        return;
    }
    SeatName(v, i, GK_FIELD(name));
    Ui_Name(UI_LOBBY_NAME, dx, 0, name, UI_INK);
    Ui_Name(UI_LOBBY_WHO, dx, 0, v->seatWho[i], UI_INK);
    Ui_Piece(UI_LOBBY_MARK, dx, 0, UIS_MARK, 0,
             (short)(v->seatReady[i] ? 7 : 8), UI_INK_BLACK);
}

static void DrawRow(const View *v, int row)
{
    if (row == ROW_MAP) DrawMap(v);
    else if (row == ROW_READY) DrawReady(v);
    else DrawDrawer(v, row);
}

/* The keys on the table's last line.  Returns how many. */
static short FooterKeys(const View *v, UiKey *keys)
{
    static const UiKey kAlways[] = {
        { "Arrows", "choose", HIT_NONE },
        { "Return", "ready", ROW_READY }, { "Esc", "title", HIT_BACK }
    };
    static const UiKey kSay = { "1-5", "say", HIT_NONE };
    static const UiKey kSayOff = { "0", "show words", HIT_NONE };
    short n = 0;

    keys[n++] = kAlways[0];
    if (v->say) keys[n++] = v->say > 1 ? kSay : kSayOff;
    keys[n++] = kAlways[1];
    keys[n++] = kAlways[2];
    return n;
}

/* What happens next, who else is about or why something is dim, the keys. */
static void DrawFooter(const View *v)
{
    UiKey keys[6];
    short n = FooterKeys(v, keys);

    Ui_Box(UI_LOBBY_NOTE, 0, 0, UIS_STEEL, 0);
    Ui_Words(UI_LOBBY_STATUS, 0, 0, v->status, UI_WHITE | UI_PLAIN);
    Ui_Words(UI_LOBBY_NOTE_T, 0, 0, v->note, UI_WHITE | UI_PLAIN);
    Ui_Keys(UI_LOBBY_HINT, keys, n);
}

static void DrawSign(void)
{
    Ui_Box(UI_LOBBY_SIGN, 0, 0, UIS_BOARD, 0);
    Ui_Words(UI_LOBBY_SIGN_T, 0, 0, "LOBBY", UI_WHITE);
}

/* ---- only what changed is drawn again: a whole lobby takes the Mac SE
 * seconds ---- */

/* Whether a row looks as it did. */
static int SameRow(const View *a, const View *b, int row)
{
    char now[24], was[24];

    if (RowState(a, row) != RowState(b, row) ||
        Off(a, row) != Off(b, row)) return FALSE;
    if (row == ROW_MAP) return a->mapId == b->mapId;
    if (row == ROW_READY) return a->ready == b->ready;
    Value(a, row, GK_FIELD(now));
    Value(b, row, GK_FIELD(was));
    return strcmp(now, was) == 0;
}

/* The same podium, however the robot on it stands. */
static int SameSeat(const View *a, const View *b, int i)
{
    return a->seatUsed[i] == b->seatUsed[i] &&
           a->seatColour[i] == b->seatColour[i] &&
           a->seatReady[i] == b->seatReady[i] &&
           a->seatHead[i] == b->seatHead[i] &&
           strcmp(a->seatWho[i], b->seatWho[i]) == 0;
}

static int SamePose(const View *a, const View *b, int i)
{
    return a->seatPose[i] == b->seatPose[i] &&
           a->seatLift[i] == b->seatLift[i];
}

static int SameFooter(const View *a, const View *b)
{
    return a->nlocal == b->nlocal && a->say == b->say &&
           strcmp(a->status, b->status) == 0 && strcmp(a->note, b->note) == 0;
}

/* What of the screen differs from what is shown. */
typedef struct {
    unsigned short rows, seats, figures;    /* a bit for each */
    int footer;
    short count;                            /* of the rects */
    UiRect rects[ROWS + SEATS + 2];
} Changes;

static void AddRect(Changes *c, short left, short top, short right,
                    short bottom)
{
    UiRect *r = &c->rects[c->count++];

    r->left = left;
    r->top = top;
    r->right = right;
    r->bottom = bottom;
}

/* A column from the top (the hop included) to under the robot's feet, or to
 * under its plate. */
static void SeatRect(Changes *c, int i, int whole)
{
    LayPlace step, foot, plate;
    short x, half;

    Ui_Place(UI_LOBBY_STEP, 0, 0, &step);
    Ui_Place(UI_LOBBY_ROBOT, 0, 0, &foot);
    Ui_Place(UI_LOBBY_PLATE, 0, 0, &plate);
    half = (short)(step.x / 2);
    x = (short)(foot.x + step.x * i);
    AddRect(c, (short)(x - half), 0, (short)(x + half),
            whole ? (short)(plate.y + plate.h) : foot.y);
}

/* The spark's other picture: its row is drawn again, but only that shows. */
static void SparkRect(Changes *c, const View *v)
{
    LayPlace d;

    if (v->beat == gShown.beat || (c->rows & (1 << v->row))) return;
    if (v->row == ROW_READY) {
        Ui_Place(UI_LOBBY_READY, 0, 0, &d);
    } else {
        Layout_Row(Ui_Size(), v->row, &d);
        d.x = Ui_Scaled(d.x);
        d.y = Ui_Scaled(d.y);
        d.h = Ui_Scaled(d.h);
    }
    c->rows |= (unsigned short)(1 << v->row);
    Ui_SparkRect(&d, &c->rects[c->count++]);
}

/* A drawer and the spark at its left. */
static void RowRect(Changes *c, int row)
{
    LayPlace d;

    Layout_Row(Ui_Size(), (short)row, &d);
    AddRect(c, Ui_Scaled((short)(d.x - (Ui_Size() == LAY_SE ? 9 : 10))),
            Ui_Scaled(d.y), Ui_Scaled((short)(d.x + d.w)),
            Ui_Scaled((short)(d.y + d.h)));
}

static void Compare(const View *v, Changes *c)
{
    LayPlace note;
    int i;

    memset(c, 0, sizeof(*c));
    for (i = 0; i < SEATS; i++) {
        if (!SameSeat(v, &gShown, i)) c->seats |= (unsigned short)(1 << i);
        else if (!SamePose(v, &gShown, i))
            c->figures |= (unsigned short)(1 << i);
        else continue;
        SeatRect(c, i, (c->seats >> i) & 1);
    }
    for (i = 0; i < ROWS; i++) {
        if (SameRow(v, &gShown, i)) continue;
        c->rows |= (unsigned short)(1 << i);
        RowRect(c, i);
    }
    SparkRect(c, v);
    c->footer = !SameFooter(v, &gShown);
    if (c->footer) {
        Ui_Place(UI_LOBBY_NOTE, 0, 0, &note);
        AddRect(c, note.x, note.y, (short)(note.x + note.w),
                (short)(note.y + note.h));
    }
}

static void DrawChanges(const View *v, const Changes *c)
{
    LayPlace note;
    int i;

    Renderer_DrawPicture(ART_PIC_BACKDROP);
    if (c->seats | c->figures) DrawSign();
    for (i = 0; i < SEATS; i++) {
        if (c->seats & (1 << i)) DrawSeat(v, i);
        else if (c->figures & (1 << i)) DrawFigure(v, i);
    }
    for (i = 0; i < ROWS; i++)
        if (c->rows & (1 << i)) DrawRow(v, i);
    if (c->footer) {
        Ui_Place(UI_LOBBY_NOTE, 0, 0, &note);
        Screens_DropHits(note.x, note.y, note.w, note.h);
        DrawFooter(v);
    }
}

static void DrawAll(const View *v)
{
    int i;

    Renderer_BeginScreenDraw();
    Renderer_DrawPicture(ART_PIC_BACKDROP);
    if (gDirty) Renderer_ShowSoFar();   /* coming in: the SE takes a second */
    Screens_ClearHits();
    DrawSign();
    for (i = 0; i < SEATS; i++) DrawSeat(v, i);
    for (i = 0; i < ROWS; i++) DrawRow(v, i);
    DrawFooter(v);
    Renderer_KeepScreen();
    Screens_KeepHits();
    memcpy(&gKept, v, sizeof(gKept));
}

/* Coming back to the lobby: the picture as it was last drawn whole, on which
 * only what has changed since is drawn (a whole one takes the SE a second). */
static int Recall(short iris)
{
    if (!gDirty || !Renderer_RecallScreen()) return FALSE;
    Screens_RecallHits();
    memcpy(&gShown, &gKept, sizeof(gShown));
    gShown.iris = iris;             /* drawn over it, not kept in it */
    return TRUE;
}

void Lobby_Draw(void)
{
    View v;
    Changes c;
    int patch, back;

    Gather(&v);
    /* Gather() clears it first, so the padding compares equal too */
    /* NOLINTNEXTLINE(bugprone-suspicious-memory-comparison,cert-exp42-c,cert-flp37-c) */
    if (!gDirty && memcmp(&v, &gShown, sizeof(v)) == 0) return;
    back = Recall(v.iris);
    patch = back || (!gDirty && v.iris == gShown.iris);
    c.count = 0;
    if (patch) {
        Compare(&v, &c);
        if (back && c.count) Renderer_ShowSoFar();
        patch = (back && !c.count)
                || Renderer_BeginScreenPatch(c.rects, c.count);
    }
    if (!patch) DrawAll(&v);
    else if (c.count) DrawChanges(&v, &c);
    memcpy(&gShown, &v, sizeof(v));
    gDirty = FALSE;
    Screens_DrawIris();
    Renderer_EndScreenDraw();
}
