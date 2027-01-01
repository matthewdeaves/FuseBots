#!/bin/sh
# Run inside the ImageMagick container by ui.sh, in the repository's root.
#   cut.sh RENDERS OUT     the renders of ui.py, which have an SDL window's size,
#                          to resources/gfx/sdl/ui-*.bmp, and halved, with hard
#                          edges, to OUT/*.pam, which uipal gives the palette
#   cut.sh RENDERS OUT SHEET PART...   that sheet alone, from these renders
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

# maps: the three, small, from the game's own tiles, and those not chosen: only
# darker, for one still wants to know them apart, in the Macs' palette too
maps() {
    sh tools/art/ui/maps.sh "$tmp/2" && half ui-map
    for d in 1 2; do
        magick "$tmp/$d/ui-map.png" \( +clone -color-matrix '.48 .06 .06 .06 .48 .06 .06 .06 .48' \) +append +repage "PNG32:$tmp/$d/ui-map.png"
    done
    finish ui-map
}

# cup: a trophy still to be won, its shape alone, and the won one
cup() {
    magick "$sdl/icons.bmp" -crop 64x64+256+0 +repage \
        \( +clone -channel RGB -fill '#d8bc84' -colorize 100 +channel \) +swap -append +repage "PNG32:$tmp/2/ui-cup.png"
    half ui-cup && finish ui-cup
}

# wall: behind lobby and cards
wall() {
    cp "$in/shop.png" "$tmp/2/backdrop.png"
    half backdrop
    magick "$tmp/1/backdrop.png" -type TrueColorAlpha -depth 8 "$out/backdrop.pam"
    magick "$tmp/2/backdrop.png" -alpha off -strip -define bmp:format=bmp3 -type TrueColor "$sdl/backdrop.bmp"
}

# mark: on the next wall to fall
mark() {
    cp "$in/falling.png" "$tmp/2/falling.png"
    half falling
    magick "$tmp/1/falling.png" -type TrueColorAlpha -depth 8 "$out/falling.pam"
    magick "$sdl/tiles.bmp" \( "$tmp/2/falling.png" "$tmp/2/falling.png" "$tmp/2/falling.png" -append \) \
        -geometry +768+0 -compose copy -composite +repage -strip -define bmp:format=bmp4 "$tmp/tiles.bmp"
    cp "$tmp/tiles.bmp" "$sdl/tiles.bmp"
}

# only one: ui-cup, ui-map, backdrop, falling, or a sheet: NAME PART...
if [ $# -gt 2 ]; then
    shift 2
    case $1 in
    ui-cup) cup ;;
    ui-map) maps ;;
    backdrop) wall ;;
    falling) mark ;;
    *) sheet "$@" ;;
    esac
    rm -rf "$tmp"
    exit
fi

for n in board plate steel hazard key crate rays bunting letters cross; do sheet "ui-$n" "$n"; done
sheet ui-button button-rest button-chosen button-pressed button-off
sheet ui-drawer drawer-rest drawer-chosen drawer-pressed drawer-off
sheet ui-value value-rest value-off
sheet ui-tag tag-tip tag-name
sheet ui-spark spark-0 spark-1
sheet ui-sign sign-robot sign-players sign-volume sign-bots sign-skill sign-wins sign-chart sign-start
sheet ui-mark mark-shield mark-arrow mark-boot mark-bang mark-crate mark-clock mark-lot mark-tick mark-wait mark-mute

maps

cup

# the six pick-ups, large, for the help page: the game's own badges
for k in 0 1 2 3 4 5; do
    magick "tools/art/out/render/power_${k}_2.png" -trim +repage -filter Lanczos -resize 74x74 -gravity center \
        -background none -extent 80x80 +repage "PNG32:$tmp/2/gift-$k.png"
    half "gift-$k"
    rim 1 "gift-$k" 1
    rim 2 "gift-$k" 2
done
for d in 1 2; do (cd "$tmp/$d" && magick gift-[0-5].png +append +repage PNG32:ui-gift.png); done
finish ui-gift

for n in panel hazard-head; do
    cp "$in/$n.png" "$tmp/2/$n.png"
    half "$n"
done
# the panel: header, header with the question's hazard frame, one player
for d in 1 2; do

    w=$((160 * d)) h=$((88 * d)) s=$((82 * d))
    magick "$tmp/$d/panel.png" -crop "${w}x${h}+0+0" +repage "$tmp/$d/head.png"
    magick "$tmp/$d/panel.png" -crop "${w}x${s}+0+$((h + s))" +repage -background '#141a34' -extent "${w}x${h}" "$tmp/$d/slot.png"
    magick "$tmp/$d/head.png" "$tmp/$d/hazard-head.png" -geometry "+$d+$d" -composite "$tmp/$d/ask.png"
    # inside, exactly the colour that the code clears with
    for n in head ask slot; do
        magick "$tmp/$d/$n.png" -fuzz 4% -fill '#141a34' -draw "color $((80 * d)),$((41 * d)) floodfill" "$tmp/$d/$n.png"
    done
    magick "$tmp/$d/head.png" "$tmp/$d/ask.png" "$tmp/$d/slot.png" -append +repage "PNG32:$tmp/$d/ui-panel.png"
done
finish ui-panel

wall
mark
rm -rf "$tmp"
