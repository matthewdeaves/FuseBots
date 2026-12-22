/*
 * fusebots.r -- Menu resources for FuseBots
 *
 * Apple menu (desk accessories) and File menu (Quit).
 * Source: Macintosh Game Programming Techniques (1996), Chapter 4.
 */

#include "Retro68APPL.r"
#include "Menus.r"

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

/* Signature, bundle and version. The icon family (id 128) is generated art:
 * resources/fusebots_icons.r. The Finder only reads the BNDL when the file's
 * "has bundle" bit is set, which tools/set-bundle-bit.sh does after the build.
 */
data 'FUSB' (0, purgeable) {
    $"0C46757365426F747320322E30"
};

data 'BNDL' (128, purgeable) {
    $"46555342000000014652454600000000"
    $"008049434E23000000000080"
};

data 'FREF' (128, purgeable) {
    $"4150504C000000"
};

data 'vers' (1, purgeable) {
    $"02008000000003322E30"
    $"0C46757365426F747320322E30"
};

data 'vers' (2, purgeable) {
    $"02008000000003322E30"
    $"0C46757365426F747320322E30"
};

