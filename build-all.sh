#!/bin/sh
# The old name for tools/build-classic.sh: the same build, left in build-*/,
# with the tests of the 68k one.
# Usage: ./build-all.sh [68k|ppc-mactcp|ppc-ot|all]
cd "$(dirname "$0")" || exit 1
[ "${1:-all}" = all ] && set -- 68k ppc-mactcp ppc-ot
if [ -z "${RETRO68_TOOLCHAIN:-}" ] && [ -d "$HOME/Retro68-build/toolchain" ]; then
    export RETRO68_TOOLCHAIN="$HOME/Retro68-build/toolchain"
fi
CHECK=1 OUT="$PWD" PREFIX=build- exec tools/build-classic.sh "$@"
