# FuseBots 2.0 plan

Written 2026-12-22 after a full read-only review of
FuseBots, PeerTalk and clog. Findings marked (S) are suspected from reading and are
confirmed by a test before being fixed.

**Goal:** a finished Bomberman-style game that 68k, PowerPC and modern Macs play together
over a local network, with rendered and animated art, sound, power-ups, several maps,
rounds with scores, bots, and more than one player per machine.

**Done means** (each item is shown by a run, not by reading code):
1. Every target builds clean: 68k MacTCP, PPC MacTCP, PPC Open Transport, OS X PowerPC,
   Intel/arm64 macOS, Linux.
2. Host tests pass, including simulated multi-machine matches with loss and disconnects.
3. A 68k guest, a PPC guest and an SDL client finish a best-of-3 together in VMs.
4. The same on real hardware: Mac SE, 6200, 6400, a G4 on 10.4, a G5 on 10.3/10.4/10.5.
5. Target: the Mac SE holds 10 fps or better in a four-player round, measured.
   Not met yet: 6.6 busy and 12.0 quiet on the real machine, 2026-12-22.
6. Downloadable packages for each target.

## Decisions

| Area | Decision | Why |
|---|---|---|
| Who is who | GAME_START carries an explicit roster. Slots are no longer IP rank | Rank differs between machines when a peer is in the menu or on another version: phantom players, rounds that never end |
| Referee | One machine, named in GAME_START, owns blasts, blocks, pickups and results | One answer to every race. The fastest machine is chosen so the SE is not the bottleneck |
| Referee lost | Next in roster order takes over; every machine holds the same order | No election traffic |
| Deaths | The victim's machine decides | Its position is the only exact one |
| OS X | SDL2 on every OS X version (10.3.9 and up) | One modern renderer and one sound path |
| Art | Blender renders, reduced by scripts to 64 px, 32 px 8-bit, 16 px 1-bit | Free, repeatable, runs in a container on Linux. Replaces the Mac-only pixeltrue step |
| Principle VI | Amended: rendered, animated art. Rectangle fallback stays | Matt asked for excellent graphics |

## Protocol 7

All multi-byte fields big-endian through `net_wire.c`. Every in-round message carries
`round`; a message from another round is dropped.

| Message | Path | Content |
|---|---|---|
| LOBBY | fast, see below | version, ready, colour, local player count, speed class, screen |
| GAME_START | reliable | version, round, mapId, map CRC, seed, bestOf, referee, 4 x {owner IPv4, local index, kind, colour, speed class} |
| ROUND_READY | reliable | round. Play starts when all have sent it, or after 5 s |
| POSITION | fast | round, then per actor: slot, facing, x, y (256 units per tile) |
| BOMB | reliable, owner | round, bomb id, slot, col, row, range |
| BLAST | reliable, referee | round, bomb id, col, row, range, destroyed blocks |
| CLAIM / GRANT | reliable, owner / referee | round, slot, col, row |
| KILLED | reliable, victim | round, slot, killer |
| ROUND_END | reliable, referee | round, winner or draw, scores, match over |
| MAP_STATE | reliable, referee | late joiner watches this round and plays the next |

- Bomb id is `slot * 8 + n`. Two bombs may share a tile, so no placement can conflict.
- Every machine counts fuses for display; only BLAST explodes a bomb. Chains are worked
  out by the referee and sent as one BLAST per bomb.
- Power-ups come from `seed` and the tile, so every machine agrees with no traffic. They
  are taken only on GRANT.
- No traffic from a peer for 5 s in a round: its players leave the round.
- A sender is matched to its roster entry by peer address and may speak only for its slots.
  The one exception: the referee's POSITION may tell of any slot but the receiver's own.
- A slow (class 0) Mac pays about 15 ms for each datagram in and 10 ms out, whatever
  its size. So each machine sends all it has to tell a peer in one POSITION, every 4
  ticks, or every 12 to or from a slow one. While the referee is heard from, positions
  to and from a slow Mac go only by way of it.
- LOBBY: every second outside a match; inside one, only where nothing else has been
  sent for half a second, on a change of phase, and every 3 s.

## Gameplay

- 2-4 players, any mix of humans and bots. Up to 2 humans on one keyboard, plus gamepads on SDL.
- Power-ups: flame (range, max 8), extra bomb (max 6), speed (3 steps). Chain reactions.
- Three maps with their own theme. Best of 1, 3 or 5. Sudden death after 2 minutes: walls close in.
- Lobby: ready, colour, map, best-of, bots. Playable alone against bots with no network.
- Esc leaves a round. Score screen between rounds without dropping connections.

## Defects to fix

**PeerTalk, must:** OT partial send corrupts the stream (#14); OT reads one chunk per event and
can drop the pending event while connecting; OT UDP error never cleared (S); MacTCP
`TCPRcv` can block forever on a stale flag; MacTCP `TCPSend` freezes the game for a
minute when a peer dies; 32 peers' worth of memory on a 4 MB SE; one UDP datagram per
poll on MacTCP; local address becomes 127.0.0.1 with no default route; reliable messages
refused by flow control are silently lost.
**PeerTalk, should:** dead peer noticed after 60 s; restarted peer refused as a duplicate; second
`PT_Connect` leaks; refused OT dial waits 15 s; oversize length wedges a stream; wait of
0 ticks (#15).
**clog:** one synchronous disk write per line; release builds log warnings only.
**Game, must:** phantom players; differing slot maps; no way out of a round and one-player rounds
never end; a bomb appearing under a player drags or traps them.
**Game, should:** rematch loses players; ghost slot after a disconnect; unbounded range and spawns off the
map (KI-010); SDL ignores TMAP maps.
**Renderer, must:** offscreen buffers use the screen's depth and run out of memory in Millions (use
fixed 8-bit); uncovering the window repaints only dirty tiles; SDL calls that do not exist
in 2.0.3.
**Renderer, should:** SE found by screen width; explosions cancel each other on the SE; FPS overlay
flickers; fixed-size SDL window; SE art stored as 4-bit PixMaps (S).

## Shared interfaces

`include/artdefs.h` (sheet layout), `include/renderer.h`, `include/sound.h` and the intent
calls in `include/input.h` are fixed first, with stubs, so the parts below can be built at the same time.

| Part | Owns |
|---|---|
| Net library | peertalk, clog |
| Core | game.h, coredefs.h, net*, session, bomb, player, power-ups, bots, maps, wincond, screen_*, tests/ |
| Classic | renderer.c, main.c, input.c, sound_mac.c, *.r except generated ones, CMakeLists.txt |
| SDL | renderer_sdl.c, main_posix.c, input_sdl.c, sound_sdl.c, build-sdl.sh, OS X packages |
| Art and sound | tools/art/, resources/gfx, resources/sfx, generated .r files, png2pict.py |

## Order

1. Interfaces and stubs; baseline builds.
2. The five parts side by side, each on its own branch, merged to `v2` when its checks pass.
3. Whole game on Linux: several SDL clients with bots on one machine, then with packet loss.
4. VMs: 68k in maxivmac, PPC and OS X in QemuMac, playing against the SDL client.
5. Real Macs, SE frame rate, memory. Tune.
   Alongside 3-5, council rounds (`council/README.md`) judge design and engineering and drive the fixes.
6. Performance review and fixes on every machine and build: `performance.md`.
7. Packages, README, screenshots, release.

## Known limits

- VM tests of classic Mac OS need a ROM and system disks, which are not in any repo.
- Real-hardware tests need the Macs switched on.
- Eight computers with a Mac among them, nine without: a Mac makes at most 7 links
  (`PT_MAC_MAX_PEERS` in PeerTalk 1.x), so a ninth does not reach it. PeerTalk 2.0.0
  joins them by one computer that passes messages on; until the game is on it, this stays.
- The PowerPC part of the Mac app is built and started by hand only: docs/building.md.
- The memory sizes in `resources/fusebots_size.r` are measured under System 6 with
  MultiFinder. Under System 7.0 the game was started from an emulated SE's start-up
  floppy, which has no partitions and no MacTCP: it plays, but that says nothing
  about the sizes. A System 7 with its Finder on a hard disk is still to be tried.
- `books/` is no longer in the public repo: a local folder that git ignores.

Animation: see [animation.md](animation.md). Its frame counts replace any smaller ones above.

Mac SE: 24 px tiles, not 16; the window fills the screen. See [mac-se-art.md](mac-se-art.md).
