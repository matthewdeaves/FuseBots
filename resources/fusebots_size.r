/*
 * fusebots_size.r -- SIZE resource (memory partition)
 *
 * The colour tier: 2.0 MB in use on a Mac II without network or sounds (its
 * log, 26 Dec 2026), 0.35 for sounds, 0.3 for PeerTalk, 0.1 for music, then on
 * the menus 0.45 while the big robots come in and 0.17 for a background.  With
 * 3 MB the last two found no room (OS 9).  Drawn shapes stand in for what does
 * not fit, so less will do.  The Mac SE tier needs far less, and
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
    4096 * 1024,    /* preferred size: 4 MB */
    1296 * 1024     /* minimum size */
};
