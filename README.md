<h1 align="center">FuseBots</h1>

<p align="center">
  <img src="docs/images/apple-silicon-menu.webp" alt="FuseBots title screen with four robots" width="640">
</p>

<p align="center">
  <b>Four little robots. Lots of bombs. Every Mac from 1987 to today, in the same match.</b>
</p>

Drop bombs, blow open crates, grab what falls out, and be the last robot
standing. Play the computer, a friend at the same keyboard, or up to four
players across your network. A black and white Mac SE can take on a new
MacBook, and it's a fair fight.

**[Download the latest version](https://github.com/matthewdeaves/FuseBots/releases/latest)**

## See it run

<!-- MACHINES -->
<p align="center">
  <img src="docs/images/apple-silicon-game.webp" alt="A round in the garden on an Apple Silicon Mac" width="640"><br>
  <em>Apple Silicon Mac</em>
</p>

<p align="center">
  <img src="docs/images/apple-silicon-lobby.webp" alt="Choosing robots in the lobby" width="400">
  <img src="docs/images/apple-silicon-winner.webp" alt="The winner's podium" width="400"><br>
  <em>Pick your robot, win the trophy</em>
</p>

## Which download?

| Your Mac | Get |
|---|---|
| Mac OS X 10.3.9 or later on PowerPC, 10.6 or later on Intel, or any Apple Silicon Mac | `FuseBots-…-Mac-OS-X.dmg` |
| Mac SE or another black and white Mac | `FuseBots-SE-800K` floppy (`.dsk`, or `.image` for Disk Copy) |
| Colour 68k Mac | `FuseBots-68K.bin` |
| Power Mac with MacTCP | `FuseBots-PPC-MacTCP.bin` |
| Power Mac with Open Transport | `FuseBots-PPC-OT.bin` |
| BlueSCSI | `HD1_FuseBots.hda`: copy it to the SD card |
| Mini vMac | `FuseBots-20MB.dsk` |

The Mac OS X app is one download for all three kinds of Mac, and Apple has
notarised it, so a new Mac will open it.

## Play together

1. Put the computers on the same network.
2. Start FuseBots on each one and choose **Play**. They find each other.
3. Everyone picks a robot and presses **Return** when ready.

Someone missing? Bots fill the empty places. Classic Macs need MacTCP or Open
Transport set up to play over the network.

## Controls

| | One player | Two at one computer |
|---|---|---|
| Move | Arrow keys or WASD | Player 1: arrow keys. Player 2: WASD |
| Drop a bomb | Space | Player 1: Space. Player 2: Tab |

Return is ready, Esc goes back, M mutes and - / + change the volume. On Mac OS X
and macOS, F switches full screen and game controllers work too.

## Power-ups

| | |
|---|---|
| **Flame** | Bigger explosions |
| **Bomb** | One more bomb at a time |
| **Speed** | Move faster |
| **Shield** | Survive one hit |
| **Pierce** | Blasts go through crates |
| **Kick** | Walk into a bomb to send it sliding |

Explosions burn power-ups left lying around, so be quick.

## How does a 1987 Mac keep up?

Every Mac runs the same game rules, written in plain C.
[PeerTalk](https://github.com/matthewdeaves/peertalk) lets them find each other
and share what happened, with no server. FuseBots was made to put it to the test.

Want to build it or look inside? Start with
[docs/building.md](docs/building.md). The story so far is
[on the blog](https://matthewdeaves.com/blog/2026-04-06-bombertalk-alpha/), from
when the game was called BomberTalk.

The game is [0BSD](LICENSE): use it for anything, no credit needed. Sounds are
[CC0](resources/sfx/CREDITS.md), and the lettering is
[Lato](resources/font/LICENSE.txt) under its own open licence. The texts in
`books/` belong to their authors and publishers.
