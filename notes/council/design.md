# Design checks

`!` = serious. Answer `<id> pass|fail|n/a <frame or file:line> <8 words>`. Judge each tier as its own machine: SDL (64 px), colour classic
(32 px, 256 colours), Mac SE (24 px, black and white; see ../mac-se-art.md). Most effort goes to P1, P2 and P6.

## P1 Reading the field at a glance
- P1.1 ! In a busy frame a player cannot be told from the floor, blocks or another player, at real size, including in 1-bit
- P1.2 ! Your own player cannot be found within a second at the round start
- P1.3 ! What is deadly and what is safe is unclear: flame edges do not match the tiles that kill
- P1.4 Solid wall, breakable block and floor are not distinct in every theme
- P1.5 A bomb about to explode does not look different from a new one
- P1.6 Power-ups cannot be told apart, or do not suggest what they do
- P1.7 Colour is the only thing telling two players or states apart

## P2 Feel and fairness
- P2.1 ! The time from key to visible response is over 100 ms (SE: over one drawn frame)
- P2.2 ! A player dies with no visible cause, or survives inside a visible flame
- P2.3 Turning into a gap snags on corners
- P2.4 Animation pops, slides or freezes: steps do not match movement
- P2.5 An event (placing, explosion, pickup, death, win) has no answer in both picture and sound
- P2.6 Shake, flash or glow hides the field or tires the eyes

## P3 Screens and words
- P3.1 ! Text is cut off, overlaps or cannot be read on any tier
- P3.2 ! A screen does not show how to go on or how to leave
- P3.3 The most important thing is not the most prominent
- P3.4 A label is jargon, too long, or one thing has two names
- P3.5 The side panel misses or buries score, round, time or power-ups, or shows one nobody uses

## P4 Craft
- P4.1 Light, outline or perspective differs between sprites that share a screen
- P4.2 A small tier looks like a shrunken render, not pixels made for that size
- P4.6 The SE shows a grey mush, flicker or unused screen where black, white and pattern could be bold
- P4.3 Tile seams, repeated patterns or halos show
- P4.4 Theme, characters, title and type do not look like one game
- P4.5 ! A character, tune, logo or layout is recognisably another game's

## P5 Sound
- P5.1 ! A sound clips, clicks, cuts off wrongly, or slows the game
- P5.2 Common sounds tire after a minute, or important ones are masked
- P5.3 The music loop has an audible seam or fights the effects
- P5.4 Sound cannot be turned off, or its state is not shown

## P6 Journeys (walk each one in order)
- P6.1 ! A journey cannot be finished, or a "never" clause happens
- P6.2 ! Waiting for others, disconnects or a version mismatch is not explained on screen
- P6.3 The first useful step is not visible from the first screen
- P6.4 A step asks for something the game could know
- P6.5 The next round or rematch takes longer or more keys than needed
- P6.6 The same job has a different key, place or word on another screen or machine

## P7 Animation (judge from frame strips and short captures, not single frames)
- P7.1 ! An animation hides the field, delays a key press, or misstates what is deadly
- P7.2 Walking slides, stutters or does not match the speed and direction of movement
- P7.3 A loop has a visible jump, or everyone moves in perfect step
- P7.4 An action lacks its beat: bomb down, fuse, burst, burn, smoke, block break, pickup, death, win
- P7.5 A screen or round changes with a hard cut, or its transition makes players wait
- P7.6 Menu, lobby or scores are lifeless; or a small tier lost an animation it could afford
- P7.7 Motion has no weight: nothing squashes, stretches, eases or settles

Proposals: `P<n> | area | smallest change | checks it clears | risk`. Not judged: personal taste with no player effect; features outside the plan.
