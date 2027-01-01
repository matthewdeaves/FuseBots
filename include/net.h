/*
 * net.h -- PeerTalk transport for the game core.
 *
 * Carries the core's messages (core.h) and reports peers to it. Keeps
 * PeerTalk includes out of game headers.
 */
#ifndef NET_H
#define NET_H

#define NET_APP_ID "FuseBots"           /* PeerTalk's, and the server's */

void Net_Init(const char *playerName);   /* also starts the session */
void Net_Shutdown(void);
void Net_Poll(void);

#endif /* NET_H */
