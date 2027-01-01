#!/bin/sh
# optimised.sh BUILD -- fails if anything in this build, by make or Ninja, is
# compiled without -O1, -O2, -O3 or -Os. CMake gives a library that is added
# before CMAKE_C_FLAGS is set none of them: PeerTalk and clog were built so in
# 2.0.0, 8.5 KB larger.
set -eu
[ $# -eq 1 ] || { echo "usage: $0 BUILD" >&2; exit 2; }
list=$(find "$1" -name flags.make -o -name build.ninja)
[ -n "$list" ] || { echo "$1: no flags.make or build.ninja in it" >&2; exit 2; }
# the last -O counts; Ninja names the object in the line "build ..." before
# shellcheck disable=SC2016 # awk's own $
echo "$list" | tr '\n' '\0' | xargs -0 awk '
    FNR == 1 { what = FILENAME }
    /^build / { what = $2 }
    /^(C(XX)?_FLAGS| +FLAGS) *=/ {
        seen = 1
        level = ""
        for (i = 3; i <= NF; i++) if ($i ~ /^-O/) level = $i
        if (level !~ /^-O[123s]$/) { print "not optimised: " what; bad = 1 }
    }
    END { if (!seen) print "no flags found"; exit bad || !seen }'
