#!/usr/bin/env bash
# Test fixture only. Run on a disposable Switch build, after a normal build.
# Discard 4% of incoming video packets during seconds 45..54, either
# individually or in groups of four. Never change the host or the network.
set -eu
case "${2:-uniform}" in
    uniform) pattern='++arrivals % 25 == 0'; output=TEST-ONLY-loss.nro ;;
    burst)   pattern='++arrivals % 100 >= 96'; output=TEST-ONLY-loss-burst.nro ;;
    *) echo 'Expected uniform or burst' >&2; exit 1 ;;
esac
cd "${1:?provide a disposable CMake build directory}"
source_file=extern/foundation-common/RtpVideoQueue.c
if [[ -f extern/baseline-loss/RtpVideoQueue.c ]]; then
    test ! -e "$source_file"
    source_file=extern/baseline-loss/RtpVideoQueue.c
    output=${output/TEST-ONLY-/TEST-ONLY-baseline-}
fi
test -f "$source_file"
test ! -e "$output"
test ! -f "$source_file.original"
cp "$source_file" "$source_file.original"
trap 'mv "$source_file.original" "$source_file"; touch "$source_file"' EXIT
sed -i '/^int RtpvAddPacket(.*{$/a\    static uint64_t start; static unsigned arrivals;\n    uint64_t now = PltGetMillis();\n    if (!start) start = now;\n    if (now-start >= 45000 && now-start < 55000 && '"$pattern"') return RTPF_RET_REJECTED;' "$source_file"
grep -Fq "$pattern" "$source_file"
cmake --build . --target Moonlight.nro -j4
mv Moonlight.nro "$output"
