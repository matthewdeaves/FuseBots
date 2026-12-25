/*
 * one_machine.h -- One machine in a round, everyone else played by the test:
 * what it hears is made by hand, what it sends is kept to be looked at.
 *
 * The seats: ME, HER and HIM, and a bot. HER machine is the fastest or, for
 * Begin(1), mine is: the fastest is the referee and plays the bot.
 */
#ifndef ONE_MACHINE_H
#define ONE_MACHINE_H

#include "core.h"
#include "tilemap.h"
#include "net_wire.h"
#include "test_util.h"
#include <string.h>

#define ME      0x0A000002UL
#define HER     0x0A000003UL
#define HIM     0x0A000004UL
#define STRANGER 0x0A000009UL
#define ROUND   500
#define START_BYTES 52
#define END_BYTES 65
#define TALLY_AT 35
#define SEATS_AT 18
enum { SLOT_ME = 0, SLOT_HER, SLOT_HIM, SLOT_BOT };

typedef struct {
    unsigned long to;
    unsigned char type, data[MSG_MAXLEN];
    int len;
} Sent;

static Sent sent[256];
static int nSent;
static long now;
/* A Mac's clock counts from its start in 32 bits: after 414 days on it is
 * below nothing, and so are all times until it has been round. */
#define LATE (-2147400000L)
static long clockFrom = 10000;

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    CHECK(len >= 0 && len <= MSG_MAXLEN, "message fits");
    if (nSent == 256) nSent = 0;
    sent[nSent].to = ip;
    sent[nSent].type = type;
    sent[nSent].len = len;
    memcpy(sent[nSent++].data, data, (size_t)len);
}

/* The last message of this type sent since nSent was set to 0, or none */
static const Sent *Last(int type)
{
    int i;

    for (i = nSent; i-- > 0; ) {
        if (sent[i].type == type) return &sent[i];
    }
    return 0;
}

static void Hear(unsigned long from, int type, const unsigned char *m, int len)
{
    Session_Message(from, (unsigned char)type, m, len, now);
}

/* Do I play this slot? */
static int Mine(int slot)
{
    unsigned char mine[MAX_PLAYERS];

    Session_Mine(mine);
    return mine[slot];
}

static void PutSeat(unsigned char *m, int slot, unsigned long ip, int kind,
                    int cls)
{
    unsigned char *p = m + SEATS_AT + slot * 8;

    NetWire_PutU32(p, ip);
    p[4] = 0;
    p[5] = (unsigned char)kind;
    p[6] = (unsigned char)slot;
    p[7] = (unsigned char)cls;
}

static int Count(int type, unsigned long to)
{
    int i, n = 0;

    for (i = 0; i < nSent; i++) n += sent[i].type == type && sent[i].to == to;
    return n;
}

/* A START as the layout in session.c has it */
static void PutStartOf(unsigned char *m, int round, int refereeMe)
{
    memset(m, 0, START_BYTES);
    m[0] = BT_PROTOCOL_VERSION;
    NetWire_PutU16(m + 1, (unsigned short)round);
    m[3] = 1;                                   /* the match's first round */
    m[4] = 3;                                   /* best of three */
    NetWire_PutU16(m + 6, Map_Crc(0));
    NetWire_PutU32(m + 8, 0x01234567UL);        /* the seed */
    m[12] = 1;
    PutSeat(m, SLOT_ME, ME, KIND_HUMAN, refereeMe ? 3 : 1);
    PutSeat(m, SLOT_HER, HER, KIND_HUMAN, 2);
    PutSeat(m, SLOT_HIM, HIM, KIND_HUMAN, 1);
    PutSeat(m, SLOT_BOT, 0, KIND_BOT, 0);
}

/* A machine waiting in the lobby that knows the two others */
static void Wait(void)
{
    now = clockFrom;
    nSent = 0;
    Session_Init(ME, "me", 1, 7);
    Session_PeerUp(HER, "her", now);
    Session_PeerUp(HIM, "him", now);
    Session_EnterLobby();
}

static void Tick(int dt)
{
    now += dt;
    Hear(HER, 0xFF, 0, 0);      /* they are there, and say nothing else */
    Hear(HIM, 0xFF, 0, 0);
    Session_Tick(now, (short)dt);
}

/* In a round that has just begun to be played */
static void Begin(int refereeMe)
{
    unsigned char m[START_BYTES];
    int i;

    Wait();
    PutStartOf(m, ROUND, refereeMe);
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_WAIT, "the START is taken");
    CHECK_EQ(Session_IsReferee(), refereeMe, "the fastest is the referee");
    m[0] = m[1];
    m[1] = m[2];
    Hear(HER, MSG_READY, m, 2);
    Hear(HIM, MSG_READY, m, 2);
    while (gC->phase == PHASE_WAIT && now - clockFrom < 1000) Tick(1);
    CHECK_EQ(gC->phase, PHASE_PLAY, "the round is played");
    TileMap_Load(0, 0);         /* a crate in every place, as in the text */
    Round_HidePowerups();
    for (i = 0; i < MAP_CELLS; i++) (void)Round_Powerup(i % MAP_COLS, i / MAP_COLS);
    nSent = 0;
    gC->events = 0;
}

#endif /* ONE_MACHINE_H */
