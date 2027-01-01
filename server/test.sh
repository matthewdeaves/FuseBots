#!/bin/sh
# Builds the server and tries it, in a container with no network of its own.
#   server/test.sh HUB_DIR PEERTALK_DIR CLOG_DIR
set -eu
[ $# -eq 3 ] || { echo "usage: $0 HUB_DIR PEERTALK_DIR CLOG_DIR" >&2; exit 2; }
game=$(cd "$(dirname "$0")/.." && pwd)
image=peertalk-hub-test:1
docker build -q --network host -t "$image" - <"$1/tests/Dockerfile" >/dev/null
docker run --rm --cpus 2 --cpu-shares 64 --network none -u 0 \
    --cap-add NET_ADMIN --cap-add SYS_ADMIN --security-opt apparmor=unconfined \
    -v "$game:/game:ro" -v "$(cd "$1" && pwd):/hub:ro" \
    -v "$(cd "$2" && pwd):/pt:ro" -v "$(cd "$3" && pwd):/clog:ro" "$image" sh -c \
    'cmake -S /game/server -B /tmp/b -DHUB_DIR=/hub -DSERVER_TESTS=ON \
         -DPEERTALK_DIR=/pt -DCLOG_DIR=/clog >/dev/null &&
     { cmake --build /tmp/b -j2 >/tmp/build.log || { cat /tmp/build.log; false; }; } &&
     /game/tools/optimised.sh /tmp/b &&
     ctest --test-dir /tmp/b --output-on-failure'
