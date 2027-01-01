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
time, time between rounds, heap and stack low-water marks (the bench marks a
run FAILED above three quarters of the stack; window updates are left out,
since QuickDraw sizes its scratch there by the stack that is free), program size,
network bytes and messages per second.

Built so far (`src/profile.c`): one scene, four players with long blasts and
shields at the hardest bot level, the first 600 frames of play at a fixed
step. It logs net, input with sound, update, bots, drawing and copy to screen
(median, 95th percentile, worst) and a check figure that two runs of the same
game must share, then quits. The classic benchmark below also shows free memory
and stack use, and an unattended match (`src/matchstat.c`) counts messages and
bytes. Not built: the frame plan as its own figure, sudden death and bots alone
as scenes, start-up and between-round times.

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
not all met: the SE reaches 12.0 in the quiet scene and 6.6 in the busy one.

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

## Mac SE round, 24 December 2026 (emulated)

All figures here are from the benchmark on an EMULATED Mac SE under System
6.0.7. It counts 68000 cycles and repeats exactly, but it does not model the
wait states of screen memory, and gives about 1.45 times the frame rate of the
real machine. No real SE has run this code yet: the last real figures are those
above, 12.0 quiet and 6.6 busy. The target stays 10 busy on the real one, about
14.8 here, and is not reached here either.

Ticks for the 200 frames, quiet / busy. Each line is one commit:

| Step | After it |
|---|---|
| Where this round began | 707 / 1223 |
| Packed sprite cells: four rows to a turn of the loop | 706 / 1219 |
| Frame plan: a third less work per sprite | 692 / 1178 |
| Restoring floor: one pass over the grid, no call per block | 669 / 1131 |
| Showing tiles: the same | 640 / 1078 |
| Sprites: one loop over the frame's list, no call chain per sprite | 629 / 1043 |
| Robots: the danger map in fewer steps, same decisions | 629 / 1033 |
| Sound: a copy instead of the ROM's resampling loop | 553 / 890 |
| With the design and engineering fixes merged | 553 / 880 |

Both ends were measured again with the Sound Manager version fix in: 707 / 1211
with those fixes but without this round's work, 553 / 880 with it. All builds
measured, before and after that fix, took the Sound Driver path (the log says
"Sound: using the Sound Driver").

The title's sparks were measured apart: a step took 185 ms where one was due
every 133 ms. Redrawing only their squares made it 57 ms, and on the SE they now
step half as often.

The pictures are the same: a hash of 16 bands of the screen after every one of
the 400 frames matched between the code before and after, with the items' bob
started at zero in both. It runs from launch, so without that two runs of the
SAME code can differ by the items' phase. Do not take that for a drawing fault.

In ms a frame, first and last:

| | Quiet | Busy |
|---|---|---|
| Frames a second | 16.9 to 21.6 | 9.8 to 13.6 |
| Rules | 20.6 to 17.7 | 26.7 to 24.1 |
| of it: robots | 9.7 to 8.0 | 12.8 to 10.8 |
| Drawing, all | 36.1 to 25.9 | 72.3 to 46.6 |
| of it: restoring floor | 7.2 to 4.0 | 15.9 to 9.8 |
| of it: sprites | 4.8 to 3.9 | 16.2 to 10.8 |
| of it: side panel | 2.6 to 2.7 | 5.9 to 5.2 |
| of it: to screen | 7.8 to 3.9 | 12.6 to 5.6 |

Phases are added up from the 1/60 s clock, so they wander by 1 to 3 ms between
builds. Ticks for the whole scene do not, except that which sounds play depends
on the clock: about 5 ticks. A build with sound off is the better judge of a
small change.

What we learned:

- **Sound was the largest single cost**, and in no phase of its own: the Sound
  Driver's interrupt, about 25,000 cycles a tick, was spread over all of them.
  With sound off the game took 520 / 827 ticks where it took 629 / 1033 with
  it. It also explains much of the drawing and rules time that no phase named.
  `Fill()` in `sound_mac.c` now does that work, only with the driver found in
  the SE's ROM. The longer samples cost 62 K of heap. On the emulator the
  sound buffer held the driver's own samples in every tick compared. It has to
  be heard on a real SE before a release. To go back to the driver's own, make
  `FindDriverFill()` leave `gDriverFill` NULL: nothing is replaced then.
- The rest was calls: getting to a 24-row copy cost as much as the copy.
- The benchmark's own timers take about 6% of a busy frame, 8% of a quiet one.
  They are in all figures here, and not in a release build.

Tables: 180 bytes for the packed cells' index.

Tried and dropped:

- Working out sprite overlaps only for sprites on more than one tile: no gain
  in three versions (523 / 830 against 520 / 827, sound off).
- The driver's other two synthesisers: four-tone is no cheaper than free-form,
  and square wave would change how the game sounds.

Largest costs left, busy: rules outside the robots (13 ms, a long tail with
nothing above 2.5% of the frame), robots, sprites, restoring floor.

## Mac SE, second round, 24 December 2026 (emulated)

The same emulated Mac SE and the same reservations as above. No real SE has run
this code: its last figures are still 12.0 quiet and 6.6 busy.

The benchmark itself was wrong first. The clock at launch went into the round's
seed, so two builds could play different matches, up to 4% apart. It now plays
the same one every time and reports a check figure for each scene; only runs
with the same check figures compare. The code the last round ended with takes
564 / 910 ticks in this match (553 / 880 was in another).

Ticks for the 200 frames, quiet / busy. Each line is one commit:

| Step | After it |
|---|---|
| Where this round began | 564 / 910 |
| Panel: the shield's mark alone, a glyph by its runs | 562 / 875 |
| `-O3` for `screen_game.c`, `anim.c`, `renderer.c`: 19 K of code | 553 / 857 |
| Showing tiles: one alone goes as longs | 551 / 850 |
| Panel: slots compared a long at a time | 544 / 844 |
| Sounds and the log: out at once when there is nothing | 541 / 840 |
| Showing the frame: five ROM calls fewer | 536 / 836 |

That is 21.2 to 22.3 frames a second in the quiet scene, 13.1 to 14.3 in the
busy one: 5% and 8% less time. The matches were the same in every step, and so
were the simulated ones on the host. No tables.

The target, about 14.8 here for 10 on the real one, is still not reached.

The benchmark's own phase timers are in all of these. With them taken out, the
code of the `-O3` step took 508 / 810, not 553 / 857. That is no gain, only what a release build is spared;
the real SE's figures were taken with the timers in, so compare with those.

Tried and dropped:

- Copying four tiles in a row at once: 571 / 888 against 562 / 875. Runs that
  long are too rare to pay for looking.
- `-O3` for `frameplan.c` and `blit1.c`: no gain, 540 / 947 against 538 / 943
  in another match.

Not tried: drawing a sprite that covers a whole tile straight from the clean
floor, in place of restoring and then drawing. By counting cycles it would save
1 to 2% of a busy frame, for a second format of the packed cells.

Nothing stands out any more. The largest parts of a busy frame are drawing
sprites (13%), copying tiles (12%), the ROM (11%) and the frame plan (7%); the
rest is a long tail with nothing in the rules above 3%.

## Mac SE, third round, 24 December 2026 (emulated)

**Measured on the emulator only.** The real SE's last figures are still those of
22 December, 12.0 quiet and 6.6 busy, with much older code. The emulator does
not model the wait states of screen memory, so a gain here need not be the same
gain there.

Ticks for the 200 frames, quiet / busy, in the same match as the round before:

| Step | After it |
|---|---|
| Where this round began | 534 / 834 |
| The game's state at a fixed address, not behind a pointer variable | 526 / 824 |
| Sound: a shorter wait in `Fill()`, 5/16 ms for 7/16 | 523 / 819 |
| Frame plan: a sprite that moved is paired without a search | 521 / 817 |
| Frame plan: most sprites stand on one row of tiles | 521 / 815 |
| Sprites: less to do before the first row, rows written out | 517 / 804 |
| Tile copies written out, row by row | 514 / 798 |

That is 23.3 and 15.0 frames a second on the emulator. The aim was 806 ticks or
fewer in the busy scene, about 14.8 a second, since at the two machines' ratio
in the past (about 1.45) that would be 10 on a real SE. That is a sum, not a
measurement: whether a real SE reaches 10 has to be seen on one.

The matches played were the same in every step. No tables were added; the code
grew by about 0.8 K.

`Fill()` runs just behind the sound hardware. It now writes its first word about
1,190 cycles after the interrupt and stays about 900 cycles ahead of what is
being played, on the emulator. Listen for clicks on a real SE.

Tried and dropped:

- Sprites that cover a tile drawn straight from the clean floor, without
  restoring it first: 535 / 833 against 534 / 834, for 18.7 K more memory.
- Looking through the sprites in order before chaining them: 520 / 817 against
  521 / 817.
- Other compiler flags (no ivopts, no PRE or GCSE, register renaming, region
  allocation): none gained. Link-time optimisation stops the compiler with an
  internal error.

## GameKit and PeerTalk 2.0, 24 December 2026 (emulated)

Ticks for the 200 frames, quiet / busy:

| Step | After it |
|---|---|
| Where it began | 512 / 784 |
| PeerTalk 2.0's callbacks | 512 / 785 |
| `GkBits1_Copy` for `Copy_Rect` | 512 / 783 |
| `GkBits1_Cell` for `Blit1_Cell` | 512 / 785 |
| `GkFull` for `fullscreen.c` | 512 / 785 |
| `GkTime_Micros` in the timing build | 489 / 763 |
| `GkFile` for the choices | 489 / 762 |

**The game is no faster for it.** `GkTime_Micros` reads the tick counter where
`Prof_Clock` called `TickCount()`, a trap, twice a phase: the measuring costs
less. Compare later figures with 489 / 762, never with those above. The bench
played alone, so PeerTalk had no messages to deliver. A tick either way is noise.

## Speed round, 25 December 2026 (emulated)

Ticks for the 200 frames, quiet / busy. The order in which robots move now goes
round from tick to tick, so other matches are played than before: compare from
477 / 853 on.

| Step | After it |
|---|---|
| The round's start; then the moving order goes round | 481 / 823; 477 / 853 |
| Pickups taken are looked at only when one goes | 468 / 846 |
| Bombs from the rules' list; panel and near misses only on a change | 458 / 838 |
| Sound filler without a wait, 12 words of lead in place of 18 | 450 / 819 |
| No long multiplies in a step; a bare tile told by one byte | 443 / 813 |
| Frame plan: runs of sprites that stayed, in one short loop | 437 / 798 |
| Danger kept as which blast comes first, not as times | 429 / 775 |
| A sprite with a new picture in its old place in the short loop too | 426 / 768 |
| Flames, then pickups, listed in one loop | 423 / 745 |
| Loops over other machines end at the last there has been | 417 / 739 |
| Tiles that are not set passed over three times as fast | 409 / 723 |
| Bare floor passed over, pickups rolled as the round is set up | 406 / 720 |

That is 29.5 and 16.7 frames a second on the emulator; the slowest busy frame
fell from 166 to 133 ms (the clock counts in steps of 16.7). In it every row is
on fire at once: 26 ms go into the sprites' rows, 16 into tiles and 12 into the
plan. That is the price of the picture, not of drawing anything twice: counted
in the two slowest frames (9 ticks each), of 72 and 82 sprites 63 and 51 are
new, have moved or show another picture, 35 and 33 of them flames that just
caught or changed; 45 and 46 tiles of the 195 are restored. Only 3 and 7 are
drawn although they are unchanged, because something changed over the same tile,
and 0 and 3 of those are flames. The timing itself costs about 2 ms a frame, which a release does not pay.
None of it was measured on a real SE. Listen there for clicks: the filler runs
closer behind the sound hardware than before.

Tried and dropped:

- The robots' maps cleared eight longs a turn: 442 / 812 against 443 / 813.
- Four tiles side by side copied in one: 410 / 724 against 407 / 720.
- Both ways to look for a sprite out of `Pair()`: 412 / 729 against 410 / 724.
- The tile copies in one piece of assembler: 411 / 727 against 408 / 724.

## Budget round, 25 December 2026 (emulated)

Ticks for the 200 frames, quiet / busy; the matches are the same in every row.

| Step | After it |
|---|---|
| The round's start | 405 / 725 |
| GameKit's speed branch, nothing of ours changed | 405 / 725 |
| `-fwrapv`: clocks may run over their end | 401 / 724 |
| Fire marked for every bomb, power-ups named when first picked up | 501 / 788 |
| The name stamped into the top row, once, not drawn in each frame | 411 / 740 |
| Round 7's pictures: a floor's shade ends where its neighbours' do | 420 / 771 |
| Only tiles beside a changed one are looked at again | 415 / 760 |
| Three calls for a long divide or multiply gone | 412 / 756 |
| Tiles that are never drawn over the field not laid out for it: 15 K less memory | 412 / 754 |
| Alone, the game can be paused | 412 / 753 |
| The shield is a dome of 15 rows, no longer four arcs over 36 | 413 / 746 |

Of the new pictures only the shield cost time in play: with the old marks or the
old robots it stayed 412 / 754, with the old shield it was 411 / 741. A cell is
drawn from its first row to its last, so what counts is how tall a picture is,
not how much of it is empty.

Without the names it is 408 / 736: the other 7 / 12 are what the marks for every
bomb cost. The names were outlined words, for which QuickDraw takes 25 ms a
frame. Kept as a picture and put on in each frame they still took 451 / 761.

Tried and dropped:

- `GkBits1_Packed` for `Blit1_DrawList`: 405 / 727 against 405 / 725, and again
  412 / 745 against 411 / 740.
- `GkWire` for `net_wire.c`: 384 cycles for 16 bits written and 318 read, against
  200 and 170. Our messages are read at fixed places, `GkWire` minds the end of
  the message at each. `OnPos` and the like check the length once.

`-fno-fold-mem-offsets` (a pass of GCC 16.1 that writes to wrong addresses on a
68000) costs nothing: 451 / 761 with it, 451 / 760 without.

What it may cost is in `tests/budget.txt` now: cycles of ten routines and of the
rules on a simulated 68000, and the program's size, by `ctest` in the 68k build;
the bench by `tools/bench-se.sh`.

### Where a busy scene goes

`PROFILE=1 tools/bench-se.sh` on the tree at 411 / 740: 400 samples, 27 ms apart,
of the busy scene. Shares of the time, each with what it calls:

| Routine | Share |
|---|---|
| Drawing the field (`Game_Draw`) | 54.5 % |
| - plan, restoring and sprites (`FinishSprites`) | 28.8 % |
| - - the sprites' rows (`Blit1_DrawList`) | 12.3 % |
| - - tiles restored (`Copy_Tiles`) | 6.8 % |
| - - the plan (`Plan_Resolve`) | 6.3 % |
| - tiles to the screen (`Show_Tiles`) | 4.0 % |
| The rules (`Round_Tick`) | 19.8 % |
| - what robots plan (`Bot_Plan`) | 5.3 % |
| - how far blasts reach (`Round_Arms`) | 5.0 % |
| Animations, near misses and the rest of the update (`Screens_Update`) | 7.0 % |
| The ROM, called from anywhere | 9.8 % |

### The slowest busy frame

Looked into with a sample every millisecond (7,834 cycles), 7000 of them from the
busy scene, council-r9 and this round's tree in the same way. A chain goes off, so
in one frame crates break, tiles change and every flame is new. Where the slowest
picture goes, in thousand cycles, each routine without what it calls:

| Part | council-r9 | Now |
|---|---|---|
| The rules: the chain, the danger to robots, moves | 242 | 250 |
| ROM, system and the sound at interrupt level | 188 | 211 |
| The sprites' rows, nearly all of them new flames | 172 | 164 |
| The frame plan | 156 | 164 |
| The background drawn anew | 117 | 86 |
| Tiles restored and shown | 109 | 109 |
| Finding what to draw | 70 | 101 |
| **The picture** | **156 ms** | **153 ms** |

That is one picture of each, so small differences mean little; only the
background's comes from a known change. Two parts were taken on:

- **The background.** A wall's or crate's picture does not hang on its neighbours,
  so only floor beside a change is looked at again, and a row that did not change
  is known by four comparisons.
- **The frame plan.** Flames are added row by row, so their order says which are new
  without a search: a chain's plan took 80,000 cycles instead of 99,000 on the
  simulated 68000. In the bench both scenes were slower with it (416 / 751 against
  415 / 747) and the slowest picture no shorter. Taken out again.

By the bench, which counts in ticks of 16.7 ms, the slowest picture is 150 ms
before and after, and the next longest take 120. No part left is done twice. A
chain spread over two frames would do it, but players on other machines would see
two chains.

## Tenth round, 25 December 2026 (emulated)

The bench is steady: padding of 600 bytes changes nothing, so a difference of one
tick is one. Each step alone, quiet / busy:

| Step | Ticks |
|---|---|
| Before (council-r9) | 411 / 743 |
| The border stirs | 414 / 744 |
| The panel as a list, the background as above | 415 / 747 |
| Panel items without `memset` and `SetRect`; its places asked for only when due | 413 / 744 |
| Words that begin at their place are not measured | 412 / 743 |
| `sprintf` for whole numbers alone | 412 / 743 |

That `sprintf` is newlib's own; the usual one brings code and tables for numbers
with a fraction. Without it the code is 33 K smaller, data and zeros 940 bytes, and
the SE has 2,641 K free where it had 2,608.

The figures up to council-r9 were made with clog 1.5.1 and a PeerTalk near the
pinned one. `tools/build-classic.sh` now says when a library is not at its pin.

## Eleventh round, 26 December 2026 (emulated)

What nothing calls no longer goes into the 68k program (`--gc-sections`): 41 K less
code, 64 K more memory free on the SE.

**The longest picture**, a chain that breaks crates, is no longer one. The SE shows
the fire, then the ends of its arms, then what it broke, then the panel, each a
whole picture (`NewTiles` in screen_game.c); a mark on the floor stays until the
arm's end burns there. A slow Mac's robots think in the tick after a blast, which
changes the matches played, so the last four rows are of another match than the first
two. Each step alone, ticks for 200 pictures quiet / busy, and the longest busy one:

| Step | Ticks | Longest |
|---|---|---|
| Before | 412 / 745 | 150 ms |
| `--gc-sections` | 413 / 745 | 150 ms |
| Arms' ends one picture later, known by a list of what burnt before | 414 / 755 | 150 ms |
| The same, known by the time the flame has left | 413 / 748 | 150 ms |
| And the broken crates one later | 413 / 750 | 133 ms |
| Robots think in the next tick | 408 / 710 | 133 ms |
| Of these the arms' ends taken out again | 407 / 709 | 150 ms |
| The ends back; marks and panel later as well | 406 / 705 | 133 ms |
| A background tile copied straight (`Copy_Tile`) | 405 / 702 | 133 ms |
| The crates two pictures later, the panel three | 405 / 696 | 116 ms |

A real SE takes 150 ms where the emulator says 116 ("A real Mac SE" below): the
goal is 150. What is left in such a picture is spread wide: the sprites' rows
some 20 ms, the plan 16, tiles restored and shown 12, the rules 10 to 15.

## Sound on the SE: our own filler stays, and there is no music yet

GameKit's `gk_sound.h` was tried in place of our filler (26 December 2026). Ticks
for 200 pictures quiet / busy, limits 407 / 700:

| Filler | Ticks |
|---|---|
| Ours: a tick of samples ready doubled, copied by `movep.l` | 405 / 697 |
| `GkSnd_Words`: each of 185 samples doubled as it is copied | 412 / 715 |

By counting cycles that is about 5,900 a tick against 3,560. Ours costs memory
instead: the doubled copies of the effects.

Then GameKit got `GkSound_Quick`, which doubles at loading as ours does. The
bench was begun at four places within a tick, as which picture waits for the
next tick depends on it. Ticks quiet / busy, and the slowest busy picture:

| Begun after | Ours | `GkSound_Quick` |
|---|---|---|
| 0 | 404 / 696, 116 ms | 404 / 693, 116 ms |
| 600 turns of a loop | 405 / 696, 116 ms | 404 / 694, 133 ms |
| 1,200 | 405 / 696, 116 ms | 405 / 694, 116 ms |
| 1,800 | 405 / 697, 116 ms | 405 / 694, 116 ms |

It is quicker on the whole, but one picture in 200, the longest, may come a tick
later. The longest picture is what is open on the SE, so ours stays. Tried twice, on 26 December 2026
and on 1 January 2027 (GameKit a2cc307).

Colour Macs play their music through GameKit. The SE has none yet: GameKit's
player for it needs the sound buffer that our filler writes, and two cannot share
it. With `GkSound_Quick` it had music in a trial, so
it gets both once the longest picture allows it.

## The cards after a round and a match, on an SE

Until 1 January 2027 the bench stopped at play, and nobody had measured a card. At
ten ticks to a picture by the game's clock, the emulated SE took 45 ticks a picture
on average and 80 for the longest. Each step of the confetti drew some twenty small
places again, and for each picture the whole card was worked through and mostly
clipped away. Longest picture of a card that stands, in ticks:

| Step | Average | Longest |
|---|---|---|
| Before | 45 | 80 |
| Confetti laid over the finished card, before bare wall only (`Renderer_Slips`) | 27 | 54 |
| One robot, its cups or the spark a picture, in turns (`OneATime`) | 21 | 28 |
| Frames, words and columns outside the changed place skipped unmeasured | 6 | 14 |
| A robot and its cups in different pictures | 6 | 10 |
| The same in less code (the code limit stays at 323,000) | 6 | 11 |

The bench now measures 16 pictures of each card, limit 12 ticks; the building of a
card, four pictures, is not in it. Of the steps the first two rows were run over 28
pictures a card, which took in the start of the next round as well. Confetti no
longer falls in front of the signs and robots on an SE. Colour Macs are as they were: see below.

Play, begun at four places within a tick, before and after: 404 to 405 and 405 to
406 ticks quiet, 695 to 697 and 696 to 697 busy; the longest quiet picture 66 or 83 ms
with either, by the place, the longest busy one 116 and 116 to 117.

## The card after a round, on a Mac II

On an emulated Mac II (68020, 16 MHz, 256 colours) nobody ever saw this card: the
field stood still, the screen went black, the next round was there. The card was due
90 ticks after the round, the next round at 300, whatever had been drawn. Of that time

- reading in the card's art took all, and more: about ten seconds, seven of them for
  the big robots. It was let go for each round, however much memory was free;
- a picture of a card takes 60 to 111 ticks, 69 on average;
- the first ones had the opening circle on them, small or still shut.

Now:

- The art stays in during a round when 1 MB is free besides (`KEEP_SPARE`). This Mac II
  has some five.
- No opening or closing circle when a picture takes four ticks or more on average,
  until it is under three again (`slow` in `src/anim.c`): measured, whatever the
  processor is.
- A card is up for at least 170 ticks from its first picture without a circle
  (`Session_CardSeen`). A referee begins the next round no sooner. On any other
  machine the START waits until then, 540 ticks after the round at the latest. The
  others count down only when all are READY, or after 300 ticks, so they wait too:
  no new message. Play begins for all within one picture of the slowest. Somebody's
  Return (a START well before the 300 ticks) is taken at once, as before.

A slow colour Mac without that 1 MB still reads the art in after each round. Nothing
is heard or sent meanwhile, and after 300 ticks of silence the others go on without it.

The patch saving the SE has (`Renderer_Slips`, one part a picture) is not in the
colour drawing yet: each picture is the whole card again. Play on a Mac II: 1,731
ticks for 200 quiet pictures (6.9 a second), 4,395 for 200 busy ones (2.7 a second).
`tools/bench-colour.sh` measures all this in some seven minutes.

## A real Mac SE, 1 January 2027

The bench, 200 pictures a scene, at 5309dc8:

| | quiet | busy |
|---|---|---|
| ticks | 478 | 829 |
| pictures a second | 25.1 | 14.4 |
| longest picture, ms | 100 | 150 |

The emulator says 405 and 697 ticks for the same, so a real SE takes 1.2 times as
long now, not the 1.45 of the older code. On 22 December it made 12.0 and 6.6.

## The smallest partition, 1 January 2027

An emulated 4 MB Mac SE under MultiFinder with the minimum of 1296 K: 124,160 bytes
free after PeerTalk's 8 links, and 99,056 after each of a match's seven rounds, the
same each time. The match ended and the game quit. Other sizes, which were started
but not played, are in `resources/fusebots_size.r`.

## Open

The longest picture: 150 ms on a real SE, at the goal and not under it.
