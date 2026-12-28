#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
src=app/src/foundation
tests=tests/foundation
cxx=(g++ -std=c++17 -Wall -Werror)
"${cxx[@]}" "$tests/bitrate.cpp" "$src/Bitrate.cpp" -lexpat -o "$out/bitrate"
"${cxx[@]}" "$tests/adaptive.cpp" -o "$out/adaptive"
gcc -std=c11 -Wall -Werror "$tests/fec.c" "$src/FoundationFec.c" -o "$out/fec"
for name in displays commands; do
    "${cxx[@]}" "$tests/$name.cpp" "$src/${name^}.cpp" -l:libjansson.so.4 -lexpat -o "$out/$name"
done
"${cxx[@]}" -DPLATFORM_SWITCH -Iapp/src/crypto -Iextern/moonlight-common-c/src \
    "$tests/applist.cpp" app/src/libgamestream/xml.cpp "$src/Commands.cpp" \
    -l:libjansson.so.4 -lexpat -o "$out/applist"
"${cxx[@]}" -DPLATFORM_SWITCH -Iapp/src/crypto -Iextern/moonlight-common-c/src \
    "$tests/session.cpp" -o "$out/session"
gcc -std=gnu11 -Wall -Werror -Iextern/moonlight-common-c/src "$tests/touchpad.c" -o "$out/touchpad"
for test in bitrate adaptive fec displays commands applist session touchpad; do
    "$out/$test"
    echo "PASS $test"
done
python3 -B "$tests/profile.py"
