#!/bin/sh
# field.sh TILE THEME [-se] < MAP     a map of 15 x 13 letters to uimock's lines:
#   # wall  P pillar  + crate  . floor   (rows as in src/tilemap.c; 1 to 6: crate breaking)
awk -v t="$1" -v theme="$2" -v se="${3:-}" '
function tile(col) { printf "img tiles%s %d %d %d %d %d %d\n", se, c * t, r * t, col * t, theme * t, t, t }
{ row[NR - 1] = $0 }
END {
    for (r = 0; r < 13; r++) for (c = 0; c < 15; c++) {
        k = substr(row[r], c + 1, 1)
        up = r ? substr(row[r - 1], c + 1, 1) : "."
        if (k == "#") tile(3)
        else if (k == "P") tile(4)
        else if (k == "+") tile(5)
        else {
            tile(se == "" && up ~ /[#P+]/ ? 2 : (r + c) % 2)
            if (k ~ /[1-6]/) tile(5 + k)
        }
    }
}'
