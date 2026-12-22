# Performance stage

Runs when the 2.0 features are merged and before release, over FuseBots,
PeerTalk and clog, on every supported machine and build. Then fix forward.

## Rules

1. Measure first. No change is kept without a before and after figure from an
   optimised build of the same scene, several runs each.
2. A 68k or PowerPC speed figure counts only from the real machine. Emulators
   show relative cost and memory, never frame rate.
3. Same game everywhere: the simulated matches must give byte-identical results
   before and after, and drawing changes must give the same pixels.
4. Plain code off the hot paths stays plain. Revert what gains nothing.

## What to measure

A timing build (compiled out of releases) replays one fixed, seeded four-player
round and logs, per phase: input, network, rules, bots, frame plan, draw, copy
to screen, sound. For each: median, 95th percentile and worst. Also start-up
time, time between rounds, heap and stack low-water marks, program size,
network bytes and messages per second.

Built so far (`src/profile.c`): one scene, four players with long blasts and
shields at the hardest bot level, the first 600 frames of play at a fixed
step. It logs net, input with sound, update, bots, drawing and copy to screen
(median, 95th percentile, worst) and a check figure that two runs of the same
game must share, then quits. Not built: the frame plan as its own figure, the
other scenes, start-up and between-round times, memory and network counts.

- Classic: `cmake -DFUSEBOTS_PROFILE=ON` builds `src/bench.c` in place of
  `profile.c`. It needs no network or keyboard: 200 frames of a round's start,
  then 200 of a busy scene (four shields, long piercing blasts), then a screen
  with average and worst frame rate, ms per phase, free memory and stack use,
  also saved as `FuseBots Bench` beside the program. A key or click quits.
- Linux: `PROFILE=1 OUT=build-profile bash tools/build-sdl.sh`, run it.
- OS X PowerPC: `PROFILE=1 OUT=build-osx-profile bash tools/build-osx-ppc.sh`,
  read `~/Library/Logs/FuseBots Log`.

Scenes: quiet round; four players with four large blasts, shields and
crumbling crates; sudden death; bots planning at the hardest level.

| Build | Machine | Target in the busy scene |
|---|---|---|
| 68k MacTCP, SE | Mac SE, 8 MHz, 4 MB | 10 fps at worst, 15 typical |
| PPC MacTCP | 6200, 6400 | 60 fps (the `FRAME_TICKS` cap) |
| PPC Open Transport | Mac OS 8/9 | 60 fps |
| OS X PowerPC | G4 10.4; G5 10.3, 10.4, 10.5 | display rate, spare CPU |
| Modern Mac, Linux | | display rate, low CPU when idle |

The other 68k colour Macs share the 68k build; we have none to time, so say so.

## Data-oriented design: candidates, to be proved by the timings

The board is already flat byte arrays in one static `Core`. Look at:

- **Work lists instead of scans.** Keep short lists of live bombs, flame cells
  and crumbling cells, so a tick costs what is happening, not the board size.
  A 68000 has no data cache: fewer reads and no multiplies are what count.
- **Hot and cold apart.** `Actor` mixes per-tick fields (position, facing,
  timers) with roster and network bookkeeping. Split if the 603's small cache
  or the 68000's addressing shows a gain.
- **One index per cell.** `[row][col]` on several grids costs a multiply or
  shift each; use one cell index and neighbour offsets, with row starts in a
  table.
- **Batches by kind.** The frame plan emits draw commands grouped by sprite
  sheet, so the renderers run one tight loop per kind.
- **Dirty cells only.** Merge neighbouring dirty cells into long-word aligned
  spans before copying to the screen.
- **Work out once.** Tables for row addresses, shifted 1-bit sprites and
  masks where the SE's memory allows; report the bytes each one costs.
- **Spread the peaks.** Bot planning a few cells per tick, never a whole
  search in one frame.
- **PeerTalk and clog.** Copies per message, polls that find nothing, and
  logging cost when a level is switched off.

## Order

1. Timing build, and baselines on Linux and the emulators.
2. Baselines on the real Macs, in the same session as the 2.0 hardware tests.
3. A read-only review per repo ranks hot spots against the timings.
4. Fix the largest first, one change at a time, all gates green.
5. Real Macs again; before and after figures go in this file.

## Results, 22 December 2026

Real machines, the `bench.c` self-test, average frames a second in the quiet
scene and in the busy one.

| Machine | Before | Now | Notes |
|---|---|---|---|
| Mac SE | 3.5 / 1.7 | 12.0 / 6.6 | slowest single frames 8.1 / 4.7 |
| Power Mac 6400 | 29.5 / 26.6 | 50.6 / 38.9 | "before" was capped at 30 |
| Performa 6200 | 27.2 / 20.6 | 40.6 / 25.0 | "before" was capped at 30 |

The PowerPC figures predate the kick and the row masks. The targets above are
not all met: the SE is near 15 in the quiet scene but under 10 in the busy one.

What an SE frame costs now, in ms, quiet / busy:

| Drawing, all | of it: restoring floor | sprites | side panel | to screen | Rules | of it: robots | Events |
|---|---|---|---|---|---|---|---|
| 46.1 / 96.4 | 8.8 / 22.1 | 6.0 / 23.0 | 4.8 / 7.3 | 7.8 / 15.3 | 30.5 / 42.6 | 15.0 / 21.1 | 4.4 / 8.1 |

What paid off:

- Changed tiles as one bit mask per row, and `Core.lit` for rows with flames.
- Copying rows of the 1-bit field directly, with no CopyBits in play.
- Asking for events twice a second in a round, or at once when a key waits:
  every WaitNextEvent on an SE under MultiFinder gave away about 20 ms.
- Fewer datagrams. MacTCP on the SE takes about 15 ms to receive one and 10 to
  send one, whatever its size, so a slow Mac hears positions from the referee
  only, five times a second, and few lobby messages.

What did not: nothing is left above 10% in a sample of the SE's time. The two
largest are the row copy and the sprite blit, both already in assembler.
