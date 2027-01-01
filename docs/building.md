# Building FuseBots

[clog](https://github.com/matthewdeaves/clog) and
[PeerTalk](https://github.com/matthewdeaves/peertalk) do the logging and the
networking, [GameKit](https://github.com/matthewdeaves/gamekit) is what our games
share. The scripts below look for them next to this folder; set `CLOG_DIR`,
`PEERTALK_DIR` and `GAMEKIT_DIR` if yours are elsewhere.

| For | Run | On |
|---|---|---|
| Your own computer | `tools/build-sdl.sh` | Linux or macOS, with SDL2 and pkg-config |
| Classic Macs, all four versions | `tools/build-classic.sh` | Linux, with [Retro68](https://github.com/autc04/Retro68) |
| Apple Silicon app | `tools/build-macos.sh` | A current Mac |
| Intel part of the Mac app | `tools/build-osx-notary-intel.sh` | Mac OS X 10.7 with Xcode 4.6 and a 10.10 SDK |
| PowerPC part of the Mac app | `tools/build-osx-ppc.sh` | Linux |

Each script explains its settings at the top.

## Tests

```bash
make -C tests check          # the rules, whole simulated matches, drawing
cmake --build build-tests --target health    # sizes, dead code, clones, scripts
cmake --build build-tests --target mutants   # do the tests notice a broken rule?
tools/static-analysis.sh
```

CMake builds the tests and `ctest` runs them, two at a time (`JOBS=8` for more).
The health target runs lizard, cppcheck, jscpd, shellcheck and clang-tidy;
`make check` includes it when they are all here. The mutants need Mull 0.40 with
clang 19, and hours: [notes/mutation.md](../notes/mutation.md).

## What is proven where

"Compiled" says nothing about whether it runs.

| Build | By CI, when started by hand | Only by hand |
|---|---|---|
| Rules, network play, drawing helpers | `make -C tests check` on Linux | |
| SDL game on Linux | built, window and controls driven, package started | real graphics cards, sound, gamepads |
| Apple Silicon app | built and started without a screen | everything on screen |
| 68k and 68k-se | compiled, packed; the assembler and what routines cost on a simulated 68000 (`-DFUSEBOTS_TESTS=ON`, then `ctest`) | `tools/smoke-classic.sh`, `tools/smoke-lacking.sh`, `tools/bench-se.sh`, `tools/play-se.sh` in an emulator; real Macs |
| Linux server with its hub | not now: the hub is a private repository | `server/test.sh`, built and played on in a container |
| PowerPC classic (MacTCP, Open Transport) | compiled | `tools/smoke-ppc.sh` in an emulator; real Macs |
| Intel part of the Mac app | the same code built and started for 10.13 on an Intel Mac | the 10.6 build we ship, its i386 part; real Macs |
| PowerPC part of the Mac app | **not built, a known gap**; the rules and wire format run as big-endian PowerPC code | see below |

The last two cannot be built there as we ship them: the Intel part needs Xcode
4.6 on Mac OS X 10.7, the PowerPC part Apple's 10.3 SDK, and neither may be put
in a public image.

So nothing automatic sees a broken window, sound or network in the PowerPC part.
Whoever makes a release does it by hand: builds it with `tools/build-osx-ppc.sh`,
in a container of his own that has Apple's SDK, and starts it on a PowerPC Mac with
Mac OS X 10.3.9 to 10.5: the window and full screen, sound, the keys, and a round with another
computer.

CI cannot start a classic build: that needs Apple's ROMs and system disks, which
it may not have. With your own, the maxivmac emulator and hfsutils:

```bash
CMAKE_ARGS=-DFUSEBOTS_AUTOPLAY=machines=1,bots=3,bestof=1,net=0 \
  OUT=build-auto tools/build-classic.sh 68k-se
tools/smoke-classic.sh maxivmac MacSE.ROM system.hfs build-auto/68k-se/FuseBots.bin out
```

`tools/smoke-lacking.sh` takes the same arguments and starts the game without its
pictures, without its sounds and with little memory.

`MACS=folder EMULATOR=maxivmac tools/play-se.sh PROGRAM.bin OUT` opens every page,
plays a match and quits on the emulated Mac SE, and fails when the game touches a word
at an odd address: a real 68000 stops there, an emulator does not. Before every release.

`MACS=folder tools/bench-se.sh` plays the timing build on the emulated Mac SE and
compares it with `tests/budget.txt`, which also has the most cycles and bytes the
68k build's `ctest` allows.
`tools/bench-colour.sh` then plays the same program on an emulated Mac II.

A PowerPC version runs in QEMU, with your own Mac OS 9 disk:

```bash
CMAKE_ARGS=-DFUSEBOTS_AUTOPLAY=machines=1,bots=3,bestof=1,net=0 \
  OUT=build-auto tools/build-classic.sh ppc-ot
tools/smoke-ppc.sh macos9.qcow2 build-auto/ppc-ot/FuseBots.bin out
```

The game plays a round of bots and quits; the script fails if its log does not
say so, or holds an error. It also takes pictures. It explains its settings at
the top.

## Making a release

1. Set the version in the file `VERSION`: every package and the Finder's "Get
   Info" take it from there.
2. Build the four Mac parts and the four classic versions from the same commit.
3. `tools/release-mac.sh` joins the Mac parts, signs the app, has Apple notarise
   it and makes the disk image.
4. Write `docs/releases/TAG.md` and push the tag. Nothing is built on GitHub.
5. `tools/release-classic.sh TAG OUT` builds the classic programs and the floppy
   on Linux from a clean clone of the tag. Put them, the disk image and its
   `.sha256` into a draft release.
6. `tools/check-release.sh TAG` downloads and checks every file. Run it on the
   draft, publish, then run it again: it also tries each download link.

## Watching a game's log

The SDL builds (Linux and Mac OS X) write `FuseBots Log`: in the folder the game
was started from on Linux, in `~/Library/Logs` on a Mac. It records what matters;
start the game from a terminal with `BT_LOG=debug` for everything, for example
`BT_LOG=debug ./FuseBots` or
`BT_LOG=debug FuseBots.app/Contents/MacOS/FuseBots`.

A debug build made with `-DFUSEBOTS_NETLOG=ON` also sends its log over the network:

```bash
socat -u UDP-RECV:7356,reuseaddr -
```

## Finding your way around

- `src/`, `include/`: one game core, with drawing, sound and input for classic
  Macs and for SDL. See [the architecture notes](../notes/architecture.md).
- `resources/`, `tools/art/`: the art and sound, and what makes them. See
  [the asset pipeline](asset-pipeline.md).
- `tests/`: runs on any computer, no Mac needed.
