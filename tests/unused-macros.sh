#!/bin/sh
# unused-macros.sh -- names defined and used nowhere: in a file of src/ by that
# file, in a header by anything. The compiler's -Wunused-macros sees no header
# and, on the host, none of the classic sources. The art's contract
# (artdefs.h) names all there is, used or not; _X_SOURCE is for the C library.
set -eu
cd "$(dirname "$0")/.."
awk '
    { text = $0 }
    /^#[ \t]*define[ \t]/ {
        name = $0
        sub(/^#[ \t]*define[ \t]+/, "", name)
        sub(/[^A-Za-z0-9_].*/, "", name)
        sub(/^#[ \t]*define[ \t]+[A-Za-z0-9_]+/, "", text)
        at = FILENAME ~ /^src/ ? FILENAME : "any"
        if (FILENAME !~ /^tests|artdefs/ && name !~ /_H$|^_.*_SOURCE$/) where[at, name] = FILENAME ":" FNR
    }
    {
        gsub(/[^A-Za-z0-9_]+/, " ", text)
        n = split(text, word, " ")
        for (i = 1; i <= n; i++) { used[FILENAME, word[i]] = 1; used["any", word[i]] = 1
            if (FILENAME ~ /def$/) listed[word[i]] = 1 }
    }
    END {
        for (key in where) {
            if (key in used) continue
            split(key, part, SUBSEP)
            if (part[2] in listed) continue
            print where[key] ": " part[2] " is used nowhere"
            bad = 1
        }
        exit bad
    }' src/*.c include/*.h include/*.def tests/*.c tests/*.h CMakeLists.txt cmake/*.cmake
