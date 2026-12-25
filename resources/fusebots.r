/*
 * fusebots.r -- Menu resources for FuseBots
 *
 * Apple menu (desk accessories) and File menu (Quit).
 * Source: Macintosh Game Programming Techniques (1996), Chapter 4.
 */

#include "Retro68APPL.r"
#include "Menus.r"
#include "Dialogs.r"

resource 'MENU' (128, "Apple") {
    128,
    textMenuProc,
    allEnabled,
    enabled,
    apple,
    {
        "About FuseBots\311", noIcon, noKey, noMark, plain
    }
};

resource 'MENU' (129, "File") {
    129,
    textMenuProc,
    allEnabled,
    enabled,
    "File",
    {
        "Quit", noIcon, "Q", noMark, plain
    }
};

/* The bundle; its signature and the version are in fusebots_version.r.in. The icon family (id 128) is generated art:
 * resources/fusebots_icons.r. The Finder only reads the BNDL when the file's
 * "has bundle" bit is set, which tools/macfile.c sets after the build.
 */
data 'BNDL' (128, purgeable) {
    $"46555342000000014652454600000000"
    $"008049434E23000000000080"
};

data 'FREF' (128, purgeable) {
    $"4150504C000000"
};


/* A Mac with less than 2 MB: all it is told, before it quits (main.c). */
resource 'ALRT' (128, purgeable) {
    { 60, 76, 186, 436 }, 128,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    alertPositionMainScreen
};

resource 'DITL' (128, purgeable) {
    {
        { 90, 270, 110, 340 }, Button { enabled, "Quit" },
        { 16, 76, 74, 340 }, StaticText {
            disabled, "FuseBots needs 2 MB of memory."
        }
    }
};

resource 'ALRT' (129, purgeable) {
    { 60, 76, 206, 436 }, 129,
    {
        OK, visible, silent,
        OK, visible, silent,
        OK, visible, silent,
        OK, visible, silent
    },
    alertPositionMainScreen
};

resource 'DITL' (129, purgeable) {
    {
        { 110, 270, 130, 340 }, Button { enabled, "OK" },
        { 16, 76, 96, 340 }, StaticText {
            disabled, "FuseBots\rBreak crates, lay bombs, be the last robot standing.\rPress H on the title page for help."
        }
    }
};

resource 'ALRT' (130, purgeable) {
    { 60, 76, 186, 436 }, 130,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    alertPositionMainScreen
};

resource 'DITL' (130, purgeable) {
    {
        { 90, 270, 110, 340 }, Button { enabled, "Quit" },
        { 16, 76, 74, 340 }, StaticText {
            disabled, "Not enough memory. Close other programs, or "
                      "give FuseBots more in Get Info."
        }
    }
};
