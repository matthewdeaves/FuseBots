#!/bin/sh
# Run inside the art container by ui.sh, in the repository's root.
#   cut.sh RENDERS OUTDIR     the renders of ui.py to the colour Macs' size and
#                             palette, states and signs joined into sheets
set -eu
in=$1
out=$2
tmp=$(mktemp -d)
mkdir -p "$out"

# the colours the other colour sheets already use, without the clear one, and
# those of the enamel, the steel and the bench (UI_MORE): reduce.py's palette
# has to be made again with these pieces among its samples
UI_MORE="fff0c8 f0dcac d8bc84 f0d08c ffd24a f0b428 b86c10 1c2c68 24367c 141a34 5c6888 74829e 4a2c18 382010 603c20 fff6dc a89878 80603c d09a58 8a5626 a85e08 202e6c 78819c 502c10 e0b060"
set --
for c in $UI_MORE; do set -- "$@" "xc:#$c"; done
magick -size 1x1 "$@" +append "$tmp/more.png"
magick resources/gfx/colour/*.png "$tmp/more.png" -alpha off -unique-colors +append \
    -fill black -opaque '#ff00ff' -unique-colors "$tmp/pal.png"

# reduce NAME DITHER: half the render's size, edges hard, in the palette
reduce() {
    size=$(magick identify -format '%w' "$in/$1.png")
    by=50%
    case $1:$size in shop:640 | panel:160 | bunting:640) by=100% ;; esac
    magick "$in/$1.png" -filter Box -resize $by -channel A -threshold 50% +channel \
        -background black -alpha background "$tmp/a.png"
    magick "$tmp/a.png" -alpha extract "$tmp/m.png"
    magick "$tmp/a.png" -alpha off -dither "$2" -remap "$tmp/pal.png" "$tmp/m.png" \
        -alpha off -compose copy_opacity -composite -strip "PNG32:$tmp/$1.png"
}

# a dark pixel all round, as the game's icons have
rim() {
    magick "$tmp/$1.png" \( +clone -alpha extract -morphology Dilate Diamond:1 -background '#161022' -alpha shape \) \
        +swap -compose over -composite +repage "PNG32:$tmp/$1.png"
}

# sheet NAME PART...: one below the other
sheet() {
    name=$1
    shift
    n=0
    for part; do
        [ -f "$in/$part.png" ] || return 0
        reduce "$part" None
        case $name in ui-sign | ui-mark) rim "$part" ;; esac
        set -- "$@" "$tmp/$part.png"
        n=$((n + 1))
    done
    shift "$n"
    magick "$@" -append +repage -strip "PNG32:$out/$name.png"
}

for n in board chain plate steel hazard key crate rays bunting panel letters falling; do
    [ -f "$in/$n.png" ] || continue
    reduce $n None
    cp "$tmp/$n.png" "$out/ui-$n.png"
done
if [ -f "$in/shop.png" ]; then
    reduce shop FloydSteinberg
    cp "$tmp/shop.png" "$out/ui-shop.png"
fi
sheet ui-button button-rest button-chosen button-pressed button-off
sheet ui-drawer drawer-rest drawer-chosen drawer-pressed drawer-off
sheet ui-value value-rest value-off
sheet ui-spark spark-0 spark-1
sheet ui-sign sign-robot sign-players sign-volume sign-bots sign-skill sign-wins sign-chart
sheet ui-mark mark-shield mark-arrow mark-boot mark-bang mark-crate mark-clock mark-lot mark-tick mark-wait mark-mute
rm -rf "$tmp"
