#!/bin/sh
# Builds and runs the tests: test.sh [command that runs an .exe, like wine]
cd "$(dirname "$0")"
python3 -m ziglang c++ -std=c++23 -Wall -Wextra -Werror tests/layout_test.cpp -o build/layout_test.exe && build/layout_test.exe || exit 1
[ -n "$1" ] || exit 0
for t in ${T:-tests/*_test.cpp}; do
  n=$(basename "$t" .cpp); [ "$n" = layout_test ] && continue
  # These two make windows that Windows only allows with our manifest.
  case $n in explorer_test|inside_test) r=build/furtheris.res ;; *) r= ;; esac
  sed -e "s#src/main.cpp build/furtheris.res -o build/Furtheris.exe -Wl,--subsystem,windows#$t $r -o build/$n.exe#" -e '/ziglang rc/d; /^ls /d; /^cd /d; /^mkdir/d' build.sh | sh || exit 1
  timeout 60 "$@" "build/$n.exe" || { echo "FAILED $n"; exit 1; }
done
