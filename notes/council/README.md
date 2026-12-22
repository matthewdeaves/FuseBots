# Council: how BomberTalk, PeerTalk and clog get better in rounds

A bounded review-and-fix loop in two modes. **Design** judges what a player sees, hears and does. **Engineering** judges structure,
correctness, tests and speed in all three repos. Checks: [design.md](design.md), [engineering.md](engineering.md). Scores: `score.py`. History: [ledger.md](ledger.md).

```
intent: friends on any mix of old and new Macs on one network play quick, funny, fair bomb matches together
loved:  the same match on a 1987 Mac SE and a modern Mac; every machine gets art and sound made for it
journeys (in rank order):
  J1 Network match: open -> see the others arrive -> pick colour, ready -> play rounds -> scores -> match winner -> rematch
     Never: a round that cannot end; machines disagreeing on a winner; a player left behind on the rematch
  J2 First game alone: open -> play against bots within three key presses -> understand bombs and power-ups without a manual
     Never: a dead end when no network is there
  J3 Two people, one keyboard: choose two players -> both know their keys -> play
     Never: one player's keys moving the other
  J4 Someone drops out or arrives mid-round: the round carries on -> the newcomer watches -> plays the next round
     Never: a freeze, a ghost player, a kicked lobby
  J5 Quit or leave at any point: Esc -> lobby or menu; quit -> back to the Finder, screen and sound as they were
needs:
  N1 it just connects, with nothing to configure        N2 I always know which one is me, and what is dangerous
  N3 controls answer at once                            N4 deaths feel fair and I can see what killed me
  N5 it looks and sounds made for my Mac                N6 nobody waits long for the next round
invariants:
  - one protocol and one set of rules on every machine; no machine-specific rule
  - 68k Mac SE, 4 MB, System 6.0.8 stays playable at 10 fps or better
  - C89 shared code; layers as in ../architecture.md, enforced by tests/check_layers.py
  - PeerTalk's public API stays source compatible; no allocation after PT_Init; clog stays tiny
  - original characters, art, names and music; free licences recorded
  - no host names, addresses or personal details in these public repos
off-limits: the name BomberTalk; history and tags already released; books/
areas, design: menu+lobby, play-sdl, play-colour, play-se, scores, sound
areas, engineering: rules, network, screens, backend-sdl, backend-classic, art-tools, peertalk-core, peertalk-backends, clog, build+release
```

## A round

1. **Gate green first:** every target builds with no new warnings; host tests, layer check and match simulator pass; sanitizers clean.
2. **Tools before opinions:** compilers at high warning levels, cppcheck, sanitizers, layer check, simulator soak, size and frame-time
   figures, and for design the measured items (text fits, contrast, sprite distinctness, sound levels). Results go in a facts file.
   Judges are told not to find them again.
3. **One read-only judge** (Opus) answers each applicable check with evidence, and gives at most 5 proposals per area.
   It does not score and is not told which changes were made. Design evidence is at most about 20 frames plus contact sheets and
   sound measurements, taken on all three tiers. Unchanged areas are not judged again.
4. **The chair** scores with `score.py` and picks 2-4 changes: serious tool findings, then serious fails, then proposals. Every change names
   the checks it clears. Deleting beats adding.
5. **One Sonnet implementer per change**, in its own worktree, with a file list. No two changes share a file.
6. Merge, run the gate, re-judge the changed areas. **Keep** a change only if the gate is green, nothing newly fails and a targeted check
   now passes. Otherwise revert it; it may come back once.
7. Add a row to the ledger.

**Stop** when no serious fail is left and every area scores 9 or more, after 8 rounds, or after two rounds that kept nothing.
Questions of taste for the owner are collected in the ledger and do not stop the loop.
"Not seen running" is never a pass: say "not verified", and on what.

## Order

Design rounds start once the parts are merged and all three tiers produce real frames. Engineering rounds on PeerTalk and clog can start as soon as
their branches are finished; on the game after the merge. A design change that adds or removes a surface is listed for the next engineering round.
The two modes do not change the same files in the same round.

## Owner's rule: fix all of it (2026-12-22)

Every fault a judge finds that the chair confirms gets fixed, not only the 2-4 picked for a round. The pick decides the order. A finding leaves the list only when it is fixed, or when the ledger says why it is not a fault.
