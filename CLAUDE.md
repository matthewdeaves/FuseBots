# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Constitution (Binding)

These 10 principles govern ALL implementation decisions. Full text: `.specify/memory/constitution.md`

1. **Prove PeerTalk Works** — Every design decision MUST prioritize demonstrating PeerTalk SDK capabilities.
2. **Run on All Three Macs** — 68k MacTCP (Mac SE), PPC MacTCP (6200), PPC OT (6400). No feature ships if it breaks any target.
3. **Ship Screens, Not Just a Loop** — Loading, menu, lobby, gameplay screens required.
4. **C89 Everywhere** — All game code MUST be C89/C90 for Retro68 compatibility.
5. **Mac SE Is the Floor** — 4 MB RAM, 8 MHz 68000 sets the minimum bar.
6. **Rendered Graphics, Never Blocking** — Animated art and sound built by script. Renderer falls back to simple shapes if art is missing.
7. **Fixed Frame Rate, Poll Everything** — WaitNextEvent(sleep=0), GetKeys(), PT_Poll(). No threads.
8. **Network State Is Authoritative** — PT_FAST for positions and lobby, PT_RELIABLE for game events; one referee per match.
9. **The Books Are Gospel** — The 6 game programming books in `books/` are authoritative. Consult them before implementing any subsystem.
10. **One Codebase, Three Builds** — Single src/ tree, CMake toolchain selection.

## Before Every Change

- [ ] Does this help prove PeerTalk works? (I) — if no, lower priority
- [ ] Does this build on all three targets? (II) — if no, fix it
- [ ] Is this C89-clean? (IV) — no `//` comments, no mixed declarations, no VLAs
- [ ] Will this fit in 1 MB on the Mac SE? (V) — if unsure, check FreeMem()

## Build Commands

Environment variables:
- `RETRO68_TOOLCHAIN` — `~/Retro68-build/toolchain` (required)
- `PEERTALK_DIR` — local peertalk checkout (optional; fetched from GitHub if omitted)
- `CLOG_DIR` — local clog checkout (optional; fetched from GitHub if omitted)

```bash
# 68k MacTCP (build-68k/) — Mac SE, System 6
mkdir -p build-68k && cd build-68k && \
cmake .. -DCMAKE_TOOLCHAIN_FILE=$RETRO68_TOOLCHAIN/m68k-apple-macos/cmake/retro68.toolchain.cmake && make

# PPC Open Transport (build-ppc-ot/) — Performa 6400, System 7.6.1
mkdir -p build-ppc-ot && cd build-ppc-ot && \
cmake .. -DCMAKE_TOOLCHAIN_FILE=$RETRO68_TOOLCHAIN/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
  -DPT_PLATFORM=OT && make

# PPC MacTCP (build-ppc-mactcp/) — Performa 6200, System 7.5.3
mkdir -p build-ppc-mactcp && cd build-ppc-mactcp && \
cmake .. -DCMAKE_TOOLCHAIN_FILE=$RETRO68_TOOLCHAIN/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
  -DPT_PLATFORM=MACTCP && make

# Using local checkouts (optional, overrides FetchContent):
#   -DPEERTALK_DIR=~/peertalk -DCLOG_DIR=~/clog

# SDL2 / POSIX (build-sdl/) -- modern desktop + Apple Silicon (011-macosx-sdl2)
# Native gcc/clang, no cross toolchain. Needs libsdl2-dev + pkg-config and
# peertalk/clog checkouts (defaults ../peertalk, ../clog). Runs on Linux (a
# faithful little-endian proxy for the M5) and modern macOS.
PEERTALK_DIR=~/peertalk CLOG_DIR=~/clog bash tools/build-sdl.sh   # -> build-sdl/FuseBots

# Static analysis (cppcheck, clang-tidy, scan-build, make check under ASan/UBSan;
# optional Retro68 -fanalyzer when RETRO68_TOOLCHAIN is set). Stages: cppcheck tidy scan tests retro68
PEERTALK_DIR=~/peertalk CLOG_DIR=~/clog bash tools/static-analysis.sh
```

After changes, always build and verify all three classic targets compile clean before committing.

The **SDL2 build** (`BT_POSIX`) reuses the entire shared game core + `net.c`; only the
renderer/input/main-loop/time backends are swapped (`renderer_sdl.c`, `input_sdl.c`,
`main_posix.c`, `platform_posix.c`) plus a small QuickDraw text/rect shim (`mac_shim.c`,
`include/mac_shim.h`, `src/font8x8.h`) so `screen_*.c` stay identical. It is byte-order
correct against big-endian classic Macs via `net_wire.c`. Headless smoke: `SDL_VIDEODRIVER=dummy
BT_SCREENSHOT=out.bmp ./build-sdl/FuseBots` saves the menu frame; `tools/sdl_probe.c` dumps a
gameplay board frame.

## Assets

`tools/build-asset.sh <frames-dir> <asset-name>` is the only supported way to produce game
graphics: it grid-trues generated PNG frames with [pixeltrue](https://github.com/matthewdeaves/pixeltrue)
(one voted grid across the directory; a red correction verdict fails the run), derives the
colour / Mac SE / SDL tiers, writes the PICTs and atlas into `resources/gfx/`, and regenerates
the Rez data blocks. Never hand-edit `resources/fusebots_gfx*.r` — they are generated.

Tier sizes, palettes, resource ids and low-memory policy live in `resources/gfx/assets.json`;
add an asset there before building it, and keep ids in sync with the `rPict*` defines in
`include/game.h`. `tools/png2pict.py` writes the PICTs directly — ImageMagick cannot emit the
1-bit BitMap form the Mac SE's original QuickDraw needs, and is used only as a PNG decoder.
Full detail, including the outstanding hardware verification of the SE tier, in
`docs/asset-pipeline.md`.

## Hardware Deployment

Deploy builds to real Classic Mac hardware using the [classic-mac-hardware-mcp](https://github.com/matthewdeaves/classic-mac-hardware-mcp) MCP server. See that repo's README for setup. Never use raw FTP scripts — the MCP server handles rate limiting and path normalization for RumpusFTP.

## Architecture

### Main Loop (`main.c`)

```
while (!gQuitting) {
    WaitNextEvent(sleep=0)  →  HandleEvent (menus, Cmd-Q only)
    Net_Poll()              →  PeerTalk callbacks fire (messages, connect/disconnect)
    Input_Poll()            →  GetKeys() every iteration, OR new edges into accumulator
    if (deltaTicks >= FRAME_TICKS) {
        gGame.deltaTicks = actual elapsed ticks (capped at 10)
        Screens_Update()    →  dispatches to current screen's Update()
        Screens_Draw()      →  dispatches to current screen's Draw()
        Input_ConsumeFrame() → clears accumulated edges for next frame
    }
}
```

### Layers

`notes/architecture.md` says who owns what; `tests/check_layers.py` enforces it from the includes and
runs with the host tests. Rules (`session.c`, `round.c`, `bot.c`, `tilemap.c`, `movement.c`, `raycast.c`,
`net_wire.c`) use no Toolbox, SDL, network, clock or logging: all their state is in the `Core` struct
(`gC`, `include/core.h`). Screens use `app.h` and `core.h`. `net.c` is the only user of `peertalk.h`.

### Timing Model — CRITICAL

- Gameplay timers (fuse, flame, movement, bots) count down by `deltaTicks` (capped at 10 by the main loop), never by 1.
- Network and coordination timers (liveness, lobby, ready timeout, countdown, stall, sudden death) compare
  `gC->now` (TickCount) values, so they do not drift on a slow machine.
- Constants are in `include/core.h`.

### Rules: session and round

- **Positions** are in units, 256 per tile, on every machine. The rules have no tile size; only drawing
  converts (`units * tileSize / UNIT`), and `tileSize` may be any value (24 on the Mac SE, 32, 64).
- **Phases**: `PHASE_OFF`, `LOBBY`, `WAIT` (ready barrier, then 3-2-1), `PLAY`, `SCORE`, `MATCH`.
- **Roster**: `GAME_START` names every slot's machine address, local index, kind and colour. A machine owns a
  set of slots and may speak only for them. Senders are matched by peer address.
- **Referee**: the fastest speed class in the roster (ties in roster order). It alone explodes bombs
  (chains included), grants pickups, closes the map in sudden death and ends rounds. If it goes, the next
  in `gC->order[]` takes over and sends `SYNC`. A victim's own machine decides its death.
- Every in-round message carries the round number; other rounds are dropped.
- A member silent for 5 s leaves the round. A machine that hears nothing from the referee for
  `STALL_TICKS` gives the round up and returns to the lobby. A late joiner watches, then plays.
- **Maps**: three, compiled in (`tilemap.c`), checked by CRC in `GAME_START`, with a sudden-death spiral.
- **Power-ups** (`notes/powerups.md`): only the referee grants. A shield is two counters, `shields` taken
  (set by `GRANT`) and `broken` (set by the actor's own machine, sent in `HIT`); both only go up and `SYNC`
  merges them by maximum, so crossing or lost messages converge. Pierce travels with the bomb.
- **Bots** run on the referee, one breadth-first search at a time, a slice per tick (`bot.c`).
- **Events** (`EV_*`) are how rules tell the screens what to play or animate.

### Screen State Machine (`screens.c`)

Each screen implements `Init()`, `Update()`, `Draw()`. Transition via `Screens_TransitionTo()`.

```
SCREEN_LOADING → SCREEN_MENU → SCREEN_LOBBY → SCREEN_GAME
                      ↑              ↑              │
                      └──────────────┴──────────────┘
```

### Renderer Pipeline (`renderer.c`)

Two offscreen buffers: **background** (static tilemap) and **work** (per-frame compositing).

- Color Macs: GWorld-based (`NewGWorld`, `LockPixels`/`UnlockPixels`)
- Mac SE: BitMap + GrafPort (manual allocation, 1-bit monochrome)

**Gameplay frame:**
1. `Renderer_BeginFrame()` — dirty rect CopyBits bg→work (partial or full), locks sprite PixMaps
2. `Renderer_BeginSpriteDraw()` — saves port, sets work port + color state once for all sprites
3. Draw bombs, explosions, players into work buffer (using cached PixMap pointers). Color Macs use srcCopy + pre-computed mask regions (not transparent mode) for 2-3x faster sprite blits. Fallback to transparent mode if mask region is NULL.
4. `Renderer_EndSpriteDraw()` — restores saved port
5. `Renderer_EndFrame()` — unlocks sprites, unlocks work, dirty rect CopyBits work→window, clears dirty grid

**Menu/loading/lobby screens:** Use `Renderer_BeginScreenDraw()` / `Renderer_EndScreenDraw()` which clear work to black and draw text directly.

**Dirty Rectangle System** (002-perf-extensibility):
- Tile-granularity boolean grid `gDirtyGrid[MAX_GRID_ROWS][MAX_GRID_COLS]`
- `Renderer_MarkDirty(col, row)` — mark a tile for redraw next frame
- `Renderer_MarkAllDirty()` — full-screen mode (called after RebuildBackground)
- If >50% tiles dirty, falls back to full-screen CopyBits (avoids overhead of per-tile iteration)
- 32-bit aligned CopyBits rects via `AlignRect32()` — longword moves on both SE (32-pixel) and color (4-pixel)
- All sprite GWorlds locked once in BeginFrame, cached as `static BitMap *` pointers, unlocked in EndFrame
- Sprite mask regions (`RgnHandle`) pre-computed at PICT load time via `CreateMaskFromGWorld()` + `BitMapToRegion()`. Enables srcCopy + maskRgn (3x faster than transparent mode per Sex Lies p.5988). Disposed at Renderer_Shutdown(). NULL = fallback to transparent mode.
- `Renderer_BeginSpriteDraw()`/`Renderer_EndSpriteDraw()` bracket: single SavePort/SetPortWork/RestorePort per frame instead of per-sprite. Individual draw functions check `gSpriteDrawActive` flag and skip own port management when true.
- `RebuildBackground()` batches tile drawing by type: one ForeColor per tile type (3-4 passes) instead of per-tile. Reduces ForeColor trap calls from O(tiles) to O(tile_types). Only affects fallback rectangle path; tile sheet CopyBits path unchanged.

**Performance rules:**
- ForeColor(blackColor)/BackColor(whiteColor) set once on work port at init + after each RebuildBackground (006-renderer-optimization). No per-frame color state setup needed — work port state persists across frames.
- `Renderer_RebuildBackground()` redraws all tiles — only call directly for initialization (Renderer_Init, Game_Init)
- `Renderer_RequestRebuildBackground()` sets deferred flag — use for gameplay events (explosions, network block-destroy). Coalesced to one rebuild per frame in BeginFrame.
- Port save/lock is hoisted to `RebuildBackground`, not per-tile
- Pascal strings and `StringWidth()` results are cached as statics in screen draw functions
- `RGBColor` constants are `static const` at file scope, not stack-allocated per tile
- Mark tiles dirty in every code path that changes visible state: player move, bomb place/explode, block destroy, explosion expire, network position update, player disconnect
- An actor covers the tiles it straddles and the row above its feet; screens mark all of them, before and after a move.

### Network Layer (`net.c`)

PeerTalk wrapper: discovery, auto-mesh (`PT_EnableAutoMesh`; the app never dials), and the bytes in
and out of `Session_Message` / `Net_Out`. `LOBBY` and `POS` go `PT_FAST`, everything else `PT_RELIABLE`.
`BT_PROTOCOL_VERSION 7` (`core.h`); layouts are in the header comment of `session.c`. All multi-byte
fields are big-endian through `net_wire.c`. An older version is shown in the lobby as "other version".

### Global State

`gGame` (`app.h`): screen, window measurements, tile size, `deltaTicks`. `gC` (`core.h`): lobby, roster,
match and round. Screens read `gC` and write only the local choices and inputs.

### Tests

```bash
make -C tests check   # unit tests, layer check, test_sim (about a minute)
make -C tests soak    # test_sim with 20000 seeds and 3000000 fuzzed messages
```

`tests/test_sim.c` runs up to four complete machines over a fake network (latency, UDP loss, reordering,
crashes, walk-outs, cut links, late joins, mixed speed classes and frame rates) with bots playing, and
checks that they agree every round. `SIM_SEED`/`SIM_SEEDS` choose seeds; `SIM_TRACE=1` prints rounds,
`=2` every state change. `BT_AUTOPLAY="machines=3,bots=1,bestof=3,level=1,map=0,local=1"` makes an SDL
client play a match unattended and log `RESULT` lines.

## Code Style

- C89/C90: no `//` comments, no mixed declarations, no VLAs, no stdint.h
- All memory allocated at init time — no malloc during gameplay
- GetKeys() for input polling — never use keyDown events for movement. Movement checks both `Input_IsKeyDown()` (held) and `Input_WasKeyPressed()` (accumulated edges) to catch quick taps between frames on slow machines.
- WaitNextEvent(sleep=0) — never yield CPU in game loop
- GWorld double-buffering — draw to offscreen, CopyBits to window
- PeerTalk poll-based — call PT_Poll() every frame

## Known Platform Gotchas

**Mac SE (System 6)**: No Color QuickDraw. `NewCWindow` unavailable — use `NewWindow` fallback. GWorlds are 1-bit (monochrome). System 6 has no Gestalt — use `SysEnvirons` if needed.

**PPC toolchain**: File is `retroppc.toolchain.cmake`, NOT `retro68.toolchain.cmake`. `CMAKE_SYSTEM_NAME` is `RetroPPC`.

**MaxApplZone/MoreMasters**: MUST be called before ANY Memory Manager calls. First thing in `InitToolbox()`.

**C89 + clog**: clog uses variadic macros (C99). Do NOT use `-pedantic`. Use `-Wall -Wextra` only.

**OT linker**: PPC OT builds link `OpenTransportAppPPC` + `OpenTransportLib` + `OpenTptInternetLib`. PeerTalk links them PRIVATE, so FuseBots must link them too (static lib deps don't propagate).

**Byte order**: classic Macs are big-endian and modern hosts are not. Every multi-byte wire field goes
through `net_wire.c`, a byte at a time; never send a raw struct.

**Mac SE performance**: Lobby ~3fps, gameplay 10-19fps (measured 2026-04-10). Minimize Toolbox trap calls in hot paths. Cache `StringWidth()`, avoid per-tile `SavePort`/`LockPixels`. Movement cooldown must fall through on expiry (not waste a frame), and direction input must use accumulated edges — at 3-10fps a quick tap can complete entirely between frames.

**CopyBits alignment for sub-tile sprites**: Sub-tile sprite positions will be misaligned for CopyBits (up to ~2x penalty per Sex Lies p.148). Accepted: Mac SE uses PaintRect (no penalty), PPC uses transparent mode (already slower). If PPC FPS drops measurably, consider pre-shifted sprite GWorlds (4 copies per sprite) as mitigation.

**SDL2 build seam (`BT_POSIX`)**: game.h has three branches — classic (individual Toolbox headers), `BT_CARBON` (`<Carbon/Carbon.h>`), and `BT_POSIX` (`include/mac_shim.h`, no Toolbox at all). The shared core touches only a tiny Toolbox slice off the renderer: `TickCount` + a QuickDraw text/rect subset the screens call between `Renderer_BeginScreenDraw`/`EndScreenDraw`. `mac_shim.h` supplies the value types (Rect/Point/RGBColor/Str255/WindowPtr) and declares that subset; `mac_shim.c` draws it into the SDL work surface via an embedded 8x8 font. New multi-byte-emitting shared code must add nothing Toolbox-y outside this seam, or the SDL build breaks. `sdl_backend.h` carries SDL types between `mac_shim.c` and `renderer_sdl.c` only — never include it from shared code.

**FUSEBOTS_DEBUG**: CMake option (default ON). When OFF, adds `-DCLOG_STRIP` causing all `CLOG_*` macros to expand to `((void)0)`. clog library still linked (PeerTalk depends on it). Guard `clog_init`/`clog_set_file`/`clog_set_network_sink`/`clog_shutdown` with `#ifndef CLOG_STRIP`.

## Spec Artifacts

- `specs/001-v1-alpha/` — v1.0-alpha design: `data-model.md` (network message formats), `contracts/network-protocol.md` (IP-sort player IDs, message flow), `contracts/asset-pipeline.md` (PICT resource layout).
- `specs/002-perf-extensibility/` — Performance & extensibility upgrade: dirty rectangles, protocol versioning, TMAP resource loading, PlayerStats struct. Key refs: `data-model.md`, `contracts/network-protocol.md`, `research.md`.
- `specs/004-smooth-movement/` — Smooth sub-tile pixel movement: pixel-authoritative positions, AABB collision, bomb walk-off, corner sliding, MsgPosition v3, remote interpolation, disconnect cleanup, FUSEBOTS_DEBUG toggle. Key refs: `research.md` (10 decisions), `data-model.md`, `contracts/`, `tasks.md` (37 tasks).

## Reference Books

Six classic Mac game programming books in `books/` — consult before implementing any subsystem:
- **Black Art of Macintosh Game Programming (1996)** — primary reference
- **Tricks of the Mac Game Programming Gurus (1995)** — tile games, GWorld tricks, CopyBits optimization
- **Mac Game Programming (2002)** — keyboard polling, collision, dirty rectangles
- **Macintosh Game Programming Techniques (1996)** — menus, GWorlds
- **Sex, Lies, and Video Games (1996)** — buffered animation, CopyBits benchmarks
- **Macintosh Game Animation (1985)** — historical reference

## Active Technologies
- C89/C90 (Retro68 cross-compiler) + PeerTalk SDK v1.11.2, clog v1.4.1, Retro68/RetroPPC toolchains
- Classic Mac Toolbox (QuickDraw, QDOffscreen, Resource Manager), Mac resource fork ('TMAP' resource type 128)
- C89/C90 (Retro68/RetroPPC cross-compiler) + PeerTalk SDK v1.11.2, clog v1.4.1, Classic Mac Toolbox (TickCount) (007-timer-fixes)
- N/A (no persistent storage; all state in memory) (007-timer-fixes)
- C89 / C90 only. Retro68 (m68k-apple-macos) and RetroPPC (powerpc-apple-macos) cross-compilers. `-std=c89 -Wall -Wextra`. No `//` comments, no mixed declarations, no VLAs, no `stdint.h`, no C99 features. clog uses variadic macros (C99) — do NOT add `-pedantic`. + Classic Mac Toolbox (QuickDraw, QDOffscreen, Memory Manager, Resource Manager); PeerTalk SDK v1.11.2; clog v1.4.1. (008-perf-hotpath)
- N/A. All game state is in-memory; tilemap comes from `kLevel1` static data or `'TMAP'` resource 128. (008-perf-hotpath)
- C89/C90 (Retro68/RetroPPC cross-compiler) + Classic Mac Toolbox (QuickDraw, QDOffscreen, Resource Manager, Memory Manager), PeerTalk SDK v1.11.2, clog v1.4.1 (010-renderer-review-cleanup)
- N/A (all state in memory; resources from resource fork) (010-renderer-review-cleanup)
- C89/C90 for shared core (`-std=c89 -Wall -Wextra`); platform backends target C89 where practical (SDL2 and Carbon are C-callable). + PeerTalk SDK v1.12.1 (POSIX/BSD backend), clog v1.4.1, SDL2 (modern target only), Carbon + QuickDraw (OS X 10.3–10.7 target only), Classic Mac Toolbox (existing classic targets). (011-macosx-sdl2)
- N/A — all state in memory; tilemap from `kLevel1` or `'TMAP'` resource 128 (classic) / equivalent embedded data (POSIX). (011-macosx-sdl2)

## Recent Changes
- 2.0 core: protocol 7, referee and roster, rounds and scores, power-ups, chains, bots, three maps,
  sudden death, countdown, simulator tests. Replaces the `player`, `bomb`, `collision`, `netcoord`,
  `net_auth`, `net_handlers`, `net_send`, `tilemap_parse` and `wincond` modules and `maps/level1.h`
  that the older entries below describe.
- v1.12.0: Network-input hardening and sender identity (static-review follow-up). Wire protocol unchanged (`BT_PROTOCOL_VERSION` stays 6); no PeerTalk change required.
  - **Bounds fixes**: `TileMap_ApplySnapshot` (tilemap_parse.c) validates post-clamp dims and payload length before touching state, fixing a `MSG_MAP_STATE` over-read (e.g. a 2x2 packet read as 7x7), and rejects snapshots whose dimensions differ from the local map (no more resizing under a fixed window/offscreen). `MSG_GAME_START` roster size is validated (`NetWire_ValidRoster`, 1..MAX_PLAYERS) and the lobby refuses to launch if the local rank has no player slot. Received positions are clamped to the play area (`NetCoord_ToLocalClamped`); a remote `MSG_BLOCK_DESTROYED` only clears `TILE_BLOCK` (`TileMap_ClearBlock`).
  - **Lobby/seating fixes**: `Net_GetDiscoveredPeerAddress` now indexes the same filtered live-peer list as the name getter (name and address no longer pair up wrongly after a peer departs). A local rank beyond the announced roster is seated by widening the roster (`NetWire_SeatRoster`) instead of spawning at (0,0) in a wall. `passThroughBombIdx` is initialised to -1 for never-seated slots. Removed unused `GameState.gameOverAuthority`.
  - **KI-009 sender identity** (`src/net_auth.c`, pure rules, host tested in `tests/test_net_auth.c`): the sender's slot comes from the peer that delivered the message (stored binding `players[i].peer`), not from a wire claim. Spoofed claims are dropped (position/bomb placed/player killed must claim the sender's own slot; bomb explode must be from the bomb's owner; game start lobby-only; position in-game only). `Player_Init` no longer clears `players[i].peer`. See `notes/net-identity.md`.
  - **KI-011 late-join admission**: an unseated peer is admitted only into the free slot its live rank gives it and which it claims (`NetAuth_AdmitLateJoiner`, applied identically on every machine), growing `numPlayers`; a late `GAME_START` outside the lobby is dropped. Limit: a joiner sorting into the middle of a running game waits for the next round.
  - **Build/tooling**: `net_auth.c` added to the SDL and macOS app build lists; Retro68 `-Wpointer-sign` casts for Pascal string literals in main.c; new `tools/static-analysis.sh` (cppcheck, clang-tidy, scan-build, `make check` under ASan/UBSan, optional Retro68 `-fanalyzer`); notes KI-010 (bomb range, open).
  - **Tests**: `make -C tests check` passes: 2473 checks across 10 host test programs (largest: 1069 and 936 in the net-auth/scenario and netcoord suites), plus the png2pict script tests.
- 011-macosx-sdl2 (auto-mesh): Moved full-mesh formation out of the app and into PeerTalk. New SDK call `PT_EnableAutoMesh(ctx, enable)` (peertalk `pt_core.c` `pt_mesh_dial_sweep`, gated on a `PT_MESH_RETRY_INTERVAL=2s` timer + per-peer `connect_start` so an in-flight dial is never repeated): when enabled, PeerTalk keeps a TCP connection to every discovered peer, dialing only the pairs where `local_ip < peer_ip` (`PT_ShouldInitiate`) so each pair is dialed from exactly one side — the simultaneous-connect race cannot arise and the mesh self-heals after drops. FuseBots: `Net_Init` enables auto-mesh; removed `Net_ConnectToAllPeers` and `Net_GetLocalRank` (net.c/net.h), the on_game_start manual dial, the whole `screen_lobby.c` stagger/retry/timeout/initiator-receiver state machine (now `gStartRequested`/`gMeshWaitStart` + wait-for-`connectedCount >= expected-1` with `MESH_FORM_TIMEOUT_TICKS=900` fallback), the `MESH_STAGGER_PER_RANK` constant and `GameState.meshStaggerStart` field. Fixes the 011 cross-era regression where the OT↔MacTCP link never formed (G5 saw 3 players, OT+MacTCP saw 2) because the lobby only dialed in narrow windows. Peertalk `test_seam` +8 checks (auto-mesh sweep: dial-direction, retry throttle, in-flight/connected skip, self-heal) = 120. No protocol bump — topology/timing only. The rule: **PeerTalk owns who-is-connected-to-whom; the app owns when-to-play and who-is-who.**
- 008-perf-hotpath: Book-grounded and cppcheck-verified hot-path optimizations. (FR-001) Cache TileMap_GetCols/Rows locals in CollideAxis and inline Bomb_ExistsAt into BOMB_GRID_CELL(col,row) macro read in CheckTileSolid — removes per-tile function-call dispatch (Tricks of the Gurus p.802-805 Mac SE benchmark: macro ~6x faster than function call). New bomb.h public: `extern unsigned char gBombGrid[][]` + BOMB_GRID_CELL macro. (FR-002) Inline SetRect in the two per-frame AABB kill-check loops in bomb.c (ExplodeBomb's kill check and Bomb_Update's walk-into-explosion check) — direct Rect field writes avoid Toolbox trap dispatch (Tricks p.41867 Mac SE: SetPt trap 926 ticks / 300k calls vs macro 77 ticks, 12x faster). (FR-003) Drop the redundant entry ForeColor(blackColor)/BackColor(whiteColor) asserts in Renderer_DrawPlayer's Mac SE fallback body path — Renderer_BeginSpriteDraw already establishes them once per frame. Trailing ForeColor(blackColor) retained to reset for next player. ~8 traps/frame saved on SE. (FR-004) Edge-trigger Player_Update and Player_SetPosition CLOG_DEBUG output — fire only on grid-cell, target-tile, or facing change instead of every frame. Eliminates per-frame UDP debug-broadcast flood on color Macs. (FR-005) Remove unused TileMap_IsSolid from header and source (cppcheck-confirmed unused). (FR-006) Remove statically-unreachable `if (gGame.isMacSE)` branch in LoadPICTResources plus its dead ternary in mask-region construction — caller guards on !gGame.isMacSE. Comment left pointing to rPict*SE IDs in game.h for future SE PICT support. (FR-007) Swap FreeMem() for PurgeSpace() in low-heap checks — obtainable memory including purgeable blocks per Inside Macintosh IV p.7680. Bonus cleanup: Bomb_ExistsAt removed (last caller switched to BOMB_GRID_CELL macro). Rejected (books contradict): CopyMask swap — Tricks p.6239 "stay away from CopyMask". Withdrawn after re-analysis: TileMap_Init memset removal — loop only covers active [rows × cols] sub-region of the [25][31] array, so memset is load-bearing. No protocol version bump — local optimizations only.
- 007-timer-fixes: Convert four network/coordination timers from deltaTicks decrement to TickCount() wall-clock timing (fixes KI-001 through KI-005). Grace period (disconnectGraceStart), failsafe (gameOverFailsafeStart), timeout (gameOverTimeoutStart), and mesh stagger (meshStaggerStart) now use `TickCount() - startTick >= threshold` pattern matching existing lobby timers. Fixes timer drift caused by deltaTicks cap at 10 on slow machines (Mac SE at <6fps). Bomb fuse-expiry log downgraded from CLOG_INFO to CLOG_DEBUG. GameState fields renamed from *Timer (short) to *Start (unsigned long). No protocol version bump — local timing only.
- 006-renderer-optimization: Five renderer performance optimizations from book research. (1) Sprite draw bracket: Renderer_BeginSpriteDraw/EndSpriteDraw batches SavePort/SetPortWork/RestorePort to once per frame instead of per-sprite (~30 fewer traps/frame on SE). (2) Color state at init: ForeColor/BackColor set once at Renderer_Init + post-RebuildBackground, removed from BeginFrame (~5 fewer traps/frame). (3) Mask region sprite blitting: pre-computed RgnHandle per sprite via CreateMaskFromGWorld/BitMapToRegion, CopyBits uses srcCopy+maskRgn instead of transparent mode (2-3x faster per Sex Lies benchmarks). Falls back to transparent if mask creation fails. (4) Batched tile drawing: RebuildBackground draws tiles in passes by type (one ForeColor per type) instead of per-tile, reducing ForeColor calls from O(tiles) to O(tile_types). (5) TILEMAP_TILE macro: direct array access in bomb raycast and player collision hot paths, bypassing TileMap_GetTile function call overhead. New renderer.h API: Renderer_BeginSpriteDraw/EndSpriteDraw. New tilemap.h macro: TILEMAP_TILE(map, col, row). New renderer.c statics: gSpriteDrawActive, gPlayerMaskRgn[], gBombMaskRgn, gExplosionMaskRgn, gTitleMaskRgn, CreateMaskFromGWorld(). Modified player.c: CheckTileSolid takes const TileMap *map parameter.
- 005-network-authority: Owner-authoritative bomb explosions (only bomb owner broadcasts MSG_BOMB_EXPLODE and MSG_BLOCK_DESTROYED, ~67% TCP traffic reduction). Authority-based game over (lowest-rank connected player sends MSG_GAME_OVER, 120-tick failsafe for non-authority). Graceful game-over shutdown (90-tick grace period before TCP teardown, fixes Mac SE disconnect reason 2). Mesh stagger (rank * 30 ticks delay before first connect after MSG_GAME_START, fixes 6200 TCP connect failure). Heap monitoring (256KB threshold, checked at init + every 30s). Protocol v5 (behavioral change only, v4-compatible). New constants: DISCONNECT_GRACE_TICKS(90), MESH_STAGGER_PER_RANK(30), GAME_OVER_FAILSAFE_TICKS(120), GAME_OVER_TIMEOUT_TICKS(180), LOW_HEAP_WARNING_BYTES(262144), HEAP_CHECK_INTERVAL_TICKS(1800). New GameState fields: disconnectGraceStart, meshStaggerStart, gameOverAuthority, localGameOverDetected, gameOverFailsafeStart, gameOverTimeoutStart, heapCheckTimer. New net.c functions: Net_IsLowestRankConnected(), Net_GetLocalRank().
- v1.6.0: Guard gameplay message handlers (bomb placed/explode, block destroyed, player killed) with screen check — prevents processing game events during mesh formation in lobby on slow machines. Deduplicate block-destroy messages (skip if tile already TILE_FLOOR) — eliminates redundant RebuildBackground from near-simultaneous fuse expiry. Requires PeerTalk v1.11.0 (discovery v2 with UDP leave broadcast, OT listener fix).
- v1.3.0: Migrated to PeerTalk SDK v1.9.0. Player ID assignment now uses `PT_GetPeerRank()` instead of app-level IP parsing/sorting (~80 lines removed from net.c). Debug logging now uses PeerTalk's debug broadcast channel (`PT_EnableDebugBroadcast`/`PT_DebugSend`) instead of manual UDP log sink — PeerTalk owns the network pipe, clog stays file-only. 3-line bridge wires clog into the debug channel.
- 004-smooth-movement: Pixel-authoritative positions replace grid-locked movement. Fractional accumulator for resolution-independent speed. AABB collision with tilemap (axis-separated) and explosions (overlap = death). Bomb walk-off via passThroughBombIdx. Corner sliding. MsgPosition v4 with tile-independent network coords (256 units/tile) — fixes false kills and crashes when SE (16px) and PPC (32px) play together. Remote interpolation. Disconnect dirty rect fix. FUSEBOTS_DEBUG CMake toggle. Mac SE clog UDP sink disabled (MacTCP send too slow). All CLOG_STRIP-safe.
- Input responsiveness + TCP keepalive: Movement cooldown falls through on expiry instead of wasting a frame (critical at Mac SE 3-10fps). Direction input checks both held keys and accumulated edges to catch quick taps between frames. PeerTalk TCP keepalive (type 254, 20s interval) prevents connection timeout during gameplay — positions go via UDP, so TCP starved if no game events for 60s.
- 003-optimize-correctness: ForeColor/BackColor normalization on all platforms (not just Mac SE) for faster CopyBits. Deferred background rebuild via Renderer_RequestRebuildBackground() batching multiple block-destroys to one rebuild per frame. TileMap_Reset() for round restarts without Resource Manager calls. Spatial bomb grid (gBombGrid) for O(1) Bomb_ExistsAt(). Peer pointer NULLed on disconnect.
- 002-perf-extensibility: Dirty rectangle renderer optimization, LockPixels hoisting, static color constants, 32-bit CopyBits alignment. Protocol versioning (BT_PROTOCOL_VERSION 2) with lobby mismatch indicator. TMAP resource-based map loading with dynamic grid dimensions. PlayerStats struct replacing standalone bombRange. -std=c89 enforced in CMake.
