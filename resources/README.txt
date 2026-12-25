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

Mac OS 6 to 9: copy the program to your hard disk and open it. The .bin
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

                One player           Two at one computer
  Move          arrow keys or WASD   first: arrow keys, second: WASD
  Drop a bomb   Space                first: Space, second: Tab

Press Return when you are ready and Esc to leave. M turns the sound on or off,
- and + change the volume, and F switches full screen. Press H on the title
page to read how to play, and K to choose your own keys. Game controllers work
too.

If the computers do not find each other, check that they are on the same
network and that firewalls allow UDP ports 7353 and 7355 and TCP port 7354.

Source, more downloads and help: https://github.com/matthewdeaves/FuseBots
FuseBots is free under the licence in LICENSE.txt; the font has its own.
