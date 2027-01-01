# Do the tests notice a broken rule?

`cmake --build build-tests --target mutants` changes one small thing at a time
(`<` to `<=`, `+` to `-`, a call left out) in the rules and at the network's
edge, runs the tests, and lists every change that no test noticed. Files:
`mull.yml`. How: `tools/mutants.cmake`. It needs Mull 0.40 with clang 19.

- Everything takes hours: once a week or before a release. It fails under 80 %.
- `MUTANTS_SINCE=origin/main cmake --build build-tests --target mutants` takes
  only the lines changed since then.
- Not run once per mutant: `test_sim`, the matches of four machines over a bad
  network. Four shorter programs stand in for it: `test_cases`, `test_digest`,
  `test_edge` and `test_session`.
- A survivor gets a test, or the code goes, or its reason goes in the list below.
  No test that only repeats the code.

## 24 December 2026

| File | Changes | Noticed | |
|---|---|---|---|
| `session.c` | 1491 | 1389 | 93 % |
| `round.c` | 1448 | 1348 | 93 % |
| `bot.c` | 753 | 680 | 90 % |
| `frameplan.c` | 274 | 225 | 82 % |
| `tilemap.c` | 139 | 124 | 89 % |
| `net_wire.c` | 49 | 48 | 98 % |
| `movement.c`, `raycast.c` | 16 | 16 | 100 % |
| `spark.c` (25 December) | 232 | 222 | 96 % |
| **All but `spark.c`** | **4170** | **3830** | **91.8 %** |

67 minutes on two busy cores. One of the 340 left let a bomb number one too high
into a SYNC; it has a test since. `tally.c` came later: 53 changes, run alone;
the one left is a clamp at 0.

## 26 December 2026: the lines changed since

`MUTANTS_SINCE` at 7d0b96a, the last commit to this note, over the state of
115e5bf: 540 changes in `session.c`, `round.c`, `spark.c`, `tally.c`,
`tilemap.c`, `bot.c` and `frameplan.c`. 453 were noticed at first. Then tests came
for who is near enough for a kick, a claim or a bomb, for one bomb too many right
after a change of referee, for a BLAST that overtakes its BOMB, for the tiles a
crate can come to, for the counting of one's own bombs, for the first knock-out of
a match and for the head starts as they are told: **481 of 540, 89 %**, and some
more by the last of these tests, which that run did not have yet. What is left is
in the list below, or in code that `test_sim` alone looks at.

What the first runs led to:

- **Tests that were missing.** The limits of what a message may say (`test_edge.c`),
  what a machine tells the others and when (`test_session.c`), two machines that
  start a round at once, a referee that goes while the next in line is gone too,
  the rules at their limits (`test_rules.c`), that a map is fair (`test_tilemap.c`).
- **Code that did nothing**, now gone: checks that every caller had made already,
  start values that are always overwritten, a second name for the same time.
- **A planted fault**: without the length check in `OnBlast` a short message is read
  past its end. `test_edge` fails ("BLAST"); every other test passed.

`spark.c`, run alone on 25 December: 232 changes, 21 noticed by nothing. One was
the rule that a crate gives way to a bomb laid meanwhile; tests now have that,
every side of the rim, the lanes and the referee's wait for others. The ten
left are in the list below.

## What may survive

| Where | The change | Why nobody notices |
|---|---|---|
| Clamps: `if (n > MAX) n = MAX` | `>` to `>=` | the same number |
| `x < 0 ? -x : x`, "the larger of two" | `<` to `<=` | the same number |
| Loops over an array | one round more, or a start below 0 | what lies there does nothing. In the mutants' build a read past an array of known size stops the program, so these end in a struct's next field |
| Counters that mark a change (`tileSeq`, `bombSeq`) | `++` to `--` | only "is it another number" is asked |
| Start values (`best = -1`, `sentX = -1`) | another number | anything out of range does |
| `Round_Arms`, `Round_Reach`: room to the edge | too much room | the border wall stops the ray first |
| Time limits of a second or more (`LIVENESS_TICKS`) | one tick later | nothing hangs on the tick; those that decide a round are tested to the tick |
| Marks for the next search (`armTiles`, `farmSeq`, `dangerOk`) | never valid | worked out again: the same answer, slower |
| `gone & (1 << i)` in `session.c` | never seen as gone | `MemberGone` asks again and does nothing twice |
| `InMatch() &&` before a question of the referee | left out | the caller has asked, or nobody is in the order of referees then |
| `spark.c`: the corners of the rim (`pos < RIM_RIGHT`), `Less`, `Within`, `Short` | `<` to `<=` | both sides give the same tile, the same number, or a way as long |
| `spark.c`: `Slides` | on past the rim, or to a cell of a side it does not come from | `Free` stops it at the edge, and that side's answer is then another cell |
| `session.c`: `posAt`, `lobbySentAt` of one just met | another time long ago | the first message goes out either way |
| `Session_PutFull`, `Tally_Holds` | wrong bytes | not in these programs: `server/test.sh` and `test_screens` look at them |
| `CountCompany` in `session.c` | `n++` to `n--` | only "are there any" is asked |
| Seed mixing (winner of a draw, places of three) | another sum | another lot, as fair, and the same on every machine |
| `frameplan.c`: the hash, "same place as before?", tables past 1024 pixels | another choice | the same picture; the bench would show the time |
| `gC->colour` from the address | another colour | a first proposal; the seats sort out clashes |

Not equal, and left alone: some of the 73 in `bot.c`. A robot that looks a tile less
far plays a little differently, not wrongly. `test_digest` notices most such
changes; how well robots play is measured in matches.
