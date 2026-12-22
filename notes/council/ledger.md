# Council ledger

| Mode, round | Area | Score, old to new | Serious left | Change | Kept? |
|---|---|---|---|---|---|
| Engineering 0 | peertalk-backends | - to 5 (E1 10, E2 1, E3 5, E4 3, E5 10, E6 3) | E3.2 E3.4 E3.5 E4.2 E6.5 | Baseline, by reading only. Round 1 in work: one byte per MacTCP event, UDP read re-entry, OT listener flag, tests for each, lab addresses out | - |
| Engineering 0 | peertalk-core | - to 4 (E1 6, E2 1, E3 2, E4 3, E5 10, E6 1) | E3.1 E3.2 E3.3 E3.5 E4.2 E6.5 | Baseline, by reading only. Round 1 in work: refresh own addresses, monotonic clock, bounded event loop, no silent swap, unused code out | - |
| Engineering 0 | clog | - to 6 (E1 8, E2 1, E3 9, E4 6, E5 10, E6 4) | none | Baseline, by reading only. Round 1 in work: examples that compile, safe default file name, tick overflow, release contents | - |
| Engineering 1 | peertalk-core | 4 to 6 (E1 8, E2 6, E3 9, E4 3, E5 5, E6 3) | E5.1 E6.1 (both: not seen running) | Dead-peer detection, bounded polling, monotonic clock, tests. Next: honest message size limit, POSIX disconnect delivery, redial after discovery stops, platform code out of core, release package | yes |
| Engineering 1 | peertalk-backends | 5 to 5 (E1 8, E2 1, E3 4, E4 6, E5 1, E6 10) | E3.3; E3.4 E5.1 (not seen running) | One byte per event, read re-entry, listener flag, tests. Next: no long busy-wait when MacTCP shuts down, then run both classic backends on emulated Macs | yes |
| Engineering 2 | peertalk-core | 6 to 7 (E1 10, E2 8, E3 10, E4 6, E5 5, E6 5) | E5.1 (not seen running) E6.5 | Platform code out of core, honest size limit, background close, tests for every fix. Next: public image in the mesh script, free test ports, docs, release package | yes |
| Engineering 2 | peertalk-backends | 5 to 5 (E1 8, E2 1, E3 5, E4 3, E5 4, E6 10) | E3.5 E4.2; E5.1 (not seen running) | Busy wait gone, separate accepts, static buffer. Next: listener survives a failed restart, both readings of Apple's accept cookie, one endpoint constructor, legal quit with a stuck write | yes |
| Engineering 3 | peertalk-core | 7 to 8 (E1 10, E2 8, E3 10, E4 6, E5 5, E6 6) | E5.1 (not seen running) | Public tools only, free test ports, leave heard as QUIT, held redial. Next: held-dial edge tests, docs | yes |
| Engineering 3 | peertalk-backends | 5 to 8 (E1 10, E2 8, E3 9, E4 6, E5 4, E6 10) | E5.1 (not seen running) | Listener survives failures, both cookie forms, one constructor, legal quit. Next: QUIT mid-round, old close kept when a dial is cancelled, OT startup event | yes |

## Questions for the owner
