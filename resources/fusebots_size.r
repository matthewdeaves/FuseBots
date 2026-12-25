/*
 * fusebots_size.r -- SIZE resource (memory partition)
 *
 * The colour tier needs about 1.5 MB for its 8-bit buffers and sheets and
 * 0.35 for sounds, then what PeerTalk takes and the lobby's pictures: with 2.5
 * MB the last of these found no room.  Drawn shapes stand in for what does not
 * fit, so less will do.  The Mac SE tier needs far less, and
 * the minimum keeps it launchable on a 4 MB machine.
 *
 * Links on an emulated 4 MB Mac SE at the preferred size, 25 Dec 2026:
 * PeerTalk may take 2,063,911 bytes, makes 7 links, its most, in 187,186.
 */

#include "Retro68APPL.r"

resource 'SIZE' (-1) {
    dontSaveScreen,
    acceptSuspendResumeEvents,
    enableOptionSwitch,
    canBackground,
    multiFinderAware,
    backgroundAndForeground,
    dontGetFrontClicks,
    ignoreChildDiedEvents,
    not32BitCompatible,
    reserved, reserved, reserved, reserved, reserved, reserved, reserved,
    3072 * 1024,    /* preferred size: 3 MB */
    1200 * 1024     /* minimum size */
};
