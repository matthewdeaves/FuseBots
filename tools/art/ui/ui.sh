#!/bin/sh
# The menus' pieces, their mock-ups and their words. From any folder:
#   ui.sh render TMP [PREFIXES [SIZE]]  the Blender models (ui.py) to TMP/render:
#                                 half an hour; SIZE 1 is a quick look
#   ui.sh pieces TMP              cuts the renders for SDL and colour into
#                                 resources/gfx, finds the menus room in the
#                                 palette, sets the falling mark into the tiles
#   ui.sh piece TMP SHEET PART...   one sheet alone, in the palette there is:
#                                 piece TMP ui-tag tag-tip tag-name; or
#                                 ui-cup, ui-map, backdrop (render shop), falling
#   ui.sh mock TMP FONTS          every screen to TMP/mock/*.png, NAME-se for
#                                 the SE, NAME-2x for SDL
#   ui.sh letters TMP FONTS       the letters' widths, for tests/letters.h
# After pieces, or after a change to a picture in gfx/se, make the resources:
# build.sh --resources in the art container.
# FONTS holds chicago12.nfnt and geneva9, 12, 14 and 24: the NFNT resources of
# a System file of your own, as raw bytes. They are Apple's and must not be put
# in this repository.
# Containers: ART_IMAGE has Blender, MAGICK_IMAGE ImageMagick, CC_IMAGE a C
# compiler with zlib.
set -eu
top=$(cd "$(dirname "$0")/../../.." && pwd)
what=$1
mkdir -p "$2"
tmp=$(cd "$2" && pwd)
places=16                                   # colours given to the menus

inside() {
    image=$1 entry=$2
    shift 2
    docker run --rm --network none --cpus 2 --cpu-shares 64 --user "$(id -u):$(id -g)" -e HOME=/tmp \
        -e PYTHONDONTWRITEBYTECODE=1 -v "$top:/w" -v "$tmp:/t" -w /w --entrypoint "$entry" "$image" "$@"
}
magick() { inside "${MAGICK_IMAGE:-rts-art:1}" sh "$@"; }
cc() { inside "${CC_IMAGE:-home-server/retro-ci:1}" sh "$@"; }

compile() { # NAME: to TMP
    cc -c "cd tools/art/ui && cc -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -O2 $1.c pam.c -lz -lm -o /t/$1"
}
pams() {
    # shellcheck disable=SC2016  # for the shell in the container
    magick -c 'rm -rf /t/pam /t/pam2; mkdir -p /t/pam /t/pam2
        p() { for f in $1/*.$4; do magick $f -alpha on -type TrueColorAlpha -depth 8 $3/$(basename $f .$4)$2.pam; done; }
        p resources/gfx/colour "" /t/pam png; p resources/gfx/se -se /t/pam png; p resources/gfx/sdl "" /t/pam2 bmp
        magick resources/gfx/sdl/bigbots.bmp -filter Triangle -resize 1408x768! -type TrueColorAlpha -depth 8 /t/pam2/bigbots.pam
        magick resources/font/ui.bmp -alpha on -type TrueColorAlpha -depth 8 /t/pam2/font.pam; cp /t/pam2/font.pam /t/pam/'
}

case $what in
render)
    mkdir -p "$tmp/render"
    inside "${ART_IMAGE:-home-server/game-art:1}" blender -b -noaudio -P tools/art/ui/ui.py -- /t/render "${3:-}" "${4:-2}"
    ;;
pieces)
    compile uipal
    magick tools/art/ui/cut.sh /t/render /t/cut
    cc -c "/t/uipal resources/gfx/colour $places /t/cut/*.pam"
    ;;
piece)
    shift 2
    compile uipal
    magick tools/art/ui/cut.sh /t/render /t/cut "$@"
    cc -c "/t/uipal resources/gfx/colour 0 /t/cut/$1.pam"
    ;;
mock | letters)
    rm -rf "$tmp/fonts"
    cp -r "$3" "$tmp/fonts"
    compile uimock
    if [ "$what" = letters ]; then
        cc -c '/t/uimock -m /t/fonts'
        exit
    fi
    pams
    rm -rf "$tmp/lay" "$tmp/mock"
    mkdir -p "$tmp/lay" "$tmp/mock"
    cc -c '/t/uimock -l tools/art/ui/widths.txt /t/pam /t/fonts' > "$tmp/widths"
    WIDTHS=$tmp/widths "$top/tools/art/ui/layouts.sh" "$tmp/lay"
    # shellcheck disable=SC2016
    cc -c 'for f in /t/lay/*.txt; do
        n=$(basename $f .txt)
        case $n in field*) continue ;; *-se) ;; *) /t/uimock $f /t/pam2 /t/fonts /t/mock/$n-2x.pam -2 ;; esac
        /t/uimock $f /t/pam /t/fonts /t/mock/$n.pam
    done'
    # shellcheck disable=SC2016
    magick -c 'cd /t/mock && for f in *.pam; do magick $f -alpha off -strip ${f%.pam}.png; rm $f; done'
    ;;
*) exit 2 ;;
esac
