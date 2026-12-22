/*
 * bombertalk.r -- Menu resources for BomberTalk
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
        "About BomberTalk\311", noIcon, noKey, noMark, plain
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
 * resources/bombertalk_icons.r. The Finder only reads the BNDL when the file's
 * "has bundle" bit is set, which tools/set-bundle-bit.sh does after the build.
 */
data 'BTLK' (0, purgeable) {
    $"0E426F6D62657254616C6B20322E30"
};

data 'BNDL' (128, purgeable) {
    $"42544C4B000000014652454600000000"
    $"008049434E23000000000080"
};

data 'FREF' (128, purgeable) {
    $"4150504C000000"
};

data 'vers' (1, purgeable) {
    $"02008000000003322E300E426F6D6265"
    $"7254616C6B20322E30"
};

data 'vers' (2, purgeable) {
    $"02008000000003322E300E426F6D6265"
    $"7254616C6B20322E30"
};

