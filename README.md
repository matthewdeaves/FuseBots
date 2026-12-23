<h1 align="center">FuseBots</h1>

<p align="center">
  <b>Four little robots. Lots of bombs. Every Mac from 1987 to today, in the same match.</b>
</p>

<p align="center">
  <img src="docs/images/play.webp" alt="Four robots dropping bombs and blowing open crates" width="800">
</p>

<p align="center">
  <b><a href="https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-Mac-OS-X.dmg">Download for Mac OS X and macOS</a></b>
  &nbsp;·&nbsp;
  <b><a href="#which-download">Download for classic Macs</a></b>
</p>

Drop bombs, blow open crates, grab what falls out, and be the last robot
standing. Play the computer, a friend at the same keyboard, or up to four
players across your network. A black and white Mac SE can take on a new
MacBook, and it's a fair fight.

## Three maps

| Garden | Factory | Ice |
|:---:|:---:|:---:|
| <img src="docs/images/garden.webp" alt="Explosions crossing the garden map"> | <img src="docs/images/factory.webp" alt="Robots among the barrels on the factory map"> | <img src="docs/images/ice.webp" alt="Robots between the ice blocks and snowballs"> |

## How a match goes

| Pick your robot | Survive sudden death | Lift the trophy |
|:---:|:---:|:---:|
| <img src="docs/images/apple-silicon-lobby.webp" alt="Choosing robots in the lobby"> | <img src="docs/images/apple-silicon-sudden-death.webp" alt="Walls closing in from the edges"> | <img src="docs/images/apple-silicon-winner.webp" alt="The winner on the podium"> |

## Every Mac, same game

| Mac SE, System 6 | Power Mac, Mac OS 9 |
|:---:|:---:|
| <img src="docs/images/mac-se-match.png" alt="A match in black and white on a Mac SE"> | <img src="docs/images/mac-os-9-match.webp" alt="A match in colour on Mac OS 9"> |
| **Mac mini G4, Mac OS X 10.4** | **iMac G5, Mac OS X 10.5** |
| <img src="docs/images/mac-mini-g4-match.webp" alt="The garden map on a Mac mini G4"> | <img src="docs/images/imac-g5-match.webp" alt="A huge explosion on the ice map on an iMac G5"> |
| **Intel Mac mini, Mac OS X 10.7** | **Apple Silicon, macOS** |
| <img src="docs/images/intel-mac-match.webp" alt="The factory map on an Intel Mac mini"> | <img src="docs/images/apple-silicon-menu.webp" alt="The title screen on an Apple Silicon Mac"> |

The G4, G5 and Intel pictures were taken on the real machines. The Mac SE and
Mac OS 9 ones are from emulators.

## Which download?

| Your Mac | Download |
|---|---|
| **Apple Silicon**, any macOS | [FuseBots-Mac-OS-X.dmg](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-Mac-OS-X.dmg) |
| **Intel**, Mac OS X 10.6 or later | the same file |
| **PowerPC**, Mac OS X 10.3.9 or later | the same file |
| **Mac SE** or another black and white Mac | [FuseBots-SE-800K.dsk](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-SE-800K.dsk), or [FuseBots-SE-800K.image](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-SE-800K.image) for Disk Copy |
| **Colour 68k Mac** with MacTCP | [FuseBots-68K.bin](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-68K.bin) |
| **Power Mac** with MacTCP | [FuseBots-PPC-MacTCP.bin](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-PPC-MacTCP.bin) |
| **Power Mac** with Open Transport | [FuseBots-PPC-OT.bin](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-PPC-OT.bin) |

The Mac OS X app is one download for all three kinds of Mac, and Apple has
notarised it. The `.bin` files are the programs in MacBinary form. The floppy
holds just the game, so start the Mac from its own disk.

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

| | | |
|---|---|---|
| <img src="docs/images/power-flame.png" alt="" width="36"> | **Flame** | Bigger explosions |
| <img src="docs/images/power-bomb.png" alt="" width="36"> | **Bomb** | One more bomb at a time |
| <img src="docs/images/power-speed.png" alt="" width="36"> | **Speed** | Move faster |
| <img src="docs/images/power-shield.png" alt="" width="36"> | **Shield** | Survive one hit |
| <img src="docs/images/power-pierce.png" alt="" width="36"> | **Pierce** | Blasts go through crates |
| <img src="docs/images/power-kick.png" alt="" width="36"> | **Kick** | Walk into a bomb to send it sliding |

Explosions burn power-ups left lying around, so be quick.

## How does a 1987 Mac keep up?

<p align="center">
  <img src="docs/images/mac-se-title.png" alt="The FuseBots title screen in black and white on a Mac SE" width="480">
</p>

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
