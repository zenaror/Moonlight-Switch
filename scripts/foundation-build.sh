#!/usr/bin/env bash
# Build in a separate checkout because CMake regenerates shaders in the source tree.
set -euo pipefail
base=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$base" rev-parse --show-toplevel)
rev=$(git -C "$repo" rev-parse HEAD)
export SOURCE_DATE_EPOCH=1796752379 TZ=UTC
: "${DEVKITPRO:?Set DEVKITPRO to the isolated A64 SDK as described in docs/Foundation-integration.md}"
DEVKITPRO=$(realpath "$DEVKITPRO")
export DEVKITPRO
export DEVKITA64="$DEVKITPRO/devkitA64"
export PATH="$DEVKITPRO/tools/bin:$DEVKITA64/bin:$PATH"
test -f "$DEVKITPRO/portlibs/switch/lib/libmbedtls.a"
if test -e "$DEVKITPRO/portlibs/switch/lib/libenet.a"; then
  echo 'Use an isolated SDK without switch-enet so the build uses the bundled ENet library.' >&2
  exit 1
fi
work=$(mktemp -d)
echo "Build directory: $work"
git clone --no-checkout --no-hardlinks "$repo" "$work/client"
cd "$work/client"
git checkout --detach "$rev"
git submodule update --init --recursive --depth 1 --jobs 4 extern/{borealis,CImg,moonlight-common-c,mdns}
git submodule status --recursive
cmake -B build/switch -DCMAKE_BUILD_TYPE=Release -DPLATFORM_SWITCH=ON -DUSE_DEKO3D=ON \
    -DCMAKE_PROJECT_Moonlight_INCLUDE="$PWD/scripts/foundation-build.cmake"
# uam may produce a different byte in fill_vsh.dksh. Package the pinned assets
# in this new, disposable checkout only. No files in the working tree are changed.
git restore --source=HEAD --worktree -- resources/shaders
cmake --build build/switch --target Moonlight.nro -j "${JOBS:-6}"
python3 -B tests/foundation/switch_tls.py build/switch/Moonlight.elf
python3 -B tests/foundation/nro_labels.py build/switch/Moonlight.nro
sha256sum build/switch/Moonlight.{nro,elf}
