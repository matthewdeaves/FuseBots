#!/bin/sh
# smoke-log.sh LOG OUT_DIR NAME -- for smoke-classic.sh and smoke-ppc.sh: did
# the game play a round and quit without an error? Leaves the log readable.
set -eu
log="$2/FuseBots Log"
tr '\r' '\n' < "$1" > "$log"
fail() { echo "smoke: FAILED: $1 (pictures and log in $2)" >&2; exit 1; }
grep -q "RESULT round=" "$log" || fail "no round was played to its end" "$2"
grep -q "AUTOPLAY done" "$log" || fail "the match did not end" "$2"
grep -q "Shutting down" "$log" || fail "the game did not quit" "$2"
# the emulated Mac has no network, which the game may say
if grep -F '[ERR]' "$log" | grep -v "PT_Init failed" >&2; then
    fail "it logged an error" "$2"
fi
echo "smoke: $3 played a round and quit"
grep "RESULT round=" "$log"
