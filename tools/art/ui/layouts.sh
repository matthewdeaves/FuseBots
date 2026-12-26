#!/usr/bin/env bash
# layouts.sh DIR: writes the layouts of the mock-ups for uimock, every place out
# of include/uiplaces.def: NAME.txt for colour (twice as large, SDL) and
# NAME-se.txt. It is also the shortest description of how a screen is drawn.
# shellcheck disable=SC2086,SC2046,SC1007  # places are lists of numbers
set -euo pipefail
cd "$(dirname "$0")"
OUT=$1
DEF=../../../include/uiplaces.def
declare -A SE COL ALIGN SIZE CORNER
while IFS='|' read -r kind name a b c; do
    case $kind in
    UI_BOX) SE[$name]=$a COL[$name]=$b ;;
    UI_TEXT) SE[$name]=$a COL[$name]=$b ALIGN[$name]=${c% *} SIZE[$name]=${c#* } ;;
    UI_SHEET) CORNER[$name]="$a $b $c" ;;
    esac
done < <(sed -n 's/ *, */ /g; s/^\(UI_[A-Z]*\)(\([A-Z0-9_]*\) \([^)]*\)).*/\1 \2 \3/p' "$DEF" | tr -d '"' | awk '
    $1 == "UI_BOX" { print $1 "|" $2 "|" $3, $4, $5, $6 "|" $7, $8, $9, $10 "|" }
    $1 == "UI_TEXT" { print $1 "|" $2 "|" $5, $6, $7 "|" $8, $9, $10 "|" $3, $4 }
    $1 == "UI_SHEET" { print $1 "|" $2 "|" $3, $4, $5 "|" $8 "|" $12 }')

K=000000 W=fff6dc YELLOW=ffcc22 DIM=aab0cc WARN=ff7a66
P=(e9ebf2 ff9080 8cb8ff ffc61a)

# at NAME [DX DY]: X Y A B are the place, moved
at() {
    local v
    if [ "$T" = -se ]; then v=${SE[$1]}; else v=${COL[$1]}; fi
    read -r X Y A B <<< "$v"
    X=$((X + ${2:-0})) Y=$((Y + ${3:-0}))
}
se() { [ "$T" = -se ]; }
frame() { # SHEET STATE X Y W H
    local file cols rows cs cc
    read -r file cols rows cs cc <<< "${CORNER[$1]}"
    se && cc=$cs
    echo "nine $file$T/$rows:$2 $cc $3 $4 $5 $6"
}
box() { at "$3" ${4:-0} ${5:-0}; frame "$1" "$2" $X $Y $A $B; }   # SHEET STATE PLACE
cell() { # SHEET COLUMN ROW X Y [white]: a D sheet of the SE is dots of one colour
    local file cols rows
    read -r file cols rows _ <<< "${CORNER[$1]}"
    case $T$1 in
    -seMARK | -seSIGN | -seCUP | -seRAYS)
        if [ "${6:-}" = white ]; then echo "dots $file$T $cols $rows $2 $3 $4 $5 ffffff"
        else echo "dots $file$T $cols $rows $2 $3 $4 $5 000000"; fi ;;
    *) echo "cell $file$T $cols $rows $2 $3 $4 $5" ;;
    esac
}
word() { # PLACE COLOUR WORDS [DX DY]
    local size=${SIZE[$1]}
    at "$1" ${4:-0} ${5:-0}
    [ "$1$T" = HUD_CLOCK ] && size=B
    if [ "$size" = H ]; then echo "head ${ALIGN[$1]} $X $Y $3"
    else echo "fit $A"; echo "text $size ${ALIGN[$1]} $X $Y $2 $3"; fi
}
calm() { echo "calm $1 $2 $3 $4"; }
free() { echo "calm 0 0 0 0"; }
ink() { # STATE: K or white on this piece
    case $1$T in 2*) echo $W ;; 3-se) echo $W ;; *) echo $K ;; esac
}
spark() { # PLACE FRAME [DX DY]: at the left end of what is chosen, half way down
    at "$1" ${3:-0} ${4:-0}
    if se; then cell SPARK 0 $2 $((X - 9)) $((Y + B / 2 - 9)); else cell SPARK 0 $2 $((X - 10)) $((Y + B / 2 - 12)); fi
}
cap() { # PLACE WORD
    local x y w h
    at "$1"; x=$X y=$Y w=$A h=$B
    frame KEY 0 $x $y $w $h
    if se; then echo "text S C $((x + w / 2)) $((y + 1)) $K $2"; else echo "text S C $((x + w / 2)) $((y - 1)) $K $2"; fi
}
# how wide a line of small letters is: uimock tells (Renderer_TextWidth)
declare -A WIDE
wide() { [ -n "${WIDE[$T$1]:-}" ] || { echo "layouts.sh: how wide is \"$1\"? add it to hints.txt" >&2; exit 1; }; echo "${WIDE[$T$1]}"; }
hint() { # PLACE COLOUR ITEM...: [word] is a cap; the row is centred as a whole
    local place=$1 rgb=$2 item total=0 x y w gap=6 far=20 h=18
    shift 2
    se && gap=4 far=16 h=14
    for item; do
        w=$(wide "${item//[\[\]]/}")
        case $item in '['*) total=$((total + w + 12 + gap)) ;; *: ) total=$((total + w + gap)) ;; *) total=$((total + w + far)) ;; esac
    done
    at "$place"; y=$Y x=$((X - (total - far) / 2))
    for item; do
        w=$(wide "${item//[\[\]]/}")
        case $item in
        '['*) frame KEY 0 $x $y $((w + 12)) $h
            if se; then echo "text S L $((x + 6)) $((y + 1)) $K ${item//[\[\]]/}"
            else echo "text S L $((x + 6)) $((y - 1)) $K ${item//[\[\]]/}"; fi
            x=$((x + w + 12 + gap)) ;;
        *) if se; then echo "text S L $x $((y + 1)) $rgb $item"; else echo "text S L $x $((y - 1)) $rgb $item"; fi
            case $item in *:) x=$((x + w + gap)) ;; *) x=$((x + w + far)) ;; esac ;;
        esac
    done
}
begin() { if se; then echo "size 512 312"; else echo "size 640 416"; fi; [ -z "${1:-}" ] || echo "img $1$T 0 0"; }
sign() { # BOX TEXT WORDS
    local w
    at "$1"; w=$(($(wide "$3") + A))
    if se; then frame BOARD 0 $((256 - w / 2)) $Y $w $B; else frame BOARD 0 $((320 - w / 2)) $Y $w $B; fi
    word "$2" $K "$3"
}

# ---------------------------------------------------------------- title
title() {
    begin title
    box BUTTON 1 TITLE_PLAY; spark TITLE_PLAY 0; word TITLE_PLAY_T $K Play
    box BUTTON 0 TITLE_VOLUME; at TITLE_SIGN; cell SIGN 0 2 $X $Y; word TITLE_VOLUME_T $K "Volume 100%"
    box BUTTON 0 TITLE_MARKS; word TITLE_MARKS_T $K "Blast marks: on"
    box BUTTON 0 TITLE_QUIT; word TITLE_QUIT_T $K Quit
    se || box STEEL 0 TITLE_KEYS
    hint TITLE_HINT $W "[Arrows]" choose "[Return]" "go on"
}

# ---------------------------------------------------------------- lobby
seat() { # PLACE COLOUR COLUMN NAME WHO MARK
    local dx
    at LOBBY_STEP; dx=$((X * $1))
    box CRATE 0 LOBBY_CRATE $dx
    if [ "$2" != - ]; then
        at LOBBY_ROBOT $dx
        echo "img bigbots$T $((X - A / 2)) $((Y - B)) $(($3 * A)) $(($2 * B)) $A $B"
    fi
    box PLATE 0 LOBBY_PLATE $dx
    if [ "$2" = - ]; then word LOBBY_FREE $K "Free seat" $dx; return; fi
    word LOBBY_NAME $K "$4" $dx; word LOBBY_WHO $K "$5" $dx
    at LOBBY_MARK $dx; cell MARK 0 $6 $X $Y
}
drawer() { # SIDE ROW STATE SIGN LABEL VALUE
    local x y p=0 off=0 white=
    at LOBBY_DOWN; y=$((Y * $2)); at "$1" 0 $y; x=$X y=$Y
    [ $3 = 2 ] && p=1; [ $3 = 3 ] && off=1 white=white
    frame DRAWER $3 $x $y $A $B
    [ $3 = 1 ] && spark "$1" 0 0 $((y - Y))
    at DRAWER_SIGN $((x + p)) $((y + p)); cell SIGN $off $4 $X $Y $white
    word DRAWER_LABEL "$(ink $3)" "$5" $((x + p)) $((y + p))
    at DRAWER_VALUE $((x + p)) $((y + p))
    if se; then echo "rect $X $Y $A $B $(ink $3)"; else frame VALUE $off $X $Y $A $B; fi
    word DRAWER_VALUE_T "$(ink $3)" "$6" $((x + p)) $((y + p))
}
maps() { # STATE WHICH(3 all) NAME
    local i off=0 on white= x
    [ $1 = 3 ] && off=1 white=white
    box DRAWER $1 LOBBY_MAP
    at MAP_SIGN; cell SIGN $off 6 $X $Y $white
    word MAP_LABEL "$(ink $1)" Map
    se || box VALUE $off MAP_VALUE
    word MAP_VALUE_T "$(ink $1)" "$3"
    for i in 0 1 2; do
        on=1; [ $2 = $i ] || [ $2 = 3 ] && on=$off
        at MAP_STEP; x=$((X * i))
        at MAP_FRAME $x; echo "rect $X $Y $A $B $K"
        at MAP_PICTURE $x; cell MAP $on $i $X $Y
    done
    [ $2 = 3 ] || return 0
    for i in 0 1; do
        at MAP_STEP; x=$((X * i)); at MAP_ARROW $x
        if se; then echo "rect $X $Y 1 5 $(ink $1)"; echo "rect $((X + 1)) $((Y + 1)) 1 3 $(ink $1)"; echo "rect $((X + 2)) $((Y + 2)) 1 1 $(ink $1)"
        else cell MARK 0 1 $X $Y; fi
    done
}
lobby() { # leader|guest|two
    local off=0 mine=0
    [ $1 = guest ] && off=3
    begin backdrop
    box BOARD 0 LOBBY_SIGN; word LOBBY_SIGN_T $K LOBBY
    if [ $1 = guest ]; then seat 0 1 0 Rusty WWWWWWWWWWW 7; seat 1 3 0 Zig You 8
    elif [ $1 = two ]; then seat 0 1 0 Rusty You 7; seat 1 3 1 Zig "You, player 2" 7
    else seat 0 1 0 Rusty You 7; seat 1 3 0 Zig Hazel 8; fi
    seat 2 2 1 Bolt "Bot, normal" 7
    if [ $1 = two ]; then seat 3 0 2 Pip "Bot, hard" 7; else seat 3 -; fi
    [ $1 = guest ] && mine=0
    drawer LOBBY_LEFT 0 $([ $1 = two ] && echo 1 || echo 0) 0 Robot $([ $1 = guest ] && echo Zig || echo Rusty)
    drawer LOBBY_LEFT 1 $mine 1 "Players here" $([ $1 = two ] && echo 2 || echo 1)
    drawer LOBBY_LEFT 2 0 2 Volume 100%
    drawer LOBBY_RIGHT 0 $off 3 Bots $([ $1 = two ] && echo 2 || echo 1)
    drawer LOBBY_RIGHT 1 $off 4 "Bot skill" Normal
    drawer LOBBY_RIGHT 2 $off 5 "First to" 2
    case $1 in leader) maps 1 3 "All in turn"; spark LOBBY_MAP 0 ;; two) maps 0 1 Factory ;; *) maps 3 3 "All in turn" ;; esac
    if [ $1 = guest ]; then box BUTTON 1 LOBBY_READY; spark LOBBY_READY 1; word LOBBY_READY_T $K "Ready?"
    else box BUTTON 2 LOBBY_READY; word LOBBY_READY_T $W "Ready!" 1 1; fi
    box STEEL 0 LOBBY_NOTE
    case $1 in
    leader) word LOBBY_STATUS $W "The match starts when everyone is ready."; word LOBBY_NOTE_T $W "Hazel is still choosing" ;;
    guest) word LOBBY_STATUS $W "The match starts when everyone is ready."; word LOBBY_NOTE_T $W "Only Hazel can change the dim choices." ;;
    two) word LOBBY_STATUS $W "Ready starts the match"; word LOBBY_NOTE_T $W "Run FuseBots on another computer to join in" ;;
    esac
    if [ $1 = two ]; then hint LOBBY_HINT $W 1: "[Arrows]" "[Space]" 2: "[WASD]" "[Tab]" "[Return]" ready "[Esc]" menu
    else hint LOBBY_HINT $W "[Arrows]" move "[Space]" bomb "[Return]" ready "[Esc]" menu; fi
}

# ---------------------------------------------------------------- cards
confetti() {
    awk -v se="$T" 'BEGIN { srand(7); split("f2f2f2 ec483c 548eff fad430", c, " "); w = se ? 512 : 640; h = se ? 250 : 340; u = se ? 3 : 4
        for (i = 0; i < 44; i++) { x = int(rand() * w); y = int(rand() * h); a = 1 + int(rand() * u * 2)
            printf "rect %d %d %d %d %s\n", x, y, a, u * 2 + i % 2 * 2, se ? "ffffff" : c[i % 4 + 1] } }'
}
podium() { # CX WON COLOUR COLUMN NAME WHO WINS NEED OUT BOXES LIT(o c -)
    local cx=$1 place=CARD_LOST y k x
    [ $2 = 1 ] && place=CARD_WON
    box CRATE 0 $place $cx; y=$Y
    at CARD_FOOT $cx $y; x=$X k=$Y; at LOBBY_ROBOT
    echo "img bigbots$T $((x - A / 2)) $((k - B)) $(($4 * A)) $(($3 * B)) $A $B"
    box PLATE 0 CARD_PLATE $cx $y
    word CARD_NAME $K "$5" $cx $y; word CARD_WHO $K "$6" $cx $y
    for ((k = 0; k < $8; k++)); do
        at CARD_CUP $cx $y; x=$((X - $8 * A / 2 + k * A + 1))
        if [ $k -lt $7 ]; then if se; then echo "img icons-se $x $Y 96 0 24 24"; else echo "img icons $x $Y 128 0 32 32"; fi
        else cell CUP 0 0 $x $Y; fi
    done
    local o=$K c=$K lit=$YELLOW
    se && lit=$K
    if [ "${11}" = o ]; then at CARD_OUT_LIT $cx $y; echo "rect $X $Y $A $B $lit"; se && o=$W; fi
    if [ "${11}" = c ]; then at CARD_BOX_LIT $cx $y; echo "rect $X $Y $A $B $lit"; se && c=$W; fi
    at CARD_OUT_MARK $cx $y; cell MARK 0 3 $X $Y; word CARD_OUT $o ${9} $cx $y
    at CARD_BOX_MARK $cx $y; cell MARK 0 4 $X $Y; word CARD_BOX $c ${10} $cx $y
}
reason() { # MARK WORDS
    local w x
    box STEEL 0 CARD_REASON
    w=$(wide "$2"); at CARD_REASON_T
    if se; then x=$((X - (w + 18) / 2)); cell MARK 0 $1 $x $((Y - 1)) white; word CARD_REASON_T $W "$2" 9
    else x=$((X - (w + 22) / 2)); cell MARK 0 $1 $x $Y; word CARD_REASON_T $W "$2" 11; fi
}
buttons() { # GO LEAVE, or "" and why
    if [ -n "$1" ]; then box BUTTON 1 CARD_GO; spark CARD_GO 0; cap CARD_GO_CAP Return; word CARD_GO_T $K "$1"
    else box BUTTON 3 CARD_GO; word CARD_WAIT "$(ink 3)" "$3"; fi
    box BUTTON 0 CARD_LEAVE; cap CARD_LEAVE_CAP Esc; word CARD_LEAVE_T $K "$2"
}
question() {
    box HAZARD 0 CARD_ASK
    word CARD_ASK_T $([ "$T" = -se ] && echo $W || echo $YELLOW) "Leave the match?"; word CARD_ASK_T2 $W "The others play on"
    box BUTTON 0 ASK_LEAVE; cap ASK_LEAVE_CAP Esc; word ASK_LEAVE_T $K Leave
    box BUTTON 1 ASK_STAY; spark ASK_STAY 0; word ASK_STAY_T $K Stay
}
column() { # N K: the middle of place K of N
    local mid=320
    se && mid=256
    at CARD_STEP; CX=$((mid - ($1 - 1) * X / 2 + $2 * X))
}
card() { # ask|round|four|match
    begin backdrop
    if [ $1 = match ]; then
        at MATCH_BUNTING; cell BUNTING 0 0 $X $Y
        column 3 1; at CARD_RAYS $CX; cell RAYS 0 0 $X $Y white; confetti
        sign MATCH_SIGN MATCH_SIGN_T "RUSTY WINS THE MATCH!"
        column 3 0; podium $CX 0 3 10 Zig Hazel 1 2 3 36 -
        column 3 1; podium $CX 1 1 5 Rusty You 2 2 5 31 -
        at MATCH_TROPHY $CX; if se; then echo "img icons-se $X $Y 96 0 24 24"; else echo "img icons $X $Y 128 0 32 32"; fi
        column 3 2; podium $CX 0 2 9 Bolt "Bot, normal" 0 2 1 22 -
        buttons "Play again" Title
        return
    fi
    if [ $1 = four ]; then
        column 4 0; at CARD_RAYS $CX; cell RAYS 0 0 $X $Y white; confetti
        sign CARD_SIGN CARD_SIGN_T "RUSTY WINS THE ROUND"
        reason 4 "The walls closed in. Rusty beat Bolt on crates, 88 to 87."
        podium $CX 1 1 4 Rusty WWWWWWWWWWW 3 3 12 88 c
        column 4 1; podium $CX 0 3 7 Zig MMMMMMMMMMM 2 3 11 87 -
        column 4 2; podium $CX 0 2 8 Bolt "You, player 2" 2 3 12 87 -
        column 4 3; podium $CX 0 0 10 Pip "Left the match" 0 3 8 8 -
        buttons "" Leave "Next round in a moment"
        return
    fi
    column 3 0; at CARD_RAYS $CX; cell RAYS 0 0 $X $Y white; confetti
    sign CARD_SIGN CARD_SIGN_T "RUSTY WINS THE ROUND"
    reason 3 "The walls closed in. Rusty beat Zig on knockouts, 2 to 1."
    podium $CX 1 1 4 Rusty You 1 2 2 14 o
    column 3 1; podium $CX 0 3 10 Zig Hazel 1 2 1 17 -
    column 3 2; podium $CX 0 2 7 Bolt "Bot, normal" 0 2 0 9 -
    if [ $1 = ask ]; then question; else buttons "Next round" Leave; fi
}

# ---------------------------------------------------------------- the panel
slot() { # ROW COLOUR NAME WINS FLAME BOMB SPEED MARKS(three 0 1) ALIVE
    local y k c=${P[$2]} x px=480 h t=32
    se && px=360 t=24 c=$W
    at HUD_SLOT; y=$((Y + B * $1)) h=$B
    at HUD_SLOT $px $((B * $1))
    if se; then echo "img ui-panel-se $X $Y 0 136 152 61"; else echo "img ui-panel $X $Y 0 176 160 82"; fi
    at HUD_SLOT_TOP $px $y; calm $X $Y $A $B
    at HUD_FACE $px $y; echo "img icons$T $X $Y $(($2 * t)) 0 $t $t"
    if [ $9 = 0 ]; then
        se || c=$DIM
        for ((k = 0; k < A - 3; k++)); do
            echo "rect $((X + 1 + k)) $((Y + 1 + k)) 2 2 $(se && echo $W || echo $WARN)"
            echo "rect $((X + A - 3 - k)) $((Y + 1 + k)) 2 2 $(se && echo $W || echo $WARN)"
        done
        word HUD_GONE $(se && echo $W || echo $WARN) Out $px $y
    else
        for k in 0 1 2; do
            at HUD_MARK_STEP; x=$((X * k)); at HUD_MARK $((px + x)) $y
            if [ ${8:$k:1} = 1 ]; then cell MARK 0 $k $X $Y white
            else echo "rect $((X + A / 2 - 1)) $((Y + B / 2 - 1)) 2 2 $(se && echo $W || echo $DIM)"; fi
        done
    fi
    word HUD_NAME $c "$3" $px $y
    at HUD_CUP $px $y; if se; then echo "img icons-se $X $Y 96 0 24 24"; else cell SIGN 0 5 $X $Y; fi
    word HUD_WINS $(se && echo $W || echo $YELLOW) $4 $px $y
    k=0
    for x in $5 $6 $7; do
        free; at HUD_POWER_STEP; local dx=$((px + X * k))
        at HUD_POWER $dx $y; echo "img powerups$T $X $Y $((k * t)) 0 $t $t"
        at HUD_COUNT_CALM $dx $y; calm $X $Y $A $B
        word HUD_COUNT $W $x $dx $y
        k=$((k + 1))
    done
    free
}
header() { # CELL TITLE CLOCK NOTE
    local px=480
    se && px=360
    if se; then echo "img ui-panel-se 360 0 0 $(($1 * 68)) 152 68"; else echo "img ui-panel 480 0 0 $(($1 * 88)) 160 88"; fi
    at HUD_HEADER_CALM $px; calm $X $Y $A $B
    word HUD_TITLE $([ $1 = 1 ] && ! se && echo $YELLOW || echo $W) "$2" $px
    if [ "$3" = sudden ]; then word HUD_SUDDEN $(se && echo $W || echo $WARN) "SUDDEN DEATH" $px; else
        at HUD_CLOCK_CALM $px; calm $X $Y $A $B; word HUD_CLOCK $(se && echo $W || echo ffffff) $3 $px
        at HUD_HEADER_CALM $px; echo "calm 0 0 0 0"
    fi
    word HUD_NOTE $(se || [ $1 = 1 ] && echo $W || echo $DIM) "$4" $px
    free
}
player() { # COLOUR POSE X Y(tiles)
    awk -v c="$1" -v p="$2" -v x="$3" -v y="$4" -v s="$T" 'BEGIN { t = s ? 24 : 32
        printf "img players%s %d %d %d %d %d %d\n", s, x * t, y * t - t / 2, p % 25 * t, (c * 2 + int(p / 25)) * t * 3 / 2, t, t * 3 / 2 }'
}
play() { # play|ask|sudden
    local t=32 r=3 p dx dy k
    se && t=24 r=1
    begin; echo "use field-$([ $1 = sudden ] && echo 1 || echo 0)$T.txt"
    if [ $1 = sudden ]; then
        echo "img tiles$T $((13 * t)) $((2 * t)) $((12 * t)) 0 $t $t"
        echo "img bombs$T $((7 * t)) $((7 * t)) $((6 * t)) 0 $t $t"
        player 1 14 6 5; player 2 20 10.4 7; player 0 2 13 5
        header 0 "Round 2, first to 2" sudden "Esc: leave"
    else
        for p in 0:0:0 -1:0:1 -2:0:5 1:0:1 2:0:6 0:-1:2 0:-2:3; do
            IFS=: read -r dx dy k <<< "$p"
            echo "img flame$T $(((4 + dx) * t)) $(((9 + dy) * t)) $((k * t)) $((r * t)) $t $t"
        done
        echo "img bombs$T $((9 * t)) $((5 * t)) $((2 * t)) 0 $t $t"
        echo "img powerups$T $((7 * t)) $((7 * t)) $((5 * t)) 0 $t $t"
        echo "img powerups$T $((11 * t)) $((11 * t)) 0 0 $t $t"
        player 1 12 1.5 5; player 0 3 9.8 11; player 2 20 13 4.2
        echo "img bombs$T $((13 * t)) $t 0 0 $t $t"
        if [ $1 = ask ]; then header 1 "Leave the match?" 1:15 "Esc again: leave"
        else header 0 "Round 2, first to 2" 1:15 "Esc: leave"; fi
    fi
    slot 0 1 "Rusty (you 2)" 1 8 6 3 111 1; slot 1 3 "Zig (you)" 0 2 3 0 000 0
    slot 2 2 "Bolt (bot)" 2 2 1 2 110 1; slot 3 0 Pip 1 1 1 1 001 1
}

# the widths of what is centred: "se colour words"
while read -r a b w; do WIDE["-se$w"]=$a WIDE["$w"]=$b; done < "${WIDTHS:?a file of widths, see ui.sh}"
for T in "" -se; do
    W=fff6dc
    if se; then W=ffffff; fi
    title > "$OUT/title$T.txt"
    lobby leader > "$OUT/lobby$T.txt"
    lobby guest > "$OUT/lobby-guest$T.txt"
    lobby two > "$OUT/lobby-two$T.txt"
    play play > "$OUT/play$T.txt"
    play ask > "$OUT/play-ask$T.txt"
    play sudden > "$OUT/sudden$T.txt"
    card round > "$OUT/result$T.txt"
    card ask > "$OUT/result-ask$T.txt"
    card four > "$OUT/result-four$T.txt"
    card match > "$OUT/match$T.txt"
    t=32
    se && t=24
    for k in 0 1; do ./field.sh $t 0 $T < field-$k.map > "$OUT/field-$k$T.txt"; done
done
