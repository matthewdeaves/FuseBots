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

<p align="center">
  <img src="docs/images/garden.webp" alt="Explosions crossing the garden map" width="760">
</p>

## Three maps

| Garden | Factory | Ice |
|---|---|---|
| <img src="docs/images/apple-silicon-game.webp" alt="The garden map" width="270"> | <img src="docs/images/factory.webp" alt="The factory map" width="270"> | <img src="docs/images/ice.webp" alt="The ice map" width="270"> |

Pick a robot, play best of a few rounds, and lift the trophy. If a round drags
on, sudden death fills the edges with walls.

| | | |
|---|---|---|
| <img src="docs/images/apple-silicon-lobby.webp" alt="Choosing robots in the lobby" width="270"> | <img src="docs/images/apple-silicon-sudden-death.webp" alt="Walls closing in during sudden death" width="270"> | <img src="docs/images/apple-silicon-winner.webp" alt="The winner on the podium" width="270"> |

## Old Macs, same game

| Mac SE, System 6 | Power Macs, Mac OS 9 and Mac OS X 10.4 |
|---|---|
| <img src="docs/images/mac-se-match.png" alt="A match in black and white on a Mac SE" width="400"> | <img src="docs/images/mac-os-9-match.webp" alt="A match in colour on Mac OS 9" width="400"> |
| <img src="docs/images/mac-se-title.png" alt="The title screen on a Mac SE" width="400"> | <img src="docs/images/mac-mini-g4-match.webp" alt="A match on a Mac mini G4 with Mac OS X 10.4" width="400"> |

The bottom right picture is from a real Mac mini G4; the other three are from
emulators. The game is played on real old Macs too: a Mac SE, a Performa 6200
and a Performa 6400 spent a night in matches together.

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
| **BlueSCSI** | [HD1_FuseBots.hda](https://github.com/matthewdeaves/FuseBots/releases/latest/download/HD1_FuseBots.hda): copy it to the SD card |
| **Mini vMac** | [FuseBots-20MB.dsk](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-20MB.dsk) |

The Mac OS X app is one download for all three kinds of Mac, and Apple has
notarised it. The BlueSCSI and Mini vMac disks start up in System 6.0.8 and hold
all four classic versions: `FuseBots PPC` is for MacTCP and `FuseBots PPC OT` is
for Open Transport.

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
