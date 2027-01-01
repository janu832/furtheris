#!/bin/sh
# Builds and runs the tests: test.sh [command that runs an .exe, like wine]
# All of them run, also after one that fails. T="tests/a_test.cpp" takes only some.
cd "$(dirname "$0")"
python3 -m ziglang c++ -std=c++23 -Wall -Wextra -Werror tests/layout_test.cpp -o build/layout_test.exe && build/layout_test.exe || exit 1
[ -n "$1" ] || exit 0
all=$(for t in ${T:-tests/*_test.cpp}; do basename "$t" .cpp; done | grep -v '^layout_test$')
# The same as Furtheris.exe, with the test in place of main.cpp. A few at a time.
for n in $all; do
  # These two make windows that Windows only allows with our manifest.
  case $n in explorer_test|inside_test) r=build/furtheris.res ;; *) r= ;; esac
  sed -n -e "s#src/main.cpp build/furtheris.res -o build/Furtheris.exe -Wl,--subsystem,windows#tests/$n.cpp $r -o build/$n.exe#" -e '/ziglang rc/,$ { /ziglang rc/d; /^ls /d; p; }' build.sh > "build/$n.sh"
done
rm -f build/*_test.exe
echo "$all" | xargs -P 4 -I {} sh -c 'sh "build/{}.sh" > "build/{}.log" 2>&1 || { cat "build/{}.log"; echo "NOT BUILT {}"; }'
failed=
for n in $all; do
  timeout 60 "$@" "build/$n.exe" || { echo "FAILED $n"; failed="$failed $n"; }
done
[ -z "$failed" ] || { echo "FAILED:$failed"; exit 1; }
