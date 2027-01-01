# Running the server

A server is not needed: the Macs play by themselves. When one is there it runs the match, takes no
seat of its own, fills the empty seats with robots and lets one player start with others joining
for the next round. When it stops, a Mac takes over. It needs
[peertalk-hub](https://github.com/matthewdeaves/peertalk-hub) running on the same Linux computer,
as the same user or group. Build it with `cmake -S server -B out/server -DHUB_DIR=DIR` and
`cmake --build out/server`; without `HUB_DIR` the hub's sources are fetched.

    fusebots-server [-s SOCKET] [-f FILE] [-n NAME] [-v] [-V] [-b ROBOTS] [-m MACS]

    -s  where the hub is (default /run/peertalk-hub/hub.sock)
    -f  write the status for a games page there
    -n  the server's name on the network (default Server)
    -v  say more in the log
    -V  print the version
    -b  robots fill the seats up to this many, 0 to 4 (default 4)
    -m  Macs it takes at most, 1 to 8 (default 8)

Players open the game on a Mac on the same network; the lobby says that a server runs the match.
It starts when everybody is ready, or 20 seconds after somebody is.
Four play at a time; the others watch, and who has waited longest sits down first.

To run it as a service, `server/fusebots-server.service` is its unit file; `cmake --install` puts the
program in `bin/` and the unit in `systemd/`. The unit expects the program in
`/opt/fusebots-server/bin` and the hub's user, `peertalk`.
