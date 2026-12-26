# Menus and panel: the contract

What the code draws the screens from. The numbers stand in one place only,
`include/uiplaces.def`: the sheets (`UI_SHEET`), the boxes (`UI_BOX`) and the
words (`UI_TEXT`), for the Mac SE and for colour; SDL has twice the colour
numbers. The game includes that file, and the mock-ups are put together from
it, so a screen that differs from its mock-up is wrong in one of the two. Names,
numbers and words in the mock-ups are examples.

    enum {
    #define UI_BOX(n, ...)      UI_##n,
    #define UI_TEXT(n, ...)     UI_##n,
    #define UI_SHEET(...)
    #include "uiplaces.def"
        UI_PLACES
    };

## Sheets

Files: `resources/gfx/colour/ui-*.png` (in the shared palette, magenta clear),
`gfx/se/ui-*.png` (drawn by hand), `gfx/sdl/ui-*.bmp` (32 bit with alpha).
Resources: colour PICT 320 + n, SE PICT 420 + n, SE mask 440 + n, n being the
line's number in the file, from 0; only sheets marked M have a mask. The wall
behind lobby and cards keeps its name, size and number: `ART_PIC_BACKDROP`.

- States stand one below the other, always **rest, chosen, pressed, off**
  (`UI_BTN_*`). `ui-value`: rest, off. `ui-spark`: two frames, changed every
  quarter of a second, or only the first.
- `ui-sign` and `ui-map` have a second column: the same, off.
- `ui-sign`: robot, players, volume, bots, skill, wins, map, head start.
- `ui-mark`: shield, arrow (pierce), boot (kick), burst (knocked out), crate,
  clock, dice (by lot), tick, dots (not yet), mute.
- `ui-tag`: a frame that lies over the field in play: first a tip's, then the one
  for a name over a robot's head (YOU, ALLY, 1, 2). Words white, one line of
  `UI_NORMAL` and 2 rows more; the words' width and 24 for a tip, 14 for a name.
  The SE's tip is as high as its cell, 18, words drawn at row 1: lower, its
  inner line runs through their tails.
  Its SE PICT is 440, the number a mask of the first sheet would have, which has none.
- `ui-paper`: a piece of confetti, a robot's colour a row: four turns of a wide
  slip from its face to its edge, then four of a narrow one. None on the SE,
  which draws small white rectangles.
- `ui-cross`: over the portrait of one who is out. `ui-gift`: the six pick-ups in
  the order of `ART_POWER_*`, for the help page.
- `ui-cup`: the cards' trophies: first one still to be won, on the SE a dotted
  outline, below it the won one, on the SE black with a shine. (The trophy among
  the game's icons is white there, for the black panel.)
- `ui-panel`: header, header with the hazard frame, one player. The third cell
  uses only the slot's height; the rest of it is empty.
- `ui-letters`: 11 x 4: A to Z, 0 to 9, `!():'-.,`. The ink says how wide a
  letter is (it starts at the cell's left edge); 1 pixel between, 2 on SDL; a
  space is a third of the cell. Capitals only.
- **A frame** has a corner C: corners as they are, edges and middle repeated,
  cut off at the far end. Any size from 2C on. So screws and bolts stand in the
  corners: in the middle they would come again in every tall frame.
- **D sheets on the SE** hold only black dots. On something white draw them
  black (`srcOr`); on something black draw them white (`srcBic`).
- Column `ART_TILE_FALLING` (12) of the tiles is a piece too, one a theme: the tile that
  the next wall takes. Draw it where crumble frame 3 is drawn today.

## Words

`UI_STRONG` is a new size: Chicago 12 on the SE (the same as `UI_NORMAL`
there), Geneva 12 **bold** in colour (line 15, base 12), on SDL the same as
`UI_SMALL`. The heading letters (H) are `ui-letters`.

- On light pieces words are black, on dark ones white (`fff6dc`), on a pressed
  one white and, with all that stands on the piece, one pixel right and down.
  A dim word on the panel is `aab0cc`, a warning `ff7a66`, the players' names
  `e9ebf2 ff9080 8cb8ff ffc61a`: lighter than the robots, to be read in greys.
- An off drawer or button: SE white words, colour black ones.
- Every fixed word fits: `test_screens` draws all screens with the letters'
  widths on all three machines (`tests/letters.h`, made by `ui.sh letters`
  from the Macs' own fonts) and fails on a word that is cut.
- **People's names** (up to 11 letters, any letters) are cut to the room by
  `Renderer_TextWidth`, from the end. Eleven W need 88 of 98 pixels on the SE and
  121 of 116 in colour, so only the widest lose a letter; the room would hold
  12 W on the SE and 10 in colour.
- Caps (`ui-key`) are as wide as their word in `UI_SMALL` and 12 more; the word
  stands in their middle, on the SE at the cap's top, else 1 above it.
  SE caps are 14 high, others 18 (36). A row of caps and words
  (`..._HINT`) is centred as a whole: cap, 4, word, 16, cap; colour 6 and 20.

## The screens

**Title.** Three buttons. Volume off: state off and "Sound off (M)", no sign.
Hint: [Arrows] choose, [Return] go on.

**Lobby.** The sign, four seats a step apart, two columns of three drawers, the
map, Ready, the plate with the words.

- Left: Robot, Players, Volume. Right: Bots, Bot skill, First to. Volume is
  new here. "First to" shows the number of wins.
- A seat: crate, robot (`Renderer_DrawActorBig` with 2 as the size: on SDL too),
  plate, name, who, mark. Who: "You", "You, player 2", the owner's name,
  "Bot, normal". Nobody: only crate, plate and "Free seat".
- A drawer: sign, label, value. SE: a line instead of the value's window.
- Off (another computer leads; Bot skill without bots): state off, sign and maps
  from the second column, `ui-value` 1.
- Map: "All in turn" or the map's name. The three small maps are always there.
  All in turn: all lit, `MAP_ARROW` between them (colour `ui-mark` arrow, SE a
  triangle, 3 rows wide by 5 high). One map: that one lit, the others off.
- Ready: rest, chosen, pressed once ready ("Ready!").
- The plate: status, note, keys. One player: [Arrows] move [Space] bomb
  [Return] ready [Esc] menu. Two: 1: [Arrows] [Space] 2: [WASD] [Tab]
  [Return] ready [Esc] menu.
- "Rusty is taken, so you play Zig." is a note, no longer part of the value.

**Round won, match won.** Players stand a step apart, all together centred
(the first at window middle - (n - 1) * step / 2). When a match is won the
winner changes places with the player in place (n - 1) / 2.

- Order: backdrop, (match: bunting), rays, confetti, signs, crates, robots,
  plates, trophy, buttons. Rays, confetti only with a winner.
- The sign is as wide as its words and `CARD_SIGN`'s w. Headings: RUSTY WINS THE
  ROUND, RUSTY WINS THE MATCH!, THE ROUND IS DRAWN, THE MATCH IS DRAWN.
- The reason stands in the strip, with its mark 4 pixels before it (6 in colour);
  measure the words, mark and words are centred together (the SDL mock-ups use the
  colour widths, so there the mark stands too far left):
  burst "The walls closed in. Rusty beat Bolt on knockouts, 2 to 1."; crate "The walls closed in. Rusty
  beat Bolt on crates, 14 to 9."; dice "The walls closed in, all even.
  Rusty won by luck."; tick "Last one standing". A won match has no strip.
- A plate: name, who, a trophy for each win needed (`CARD_CUP`'s step, the row
  centred; not won yet: `ui-cup`), burst and knocked out, crate and crates.
  Both counts always; the one that decided stands on yellow `ffcc22`, on the SE
  white on black (`..._LIT`), on the winner's plate only.
- Match: a trophy drops to `MATCH_TROPHY` over the winner.
- Buttons: [Return] Next round, or Play again after a match; [Esc] Leave, or
  Title. If this computer cannot go on: the first is off, without a cap, and
  says why in `CARD_WAIT`.
- The question: `CARD_ASK` in the buttons' place; Stay is chosen, Return or a
  click on it stays, Esc or a click on Leave leaves, 3 seconds stay.

**The panel in play.** Slots a step apart from `HUD_SLOT`.

- Drawn **once**, at the start of a round or when the window is uncovered:
  `ui-panel` cell 0 and four times cell 2 (also for a free place), the power
  icons. After that nothing reaches the frames: clear only the four calm areas
  `HUD_CLOCK_CALM`, `HUD_SLOT_TOP`, `HUD_COUNT_CALM` (black; colour `141a34`) and
  draw what stands in them again. They are smaller than what is cleared today.
- `HUD_HEADER_CALM` is flat in cell 0 and in cell 1, and title, clock and note
  stand at the same places in both. When Esc asks, copy cell 1 over the header,
  then the words: title "Leave the match?", the clock running on, note "Esc
  again: leave". After 3 seconds, or once answered, cell 0 again. Two copies of
  152 x 68, only when a player presses Esc.
- Steering, bombs and other keys do not close the question.
- A bot is "Rusty (bot)"; the badge that covered the marks is gone.
- Marks: held, the picture; not held, a dot of 2 x 2 in the middle of its place.
  Just won or lost: on the SE a white box a pixel larger behind a black mark.
- Out: the face crossed out as today, "Out" in the marks' place, the name dim.
  Gone: "Left".
- Numbers on the SE are Chicago 12 now (they were Geneva 9): twice the ink.

## Drawn when, and what it costs

| Group | When needed | SE bytes | Colour bytes |
|---|---|---|---|
| 0: panel, marks, signs | always | 5,088 | 60,128 |
| 1: all other sheets | title, lobby, cards | 13,464 | 204,320 |
| backdrop | lobby, cards | as today | as today |

In memory, with masks, as `renderer.c` lays sheets out (rows of whole longs).
On the SE both groups can stay: 18.5 KB. On a colour Mac group 1 may be let go
when a round starts and loaded again for the card. If the SE gets tight, bunting
and rays go first (4,928): a missing sheet is simply not drawn.

Files: the SE program grows by 16 KB (489 to 505 KB; the 800 KB floppy keeps
296 KB free), the colour 68K program by 45 KB.

Menus draw when something changes, never each frame. In the lobby only the
robots move: patch from the window's top to `LOBBY_ROBOT`'s foot.

## Colours

The menus share the game's palette (clut 300). It was full: `ui/uipal.c` gives
up 16 places whose colour has a near neighbour, moves the pixels that used them
to that neighbour and puts the menus' colours in. Nothing else of the palette
moves, and no other pixel. In CIE76, where 2.3 is the least an eye sees:

| Of the older pictures | Pixels moved | Largest error | Mean error |
|---|---|---|---|
| players | 4.7 % | 1.93 | 0.04 |
| tiles | 4.9 % | 1.93 | 0.06 |
| bombs, flames, power-ups, fx, icons | 1.6 to 7.5 % | 1.93 | up to 0.07 |
| large robots | 4.8 % | 1.93 | 0.05 |
| title | 11.5 % | 1.93 | 0.14 |
| all together | 7.9 % | 1.93 | 0.09 |

8 places gave 1.32 at most, 24 gave 3.34: 16 is the most that cannot be seen.
The backdrop is dithered from the whole palette.

## Making them

`tools/art/ui/ui.sh` (its head says how): `render` runs the Blender models
(`ui.py`), `pieces` cuts them (`cut.sh`, `maps.sh`) and finds the colours,
`mock` puts every screen together and says which calm area is not flat, `words`
measures the words. Then `build.sh --resources`. One sheet alone, in the palette there is:
`ui.sh render TMP tag-`, `ui.sh piece TMP ui-tag tag-tip tag-name`. The SE's pieces, its backdrop
and the last column of its tiles are drawings: edit `resources/gfx/se/*.png`,
black and white only, and run `build.sh --resources`.
