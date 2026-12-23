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
#include "net_wire.h"
#include <peertalk.h>
#include <clog.h>
#include <string.h>

static PT_Context *gPTCtx = NULL;

static unsigned long PeerIp(const PT_Peer *peer)
{
    return NetWire_ParseIp(PT_PeerAddress(peer));
}

static void OnUp(PT_Peer *peer, void *user)
{
    (void)user;
    CLOG_INFO("Connected: %s", PT_PeerAddress(peer));
    Session_PeerUp(PeerIp(peer), PT_PeerName(peer), App_Ticks());
}

static void OnDown(PT_Peer *peer, PT_DisconnectReason reason, void *user)
{
    (void)user;
    (void)reason;   /* only logged */
    CLOG_INFO("Disconnected: %s (%d)", PT_PeerAddress(peer), (int)reason);
    Session_PeerDown(PeerIp(peer));
}

static void OnLost(PT_Peer *peer, void *user)
{
    (void)user;
    Session_PeerDown(PeerIp(peer));
}

/* On MacTCP this can fail for a moment, leaving us seen but not joinable:
 * Net_Poll tries again until it works. */
static void StartDiscovery(void)
{
    PT_Status status = PT_StartDiscovery(gPTCtx);

    if (status != PT_OK)
        CLOG_WARN("PT_StartDiscovery failed: %d, will retry", (int)status);
    Session_NetStarted(status == PT_OK, App_Ticks());
}

/* One handler for every type: the type travels as the user data. */
static void OnMessage(PT_Peer *peer, const void *data, size_t len, void *user)
{
    PROF_MESSAGE(0, (unsigned char)(long)user, (long)len);
    Session_Message(PeerIp(peer), (unsigned char)(long)user, data, (long)len,
                    App_Ticks());
}

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    PT_Peer *peer;
    int i, count;

    if (!gPTCtx) return;
    count = PT_GetPeerCount(gPTCtx);
    for (i = 0; i < count; i++) {
        peer = PT_GetPeer(gPTCtx, i);
        if (!peer || PT_GetPeerState(peer) != PT_PEER_CONNECTED) continue;
        if (ip && PeerIp(peer) != ip) continue;
        PROF_MESSAGE(1, type, len);
        PT_Send(gPTCtx, peer, type, data, (size_t)len);
    }
}

/* Every log line sent to the whole network, for watching a machine live. Off
 * unless built for it: each line costs every slow Mac on the network time to
 * receive and throw away. */
#if defined(BT_NETLOG) && !defined(CLOG_STRIP)
#define NETLOG
#endif

#ifdef NETLOG
/* Bridge clog output into PeerTalk's debug broadcast channel. */
static void log_to_debug(const char *msg, int len, void *user_data)
{
    PT_DebugSend((PT_Context *)user_data, msg, (size_t)len);
}
#endif

static int SpeedClass(void)
{
#if defined(BT_POSIX) || defined(BT_CARBON)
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
        Session_Init(0, playerName, SpeedClass(), (unsigned long)App_Ticks());
        return;
    }

#ifdef NETLOG
    PT_EnableDebugBroadcast(gPTCtx, 0);
    clog_set_network_sink(log_to_debug, gPTCtx);
#endif

    Session_Init(NetWire_ParseIp(PT_LocalAddress(gPTCtx)), playerName,
                 SpeedClass(), (unsigned long)App_Ticks());

    /* 1..8 were protocol 6: heard only so an old version can be named */
    for (type = 1; type <= MSG_LAST; type++) {
        if (type > 8 && type < MSG_FIRST) continue;
        PT_RegisterMessage(gPTCtx, (unsigned char)type,
                           type == MSG_LOBBY || type == MSG_POS ? PT_FAST
                                                                : PT_RELIABLE);
        PT_OnMessage(gPTCtx, (unsigned char)type, OnMessage,
                     (void *)(long)type);   /* NOLINT(performance-no-int-to-ptr) */
    }
    PT_OnConnected(gPTCtx, OnUp, NULL);
    PT_OnDisconnected(gPTCtx, OnDown, NULL);
    PT_OnPeerLost(gPTCtx, OnLost, NULL);
    PT_EnableAutoMesh(gPTCtx, 1);
    StartDiscovery();

    CLOG_INFO("Net initialized: %s", PT_LocalAddress(gPTCtx));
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
    PT_StopDiscovery(gPTCtx);
    PT_Shutdown(gPTCtx);
    gPTCtx = NULL;
}

void Net_Poll(void)
{
    if (!gPTCtx) return;
    PT_Poll(gPTCtx);
    if (Session_NetRetryDue(App_Ticks())) StartDiscovery();
}
