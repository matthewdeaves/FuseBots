#!/bin/sh
# Run inside the ImageMagick container by ui.sh, in the repository's root.
#   cut.sh RENDERS OUT     the renders of ui.py, which have an SDL window's size,
#                          to resources/gfx/sdl/ui-*.bmp, and halved, with hard
#                          edges, to OUT/*.pam, which uipal gives the palette
set -eu
in=$1
out=$2
sdl=resources/gfx/sdl
tmp=$(mktemp -d)
mkdir -p "$out" "$tmp/2" "$tmp/1"

# half NAME: as the colour Macs need it
half() {
    magick "$tmp/2/$1.png" -filter Box -resize 50% -channel A -threshold 50% +channel \
        -background black -alpha background "PNG32:$tmp/1/$1.png"
}

# rim DIR NAME N: a dark line of N all round, as the game's icons have
rim() {
    magick "$tmp/$1/$2.png" \( +clone -alpha extract -morphology Dilate Diamond:"$3" -background '#161022' -alpha shape \) \
        +swap -compose over -composite +repage "PNG32:$tmp/$1/$2.png"
}

# done SHEET: both sizes are joined; write them out
finish() {
    magick "$tmp/2/$1.png" -strip -define bmp:format=bmp4 "$sdl/$1.bmp"
    magick "$tmp/1/$1.png" -type TrueColorAlpha -depth 8 "$out/$1.pam"
}

# off SHEET WHAT: a second column beside the first: the same, off
off() {
    for d in 1 2; do
        magick "$tmp/$d/$1.png" \( +clone -channel RGB -modulate 60,45 +level 12%,72% +channel \) +append +repage "PNG32:$tmp/$d/$1.png"
    done
}

# sheet NAME PART...: one below the other
sheet() {
    name=$1
    shift
    for part; do
        cp "$in/$part.png" "$tmp/2/$part.png"
        half "$part"
        case $name in ui-sign | ui-mark) rim 1 "$part" 1; rim 2 "$part" 2 ;; esac
    done
    for d in 1 2; do
        # shellcheck disable=SC2046  # a list of files
        (cd "$tmp/$d" && magick $(printf '%s.png ' "$@") -append +repage "PNG32:$name.png")
    done
    case $name in ui-sign) off "$name" ;; esac
    finish "$name"
}

for n in board plate steel hazard key crate rays bunting letters; do sheet "ui-$n" "$n"; done
sheet ui-button button-rest button-chosen button-pressed button-off
sheet ui-drawer drawer-rest drawer-chosen drawer-pressed drawer-off
sheet ui-value value-rest value-off
sheet ui-spark spark-0 spark-1
sheet ui-sign sign-robot sign-players sign-volume sign-bots sign-skill sign-wins sign-chart
sheet ui-mark mark-shield mark-arrow mark-boot mark-bang mark-crate mark-clock mark-lot mark-tick mark-wait mark-mute

# the three maps, small, from the game's own tiles
sh tools/art/ui/maps.sh "$tmp/2" && half ui-map && off ui-map && finish ui-map

# a trophy still to be won: its shape alone
magick "$sdl/icons.bmp" -crop 64x64+256+0 +repage -channel RGB -fill '#d8bc84' -colorize 100 +channel "PNG32:$tmp/2/ui-cup.png"
half ui-cup && finish ui-cup

cp "$in/panel.png" "$tmp/2/panel.png"
half panel
# the panel: header, header with the question's hazard frame, one player
for d in 1 2; do

    w=$((160 * d)) h=$((88 * d)) s=$((82 * d)) c=$((16 * d))
    magick "$tmp/$d/panel.png" -crop "${w}x${h}+0+0" +repage "$tmp/$d/head.png"
    magick "$tmp/$d/panel.png" -crop "${w}x${s}+0+$((h + s))" +repage -background '#141a34' -extent "${w}x${h}" "$tmp/$d/slot.png"
    fw=$((158 * d)) fh=$((86 * d)) t=$((64 * d)) e=$((32 * d)) f=$((t - c))
    part() { magick "$tmp/$d/ui-hazard.png" -crop "$1" +repage "$tmp/$d/$2.png"; }
    part "${c}x${c}+0+0" nw && part "${c}x${c}+$f+0" ne && part "${c}x${c}+0+$f" sw && part "${c}x${c}+$f+$f" se
    part "${e}x${c}+$c+0" n && part "${e}x${c}+$c+$f" s && part "${c}x${e}+0+$c" w && part "${c}x${e}+$f+$c" e
    # edges and middle repeated from the first corner on, then the corners
    r=$((fw - c)) b=$((fh - c)) wide=$((fw - 2 * c)) high=$((fh - 2 * c))
    magick -size "${fw}x${fh}" xc:'#141a34' \
        \( -size "${wide}x${c}" tile:"$tmp/$d/n.png" \) -geometry "+$c+0" -composite \
        \( -size "${wide}x${c}" tile:"$tmp/$d/s.png" \) -geometry "+$c+$b" -composite \
        \( -size "${c}x${high}" tile:"$tmp/$d/w.png" \) -geometry "+0+$c" -composite \
        \( -size "${c}x${high}" tile:"$tmp/$d/e.png" \) -geometry "+$r+$c" -composite \
        "$tmp/$d/nw.png" -geometry +0+0 -composite "$tmp/$d/ne.png" -geometry "+$r+0" -composite \
        "$tmp/$d/sw.png" -geometry "+0+$b" -composite "$tmp/$d/se.png" -geometry "+$r+$b" -composite "$tmp/$d/frame.png"
    magick "$tmp/$d/head.png" "$tmp/$d/frame.png" -geometry "+$d+$d" -composite "$tmp/$d/ask.png"
    # inside, exactly the colour that the code clears with
    for n in head ask slot; do
        magick "$tmp/$d/$n.png" -fuzz 4% -fill '#141a34' -draw "color $((80 * d)),$((41 * d)) floodfill" "$tmp/$d/$n.png"
    done
    magick "$tmp/$d/head.png" "$tmp/$d/ask.png" "$tmp/$d/slot.png" -append +repage "PNG32:$tmp/$d/ui-panel.png"
done
finish ui-panel

# the wall behind lobby and cards, and the mark on the next wall to fall
cp "$in/shop.png" "$tmp/2/backdrop.png"
half backdrop
magick "$tmp/1/backdrop.png" -type TrueColorAlpha -depth 8 "$out/backdrop.pam"
magick "$tmp/2/backdrop.png" -alpha off -strip -define bmp:format=bmp3 -type TrueColor "$sdl/backdrop.bmp"
cp "$in/falling.png" "$tmp/2/falling.png"
half falling
magick "$tmp/1/falling.png" -type TrueColorAlpha -depth 8 "$out/falling.pam"
magick "$sdl/tiles.bmp" \( "$tmp/2/falling.png" "$tmp/2/falling.png" "$tmp/2/falling.png" -append \) \
    -geometry +768+0 -compose copy -composite +repage -strip -define bmp:format=bmp4 "$tmp/tiles.bmp"
cp "$tmp/tiles.bmp" "$sdl/tiles.bmp"
rm -rf "$tmp"
