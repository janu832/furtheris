#!/bin/sh
# Builds build/Furtheris.exe on Linux with Zig's clang (pip install ziglang).
set -e
cd "$(dirname "$0")"
mkdir -p build
# The part that goes into other apps. It ends up in Furtheris.exe.
python3 -m ziglang c++ -target x86_64-windows.win11_zn-gnu -std=c++23 -O2 -g0 -s -shared \
  -DUNICODE -D_UNICODE -DNTDDI_VERSION=0x0A00000C \
  -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-unknown-pragmas \
  src/inside/inside.cpp src/inside/inside.def -o build/FurtherisInside.dll -ldwmapi -lole32 -loleaut32 -luuid -lgdi32 -luser32 -ladvapi32
# Our icons, if they're here. OWN_ICONS=1 leaves them out, and then there are
# only the ones that are drawn by the program.
{
  echo "// Made by build.sh."
  n=300
  [ -n "$OWN_ICONS" ] || for f in $(ls res/icons/*.png 2>/dev/null | LC_ALL=C sort); do echo "$n RCDATA \"$(echo "$f" | sed 's#^res/##')\""; n=$((n + 1)); done
  n=400
  [ -n "$OWN_ICONS" ] || for f in case pods max; do [ ! -f res/icons/airpods/$f.png ] || echo "$n RCDATA \"icons/airpods/$f.png\""; n=$((n + 1)); done
} > res/icons.rc
python3 -m ziglang rc -fo build/furtheris.res -- res/furtheris.rc
python3 -m ziglang c++ -target x86_64-windows.win11_zn-gnu -std=c++23 -O2 -g0 -s -municode \
  -DUNICODE -D_UNICODE -DNTDDI_VERSION=0x0A00000C \
  -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-unknown-pragmas \
  $FILM src/main.cpp build/furtheris.res -o build/Furtheris.exe -Wl,--subsystem,windows \
  -ldwmapi -ld3d11 -ldxgi -ld3dcompiler_47 -ld2d1 -ldwrite -lshell32 -lshlwapi \
  -lole32 -loleaut32 -luuid -lpropsys -lwindowscodecs -lversion -liphlpapi -limm32 -lwbemuuid -lpsapi -lcomdlg32 -lgdi32 -luser32 -ladvapi32 -lshcore -ldcomp -lwinhttp -lbcrypt -lwtsapi32 -lws2_32
ls -l build/Furtheris.exe
