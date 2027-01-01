/*
 * net.c -- PeerTalk transport: lifecycle, peers and message plumbing. All
 * protocol rules are in session.c.
 *
 * No PT_Peer pointer is kept between calls: a peer is looked up by address
 * each time something is sent to it.
 */
#include "net.h"
#include "bt_profile.h"
#include "app.h"
#include "core.h"
#include <peertalk.h>
#include <clog.h>
#include <stdio.h>
#include <string.h>

static PT_Context *gPTCtx = NULL;

static void OnUp(PT_Peer *peer, void *user)
{
    (void)user;
    CLOG_INFO("Connected: %s", PT_GetPeerAddress(peer));
    Session_PeerUp(PT_GetPeerIP(peer), PT_GetPeerName(peer), Game_Clock());
}

static void OnDown(PT_Peer *peer, PT_DisconnectReason reason, void *user)
{
    (void)user;
    (void)reason;   /* only logged */
    CLOG_INFO("Disconnected: %s (%d)", PT_GetPeerAddress(peer), (int)reason);
    Session_PeerDown(PT_GetPeerIP(peer));
}

static void OnLost(PT_Peer *peer, void *user)
{
    (void)user;
    Session_PeerDown(PT_GetPeerIP(peer));
}

/* On MacTCP this can fail for a moment, leaving us seen but not joinable:
 * Net_Poll tries again until it works. */
static void StartDiscovery(void)
{
    PT_Status status = PT_StartDiscovery(gPTCtx);

    if (status != PT_OK)
        CLOG_WARN("PT_StartDiscovery failed: %d, will retry", (int)status);
    Session_NetStarted(status == PT_OK, Game_Clock());
}

static void OnMessage(PT_Peer *peer, unsigned char type, const void *data,
                      size_t len, void *user)
{
    (void)user;
    PROF_MESSAGE(0, type, (long)len);
    Session_Message(PT_GetPeerIP(peer), type, data, (long)len, Game_Clock());
}

/* The rules count on every reliable message: a machine whose queue had no room
 * for one is marked here, and Net_Poll ends its link. It comes back as one that
 * was away, and is told the round anew. */
static int gBehind;

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    PT_Peer *peer;
    int i, count;

    if (!gPTCtx) return;
    count = PT_GetPeerCount(gPTCtx);
    for (i = 0; i < count; i++) {
        peer = PT_GetPeer(gPTCtx, i);
        if (!peer || PT_GetPeerState(peer) != PT_PEER_CONNECTED) continue;
        if (ip && PT_GetPeerIP(peer) != ip) continue;
        PROF_MESSAGE(1, type, len);
        if (PT_Send(gPTCtx, peer, type, data, (size_t)len) ==
            PT_ERR_QUEUE_FULL && type != MSG_LOBBY && type != MSG_POS) {
            PT_SetPeerData(peer, &gBehind);
            gBehind = 1;
        }
    }
}

static void DropBehind(void)
{
    PT_Peer *peer;
    int i, count = PT_GetPeerCount(gPTCtx);

    gBehind = 0;
    for (i = 0; i < count; i++) {
        peer = PT_GetPeer(gPTCtx, i);
        if (!peer || !PT_GetPeerData(peer)) continue;
        PT_SetPeerData(peer, NULL);
        CLOG_WARN("Not keeping up: %s", PT_GetPeerAddress(peer));
        PT_Disconnect(gPTCtx, peer);
        PT_Connect(gPTCtx, peer);   /* auto-mesh would leave it alone now */
    }
}

/* Every log line sent to the whole network, for watching a machine live. Off
 * unless built for it: each line costs every slow Mac on the network time to
 * receive and throw away. */
#if defined(BT_NETLOG) && !defined(CLOG_STRIP)
#define NETLOG
#endif

#ifdef NETLOG
#include <gk_text.h>

/* Bridge clog output into PeerTalk's debug broadcast channel. */
static void log_to_debug(const char *msg, int len, void *user_data)
{
    PT_DebugSend((PT_Context *)user_data, msg, (size_t)len);
}

/* Before every line, to sort the machines' logs into one: the round, the
 * referee's ticks into it (199999 between rounds) and this machine's name. */
static char gStamp[32], gStampName[16];

static void Stamp(void)
{
    long t = gC->phase == PHASE_PLAY ? gC->now - gC->playStart
           : gC->phase == PHASE_WAIT ? 0 : 99999L;

    /* digits in front, so that all are as long and sort as text */
    GkText_Form(GK_FIELD(gStamp), "%ld.%ld %s ", 10000L + gC->round,
                100000L + t, gStampName);
}
#endif

static int SpeedClass(void)
{
#ifdef BT_POSIX
    return 3;
#elif defined(__powerpc__) || defined(__ppc__)
    return 2;
#else
    return gGame.isMacSE ? 0 : 1;
#endif
}

void Net_Init(const char *playerName)
{
    PT_Status status;
    int type;

    if (App_Autoplay() != NULL && strstr(App_Autoplay(), "net=0") != NULL)
        status = PT_ERR_INIT;   /* an unattended run kept to itself */
    else
        status = PT_Init(&gPTCtx, playerName);
    if (status != PT_OK) {
        /* no network: the game still plays against bots */
        CLOG_ERR("PT_Init failed: %d", (int)status);
        gPTCtx = NULL;
        Session_Init(0, playerName, SpeedClass(), (unsigned long)Game_Clock());
        return;
    }
    /* so that a game server's hub can tell this game from others */
    PT_SetAppID(gPTCtx, NET_APP_ID);

#ifdef NETLOG
    PT_StartDebugBroadcast(gPTCtx, 0);
    GkText_Copy(GK_FIELD(gStampName), playerName);
    clog_set_stamp(gStamp);
    clog_set_network_sink(log_to_debug, gPTCtx);
#endif

    Session_Init(PT_GetLocalIP(gPTCtx, NULL), playerName,
                 SpeedClass(), (unsigned long)Game_Clock());

    /* 1..8 were protocol 6: heard only so an old version can be named */
    for (type = 1; type <= MSG_LAST; type++) {
        if (type > 8 && type < MSG_FIRST) continue;
        PT_RegisterMessage(gPTCtx, (unsigned char)type,
                           type == MSG_LOBBY || type == MSG_POS ? PT_FAST
                                                                : PT_RELIABLE);
        PT_OnMessage(gPTCtx, (unsigned char)type, OnMessage, NULL);
    }
    PT_OnConnected(gPTCtx, OnUp, NULL);
    PT_OnDisconnected(gPTCtx, OnDown, NULL);
    PT_OnPeerLost(gPTCtx, OnLost, NULL);
    PT_EnableAutoMesh(gPTCtx, 1);
    StartDiscovery();

    CLOG_INFO("Net initialized: %s", PT_GetLocalAddress(gPTCtx));
}

void Net_Shutdown(void)
{
    if (!gPTCtx) return;
    Session_Quit();
#ifdef NETLOG
    /* Clear the UDP log sink BEFORE shutdown: PT_Shutdown logs during MacTCP
     * teardown, and sending through the streams being released corrupts the
     * driver (Finder crash after ExitToShell). */
    clog_set_network_sink(NULL, NULL);
#endif
    PT_StopAnnouncing(gPTCtx);
    PT_Shutdown(gPTCtx);
    gPTCtx = NULL;
}

void Net_Poll(void)
{
    if (!gPTCtx) return;
    if (gBehind) DropBehind();
    PT_Poll(gPTCtx);
#ifdef NETLOG
    Stamp();
#endif
    if (Session_NetRetryDue(Game_Clock())) StartDiscovery();
}
