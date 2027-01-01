# Power-ups

Every power-up is a shared rule. What lies under a crate comes from the round
seed, the referee grants each pickup, and the owner of a bot's hit is the
referee, so a Mac SE and a modern Mac always agree. Nothing here may depend on
frame rate, tile size, colour or sound.

| # | PW_ / ART_POWER_ | Effect | Limit |
|---|---|---|---|
| 1 / 0 | FLAME  | blast reaches one tile further | RANGE_MAX |
| 2 / 1 | BOMB   | one more bomb at a time | BOMBS_MAX |
| 3 / 2 | SPEED  | walk faster | SPEED_MAX |
| 4 / 3 | SHIELD | takes one hit for you, then breaks | one at a time |
| 5 / 4 | PIERCE | your blasts go through crates, breaking each, and stop at walls | on or off |

There is no animal to ride: the shield does that job, and is simpler.

There is no GHOST (walking through bombs): nobody walks through a bomb. Its 3
in 100 crates went to flame, bomb and speed, one each, so as many crates hold
something as before.

## Bombs are in the way
Geometry only, and only the owner of an actor applies it. A tile with a bomb
cannot be stepped into. An actor already overlapping one (the bomb landed
under it) may step off any way if its middle is on that tile; otherwise it may
back away or stand, never go further in.

## Rules
- **Blasts destroy pickups.** One lying uncovered on a tile a blast reaches
  is destroyed, and the flame carries on past it. The one whose crate that
  blast (or the same chain) breaks survives, and stays safe while those flames
  burn. The referee decides: BLAST lists the tiles whose pickup it destroys,
  SYNC carries them as taken, and a pickup is granted or destroyed, never both.
  Bots dash for one a coming blast would burn when they can get there and out,
  and don't bomb crates where that would burn one they want.
- All last until the end of the round. A pickup you already have at its limit
  still disappears and still plays its sound.
- **Shield.** A hit breaks it instead of killing. For SHIELD_SAFE_TICKS (90)
  afterwards that player cannot be hurt by flame, so the same blast or a chain
  cannot kill straight after. A sudden-death wall kills through a shield.
  One machine decides each hit, as for deaths, and tells the rest; a lost or
  late message must never leave machines disagreeing for longer than a SYNC.
- **Pierce.** Belongs to the bomb when it is placed, not to the player when it
  goes off. BLAST has to carry every broken crate, or enough to work them out.
- Carried in SYNC, so a late joiner and a new referee know them.
- Bots want them, value a shield most when they have none, and don't waste one.
- Every round hides exactly 2 shields under crates (1 with two players), placed
  from the round seed, so they are never missing and every machine, late
  joiners too, agrees where they are.
- Drop rates for the rest, of 100 crates: flame 12, bomb 12, speed 8, pierce 3,
  kick 4.  The seed lays 22 to 84 crates (`test_tilemap` prints the
  range of each map), so with 60 about 7 flame, 7 bomb, 5 speed, 2 pierce and
  2 kick are hidden; not all are uncovered.
- Tuned by simulation (`make -C tests balance`): at shield 5 per 100 crates the
  median 4-player round ran into sudden death.

## Kick
- Walk into a bomb and it slides that way until a wall, crate, bomb or another
  living player stops it, or its fuse runs out. Kept until the end of the round.
- The kicker's machine asks (`KICK`), the referee works out where the bomb ends
  and says so (`SLIDE`); every machine moves it there at once and only the
  drawing slides, `SLIDE_TICKS` a tile. `SYNC` puts right a bomb that is
  somewhere else. A `SLIDE` that overtakes its `BOMB` is kept for it.
- A sliding bomb passes over pickups.

## Events
`EV_KICK`: a bomb was kicked (the sound of a bomb put down, dust where it was).

`EV_BURN`: pickups destroyed. `gC->nBurnt` of them, each with `burnCell[k]`
(row * MAP_COLS + col) and `burnItem[k]` (PW_*).

`EV_SHIELD_HIT`: a shield broke. Sound `SND_SHIELD`, a short glassy break; the
other new pickups use the pickup sound.

## Art contract (artdefs.h)
    ART_POWER_SHIELD 3, ART_POWER_PIERCE 4, ART_POWER_KICK 5,
    ART_POWER_TYPES 6

A new sheet `shield`: one row, cells T wide x 3T/2 tall like a player, masked,
drawn over the player who has one.

    ART_SHIELD_LOOP 0, ART_SHIELD_LOOP_FRAMES 6    a bubble with a moving glint
    ART_SHIELD_BREAK 6, ART_SHIELD_BREAK_FRAMES 5  cracks, then shards fly out
    ART_SHIELD_FRAMES 11

- The robot must stay readable through the bubble. Colour classic and Mac SE
  have no transparency: draw a rim, glint and sparse sparkles, not a fill.
- Mac SE: 1-bit, 24 px. The pickups must differ by outline alone.
- While safe after a break, the player blinks (renderer, no new art).
- Player panel: the three counts as now, then small lit or unlit marks for
  shield, pierce and kick.

## Look of FuseBots
Each robot carries a fuse on its head: a short cord with a spark that burns and
sways with the walk, in every pose. It keeps the four silhouettes (antenna,
ears, headphones, hat) recognisable. The logo reads FUSEBOTS, with a lit fuse
running out of the last letter to a bomb. No speech bubbles.
