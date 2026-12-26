FuseBots @VERSION@

You are a robot with bombs. Blow up the crates, pick up what is in them and be
the last robot standing. Up to four people can play over a network, on old Macs
and new computers together. Bots take the empty places.

STARTING IT

Mac OS X and macOS: drag FuseBots to Applications and open it. It runs on
PowerPC Macs with Mac OS X 10.3.9 or later, Intel Macs with 10.6 or later and
every Apple Silicon Mac. A new macOS asks whether FuseBots may find devices on
your network: say yes, or it cannot see the other players.

A classic Mac needs 2 MB of memory or more.

System 6 to Mac OS 9: copy the program to your hard disk and open it. The .bin
files are MacBinary: if the Mac shows a document in place of the program, let
StuffIt Expander unpack it there. To play with others, MacTCP or Open Transport
has to be set up in its control panel.

Linux: unpack the folder anywhere and run ./FuseBots in it. Keep the resources
folder beside the program. It needs SDL2, which most desktops have. If it says
"libSDL2-2.0.so.0: cannot open shared object file", install it:

    Debian, Ubuntu, Mint    sudo apt install libsdl2-2.0-0
    Fedora                  sudo dnf install SDL2
    Arch                    sudo pacman -S sdl2

If it says that a version of GLIBC is not found, your system is older than the
one it was built on; build it yourself, as docs/building.md in the source says.

PLAYING

                One player           Player 1      Player 2
  Walk          arrow keys or WASD   arrow keys    W S A D
  Lay a bomb    Space                Space         Tab
  Dance         Period or T          Period        E

Player 2 plays at the same computer. Dancing teases the others and is only for
fun. Game controllers work too.

  Return    say that you are ready, or go on
  Esc       leave
  M         turn the sound on or off
  - and +   change the volume
  F         fill the screen, or go back to a window
  H         read how to play (on the title page)
  K         choose your own keys (on the title page)
  1 to 5    say a word to the others, before a match and after a round
  0         hide the words of the others, or show them again

Lay a bomb and get away. Crosses show how far it will blast, and a blast sets
off every bomb it reaches. Crates hide power-ups:

  Flame     Your blasts reach farther.
  Bomb      You can lay one more bomb at a time.
  Speed     You walk faster.
  Shield    It saves you from one hit.
  Pierce    Your blasts go through crates, but not through walls.
  Kick      Walk into a bomb to kick it. It slides away.

If you are knocked out, you become a spark at the edge of the map. Walk around
the edge and press your bomb key to push crates at the others. Late in a round
stones fall, first at the edge. Arrows show where.

If the others are better than you, take a head start on the page before the
match. You get longer blasts, or longer blasts and one more bomb. Everybody
can see it.

If the computers do not find each other, check that they are on the same
network and that firewalls allow UDP ports 7353 and 7355 and TCP port 7354.

Source, more downloads and help: https://github.com/matthewdeaves/FuseBots
FuseBots is free under the licence in LICENSE.txt; the font has its own.
