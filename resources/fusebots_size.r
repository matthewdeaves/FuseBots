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
 * An emulated 4 MB Mac SE, System 6.0.7 with MultiFinder, 1 Jan 2027, with
 * PeerTalk 2.0.0, which takes 178,980 bytes for its 8 links:
 *
 *   partition   free for it   links   free after it
 *   1312 K        222,003     8       140,544
 *   1296 K        209,715     8       124,160
 *   1280 K        197,427     8       107,776
 *
 * With 1296 K a match of seven rounds ran to its end and the game quit by
 * itself: 99,056 bytes free after every round, the same each time.  So that
 * stays the minimum; 1280 K would do for the links but was not played.  The
 * menus' pieces are drawn shapes there.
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
