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
- `GAMEKIT_DIR` — local GameKit checkout (optional; fetched from GitHub if omitted). Built with f5c5b4e (v0.9.0), the `GIT_TAG` in `CMakeLists.txt`: move both together, and run the bench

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
#   -DPEERTALK_DIR=~/peertalk -DCLOG_DIR=~/clog -DGAMEKIT_DIR=~/gamekit

# SDL2 / POSIX (build-sdl/) -- modern desktop + Apple Silicon (011-macosx-sdl2)
# Native gcc/clang, no cross toolchain. Needs libsdl2-dev + pkg-config and
# peertalk/clog/gamekit checkouts (defaults beside this one). Runs on Linux (a
# faithful little-endian proxy for the M5) and modern macOS.
PEERTALK_DIR=~/peertalk CLOG_DIR=~/clog GAMEKIT_DIR=~/gamekit bash tools/build-sdl.sh   # -> build-sdl/FuseBots

# Static analysis (cppcheck, clang-tidy, scan-build, make check under ASan/UBSan;
# optional Retro68 -fanalyzer when RETRO68_TOOLCHAIN is set). Stages: cppcheck tidy scan tests retro68
PEERTALK_DIR=~/peertalk CLOG_DIR=~/clog GAMEKIT_DIR=~/gamekit bash tools/static-analysis.sh
```

After changes, always build and verify all three classic targets compile clean before committing.

The **SDL2 build** (`BT_POSIX`) reuses the entire shared game core + `net.c`; only the
renderer/input/main-loop/time backends are swapped (`renderer_sdl.c`, `input_sdl.c`,
`main_posix.c`, `platform_posix.c`); `screen_*.c` are the same files. It is byte-order
correct against big-endian classic Macs via `net_wire.c`. Headless smoke: `SDL_VIDEODRIVER=dummy
BT_SCREENSHOT=out.bmp ./build-sdl/FuseBots` saves the menu frame.

## Assets

`tools/art/build.sh` makes every picture, sound and `resources/fusebots_*.r` art or sound file from the
scripts in `tools/art/`. The outputs are committed, so building the game needs none of it. Change the
script and rebuild; do not hand-edit an output. Sheet layouts are in `include/artdefs.h`. The three tiers,
resource ids and tools needed are in `docs/asset-pipeline.md`.

## Hardware Deployment

Deploy builds to real Classic Mac hardware using the [classic-mac-hardware-mcp](https://github.com/matthewdeaves/classic-mac-hardware-mcp) MCP server. See that repo's README for setup. Never use raw FTP scripts — the MCP server handles rate limiting and path normalization for RumpusFTP.

## Architecture

### Main Loop (`main.c`)

```
while (!gQuitting) {
    PumpEvents()            →  WaitNextEvent(sleep=0), HandleEvent (menus, Cmd-Q only);
                               in a round only every 30 ticks, or when a key waits
    Net_Poll()              →  PeerTalk callbacks fire (messages, connect/disconnect)
    Input_Poll()            →  GetKeys() every iteration, OR new edges into accumulator
    if (deltaTicks >= FRAME_TICKS) {
        gGame.deltaTicks = actual elapsed ticks (capped at 30, half a second)
        Screens_Update()    →  dispatches to current screen's Update()
        Screens_Draw()      →  dispatches to current screen's Draw()
        Input_ConsumeFrame() → clears accumulated edges for next frame
    }
}
```

### Layers

`notes/architecture.md` says who owns what. `src/SOURCES` is the one list of source files, with each
file's layer; the host build gives a layer only the headers it may include. Rules (`session.c`, `round.c`, `bot.c`, `tilemap.c`, `movement.c`, `raycast.c`,
`net_wire.c`) use no Toolbox, SDL, network, clock or logging: all their state is in the `Core` struct
(`gC`, `include/core.h`). Screens use `app.h` and `core.h`. `net.c` is the only user of `peertalk.h`.

### Timing Model — CRITICAL

- Gameplay timers (fuse, flame, movement, bots) count down by `deltaTicks` (capped at 30 by the main loop; the rules take it in slices), never by 1.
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
- **Maps**: three, compiled in (`tilemap.c`), checked by CRC in `GAME_START`. Which crates stand is drawn
  from the round's seed, by a rule of each map's own, mirrored so that corners are equal.
- **Sudden death**: the referee draws a corner and a way round, never where most stand; the first tile is
  marked for a second. The walls rest while 7 x 5 tiles are left.
- **Sparks** (`spark.c`): a person who is out runs along the rim and may push a crate onto the lane beside
  it. Only the referee lets one land, never on a robot; it hurts nobody.
- **Teams** (`gC->mTeams`): slots 0 and 1 against 2 and 3; `Round_Team()`.
- **Who did it**: `gC->by[]` is whose flame, `gC->chain[]` whose bomb began the chain (`CAUGHT_WALL`: the walls).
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

Two offscreen buffers: **background** (the field's tiles) and **work** (the whole window). Two tiers,
chosen at startup (`gGame.isMacSE`):

- Colour: 32 px tiles, 8-bit GWorlds with one fixed colour table, sprites through the masked copy in `blit8.c`.
- Mac SE: 24 px tiles, 1-bit bitmaps and the word blitter in `blit1.c`. Original QuickDraw only.

Every sheet comes from a PICT. A missing PICT is replaced by shapes drawn into the same sheet at startup,
so there is one drawing path.

**Gameplay frame:** screens draw every sprite every frame between `Renderer_BeginFrame()` and
`Renderer_EndFrame()`, inside `Renderer_BeginSpriteDraw()`/`EndSpriteDraw()`. The frame plan
(`frameplan.h`, host tested) works out which tiles changed; only those are restored, redrawn and copied to
the window.

- For a change to the field during play use `Renderer_RequestRebuildBackground()`, which is done once in the
  next frame. `Renderer_RebuildBackground()` redraws every tile at once.
- Menu, lobby and score screens draw between `Renderer_BeginScreenDraw()` and `Renderer_EndScreenDraw()`,
  or repaint parts with `Renderer_BeginScreenPatch()`.

### Network Layer (`net.c`)

PeerTalk wrapper: discovery, auto-mesh (`PT_EnableAutoMesh`; the app dials only a
machine whose link it ended because its queue was full), and the bytes in
and out of `Session_Message` / `Net_Out`. `LOBBY` and `POS` go `PT_FAST`, everything else `PT_RELIABLE`.
`BT_PROTOCOL_VERSION` is in `core.h`; layouts are in the header comment of `session.c`. All multi-byte
fields are big-endian through `net_wire.c`. A machine with another protocol version is shown in the lobby as "other version".

### Global State

`gGame` (`app.h`): screen, window measurements, tile size, `deltaTicks`. `gC` (`core.h`): lobby, roster,
match and round. Screens read `gC` and write only the local choices and inputs.

### Tests

```bash
make -C tests check   # CMake: ctest (units, layers, test_sim), then the health target; JOBS=2 at a time
make -C tests soak    # test_sim with 20000 seeds and 3000000 fuzzed messages
cmake --build build-tests --target mutants   # hours: do the tests notice a broken rule? notes/mutation.md
```

Small and quick, one rule each: `test_rules.c` (limits of a round), `test_edge.c` (outside input),
`test_tilemap.c` (fair maps), `test_powerups.c`, `test_tips.c` (what a player is told), `test_cases` (the situations in `test_sim.c`).
`test_digest` keeps numbers for whole matches and robots: if you change a rule or a robot on purpose, write
down the new ones it prints, and say so in the commit; if not on purpose, it has found a fault.

`tests/test_sim.c` runs up to four complete machines, five with the server, over a fake network (latency, UDP loss, reordering,
crashes, walk-outs, cut links, late joins, mixed speed classes and frame rates) with bots playing, and
checks that they agree every round. `SIM_SEED`/`SIM_SEEDS` choose seeds; `SIM_TRACE=1` prints rounds,
`=2` every state change. ctest runs it in nine parts (`known`, `served FIRST N`, two of `fuzz SEED N`, four of `matches FIRST N`, `wrapped FIRST N` with a long of 32 bits). `BT_AUTOPLAY="machines=3,bots=1,bestof=3,level=1,map=0,local=1"` makes an SDL
client play a match unattended and log `RESULT` lines.

The `health` target runs lizard (15 branches, 80 lines, 7 parameters; exceptions in
`tools/lizard-whitelist.txt`), cppcheck, jscpd for clones, shellcheck, ruff for the Python, and clang-tidy (`.clang-tidy`) on
the files that need no SDL. The others and scan-build need its headers: `tools/static-analysis.sh`. A
finding is mended, or excused with its reason where it stands.

### Tooling

CMake builds, ctest tests, small jobs on Mac file formats are C (`tools/macfile.c`), shell only calls
other programs. What is Python, and why it stays:
- `tools/art/scene.py`: Blender has no other script language.
- `tools/art/*.py` and `tools/png2pict.py`: numpy and Pillow programs that draw and reduce the art, run only
  when the art changes, in a container without a C compiler. Every committed picture depends on their exact
  output, so they are ported only together with new art.
- `tests/test_art_resources.py`, `tests/test_png2pict.py`: read that output back, with Pillow.
- `tools/make-sdl-font.py`: draws the font once, with Pillow.
- `tools/lacking.py`: takes resources out of a program, for `tools/smoke-lacking.sh`; it runs beside the emulators, in a
  container without a C compiler.
- `notes/council/score.py`: adds up a review's answers; no build or test uses it.

## Code Style

- C89/C90: no `//` comments, no mixed declarations, no VLAs, no stdint.h
- All memory allocated at init time — no malloc during gameplay
- GetKeys() for input polling — never use keyDown events for movement. `Input_GetIntent()` gives a player's direction and bomb: a direction key counts while it is held, or when it was tapped since the last frame (the accumulated edges); of several held the newest counts (`input_order.h`). Menus ask `Input_WasKeyPressed()`.
- WaitNextEvent(sleep=0) — never yield CPU in the game loop. During a round it is called twice a second, not every pass: each call costs an SE under MultiFinder about 20 ms
- GWorld double-buffering — draw to offscreen, CopyBits to window
- PeerTalk poll-based — call PT_Poll() every frame

## Known Platform Gotchas

**Mac SE (System 6)**: No Color QuickDraw. `NewCWindow` unavailable — use `NewWindow` fallback. GWorlds are 1-bit (monochrome). System 6 has no Gestalt — use `SysEnvirons` if needed.

**PPC toolchain**: File is `retroppc.toolchain.cmake`, NOT `retro68.toolchain.cmake`. `CMAKE_SYSTEM_NAME` is `RetroPPC`.

**MaxApplZone/MoreMasters**: MUST be called before ANY Memory Manager calls. First thing in `InitToolbox()`.

**C89 + clog**: clog uses variadic macros (C99). Do NOT use `-pedantic` (it warns at every call). Use `-Wall -Wextra` only.

**OT linker**: PPC OT builds link `OpenTransportAppPPC` + `OpenTransportLib` + `OpenTptInternetLib`. PeerTalk links them PRIVATE, so FuseBots must link them too (static lib deps don't propagate).

**Byte order**: classic Macs are big-endian and modern hosts are not. Every multi-byte wire field goes
through `net_wire.c`, a byte at a time; never send a raw struct.

**Mac SE performance**: measured figures and the method are in `notes/performance.md` (busy scene 6.6 fps, quiet 12.0 on the real machine, 2026-12-22). Keep Toolbox traps out of hot paths. Direction input must use accumulated edges: at these rates a quick tap can complete entirely between frames.

**SDL2 build seam (`BT_POSIX`)**: no Toolbox at all. `game.h` is the Toolbox header (Apple's headers) and only `main.c`, the classic backends and the timing builds may include it; everything shared uses `app.h`, `core.h` and `renderer.h`. The screens draw only through `Renderer_` calls. `sdl_backend.h` carries SDL types between the SDL backends: never include it from shared code. The host build enforces this (`cmake/sources.cmake`).

**FUSEBOTS_DEBUG**: CMake option (default ON). When OFF, adds `-DCLOG_STRIP` causing all `CLOG_*` macros to expand to `((void)0)`. clog library still linked (PeerTalk depends on it). `FUSEBOTS_NETLOG` (default OFF) also broadcasts the log to the network. Guard `clog_init`/`clog_set_file`/`clog_set_network_sink`/`clog_shutdown` with `#ifndef CLOG_STRIP`.

## Reference Books

Six classic Mac game programming books in `books/`, a local folder that git ignores and GitHub does not have — consult before implementing any subsystem:
- **Black Art of Macintosh Game Programming (1996)** — primary reference
- **Tricks of the Mac Game Programming Gurus (1995)** — tile games, GWorld tricks, CopyBits optimization
- **Mac Game Programming (2002)** — keyboard polling, collision, dirty rectangles
- **Macintosh Game Programming Techniques (1996)** — menus, GWorlds
- **Sex, Lies, and Video Games (1996)** — buffered animation, CopyBits benchmarks
- **Macintosh Game Animation (1985)** — historical reference
