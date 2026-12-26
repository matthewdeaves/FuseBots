#!/bin/sh
# The game's sounds and music from their recipes. From any folder:
#   make.sh OUT       some two minutes; then tools/art/sound.py lays them out
# scores/ holds the tunes, notes as text, and band.txt the instruments;
# sounds/fusebots.txt says what is struck, rubbed and blown for each sound.
# Nothing is recorded and nothing comes from outside. Both programs measure what
# they make and stop at what must not be: a click, a note out of tune, a sound
# too loud. compose/ makes the tunes, with GameKit's studio
# and the player that the Macs use; foley.c makes the sounds.
#   OUT/sounds/{modern,mac22,mac11,macse}/NAME-n.wav
#   OUT/tunes/{mac22,mac11,macse}/     band.bank, NAME.tune; NAME.wav: short ones as a sample
#   OUT/heard/fusebots-NAME-{modern,colourmac,mac11,macse}.wav    every tune, played
# GAMEKIT_DIR is a GameKit at the commit that CMakeLists.txt names. The compiler
# is in a container, CC_IMAGE.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
out=$(cd "$1" && pwd)
gamekit=$(cd "${GAMEKIT_DIR:?a GameKit at the commit in CMakeLists.txt}" && pwd)
docker run --rm --network none --cpus 2 --cpu-shares 64 --user "$(id -u):$(id -g)" -e HOME=/tmp \
    -v "$here:/music:ro" -v "$out:/out" -v "$gamekit:/gk:ro" -w /music --entrypoint sh "${CC_IMAGE:-home-server/retro-ci:1}" -euc '
    cc -O2 -Wall -Wextra -I/gk/src/studio -o /tmp/foley sounds/foley.c compose/measure.c -lm
    cc -O2 -Wall -Wextra -I/gk/src/core -I/gk/src/studio -o /tmp/compose compose/*.c \
        /gk/src/studio/studio.c /gk/src/core/tune.c /gk/src/core/gk_voice.c -lm
    mkdir -p /out/sounds/modern /out/sounds/mac22 /out/sounds/mac11 /out/sounds/macse /out/tunes /out/heard
    /tmp/foley sounds/fusebots.txt /out/sounds /out/heard/sounds > /out/sounds.txt || { cat /out/sounds.txt; exit 1; }
    /tmp/compose scores /out/tunes /out/heard fusebots > /out/tunes.txt || { grep WRONG /out/tunes.txt; exit 1; }
    tail -n 1 /out/sounds.txt; grep "^[0-9]* wrong" /out/tunes.txt'
