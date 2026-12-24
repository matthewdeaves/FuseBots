# Animation

Same beats on every machine, drawn for each one. Frame numbers are in `include/artdefs.h`; art comes from `tools/art/`.

| Beat | Picture | Notes |
|---|---|---|
| Round start | iris or wipe in, players pop in, 3-2-1-GO bounces | inside the existing start wait; never adds time |
| Walk | 6 frames a cycle, advanced by distance walked, dust now and then | speed power-ups quicken it by themselves |
| Standing | after 3 s: breathe, blink, look round | each player starts at a different point |
| Bomb | squash on landing, pulse and moving spark, fast flashing near the end | |
| Explosion | burst, burn, smoke; short shake on the larger machines | flame covers the tile exactly as long as it kills |
| Block | cracks and breaks in 6 frames, chips fly | |
| Power-up | bob and glint; sparkle when taken, HUD count bounces | |
| Death | 8 frames; portrait in the panel changes | |
| Round and match end | winner dances on the field, then on the scores; score counts up, trophy drops in | |
| Menu and lobby | characters idle and blink, fuse sparks, players hop in when they join and cheer when ready | |

## Where the code goes

`src/anim.c`, `include/anim.h` (screens layer): portable, no drawing and no Toolbox. It reads game state and events and answers "which frame now?",
and keeps a small fixed pool of effects. Rules never read it, nothing in it is sent over the network, and removing it cannot change who wins.
Renderers only draw the frame they are told to.

## Budget

| | Effects at once | Left out |
|---|---|---|
| SDL | 48 | nothing |
| Colour classic | 16 | full-screen fades; shake only if the frame time allows |
| Mac SE | 4 | shake, sparkle and chips (no dust or smoke); screen wipes in a few large steps |

The target for the SE is 10 fps or better with everything on (last measured on the real one, 2026-12-22: 6.6 busy, 12.0 quiet). While it is below that, effects go first, then idle frames, never the bomb or flame beats.
