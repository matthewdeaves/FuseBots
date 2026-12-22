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

## Reference Books

Six classic Mac game programming books in `books/` — consult before implementing any subsystem:
- **Black Art of Macintosh Game Programming (1996)** — primary reference
- **Tricks of the Mac Game Programming Gurus (1995)** — tile games, GWorld tricks, CopyBits optimization
- **Mac Game Programming (2002)** — keyboard polling, collision, dirty rectangles
- **Macintosh Game Programming Techniques (1996)** — menus, GWorlds
- **Sex, Lies, and Video Games (1996)** — buffered animation, CopyBits benchmarks
- **Macintosh Game Animation (1985)** — historical reference

## Recent Changes
- 2.0 core: protocol 7, referee and roster, rounds and scores, power-ups, chains, bots, three maps,
  sudden death, countdown, simulator tests. Replaces the `player`, `bomb`, `collision`, `netcoord`,
  `net_auth`, `net_handlers`, `net_send`, `tilemap_parse` and `wincond` modules and `maps/level1.h`.
