#!/bin/sh
# The menus' pieces and their mock-ups. From any folder:
#   ui.sh render TMP [PREFIXES]   the Blender models (ui.py) to TMP/render, then
#                                 cut to colour/ (some minutes; needs all pieces)
#   ui.sh mock TMP FONTS          every screen to TMP/mock/*.png
# se/ is drawn by hand: edit the pictures. FONTS holds chicago12.nfnt and
# geneva9, 12, 14 and 24: the NFNT resources of a System file of your own,
# as raw bytes. They are Apple's and must not be put in this repository.
# Containers: ART_IMAGE has Blender, MAGICK_IMAGE ImageMagick, CC_IMAGE a C compiler.
set -eu
top=$(cd "$(dirname "$0")/../../.." && pwd)
what=$1; mkdir -p "$2"; tmp=$(cd "$2" && pwd)
inside() {
    image=$1 entry=$2; shift 2
    docker run --rm --network none --cpus 2 --cpu-shares 64 --user "$(id -u):$(id -g)" -e HOME=/tmp \
        -e PYTHONDONTWRITEBYTECODE=1 -v "$top:/w" -v "$tmp:/t" -w /w --entrypoint "$entry" "$image" "$@"
}
magick=${MAGICK_IMAGE:-crown-tusk-art:1}
case $what in
render)
    mkdir -p "$tmp/render"
    inside "${ART_IMAGE:-home-server/game-art:1}" blender -b -noaudio -P tools/art/ui/ui.py -- /t/render ${3:+"$3"}
    inside "$magick" sh tools/art/ui/cut.sh /t/render tools/art/ui/colour
    ;;
mock)
    rm -rf "$tmp/pam" "$tmp/lay" "$tmp/fonts"; mkdir -p "$tmp/pam" "$tmp/lay" "$tmp/mock"
    cp -r "$3" "$tmp/fonts"
    bash "$top/tools/art/ui/layouts.sh" "$tmp/lay"
    inside "$magick" sh -c 'p() { for f in $1/*.png; do magick $f -alpha on -type TrueColorAlpha -depth 8 /t/pam/$(basename $f .png)$2.pam; done; }
        p resources/gfx/colour; p resources/gfx/se -se; p tools/art/ui/colour; p tools/art/ui/se -se
        magick resources/gfx/colour/icons.png -crop 32x32+128+0 +repage -transparent "#ff00ff" -channel RGB \
            -fill "#d8bc84" -colorize 100 +channel -type TrueColorAlpha -depth 8 /t/pam/ui-cup.pam'
    inside "${CC_IMAGE:-home-server/retro-ci:1}" sh -c 'cd tools/art/ui && cc -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -O2 uimock.c pam.c -o /t/uimock &&
        cd /t && for f in lay/*.txt; do case $f in *field*) continue ;; esac
        ./uimock $f pam fonts mock/$(basename $f .txt).pam || exit 1; done'
    inside "$magick" sh -c 'cd /t/mock && for f in *.pam; do magick $f -alpha off -strip ${f%.pam}.png; rm $f; done'
    ;;
*) exit 2 ;;
esac
