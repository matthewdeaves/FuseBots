# The Mac SE version

The aim: somebody walks past a Mac SE and stops to look. One bit, 512 x 342, 8 MHz, and it should look drawn for that screen, not converted to it.

## Size

24 px tiles. Field 360 x 312, panel 152 x 312: the full 512 px width, and all the height under the menu bar. The window has no title bar.
24 px is 2.25 times the pixels of the old 16 px tiles, and still starts on a byte. Characters are 24 x 36.
The same tier serves any Mac with a 512 px wide screen or a screen set to black and white.

## Drawing

- **Three values only.** White floor, black shapes, and one or two patterns kept for walls and shadow. A 50% grey next to detail turns to mush.
- **Shape first.** Each character is known by its outline alone: antenna, ears, headphones, cone. Solid black outline, then a 1 px white halo in the
  mask, so it stands out on any tile.
- **Tell players apart without colour:** outline plus one body fill each: white, black, stripes, and dots or checks.
- **Light from the top left**, as in the other versions: white edges on that side, black weight on the other.
- **Themes differ by pattern and shape:** hedges and flowers, rivets and plates, ice cracks and snow.
- **What stands is a dark square, what breaks is light all over**, slatted or round, in thin lines. Solid black round white is for the robots alone.
  Shrunk to half and blurred, a map must still show the two classes: stones are 72 to 80 % black, blocks 22 to 37 %. So the SE has two walls, one pillar
  and two blocks a map where colour has two, two and three; the sheet's columns `PILLAR_B` and `BLOCK_C` repeat the first of their kind.
- **Pixels placed by script or by hand at final size.** Renders may guide a pose; they are never scaled down into sprites.
- **Pictures** (the title): made at 512 x 312 with Atkinson dithering, crisp drawn outlines on top and clean areas behind text.
- **Type:** Chicago and Geneva at their own sizes, black on white or reversed.

## Motion

Every beat in `animation.md`, plus things one bit does very well:

- Flame is two frames, the burst and the fire: solid black with a ragged edge and a white zigzag bolt down the middle, so no part of a deadly tile reads as floor.
- A bomb inverts for its last flashes. A broken block bursts into solid chips.
- Death: a short invert, then the character falls apart in 8 frames.
- No iris. Screens change, and the field gives way to the score card, with a box wipe in four steps of plain black; a round starts with no transition.
- Title: the colour title by night: the same garden, stones and crates, Pip cheering, Zig in the air, Rusty and Bolt calm. Eyes blink; only those
  small areas are redrawn (sheet titlelife), each beginning at a multiple of 16 dots.
- No flicker: everything is composed off screen, and only changed areas are copied.
- No full-screen or rapid large-area flashing: at most three flashes a second.

## Budget, to be measured on the real machine

At least 10 frames a second with four players and explosions, aiming for 15. Fits its memory partition on a 4 MB Mac with System 6 and MacTCP.
An emulator can prove that it runs and looks right, not that it is fast enough.

## A row drawn is a row paid for

The SE's blitter draws each cell from its first marked row to its last, so art
that reaches higher or lower is slower, although the sheet is no bigger. A
bomber's last row is left out where it would hold only white halo, which the
white floor hides (se_actors.py, floor_row); that pays for Zig's pom and the
taller shapes. Emulated SE, ticks for 200 frames, quiet / busy: 553 / 880
before these pictures, 554 / 882 with them.
