# Who owns what

## Repositories

| Repo | Owns | Knows nothing about |
|---|---|---|
| clog | Writing log lines cheaply on any Mac | Networks, games, who calls it |
| peertalk | Finding peers, links, delivery, detecting a dead peer, memory for all of it | Players, bombs, rounds, message contents. Uses clog privately; no clog type in its public header |
| FuseBots | Everything about the game, including its art and sound scripts and output | MacTCP, Open Transport, sockets: only what `peertalk.h` offers |
| home-server | Containers and emulated Macs that any project can use | FuseBots specifics, beyond naming it as an example |

A general fault goes to the repo that owns the subject; the game never works round a library bug. PeerTalk decides that a *link* is
dead. The game decides that a *player* has left. Each library builds, tests and releases on its own, and FuseBots pins released versions.

## Inside FuseBots

```
main        starts everything, owns the loop and the window (bench.c: the classic timing build; matchstat.c: the timed match)
  |
screens     menu, lobby, play, scores: turns input into intents and state into draw calls
  |      \
network   backends     network: the only user of peertalk.h, bytes <-> rule calls
  |                    backends: renderer, input, sound; one file per platform behind one header
rules       session, rounds, movement, blasts, maps, bots, wire encoding
```

- **Rules** are plain C89 on their own data: no Toolbox, SDL, network, clock, files, logging or drawing. Time and random seeds come in as
  arguments. What happened goes out as state or events, which the screens turn into sounds and animation.
- **Screens** are shared by every platform: no `#if` for a platform, no Toolbox or SDL type, no `peertalk.h`.
- **Backends** never decide a rule and never talk to the network. The window belongs to them and to main.
- **Network** never draws, plays a sound or reads a key.

`tests/check_layers.py` checks this from the includes, also through headers, and runs with the host tests. A new source file must be given a
layer there.
