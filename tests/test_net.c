/*
 * test_net.c -- net.c over a PeerTalk that is only pretended: what happens to
 * a machine that does not keep up.
 */
#include "net.h"
#include "app.h"
#include "core.h"
#include "test_util.h"
#include <peertalk.h>
#include <clog.h>
#include <string.h>

#define PEERS 3

static struct { int up, full, sent, hungUp, dialled; void *data; } gP[PEERS];
static PT_DisconnectCallback gOnDown;
static int gDown;

static int Nr(const PT_Peer *peer)
{
    return (int)((const char *)peer - (const char *)gP) / (int)sizeof(gP[0]);
}

static PT_Peer *Of(int i)
{
    return (PT_Peer *)(void *)&gP[i];
}

/* ---- what net.c calls ---- */

GameState gGame;
Core *gC;

void Session_Init(unsigned long ip, const char *name, int cls, unsigned long s)
{
    (void)ip; (void)name; (void)cls; (void)s;
}
void Session_PeerUp(unsigned long ip, const char *name, long now)
{
    (void)ip; (void)name; (void)now;
}
void Session_PeerDown(unsigned long ip) { gDown = (int)ip; }
void Session_NetStarted(int ok, long now) { (void)ok; (void)now; }
int  Session_NetRetryDue(long now) { (void)now; return 0; }
void Session_Quit(void) { }
void Session_Message(unsigned long ip, unsigned char type, const void *data,
                     long len, long now)
{
    (void)ip; (void)type; (void)data; (void)len; (void)now;
}
long Game_Clock(void) { return 0; }
const char *App_Autoplay(void) { return NULL; }
void clog_write(ClogLevel level, const char *fmt, ...)
{
    (void)level; (void)fmt;
}

PT_Status PT_Init(PT_Context **ctx, const char *name)
{
    (void)name;
    *ctx = (PT_Context *)(void *)gP;
    return PT_OK;
}
void PT_Shutdown(PT_Context *ctx) { (void)ctx; }
PT_Status PT_StartDiscovery(PT_Context *ctx) { (void)ctx; return PT_OK; }
void PT_StopAnnouncing(PT_Context *ctx) { (void)ctx; }
PT_Status PT_SetAppID(PT_Context *ctx, const char *id)
{
    (void)ctx; (void)id;
    return PT_OK;
}
void PT_EnableAutoMesh(PT_Context *ctx, int enable) { (void)ctx; (void)enable; }
void PT_RegisterMessage(PT_Context *ctx, unsigned char type, PT_Transport how)
{
    (void)ctx;
    CHECK_EQ(how == PT_FAST, type == MSG_LOBBY || type == MSG_POS, "which way");
}
void (PT_OnMessage)(PT_Context *ctx, unsigned char type, PT_MessageCallback cb,
                    void *user)
{
    (void)ctx; (void)type; (void)cb; (void)user;
}
void PT_OnConnected(PT_Context *ctx, PT_PeerCallback cb, void *user)
{
    (void)ctx; (void)cb; (void)user;
}
void PT_OnDisconnected(PT_Context *ctx, PT_DisconnectCallback cb, void *user)
{
    (void)ctx; (void)user;
    gOnDown = cb;
}
void PT_OnPeerLost(PT_Context *ctx, PT_PeerCallback cb, void *user)
{
    (void)ctx; (void)cb; (void)user;
}
void PT_Poll(PT_Context *ctx) { (void)ctx; }
int PT_GetPeerCount(const PT_Context *ctx) { (void)ctx; return PEERS; }
PT_Peer *PT_GetPeer(PT_Context *ctx, int i) { (void)ctx; return Of(i); }
PT_PeerState PT_GetPeerState(const PT_Peer *peer)
{
    return gP[Nr(peer)].up ? PT_PEER_CONNECTED : PT_PEER_DISCOVERED;
}
unsigned long PT_GetPeerIP(const PT_Peer *peer)
{
    return (unsigned long)Nr(peer) + 1;
}
const char *PT_GetPeerName(const PT_Peer *peer) { (void)peer; return ""; }
const char *PT_GetPeerAddress(const PT_Peer *peer) { (void)peer; return ""; }
unsigned long PT_GetLocalIP(const PT_Context *ctx, const PT_Peer *peer)
{
    (void)ctx; (void)peer;
    return 9;
}
const char *PT_GetLocalAddress(const PT_Context *ctx) { (void)ctx; return ""; }
void PT_SetPeerData(PT_Peer *peer, void *data) { gP[Nr(peer)].data = data; }
void *PT_GetPeerData(const PT_Peer *peer) { return gP[Nr(peer)].data; }
PT_Status PT_Send(PT_Context *ctx, PT_Peer *peer, unsigned char type,
                  const void *data, size_t len)
{
    (void)ctx; (void)type; (void)data; (void)len;
    if (gP[Nr(peer)].full) return PT_ERR_QUEUE_FULL;
    gP[Nr(peer)].sent++;
    return PT_OK;
}
void PT_Disconnect(PT_Context *ctx, PT_Peer *peer)
{
    (void)ctx;
    gP[Nr(peer)].up = 0;
    gP[Nr(peer)].hungUp++;
    gOnDown(peer, PT_QUIT, NULL);
}
PT_Status PT_Connect(PT_Context *ctx, PT_Peer *peer)
{
    (void)ctx;
    CHECK(!gP[Nr(peer)].up, "dialled after the old link is gone");
    gP[Nr(peer)].dialled++;
    return PT_OK;
}

/* ---- */

int main(void)
{
    int i;

    for (i = 0; i < PEERS; i++) gP[i].up = 1;
    Net_Init("one");

    gP[1].full = 1;
    Net_Out(0, MSG_POS, "x", 1);
    Net_Out(0, MSG_LOBBY, "x", 1);
    Net_Poll();
    CHECK_EQ(gP[1].hungUp, 0, "a fast message may be lost");
    CHECK_EQ(gP[0].sent + gP[2].sent, 4, "the others have them");

    Net_Out(0, MSG_BOMB, "x", 1);
    CHECK_EQ(gP[1].hungUp, 0, "not while the rules are at work");
    Net_Poll();
    CHECK_EQ(gP[1].hungUp, 1, "no reliable one: its link ends");
    CHECK_EQ(gDown, 2, "the rules hear of it");
    CHECK_EQ(gP[1].dialled, 1, "and it is asked back");
    CHECK_EQ(gP[0].hungUp + gP[2].hungUp, 0, "the others stay");

    gP[1].full = 0;
    gP[1].up = 1;
    Net_Poll();
    Net_Out(2, MSG_BOMB, "x", 1);
    Net_Poll();
    CHECK_EQ(gP[1].hungUp, 1, "once only");
    CHECK_EQ(gP[1].sent, 1, "and it has the next");
    return TEST_RESULT();
}
