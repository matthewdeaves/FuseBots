#!/usr/bin/env bash
# Build every classic Mac target with Retro68, each into dist/<target>/.
#
#   tools/build-classic.sh [target...]
#   targets: 68k 68k-se ppc-mactcp ppc-ot          (default: all four)
#
# Environment:
#   PEERTALK_DIR, CLOG_DIR, GAMEKIT_DIR
#                            dependency checkouts (default ../peertalk, ../clog,
#                            ../gamekit)
#   PEERTALK_REF, CLOG_REF, GAMEKIT_REF
#                            build that commit of them instead of the files
#                            as they are
#   IMG                      toolchain image (default home-server/retro68:1, a
#                            local build of Retro68, and what releases are built
#                            with). Not used when
#                            RETRO68_TOOLCHAIN is already set
#   OUT                      output folder (default dist)
#   PREFIX                   put before each target's folder name
#   CMAKE_ARGS               extra arguments, e.g. -DFUSEBOTS_DEBUG=OFF
#   CHECK                    1: also the 68k build's tests: the assembler on a
#                            simulated 68000; and tests/budget.txt
#   JOBS                     make jobs per target (default 2)
set -euo pipefail

SRC="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${OUT:-$SRC/dist}"
IMG="${IMG:-home-server/retro68:1}"
JOBS="${JOBS:-2}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

# A dependency as a folder: the checkout itself, or a clean export of a commit.
dep() {     # name dir ref
    local dir
    dir="$(cd "$2" && pwd)"
    if [ -n "$3" ]; then
        rm -rf "$OUT/deps/$1"
        mkdir -p "$OUT/deps/$1"
        git -C "$dir" archive "$3" | tar -x -C "$OUT/deps/$1"
        dir="$OUT/deps/$1"
    fi
    echo "$dir"
}
PT="$(dep peertalk "${PEERTALK_DIR:-$SRC/../peertalk}" "${PEERTALK_REF:-}")"
CL="$(dep clog "${CLOG_DIR:-$SRC/../clog}" "${CLOG_REF:-}")"
GK="$(dep gamekit "${GAMEKIT_DIR:-$SRC/../gamekit}" "${GAMEKIT_REF:-}")"

# A library that is not the one CMakeLists.txt pins gives other sizes and other
# speeds: say so, or a bench is believed that nobody else can repeat.
pinned() {  # name dir
    local pin want have
    pin="$(sed -n "/FetchContent_Declare($1\$/,/)/s/.*GIT_TAG  *//p" "$SRC/CMakeLists.txt")"
    case "$2" in
    "$OUT"/deps/*) echo "$1: as exported; the pin is $pin"; return ;;
    esac
    if [ "$(git -C "$2" rev-parse --show-toplevel 2>/dev/null)" != "$2" ]; then
        echo "$1: a folder without its history; the pin is $pin"
        return
    fi
    have="$(git -C "$2" rev-parse HEAD)"
    want="$(git -C "$2" rev-parse -q --verify "$pin^{commit}" || echo unknown)"
    [ "$have" = "$want" ] && [ -z "$(git -C "$2" status --porcelain)" ] ||
        echo "WARNING: $1 is not at its pin $pin but at $(git -C "$2" describe --tags --always --dirty)" >&2
}
pinned clog "$CL"
pinned peertalk "$PT"
pinned gamekit "$GK"

[ $# -gt 0 ] || set -- 68k 68k-se ppc-mactcp ppc-ot
status=0

for target in "$@"; do
    args=()
    case "$target" in
        68k)        arch=m68k-apple-macos; tc=retro68
                    [ -z "${CHECK:-}" ] || args=(-DFUSEBOTS_TESTS=ON) ;;
        68k-se)     arch=m68k-apple-macos; tc=retro68
                    args=(-DFUSEBOTS_SE_ONLY=ON) ;;
        ppc-mactcp) arch=powerpc-apple-macos; tc=retroppc
                    args=(-DPT_PLATFORM=MACTCP) ;;
        ppc-ot)     arch=powerpc-apple-macos; tc=retroppc
                    args=(-DPT_PLATFORM=OT) ;;
        *) echo "unknown target: $target" >&2; exit 2 ;;
    esac
    build="$OUT/${PREFIX:-}$target"
    rm -rf "$build"
    mkdir -p "$build"
    # shellcheck disable=SC2016 # for the inner shell
    cmd='tc=${RETRO68_TOOLCHAIN:-/Retro68-build/toolchain}
src=$1 build=$2 file=$3 jobs=$4
shift 4
cd "$build" &&
cmake "$src" -DCMAKE_TOOLCHAIN_FILE="$tc/$file" "$@" >cmake.log 2>&1 &&
make -j"$jobs" >make.log 2>&1 &&
{ [ ! -f CTestTestfile.cmake ] || ctest --output-on-failure >ctest.log 2>&1; }'
    file="$arch/cmake/$tc.toolchain.cmake"
    set +e
    # shellcheck disable=SC2086 # CMAKE_ARGS is several words
    if [ -n "${RETRO68_TOOLCHAIN:-}" ]; then
        sh -c "$cmd" sh "$SRC" "$build" "$file" "$JOBS" \
            -DPEERTALK_DIR="$PT" -DCLOG_DIR="$CL" -DGAMEKIT_DIR="$GK" \
            ${args[@]+"${args[@]}"} ${CMAKE_ARGS:-}
    else
        docker run --rm --network none --cpus 2 --user "$(id -u):$(id -g)" \
            -e HOME=/tmp --entrypoint "" \
            -v "$SRC:$SRC:ro" -v "$PT:$PT:ro" -v "$CL:$CL:ro" \
            -v "$GK:$GK:ro" \
            -v "$build:$build" "$IMG" \
            sh -c "$cmd" sh "$SRC" "$build" "$file" "$JOBS" \
            -DPEERTALK_DIR="$PT" -DCLOG_DIR="$CL" -DGAMEKIT_DIR="$GK" \
            ${args[@]+"${args[@]}"} ${CMAKE_ARGS:-}
    fi
    rc=$?
    set -e
    echo "== $target: $([ $rc -eq 0 ] && echo built || echo FAILED) ($build)"
    cat "$build/cmake.log" "$build/make.log" 2>/dev/null |
        grep -E 'warning:|error:|CMake Error|undefined reference|overflow|\*\*\*' |
        head -40 || true
    [ $rc -eq 0 ] && ls -l "$build"/FuseBots.bin "$build"/FuseBots.dsk
    if [ -s "$build/ctest.log" ]; then tail -40 "$build/ctest.log"; fi
    [ $rc -ne 0 ] || "$SRC/tools/optimised.sh" "$build" || rc=1
    if [ $rc -eq 0 ] && [ "$target" = 68k-se ] && [ -n "${CHECK:-}" ]; then
        "$SRC/tools/budget.sh" floppy "$build/FuseBots.bin" || rc=1
    fi
    [ $rc -eq 0 ] || status=1
done
exit $status
