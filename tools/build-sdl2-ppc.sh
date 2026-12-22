#!/usr/bin/env bash
#
# build-sdl2-ppc.sh -- static SDL 2.0.3 for Mac OS X 10.3.9+ PowerPC (G3 and up).
#
# RUNS INSIDE the powerpc-apple-darwin cross container (GCC + cctools ld64, with
# the 10.3.9 SDK in $PPC_SDK_103). tools/build-osx-ppc.sh calls it.
#
#   build-sdl2-ppc.sh SDL_SRC PREFIX
#
# SDL_SRC must be the "panther" SDL 2.0.3 tree (tag retro/panther-ppc-sdl1-fix-v2
# of https://github.com/matthewdeaves/SDL): it carries the 10.3.9 fixes and the
# pre-10.5 joystick backend. It is copied first; SDL_SRC is never built in.
set -euo pipefail

SRC="$(cd "$1" && pwd)"
PFX="$2"
: "${PPC_SDK_103:?not in the PowerPC cross container}"
W="$(mktemp -d /tmp/bt-sdl2.XXXXXX)"
trap 'rm -rf "$W"' EXIT
OBJC=/opt/ppc-darwin-objc/bin/powerpc-apple-darwin8-gcc
C=/opt/ppc-darwin/bin/powerpc-apple-darwin8-gcc

# .m files (and configure's Objective-C probe) need the Objective-C compiler;
# FSF GCC rejects Apple's -fpascal-strings.
cat > "$W/cc" <<WRAP
#!/bin/bash
args=(); objc=0; prev=
for a in "\$@"; do
  case "\$a" in -fpascal-strings) continue ;; *.m) objc=1 ;; esac
  [ "\$prev" = -x ] && [ "\$a" = objective-c ] && objc=1
  args+=("\$a"); prev=\$a
done
if [ \$objc = 1 ]; then exec $OBJC -fnext-runtime -fobjc-exceptions -mmacosx-version-min=10.3 -mcpu=750 -isysroot $PPC_SDK_103 "\${args[@]}"; fi
exec $C -mmacosx-version-min=10.3 -mcpu=750 -isysroot $PPC_SDK_103 "\${args[@]}"
WRAP
chmod +x "$W/cc"

cp -R "$SRC" "$W/src"
rm -rf "$W/src/.git"
patch -d "$W/src" -p1 < "$(dirname "$0")/sdl2-ppc-window.patch"
mkdir -p "$W/b"
cd "$W/b"
CC="$W/cc" CFLAGS="-O2 -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-pointer-types -w" \
  LDFLAGS=-liconv "$W/src/configure" --host=powerpc-apple-darwin8 --build=x86_64-linux-gnu \
  --prefix="$PFX" --disable-shared --enable-static --disable-altivec --disable-haptic \
  --without-x > "$W/configure.log" 2>&1 || { tail -30 "$W/configure.log"; exit 1; }
grep -q 'define SDL_VIDEO_DRIVER_COCOA 1' include/SDL_config.h || { echo "Cocoa video driver not enabled"; exit 1; }
if grep -q 'define SDL_JOYSTICK_DISABLED 1' include/SDL_config.h; then echo "joystick disabled"; exit 1; fi
make -j2 > "$W/make.log" 2>&1 || { tail -40 "$W/make.log"; exit 1; }
make install > "$W/install.log" 2>&1 || { tail -20 "$W/install.log"; exit 1; }
ls -la "$PFX/lib/libSDL2.a"
