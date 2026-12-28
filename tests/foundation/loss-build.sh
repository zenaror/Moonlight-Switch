#!/usr/bin/env bash
# Test fixture only. Run on a disposable Switch build, after a normal build.
# Discard every 25th incoming video packet during seconds 45..54.
set -eu
cd "${1:?provide a disposable CMake build directory}"
source_file=extern/foundation-common/RtpVideoQueue.c
test -f "$source_file"
test ! -f "$source_file.original"
cp "$source_file" "$source_file.original"
trap 'mv "$source_file.original" "$source_file"; touch "$source_file"' EXIT
sed -i '/^int RtpvAddPacket(.*{$/a\    static uint64_t start; static unsigned arrivals;\n    uint64_t now = PltGetMillis();\n    if (!start) start = now;\n    if (now-start >= 45000 && now-start < 55000 && ++arrivals % 25 == 0) return RTPF_RET_REJECTED;' "$source_file"
grep -q '++arrivals' "$source_file"
cmake --build . --target Moonlight.nro -j4
mv Moonlight.nro TEST-ONLY-loss.nro
