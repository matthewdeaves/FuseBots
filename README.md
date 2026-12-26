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

A classic Mac needs **2 MB of memory** or more. With less, FuseBots says so
and quits.

| Your Mac | Download |
|---|---|
| **Apple Silicon**, any macOS | [FuseBots-Mac-OS-X.dmg](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-Mac-OS-X.dmg) |
| **Intel**, Mac OS X 10.6 or later | the same file |
| **PowerPC**, Mac OS X 10.3.9 or later | the same file |
| **Mac SE** or another black and white Mac | [FuseBots-SE-800K.dsk](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-SE-800K.dsk), or [FuseBots-SE-800K.image](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-SE-800K.image) for Disk Copy |
| **Colour 68k Mac** with MacTCP | [FuseBots-68K.bin](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-68K.bin) |
| **Power Mac** with MacTCP | [FuseBots-PPC-MacTCP.bin](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-PPC-MacTCP.bin) |
| **Power Mac** with Open Transport | [FuseBots-PPC-OT.bin](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-PPC-OT.bin) |

For colour, a 68k Mac needs 32-Bit QuickDraw: part of System 7, and a file of
Apple's to add to System 6. Without it the game is black and white, and says so.

On a Mac SE take the SE file, not the 68K one: it leaves out the colour pictures
and sounds, which an SE cannot use, and so fits on a floppy.

The Mac OS X app is one download for all three kinds of Mac, and Apple has
notarised it. The `.bin` files are the programs in MacBinary form. The floppy
holds the game, a Read Me and the licence, so start the Mac from its own disk.

## Setting up a classic Mac

The release script checks that each file is whole. The steps below have not
all been tried on real Macs, and they depend on what yours can read.

**Get the file across.** Use whatever your Mac already shares with a newer
computer: a memory card or drive it can read, a file server, a serial cable.

- A `.bin` file is one program packed in MacBinary. Copy it over as it is, then
  decode it on the Mac with a MacBinary tool such as StuffIt Expander. Or, on
  Linux, [hfsutils](https://www.mars.org/home/rob/proj/hfs/) unpacks it while
  copying it to a Mac-format (HFS) disk or image:
  `hmount disk.img && hcopy -m FuseBots-68K.bin :FuseBots && humount`.
  The Mac SE program is also there as
  [FuseBots-SE.bin](https://github.com/matthewdeaves/FuseBots/releases/latest/download/FuseBots-SE.bin).
- `FuseBots-SE-800K.dsk` is a floppy image for emulators and floppy drive
  emulators. A PC or USB floppy drive **cannot** write an 800K Mac disk. To make
  a real one, copy `FuseBots-SE-800K.image` to a Mac with a floppy drive and
  write it with Disk Copy 4.2. (If Disk Copy does not list the file, its type
  needs to be `dImg` and its creator `dCpy`.) Then drag FuseBots to your hard
  disk.

**Set up the network** (only to play with other computers). The Mac needs
TCP/IP, usually over Ethernet, with an address on the same network as the
others.

- **MacTCP** (System 6 and 7): open the MacTCP control panel, pick Ethernet and
  give the Mac a free address by hand, with the same subnet mask as your other
  computers. Restart.
- **Open Transport** (System 7.6.1 to Mac OS 9): open the TCP/IP control panel,
  connect via Ethernet, and use DHCP or type the address in.

If the machines do not find each other, check that they are on the same network
(not a guest Wi-Fi) and that firewalls allow UDP ports 7353 and 7355 and TCP
port 7354.

## Play together

1. Put the computers on the same network.
2. Start FuseBots on each one and choose **Play**. They find each other.
3. Everyone picks a robot and presses **Return** when ready.

The **Bots** row also has 2 v 2: the two on the left against the two on the
right. If you are knocked out, you become a spark at the edge of the map. Your
bomb key then pushes crates at the others. A dance teases the others; it is
only for fun.

On your own? You get a bot to play against, and the **Bots** row adds more.
Classic Macs need MacTCP or Open Transport set up to play over the network.

## Running the server

A server is not needed: the Macs play by themselves. When one is there it runs the match, takes no
seat of its own, fills the empty seats with robots and lets one player start with others joining
for the next round. When it stops, a Mac takes over. It needs
[peertalk-hub](https://github.com/matthewdeaves/peertalk-hub) running on the same Linux computer,
as the same user or group. Build it with `cmake -S server -B out/server -DHUB_DIR=DIR` and
`cmake --build out/server`; without `HUB_DIR` the hub's sources are fetched.

    fusebots-server [-s SOCKET] [-f FILE] [-n NAME] [-v] [-V] [-b ROBOTS] [-m MACS]

    -s  where the hub is (default /run/peertalk-hub/hub.sock)
    -f  write the status for a games page there
    -n  the server's name on the network (default Server)
    -v  say more in the log
    -V  print the version
    -b  robots fill the seats up to this many, 0 to 4 (default 4)
    -m  Macs it takes at most, 1 to 8 (default 8)

Players open the game on a Mac on the same network; the lobby says that a server runs the match.
It starts when everybody is ready, or 20 seconds after somebody is.
Four play at a time; the others watch, and who has waited longest sits down first.

To run it as a service, `server/fusebots-server.service` is its unit file; `cmake --install` puts the
program in `bin/` and the unit in `systemd/`. The unit expects the program in
`/opt/fusebots-server/bin` and the hub's user, `peertalk`.

## Controls

| | One player | Two at one computer |
|---|---|---|
| Move | Arrow keys or WASD | Player 1: arrow keys. Player 2: WASD |
| Drop a bomb | Space | Player 1: Space. Player 2: Tab |
| Dance | T or . | Player 1: . (full stop). Player 2: E |

Return is ready, Esc leaves (alone, it pauses first), M mutes and - / + change the volume. On Mac OS X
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
[docs/building.md](docs/building.md).

The game is [0BSD](LICENSE): use it for anything, no credit needed. The
pictures, sounds and music are our own and come with it. The lettering is
[Lato](resources/font/LICENSE.txt) under its own open licence.
