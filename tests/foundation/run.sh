#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
src=app/src/foundation
tests=tests/foundation
bash "$tests/package.sh" "$out"
flags=(-Wall -Werror)
if [[ ${SANITIZE:-0} == 1 ]]; then
    flags+=(-g -O1 -fsanitize=address,undefined,float-divide-by-zero
            -fno-sanitize-recover=all -fno-omit-frame-pointer)
fi
cxx=("${CXX:-g++}" -std=c++17 "${flags[@]}")
cc=("${CC:-gcc}" "${flags[@]}")
"${cxx[@]}" "$tests/bitrate.cpp" "$src/Bitrate.cpp" -lexpat -o "$out/bitrate"
"${cxx[@]}" "$tests/adaptive.cpp" -o "$out/adaptive"
"${cxx[@]}" "$tests/tools.cpp" -o "$out/tools"
"$out/tools"
echo "PASS tools"
"${cxx[@]}" "$tests/abr.cpp" "$src/Abr.cpp" -l:libjansson.so.4 -o "$out/abr"
"${cxx[@]}" "$tests/network.cpp" "$src/NetworkProbe.cpp" -l:libjansson.so.4 -o "$out/network"
"${cxx[@]}" -DPLATFORM_SWITCH "$tests/games.cpp" app/src/streaming/switch/GameProfiles.cpp \
    "$src/NetworkProbe.cpp" -l:libjansson.so.4 -o "$out/games"
"$out/games" "$out"
echo "PASS games"
"${cxx[@]}" "$tests/settings_file.cpp" -l:libjansson.so.4 -Wl,--wrap=rename,--wrap=fclose -o "$out/settings_file"
"$out/settings_file" "$out"
echo "PASS settings_file"
"${cxx[@]}" -DPLATFORM_SWITCH -DSUPPORT_UPSCALING -I"$tests/hosts" -Iapp/src/utils \
    "$tests/hosts.cpp" app/src/utils/{Host,Settings}.cpp -l:libjansson.so.4 -o "$out/hosts_test"
"$out/hosts_test" "$out"
echo "PASS hosts"
"${cc[@]}" -std=c11 "$tests/fec.c" "$src/FoundationFec.c" -o "$out/fec"
"${cc[@]}" -std=gnu11 -Iextern/moonlight-common-c/src -Iextern/moonlight-common-c/enet/include \
    "$tests/frame_bytes.c" "$src/FrameBytes.c" -o "$out/frame_bytes"
"${cxx[@]}" -Iextern/moonlight-common-c/src -Iextern/borealis/library/lib/extern/fmt/include \
    -DFMT_HEADER_ONLY "$tests/rtp_stats.cpp" -o "$out/rtp_stats"
for name in displays commands; do
    "${cxx[@]}" "$tests/$name.cpp" "$src/${name^}.cpp" -l:libjansson.so.4 -lexpat -o "$out/$name"
done
"${cxx[@]}" -DPLATFORM_SWITCH -Iapp/src/crypto -Iextern/moonlight-common-c/src \
    "$tests/applist.cpp" app/src/libgamestream/xml.cpp "$src/Commands.cpp" \
    -l:libjansson.so.4 -lexpat -o "$out/applist"
"${cxx[@]}" -DPLATFORM_SWITCH -Iapp/src/crypto -Iextern/moonlight-common-c/src \
    "$tests/session.cpp" -o "$out/session"
"${cc[@]}" -std=gnu11 -Iextern/moonlight-common-c/src "$tests/touchpad.c" -o "$out/touchpad"
"${cxx[@]}" -Iextern/moonlight-common-c/src "$tests/contacts.cpp" -o "$out/contacts"
"${cxx[@]}" -Iextern/moonlight-common-c/src "$tests/overlay_mouse.cpp" -o "$out/overlay_mouse"
mkdir -p "$out/stubs/borealis/core" "$out/stubs/opus"
touch "$out/stubs"/{switch.h,borealis/core/logger.hpp,opus/opus.h}
"${cxx[@]}" -pthread -DPLATFORM_SWITCH -I"$out/stubs" "$tests/headset.cpp" -o "$out/headset"
"${cc[@]}" -std=gnu11 -ffunction-sections -fdata-sections \
    -Iextern/moonlight-common-c/src -Iextern/moonlight-common-c/enet/include \
    "$tests/microphone.c" "$src/Microphone.c" -Wl,--gc-sections -o "$out/microphone"
common=extern/moonlight-common-c
rs="$common/nanors"
mkdir "$out/stage"
cp "$common"/src/{Connection,ControlStream,InputStream,RtspConnection,SdpGenerator,RtpAudioQueue,RtpVideoQueue,VideoStream}.c "$out/stage/"
patch -s --batch --fuzz=0 -d "$out/stage" -p1 < "$src/common-c.patch"
"${cc[@]}" -std=gnu11 -ffunction-sections -fdata-sections -I"$out/stage" -I"$common/src" \
    -I"$common/enet/include" "$tests/termination.c" -pthread -Wl,--gc-sections -o "$out/termination"
"${cc[@]}" -std=gnu11 -ffunction-sections -fdata-sections -I"$out/stage" -I"$src" \
    -I"$common/src" -I"$common/enet/include" "$tests/video_timeout.c" "$src/FoundationFec.c" \
    "$common/src/PlatformCrypto.c" -Wl,--gc-sections -lcrypto -o "$out/video_timeout"
queue_flags=(-std=gnu11 -ffunction-sections -fdata-sections -I"$src" -I"$common/src"
    -I"$common/enet/include" -I"$rs" -I"$rs/deps/obl" -I"$rs/deps"
    "$rs/rs.c" "$rs/deps/obl/oblas_common.c" "$rs/deps/obl/oblas_lite.c" -Wl,--gc-sections)
"${cc[@]}" "${queue_flags[@]}" "$tests/fec_queue.c" "$out/stage/RtpVideoQueue.c" \
    "$src/FrameBytes.c" "$src/FoundationFec.c" -o "$out/fec_queue"
"${cc[@]}" "${queue_flags[@]}" "$tests/audio_queue.c" "$out/stage/RtpAudioQueue.c" -o "$out/audio_queue"
transport_flags=(-std=gnu11 -pthread -ffunction-sections -fdata-sections -I"$src" -I"$common/src"
    -I"$common/enet/include" "$tests/mic_transport.c" "$src/Microphone.c"
    "$common/src/PlatformSockets.c" "$common/src/PlatformCrypto.c" -Wl,--gc-sections -lcrypto)
"${cc[@]}" "${transport_flags[@]}" -o "$out/mic_transport"
if [[ ${TEST_MBEDTLS:-0} == 1 ]]; then
    "${cc[@]}" -DUSE_MBEDTLS "${transport_flags[@]}" -lmbedcrypto -o "$out/mic_mbedtls"
    "$out/mic_mbedtls"
    echo "PASS mic_mbedtls"
fi
for test in bitrate adaptive abr network fec fec_queue audio_queue video_timeout termination frame_bytes rtp_stats displays commands applist session touchpad contacts overlay_mouse microphone mic_transport headset; do
    "$out/$test"
    echo "PASS $test"
done
python3 -B "$tests/profile.py" "${flags[@]}"
python3 -B "$tests/host_abr.py" "${flags[@]}"
python3 -B "$tests/bitrate_preset.py" "${flags[@]}"
python3 -B "$tests/option_help.py" "${flags[@]}"
python3 -B "$tests/overlay_session.py" "${flags[@]}"
python3 -B "$tests/connection.py" "${flags[@]}"
python3 -B "$tests/routes.py" "${flags[@]}"
python3 -B "$tests/catalog.py" "${flags[@]}"
python3 -B "$tests/focus.py" "${flags[@]}"
python3 -B "$tests/vertices.py" "${flags[@]}"
python3 -B "$tests/deko_mapping.py" "${flags[@]}"
python3 -B "$tests/pacing.py" "${flags[@]}"
python3 -B "$tests/decoder.py" "${flags[@]}"
python3 -B "$tests/launch.py" "${flags[@]}"
python3 -B "$tests/command_session.py" "${flags[@]}"
python3 -B "$tests/backlight.py" "${flags[@]}"
