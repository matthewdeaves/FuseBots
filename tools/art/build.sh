#!/bin/sh
# Regenerate every picture, sound and resource from the scripts in tools/art.
# Nothing here is needed to build the game: the outputs are committed.
#
#   tools/art/build.sh              everything, run from the repository root or anywhere
#   tools/art/build.sh --no-render  reuse the Blender frames in tools/art/out
#   tools/art/build.sh --resources  only the .r files again, from the sheets
#
# Needs Blender 4.3, python3 with Pillow and numpy, and the DejaVu fonts (the
# SDL font's Lato is in tools/art/sources/lato). When
# blender is not on the PATH the script re-runs itself in the game-art container
# through $GAME_ART (the path of a script that runs Blender in a container).
set -eu
cd "$(dirname "$0")/../.."

# The sounds and music (tools/art/music) need a C compiler and the menus' pieces
# (tools/art/ui) ImageMagick too, which are in other containers: so five steps,
# music, sheets, pieces, sheets in the final palette, resources.
if ! command -v blender >/dev/null 2>&1; then
    : "${GAME_ART:?blender not found: set GAME_ART to the game-art.sh wrapper}"
    # the last step alone: it must not reach the renders, which --sheets removes
    [ "${1:-}" != "--resources" ] || exec bash "$GAME_ART" -C . sh tools/art/build.sh --resources
    sh tools/art/music/make.sh tools/art/out/music
    CPUS="${CPUS:-2}" bash "$GAME_ART" -C . sh tools/art/build.sh --sheets "$@"
    [ "${1:-}" = "--no-render" ] || tools/art/ui/ui.sh render tools/art/out/ui
    tools/art/ui/ui.sh pieces tools/art/out/ui
    # the menus took some places of the palette: every sheet anew in what it is now
    CPUS="${CPUS:-2}" bash "$GAME_ART" -C . python3 tools/art/reduce.py --again
    CPUS="${CPUS:-2}" exec bash "$GAME_ART" -C . sh tools/art/build.sh --resources
fi

export PYTHONDONTWRITEBYTECODE=1
if [ "${1:-}" = "--resources" ]; then
    python3 tools/art/resources.py
    python3 tests/test_art_resources.py
    python3 tests/test_png2pict.py
    exit
fi
[ "${1:-}" != "--sheets" ] || shift

if [ "${1:-}" != "--no-render" ]; then
    rm -rf tools/art/out/render
    mkdir -p tools/art/out/render
    for script in scene effects; do
        blender -b -P "tools/art/$script.py" -- "$PWD/tools/art/out/render" \
            --ppt 192 --samples 32 > "tools/art/out/$script.log" 2>&1 ||
            { tail -40 "tools/art/out/$script.log"; exit 1; }
        if grep -q "^Traceback" "tools/art/out/$script.log"; then
            tail -40 "tools/art/out/$script.log"
            exit 1
        fi
    done
fi

python3 tools/art/reduce.py
python3 tools/art/sound.py
python3 tools/art/mock.py
python3 tools/make-sdl-font.py tools/art/sources/lato
