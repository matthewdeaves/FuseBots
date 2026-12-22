# Engineering checks

`!` = serious. Answer `<id> pass|fail|n/a <repo/file:line> <8 words>`. Read the code cited; say "not verified" when something was not run.
Most effort goes to E1, E2 and E3.

## E1 Separation of concerns
- E1.1 ! A layer or repo reaches into another against `notes/architecture.md`, including by sharing a global or by knowing its internals
- E1.2 One piece of state has two owners, or a fact is stored in two places that can disagree
- E1.3 ! Two paths for one job: an old path kept beside its replacement, a migration half done
- E1.4 Logic that every platform needs is written per platform, or a platform detail sits in shared code
- E1.5 The game works round a library fault instead of fixing the library

## E2 Simplicity
- E2.1 The same behaviour fits in clearly less code
- E2.2 Options, hooks or layers nobody uses; code no caller can reach
- E2.3 A function over 80 lines or complexity 15 with no reason; a clone of 10 lines or more
- E2.4 Comments that restate code, stale docs, names that no longer fit

## E3 Correctness
- E3.1 ! Bytes from the network can cause an out-of-range access, a hang, or a wrong state
- E3.2 ! Two machines can end up with different results from the same events
- E3.3 ! A call on the game loop can block, or work without a bound
- E3.4 ! Interrupt or notifier code allocates, moves memory, or races the main loop; A5 or UPP misuse
- E3.5 ! A handle, port, stream, device or sound channel is used unlocked, after release, or left open on an exit path
- E3.6 A returned error is ignored where the player would notice
- E3.7 Integer width, alignment, byte order or tick wrap-around is wrong on some target
- E3.8 Large stack buffers or recursion on 68k

## E4 Tests
- E4.1 A rule or a fixed bug has no test that would fail without it
- E4.2 ! A test was weakened to pass, or something is reported as working that was never run
- E4.3 A test depends on timing, order or the real network where it need not
- E4.4 A target or tier has no automated run at all

## E5 Speed and memory, by measurement
- E5.1 ! The SE drops under 10 fps, or does not fit its memory partition
- E5.2 Work repeats every frame though nothing changed
- E5.3 A speed claim has no figure, or none from the right kind of machine (emulators do not prove SE or G4 speed)
- E5.4 Network traffic is more than the slowest machine can take with 4 players

## E6 Build and release
- E6.1 ! A clean checkout does not build with the documented command
- E6.2 A new warning, or a warning switched off instead of fixed
- E6.3 Dependencies are not pinned; a generated file differs from what its script makes
- E6.4 A package misses its licence, version, icon or README, or carries debug output
- E6.5 ! A public file names a private host, address or person

Proposals: `P<n> | area | smallest change | checks it clears | risk`. One that adds code says what it removes. Not judged: style with no effect.
