/*
 * fusebots_size.r -- SIZE resource (memory partition)
 *
 * The colour tier needs about 1.5 MB for its 8-bit buffers and sheets and
 * 0.35 for sounds, then what PeerTalk takes and the lobby's pictures: with 2.5
 * MB the last of these found no room.  Drawn shapes stand in for what does not
 * fit, so less will do.  The Mac SE tier needs far less, and
 * the minimum keeps it launchable on a 4 MB machine.
 *
 * Links on an emulated 4 MB Mac SE, System 6.0.7 with MultiFinder, 25 Dec 2026.
 * PeerTalk makes 7 at most, a match of eight, in 187,186 bytes:
 *
 *   partition   free for it   links
 *   1312 K        206,949     7
 *   1296 K        194,661     7
 *   1280 K        182,373     6
 *   1264 K        170,085     6
 *
 * So the minimum is 1296 K: the smallest with a link to each of the other
 * seven. The menus' pieces are drawn shapes there.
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
    1296 * 1024     /* minimum size */
};
