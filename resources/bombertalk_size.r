/*
 * bombertalk_size.r -- SIZE resource (memory partition)
 *
 * The colour tier needs about 1.5 MB for its 8-bit buffers, sheets and
 * sounds before PeerTalk takes its share; the Mac SE tier needs far less, and
 * the minimum keeps it launchable on a 4 MB machine.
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
    2560 * 1024,    /* preferred size: 2.5 MB */
    1200 * 1024     /* minimum size */
};
