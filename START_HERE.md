# FuseBots: which file do I need?

| Your Mac | File |
|---|---|
| Any Mac with Mac OS X 10.3.9 or later, or macOS | `FuseBots-Mac-OS-X.dmg` |
| Mac SE or another black and white Mac | `FuseBots-SE-800K.dsk` or `.image` |
| Colour 68k Mac with MacTCP | `FuseBots-68K.bin` |
| Power Mac with MacTCP | `FuseBots-PPC-MacTCP.bin` |
| Power Mac with Open Transport | `FuseBots-PPC-OT.bin` |

## Mac OS X and macOS

Open the `.dmg` and drag FuseBots to Applications. It is one app for PowerPC, Intel
and Apple Silicon, and Apple has notarised it.

## The floppy, for a Mac SE

Both files are the same 800K disk. It holds just the game, so start the Mac from its
own disk first.

- **Floppy Emu or another drive emulator:** copy `FuseBots-SE-800K.dsk` to its card.
- **A real floppy:** open `FuseBots-SE-800K.image` with Disk Copy 4.2 on an old Mac that
  has an 800K or 1.4 MB drive, and make a disk. USB floppy drives cannot write 800K disks.

Then copy FuseBots to your hard disk, if you have one, and open it.

## The `.bin` files

These are programs in MacBinary form. Copy one to the old Mac, by FTP for example, and
open it there with StuffIt Expander. You then have FuseBots, ready to open.
`FuseBots-SE.bin` is the program from the floppy.

## To play together

Put the Macs on one network, with TCP/IP set up. Open FuseBots on each and choose the
network game. They find each other. You can also play alone against the computer.
