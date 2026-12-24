#!/bin/bash
# layouts.sh DIR: writes the layouts of the mock-ups for uimock; the numbers are
# window pixels, 640 x 416 and (-se) 512 x 312.
cd "$(dirname "$0")"
O=$1
B=000000 L=fff6dc D=aab0cc Y=ffcc22 R=ff7a66
# ---------------------------------------------------------------- colour
setting() { # x y w state sign label value [vstate]
  local x=$1 y=$2 w=$3 s=$4 v=0 ink=$B; [ $s = 3 ] && v=1
  [ $s = 2 ] && ink=$L
  echo "nine ui-drawer/4:$s 12 $x $y $w 38"
  if [ $s = 3 ]; then echo "fade ui-sign/7:$5 $((x+9)) $((y+7)) 0 0 24 24"; else echo "img ui-sign/7:$5 $((x+9)) $((y+7))"; fi
  echo "calm $((x+36)) $((y+10)) $((w-36-82)) 18"
  echo "text g12 L $((x+38)) $((y+11)) $ink $6"
  echo "nine ui-value/2:$v 6 $((x+w-76)) $((y+8)) 62 22"
  echo "calm $((x+w-73)) $((y+11)) 55 16"
  echo "text g12b C $((x+w-45)) $((y+11)) $B $7"
  [ $s = 1 ] && echo "calm 0 0 0 0" && echo "img ui-spark/2:0 $((x-9)) $((y+7))"
  echo "calm 0 0 0 0"
}
bigkey() { # x y w word : a key cap
  echo "nine ui-key 7 $1 $2 $3 18"; echo "calm $(($1+4)) $(($2+2)) $(($3-8)) 11"; echo "text g12 C $(($1+$3/2)) $(($2-1)) $B $4"; echo "calm 0 0 0 0"; }
seat() { # i colour col name who mark(8 tick 9 wait) [nameink]
  local cx=$((80+160*$1)) y=150
  echo "nine ui-crate 24 $((cx-72)) $y 144 54"
  [ "$2" != - ] && echo "img bigbots $((cx-32)) $((y-92)) $(($3*64)) $(($2*96)) 64 96"
  echo "nine ui-plate 10 $((cx-63)) 164 126 38"
  echo "calm $((cx-59)) 168 118 30"
  if [ "$2" = - ]; then echo "text g12 C $cx 174 606060 Free seat"; echo "calm 0 0 0 0"; return; fi
  echo "text g12b L $((cx-57)) 167 $B $4"
  echo "text g12 L $((cx-57)) 181 $B $5"
  echo "calm 0 0 0 0"
  echo "img ui-mark/10:$6 $((cx+42)) 167"
}
lobby() { # guest?
  local g=$1 off=0; [ $g = 1 ] && off=3
  echo "size 640 416"; echo "img ui-shop 0 0"
  echo "img ui-chain 280 -8"; echo "img ui-chain 352 -8"
  echo "nine ui-board 16 254 5 132 44"; echo "calm 272 12 96 28"; echo "head C 320 14 LOBBY"; echo "calm 0 0 0 0"
  if [ $g = 0 ]; then seat 0 1 0 "Rusty (you)" "Rowan: ready" 7; seat 1 3 0 "Zig" "Hazel: choosing" 8
  else seat 0 1 0 "Rusty" "Rowan: ready" 7; seat 1 3 0 "Zig (you)" "Hazel: choosing" 8; fi
  seat 2 2 1 "Bolt" "Bot: normal" 7; seat 3 -
  setting 10 226 200 0 0 "Robot" $([ $g = 0 ] && echo Rusty || echo Zig)
  setting 10 268 200 0 1 "Players here" 1
  setting 10 310 200 0 2 "Volume" "50%"
  setting 430 226 200 $off 3 "Bots" 1
  setting 430 268 200 $off 4 "Bot skill" Normal
  setting 430 310 200 $off 5 "First to" "2 wins"
  local s=1 v=0; [ $g = 1 ] && s=3 v=1
  echo "nine ui-drawer/4:$s 12 218 226 204 80"
  if [ $g = 0 ]; then echo "img ui-sign/7:6 227 229"; else echo "fade ui-sign/7:6 227 229 0 0 24 24"; fi
  echo "calm 254 235 46 14"; echo "text g12 L 256 233 $B Map"
  echo "nine ui-value/2:$v 6 304 231 106 21"; echo "calm 307 234 99 15"; echo "text g12b C 357 233 $B All in turn"; echo "calm 0 0 0 0"
  for i in 0 1 2; do echo "rect $((230+62*i)) 254 56 47 $([ $g = 1 ] && echo 3c3028 || echo $B)"
    if [ $g = 1 ]; then echo "fade ui-map-$i $((232+62*i)) 255 0 0 52 45"; else echo "img ui-map-$i $((232+62*i)) 255"; fi; done
  for i in 0 1; do echo "img ui-mark/10:1 $((282+62*i)) 270"; done
  [ $g = 0 ] && echo "img ui-spark/2:0 209 254"
  local rs=2; [ $g = 1 ] && rs=1
  echo "nine ui-button/4:$rs 14 218 309 204 40"; echo "calm 244 318 152 21"
  [ $g = 1 ] && echo "calm 0 0 0 0" && echo "img ui-spark/2:1 208 317" 
  echo "calm 244 318 152 21"
  if [ $g = 0 ]; then echo "text g14b C 321 320 $L Ready!"; else echo "text g14b C 320 319 $B Ready?"; fi; echo "calm 0 0 0 0"
  echo "nine ui-steel 16 10 354 620 58"; echo "calm 24 360 592 46"
  if [ $g = 0 ]; then echo "text g12 C 320 360 $L Starts when all are ready. Hazel is still choosing."; else
    echo "text g12 C 320 360 $L Starts when all are ready. Only Rowan can set the dim drawers."; fi
  echo "calm 0 0 0 0"
  bigkey 62 384 54 "Arrows"; echo "text g12 L 122 384 $L choose, change"
  bigkey 232 384 54 "Space"; echo "text g12 L 292 384 $L or"
  bigkey 312 384 54 "Return"; echo "text g12 L 372 384 $L ready"
  bigkey 440 384 34 "Esc"; echo "text g12 L 480 384 $L to the title"
}
title() {
  echo "size 640 416"; echo "img title 0 0"
  echo "nine ui-button/4:1 14 216 212 208 48"; echo "calm 240 222 160 26"; echo "stencil C 320 224 4a1c08 PLAY"; echo "calm 0 0 0 0"; echo "img ui-spark/2:0 206 224"
  echo "nine ui-button/4:0 14 216 268 208 40"; echo "img ui-sign/7:2 242 276"
  echo "calm 272 277 126 20"; echo "text g14b L 274 278 $B Volume 50%"; echo "calm 0 0 0 0"
  echo "nine ui-button/4:0 14 216 316 208 40"; echo "calm 240 324 160 22"; echo "text g14b C 320 326 $B Quit"; echo "calm 0 0 0 0"
  echo "nine ui-steel 16 178 370 284 36"
  bigkey 200 379 54 "Arrows"; echo "text g12 L 260 379 $L choose"; bigkey 326 379 54 "Return"; echo "text g12 L 386 379 $L go on"
}
podium() { # cx top height bigrow bigcol name who wins need out crates lit
  local cx=$1 y=$2 h=$3 k py
  echo "nine ui-crate 24 $((cx-72)) $y 144 $h"
  echo "img bigbots $((cx-32)) $((y-92)) $(($5*64)) $(($4*96)) 64 96"
  py=$((y+14)); echo "nine ui-plate 10 $((cx-63)) $py 126 86"
  echo "calm $((cx-59)) $((py+4)) 118 30"
  echo "text g12b C $cx $((py+3)) $B $6"; echo "text g12 C $cx $((py+17)) 303030 $7"; echo "calm 0 0 0 0"
  for ((k=0;k<$9;k++)); do if [ $k -lt $8 ]; then echo "img icons $((cx-$9*17+k*34+1)) $((py+31)) 128 0 32 32"; else echo "img ui-cup $((cx-$9*17+k*34+1)) $((py+31))"; fi; done
  [ "${12}" = o ] && echo "rect $((cx-57)) $((py+64)) 54 18 $Y"
  [ "${12}" = c ] && echo "rect $((cx+3)) $((py+64)) 54 18 $Y"
  echo "img ui-mark/10:3 $((cx-53)) $((py+65))"; echo "text g12b L $((cx-31)) $((py+64)) $B ${10}"
  echo "img ui-mark/10:4 $((cx+7)) $((py+65))"; echo "text g12b L $((cx+29)) $((py+64)) $B ${11}"
}
sign2() { # y halfwidth heading ; reason line follows by caller
  echo "img ui-chain $((320-$2+40)) $(($1-14))"; echo "img ui-chain $((320+$2-48)) $(($1-14))"
  echo "img ui-chain $((320-$2+40)) $(($1+40))"; echo "img ui-chain $((320+$2-48)) $(($1+40))"
  echo "nine ui-board 16 $((320-$2)) $1 $(($2*2)) 46"; echo "calm $((320-$2+18)) $(($1+7)) $(($2*2-36)) 30"; echo "head C 320 $(($1+10)) $3"; echo "calm 0 0 0 0"
}
confetti() { awk -v w=$1 -v h=$2 -v u=$3 -v se=$4 'BEGIN{srand(7);split("f2f2f2 ec483c 548eff fad430",c," ");for(i=0;i<44;i++){x=int(rand()*w);y=int(rand()*h);a=1+int(rand()*u*2);printf "rect %d %d %d %d %s\n",x,y,a,u*2+(i%2)*2,se?"ffffff":c[i%4+1]}}'; }
endkeys() { # y word1 word2
  echo "nine ui-button/4:1 14 120 $1 230 42"; bigkey 146 $(($1+11)) 54 Return; echo "calm 206 $(($1+10)) 120 20"; echo "text g14b L 210 $(($1+11)) $B $2"; echo "calm 0 0 0 0"; echo "img ui-spark/2:0 110 $(($1+9))"
  echo "nine ui-button/4:0 14 360 $1 160 42"; bigkey 384 $(($1+11)) 34 Esc; echo "calm 424 $(($1+10)) 74 20"; echo "text g14b L 426 $(($1+11)) $B $3"; echo "calm 0 0 0 0"
}
result() { # asked?
  echo "size 640 416"; echo "img ui-shop 0 0"
  echo "img ui-rays 64 58"
  confetti 640 340 4
  sign2 4 210 "RUSTY WINS THE ROUND"
  echo "nine ui-steel 16 130 60 380 32"; echo "calm 142 65 356 22"
  echo "text g12 L 190 67 $L Walled in: Rusty knocked out more, 2 to 1"; echo "calm 0 0 0 0"; echo "img ui-mark/10:3 164 67"
  podium 160 238 112 1 4 "Rusty (you)" "Rowan" 1 2 2 14 o
  podium 320 246 104 3 10 "Zig" "Hazel" 1 2 1 17
  podium 480 246 104 2 7 "Bolt" "Bot: normal" 0 2 0 9
  if [ "$1" = 1 ]; then
    echo "nine ui-hazard 16 100 350 440 62"; echo "calm 112 362 416 38"
    echo "text g14b L 118 361 $Y Leave the match?"; echo "text g12 L 118 380 $L The others play on without you."; echo "calm 0 0 0 0"
    echo "nine ui-button/4:0 14 320 362 112 38"; bigkey 340 371 30 Esc; echo "text g12b L 374 371 $B Leave"
    echo "nine ui-button/4:1 14 436 362 92 38";  echo "calm 454 371 58 18"; echo "text g12b C 482 372 $B Stay"; echo "calm 0 0 0 0"; echo "img ui-spark/2:0 427 369"
  else endkeys 360 "Next round" "Leave"; fi
}
match() {
  echo "size 640 416"; echo "img ui-shop 0 0"; echo "img ui-bunting 0 -6"
  echo "img ui-rays 224 60"; confetti 640 350 4
  sign2 44 210 "RUSTY WINS THE MATCH!"
  podium 320 232 118 1 5 "Rusty (you)" "Rowan" 2 2 5 31
  podium 130 246 104 3 10 "Zig" "Hazel" 1 2 3 36
  podium 510 246 104 2 9 "Bolt" "Bot: normal" 0 2 1 22
  echo "img icons 250 170 128 0 32 32"; echo "img icons 358 170 128 0 32 32"
  endkeys 364 "Play again" "Title"
}
slot() { # i colour name wins flame bomb speed marks(string of 3) alive
  local y=$((88+82*$1)) k ink=(e9ebf2 ff9080 8cb8ff ffc61a) c; c=${ink[$2]}; [ $9 = 0 ] && c=$D
  echo "calm 489 $((y+8)) 142 66"
  echo "text g12 L 523 $((y+6)) $c $3"; echo "text g12b R 631 $((y+24)) $Y $4"; echo "calm 0 0 0 0"
  echo "img icons 489 $((y+8)) $(($2*32)) 0 32 32"
  echo "img icons $((630-9-32)) $((y+15)) 128 0 32 32"
  if [ $9 = 0 ]; then for k in $(seq 0 28); do echo "rect $((491+k)) $((y+10+k)) 2 2 $R"; echo "rect $((519-k)) $((y+10+k)) 2 2 $R"; done; echo "text g12 L 523 $((y+21)) $R Out"
  else for k in 0 1 2; do if [ ${8:$k:1} = 1 ]; then echo "img ui-mark/10:$k $((523+18*k)) $((y+22))"; else echo "rect $((530+18*k)) $((y+28)) 3 3 3c4668"; fi; done; fi
  k=0; for v in $5 $6 $7; do echo "img powerups $((489+49*k)) $((y+43)) $((k*32)) 0 32 32"; echo "text g12b L $((522+49*k)) $((y+52)) $L $v"; k=$((k+1)); done
}
player() { # colour pose x y (tile px*32)
  awk -v c=$1 -v p=$2 -v x=$3 -v y=$4 -v t=$5 -v s=$6 'BEGIN{printf "img players%s %d %d %d %d %d %d\n",s,x*t,y*t-t/2,(p%25)*t,(c*2+int(p/25))*t*3/2,t,t*3/2}'; }
flames() { # col row t s : arm 2 along a row, burning; r = sheet row
  local t=$3 r=$5 s=$4 p; for p in 0:0:0 -1:0:1 -2:0:5 1:0:1 2:0:6 0:-1:2 0:-2:3; do IFS=: read dx dy k <<<$p; echo "img flame$s $((($1+dx)*t)) $((($2+dy)*t)) $((k*t)) $((r*t)) $t $t"; done; }
game() { # sudden?
  local sd=$1
  echo "size 640 416"; echo "use field-$sd.txt"
  if [ $sd = 0 ]; then flames 4 9 32 "" 3; echo "img bombs 288 160 64 0 32 32"; echo "img powerups 224 224 160 0 32 32"; echo "img powerups 352 352 0 0 32 32"
    player 1 12 1.5 5 32; player 0 3 9.8 11 32; player 2 20 13 4.2 32; echo "img bombs 416 32 0 0 32 32"
  else echo "img ui-falling 416 64"; echo "img bombs 224 224 192 0 32 32"; player 1 14 6 5 32; player 2 20 10.4 7 32; player 0 2 13 5 32; fi
  echo "img ui-panel 480 0"
  if [ $sd = 0 ]; then echo "calm 489 8 142 72"; echo "text g12 C 560 6 $L Round 2, first to 2"; echo "head C 560 28 1:15"; echo "calm 0 0 0 0"; bigkey 524 60 32 Esc; echo "text g12 L 562 60 $D leave"
  else echo "nine ui-hazard 16 481 1 158 86"; echo "calm 493 11 134 66"; echo "text g12b C 560 11 $Y Leave the match?"; echo "calm 0 0 0 0"; bigkey 497 29 32 Esc; echo "text g12 L 534 29 $L leave"; echo "text g12 L 497 46 $L any other: play on"; echo "text g12b C 560 62 $R SUDDEN DEATH"; fi
  slot 0 1 "Rusty (you)" 1 3 2 1 101 1; slot 1 3 "Zig" 0 2 3 0 000 0; slot 2 2 "Bolt (bot)" 0 2 1 2 110 1; slot 3 0 "Pip" 1 1 1 1 001 1
}
# ---------------------------------------------------------------- SE, 512 x 312
W=ffffff
ssetting() { local x=$1 y=$2 s=$3 ink=$B
  echo "nine ui-drawer-se/4:$s 5 $x $y 166 26"; [ $s = 2 -o $s = 3 ] && ink=$W
  if [ $s = 3 ]; then :; else echo "img ui-sign-se/7:$4 $((x+5)) $((y+5))"; echo "rect $((x+110)) $((y+4)) 1 18 $ink"; fi
  echo "calm $((x+24)) $((y+5)) 85 15"; echo "text c12 L $((x+24)) $((y+5)) $ink $5"
  echo "calm $((x+112)) $((y+5)) 49 15"; echo "text c12 C $((x+136)) $((y+5)) $ink $6"; echo "calm 0 0 0 0"
  [ $s = 1 ] && echo "img ui-spark-se/2:0 $((x-9)) $((y+4))"; }
skey() { echo "nine ui-key-se 4 $1 $2 $3 14"; echo "text g9 C $(($1+$3/2+1)) $(($2+0)) $B $4"; }
sseat() { local cx=$((64+128*$1)) y=98
  echo "nine ui-crate-se 20 $((cx-58)) $y 116 48"
  [ "$2" != - ] && echo "img bigbots-se $((cx-24)) $((y-69)) $(($3*48)) $(($2*72)) 48 72"
  echo "nine ui-plate-se 6 $((cx-54)) 109 108 32"; echo "calm $((cx-49)) 112 98 26"
  if [ "$2" = - ]; then echo "text g9 C $cx 119 $B Free seat"; echo "calm 0 0 0 0"; return; fi
  echo "text c12 L $((cx-48)) 112 $B $4"; echo "text g9 L $((cx-48)) 126 $B $5"; echo "calm 0 0 0 0"
  echo "img ui-ink-se/10:$6 $((cx+34)) 112"; }
slobby() { local g=$1 off=0; [ $g = 1 ] && off=3
  echo "size 512 312"; echo "img ui-shop-se 0 0"
  echo "nine ui-board-se 12 200 0 112 28"; echo "calm 212 6 88 17"; echo "head C 256 6 LOBBY"; echo "calm 0 0 0 0"
  if [ $g = 0 ]; then sseat 0 1 0 "Rusty" "Rowan (you)" 7; sseat 1 3 0 "Zig" "Hazel" 8; else sseat 0 1 0 "Rusty" "Rowan" 7; sseat 1 3 0 "Zig" "Hazel (you)" 8; fi
  sseat 2 2 1 "Bolt" "Bot, normal" 7; sseat 3 -
  ssetting 3 152 0 0 "Robot" $([ $g = 0 ] && echo Rusty || echo Zig); ssetting 3 182 0 1 "Players here" 1; ssetting 3 212 0 2 "Volume" "50%"
  ssetting 343 152 $off 3 "Bots" 1; ssetting 343 182 $off 4 "Bot skill" Normal; ssetting 343 212 $off 5 "First to" 2
  local s=1 ink=$B; [ $g = 1 ] && s=3 ink=$W
  echo "nine ui-drawer-se/4:$s 5 174 150 164 62"
  [ $g = 0 ] && echo "img ui-sign-se/7:6 181 153"
  echo "calm 200 154 132 14"; echo "text c12 L 202 154 $ink Map"; echo "text c12 R 332 154 $ink All in turn"; echo "calm 0 0 0 0"
  for i in 0 1 2; do echo "rect $((180+53*i)) 169 47 41 $B"; if [ $g = 1 ]; then echo "fade ui-map-$i-se $((181+53*i)) 170 0 0 45 39"; else echo "img ui-map-$i-se $((181+53*i)) 170"; fi; done
  for i in 0 1; do for k in 0 1 2; do echo "rect $((227+53*i+k)) $((187+k)) 1 $((5-2*k)) $ink"; done; done
  if [ $g = 0 ]; then echo "img ui-spark-se/2:0 165 171"; echo "nine ui-button-se/4:2 12 174 213 164 28"; else echo "nine ui-button-se/4:1 12 174 213 164 28"; echo "img ui-spark-se/2:0 165 218"; fi
  echo "calm 190 221 132 15"; if [ $g = 0 ]; then echo "text c12 C 257 220 $W Ready!"; else echo "text c12 C 256 219 $B Ready?"; fi; echo "calm 0 0 0 0"
  echo "nine ui-steel-se 12 4 244 504 64"; echo "calm 16 249 480 34"
  if [ $g = 0 ]; then echo "text c12 C 256 250 $W Starts when all are ready"; echo "text g9 C 256 267 $W Hazel is still choosing"; else
   echo "text c12 C 256 250 $W Starts when all are ready"; echo "text g9 C 256 267 $W Only Rowan can set the dotted drawers"; fi; echo "calm 0 0 0 0"
  skey 34 288 42 Arrows; echo "text g9 L 80 288 $W choose, change"; skey 196 288 42 Return; echo "text g9 L 242 288 $W ready"; skey 316 288 26 Esc; echo "text g9 L 346 288 $W to the title"
}
stitle() { echo "size 512 312"; echo "img title-se 0 0"
  echo "nine ui-button-se/4:1 12 168 148 176 38"; echo "calm 184 154 144 27"; echo "stencil C 256 158 $B PLAY"; echo "calm 0 0 0 0"; echo "img ui-spark-se/2:0 159 158"
  echo "nine ui-button-se/4:0 12 168 192 176 30"; echo "img ui-sign-se/7:2 188 199"; echo "calm 206 199 116 15"; echo "text c12 L 210 200 $B Volume 50%"; echo "calm 0 0 0 0"
  echo "nine ui-button-se/4:0 12 168 228 176 30"; echo "calm 188 235 136 15"; echo "text c12 C 256 236 $B Quit"; echo "calm 0 0 0 0"
  skey 168 270 42 Arrows; echo "text g9 L 214 270 $W choose"; skey 260 270 42 Return; echo "text g9 L 306 270 $W go on"; }
spodium() { local cx=$1 y=$2 h=$3 k py
  echo "nine ui-crate-se 20 $((cx-58)) $y 116 $h"
  echo "img bigbots-se $((cx-24)) $((y-69)) $(($5*48)) $(($4*72)) 48 72"
  py=$((y+11)); echo "nine ui-plate-se 6 $((cx-54)) $py 108 72"; echo "calm $((cx-49)) $((py+4)) 98 64"
  echo "text c12 C $cx $((py+4)) $B $6"; echo "text g9 C $cx $((py+16)) $B $7"; echo "calm 0 0 0 0"
  for ((k=0;k<$9;k++)); do if [ $k -lt $8 ]; then echo "img icons-se $((cx-$9*13+k*26+1)) $((py+28)) 96 0 24 24"; else echo "fade icons-se $((cx-$9*13+k*26+1)) $((py+28)) 96 0 24 24"; fi; done
  echo "img ui-ink-se/10:3 $((cx-46)) $((py+53))"; echo "img ui-ink-se/10:4 $((cx+6)) $((py+53))"
  local a=$B c=$B; [ "${12}" = o ] && echo "rect $((cx-30)) $((py+53)) 24 15 $B" && a=$W; 
  echo "text c12 L $((cx-27)) $((py+53)) $a ${10}"; echo "text c12 L $((cx+24)) $((py+53)) $B ${11}"; }
sendkeys() { echo "nine ui-button-se/4:1 12 86 $1 190 30"; echo "rect 104 $(($1+7)) 48 16 $B"; skey 106 $(($1+8)) 44 Return; echo "text c12 L 160 $(($1+7)) $B $2"; echo "img ui-spark-se/2:0 77 $(($1+6))"
  echo "nine ui-button-se/4:0 12 290 $1 136 30"; echo "rect 308 $(($1+7)) 32 16 $B"; skey 310 $(($1+8)) 28 Esc; echo "text c12 L 348 $(($1+7)) $B $3"; }
sresult() { echo "size 512 312"; echo "img ui-shop-se 0 0"; echo "img ui-rays-se 64 47"; confetti 512 250 3 1
  echo "nine ui-board-se 12 84 0 344 32"; echo "calm 100 7 312 18"; echo "head C 256 8 RUSTY WINS THE ROUND"; echo "calm 0 0 0 0"
  echo "nine ui-steel-se 12 116 34 280 24"; echo "calm 128 38 256 16"; echo "text g9 L 156 41 $W Walled in: Rusty knocked out more, 2 to 1"; echo "calm 0 0 0 0"; echo "img ui-mark-se/10:3 134 39"
  spodium 128 174 92 1 4 "Rusty (you)" "Rowan" 1 2 2 14 o; spodium 256 180 86 3 10 "Zig" "Hazel" 1 2 1 17; spodium 384 180 86 2 7 "Bolt" "Bot, normal" 0 2 0 9
  if [ "$1" = 1 ]; then echo "nine ui-hazard-se 12 60 266 392 46"; echo "calm 72 276 160 26"; echo "text c12 L 76 277 $W Leave the match?"; echo "text g9 L 76 290 $W The others play on"; echo "calm 0 0 0 0"
    echo "nine ui-button-se/4:0 12 240 275 106 28"; echo "rect 256 282 30 15 $B"; skey 257 282 28 Esc; echo "text c12 L 290 281 $B Leave"; echo "nine ui-button-se/4:1 12 356 275 84 28"; echo "text c12 C 398 281 $B Stay"; echo "img ui-spark-se/2:0 347 280"
  else sendkeys 276 "Next round" "Leave"; fi; }
smatch() { echo "size 512 312"; echo "img ui-shop-se 0 0"; echo "img ui-bunting-se 0 -3"; echo "img ui-rays-se 192 47"; confetti 512 250 3 1
  echo "nine ui-board-se 12 78 30 356 32"; echo "calm 94 37 324 18"; echo "head C 256 38 RUSTY WINS THE MATCH!"; echo "calm 0 0 0 0"
  spodium 256 174 98 1 5 "Rusty (you)" "Rowan" 2 2 5 31; spodium 104 186 86 3 10 "Zig" "Hazel" 1 2 3 36; spodium 408 186 86 2 9 "Bolt" "Bot, normal" 0 2 1 22
  sendkeys 278 "Play again" "Title"; }
sslot() { local y=$((68+61*$1)) k
  echo "calm 369 $((y+4)) 138 52"; echo "text g9 L 395 $((y+4)) $W $3"; echo "text g9 R 507 $((y+10)) $W $4"; echo "calm 0 0 0 0"
  echo "img icons-se 369 $((y+6)) $(($2*24)) 0 24 24"; echo "img icons-se 473 $((y+4)) 96 0 24 24"
  if [ $9 = 0 ]; then for k in $(seq 0 20); do echo "rect $((370+k)) $((y+7+k)) 2 2 $W"; echo "rect $((390-k)) $((y+7+k)) 2 2 $W"; done; echo "text g9 L 395 $((y+16)) $W Out"
  else for k in 0 1 2; do if [ ${8:$k:1} = 1 ]; then echo "img ui-mark-se/10:$k $((395+18*k)) $((y+16))"; else echo "rect $((401+18*k)) $((y+22)) 2 2 $W"; fi; done; fi
  k=0; for v in $5 $6 $7; do echo "img powerups-se $((369+47*k)) $((y+32)) $((k*24)) 0 24 24"; echo "text g9 L $((394+47*k)) $((y+38)) $W $v"; k=$((k+1)); done; }
sgame() { local sd=$1; echo "size 512 312"; echo "use field-$sd-se.txt"
  if [ $sd = 0 ]; then flames 4 9 24 -se 1; echo "img bombs-se 216 120 24 0 24 24"; echo "img powerups-se 168 168 120 0 24 24"; echo "img powerups-se 264 264 0 0 24 24"
    player 1 12 1.5 5 24 -se; player 0 3 9.8 11 24 -se; player 2 20 13 4.2 24 -se; echo "img bombs-se 312 24 0 0 24 24"
  else echo "img ui-falling-se 312 48"; echo "img bombs-se 168 168 144 0 24 24"; player 1 14 6 5 24 -se; player 2 20 10.4 7 24 -se; player 0 2 13 5 24 -se; fi
  echo "img ui-panel-se 360 0"
  if [ $sd = 0 ]; then echo "calm 369 5 138 57"; echo "text g9 C 436 5 $W Round 2, first to 2"; echo "head C 436 21 1:15"; echo "calm 0 0 0 0"; skey 404 48 26 Esc; echo "text g9 L 434 48 $W leave"
  else echo "nine ui-hazard-se 12 364 1 147 66"; echo "calm 374 10 126 47"; echo "text c12 C 437 10 $W Leave match?"; echo "calm 0 0 0 0"; skey 376 26 26 Esc; echo "text g9 L 406 26 $W leave, others stay"; echo "text c12 C 437 41 $W SUDDEN DEATH"; fi
  sslot 0 1 "Rusty (you)" 1 3 2 1 101 1; sslot 1 3 "Zig" 0 2 3 0 000 0; sslot 2 2 "Bolt (bot)" 0 2 1 2 110 1; sslot 3 0 "Pip" 1 1 1 1 001 1; }
play0='###############
#....+..++...S#
#.P+P+P.P+P+P.#
#.+++..+.++++.#
#+P+P.P+P+P.P.#
#..++......+..#
#+P+P.P.P.P+P+#
#.++...S..+.++#
#+P+P.P+P+P+P+#
#......+.+.++.#
#.P+P2P+P+P.P.#
#...+..+......#
###############'
play1='###############
#P############S
#.P.P.P.P.P+P.#
#.++..+..++...#
#.P+P.P+P+P.P.#
#..++......+..#
#+P+P.P.P.P+P.#
#.++...S..+.+.#
#+P+P.P+P+P+P.#
#......+.+.++.#
#.P.P.P+P+P.P.#
#...+..+......#
###############'
play1=$(echo "$play1" | sed '2s/.*/###############/;3s/.*/#.P.P.P.P.P+PX#/;s/X/./')
for k in 0 1; do v=play$k; for t in 32: 24:-se; do { echo "size 1 1"; echo "${!v}" | ./field.sh ${t%:*} 0 ${t#*:}; } | sed 1d > $O/field-$k${t#*:}.txt; done; done
h() { echo "# $1 (written by the mock-ups' script; numbers are window pixels)"; }
{ h "title"; title; } > $O/title.txt; { h "lobby, the leader's"; lobby 0; } > $O/lobby.txt; { h "lobby, a guest's"; lobby 1; } > $O/lobby-guest.txt
{ h "a round"; game 0; } > $O/play.txt; { h "sudden death, and the question"; game 1; } > $O/leave.txt
{ h "round won"; result; } > $O/result.txt; { h "round won, the question"; result 1; } > $O/result-leave.txt; { h "match won"; match; } > $O/match.txt
{ h "title"; stitle; } > $O/title-se.txt; { h "lobby"; slobby 0; } > $O/lobby-se.txt; { h "lobby, guest"; slobby 1; } > $O/lobby-guest-se.txt
{ h "a round"; sgame 0; } > $O/play-se.txt; { h "sudden death, and the question"; sgame 1; } > $O/leave-se.txt
{ h "round won"; sresult; } > $O/result-se.txt; { h "round won, the question"; sresult 1; } > $O/result-leave-se.txt; { h "match won"; smatch; } > $O/match-se.txt
{ h "the three reasons of a win, in the strip under the sign"; echo "size 640 416"; echo "img ui-shop 0 0"; y=40
for r in "3:Walled in: Rusty knocked out more, 2 to 1" "4:Walled in: Rusty broke more crates, 14 to 9" "6:Walled in, all even: Rusty wins by lot" "7:Last one standing"; do
echo "nine ui-steel 16 130 $y 380 32"; echo "calm 142 $((y+5)) 356 22"; echo "text g12 L 190 $((y+7)) $L ${r#*:}"; echo "calm 0 0 0 0"; echo "img ui-mark/10:${r%%:*} 164 $((y+7))"; y=$((y+44)); done; } > $O/reasons.txt
{ h "the three reasons of a win"; echo "size 512 312"; echo "img ui-shop-se 0 0"; y=40
for r in "3:Walled in: Rusty knocked out more, 2 to 1" "4:Walled in: Rusty broke more crates, 14 to 9" "6:Walled in, all even: Rusty wins by lot" "7:Last one standing"; do
echo "nine ui-steel-se 12 116 $y 280 24"; echo "calm 128 $((y+4)) 256 16"; echo "text g9 L 156 $((y+7)) $W ${r#*:}"; echo "calm 0 0 0 0"; echo "img ui-mark-se/10:${r%%:*} 134 $((y+5))"; y=$((y+34)); done; } > $O/reasons-se.txt
