#!/bin/sh
# maps.sh DIR: DIR/ui-map.png, the game's three maps 104 x 90 one below the
# other, laid from the SDL tiles. Called by cut.sh, in the repository's root.
set -eu
t=resources/gfx/sdl/tiles.bmp
dir=$1
for theme in 0 1 2; do
    cells=
    y=0
    # the map's rows out of src/tilemap.c: '#' wall, '+' crate
    awk -v n="$theme" '/^    [{] "/ { k++ } k == n + 1 && /^        "/ { print substr($1, 2, 15) }' \
        src/tilemap.c > "$dir/map.txt"
    [ "$(wc -l < "$dir/map.txt")" = 13 ] || { echo "maps.sh: map $theme is not 13 rows" >&2; exit 1; }
    while read -r row; do
        x=0
        while [ $x -lt 15 ]; do
            case $(printf %s "$row" | cut -c$((x + 1))) in
            '#') c=4 ;; +) c=5 ;; *) c=0 ;;
            esac
            case $x,$y in 0,* | 14,* | *,0 | *,12) c=3 ;; esac
            cells="$cells ( mpr:s -crop 64x64+$((c * 64))+$((theme * 64)) +repage )"
            x=$((x + 1))
        done
        y=$((y + 1))
    done < "$dir/map.txt"
    # shellcheck disable=SC2086
    magick "$t" -write mpr:s +delete $cells miff:- | magick montage miff:- -font tools/art/sources/lato/Lato-Black.ttf -tile 15x13 -geometry +0+0 miff:- |
        magick miff:- -filter Box -resize '104x90!' "$dir/map-$theme.png"
done
magick "$dir/map-0.png" "$dir/map-1.png" "$dir/map-2.png" -append +repage "PNG32:$dir/ui-map.png"
