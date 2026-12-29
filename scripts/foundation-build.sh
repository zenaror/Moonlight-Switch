#!/usr/bin/env bash
# Compile em árvore separada. O CMake regenera shaders dentro da árvore de fontes.
set -euo pipefail
base=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$base" rev-parse --show-toplevel)
rev=$(git -C "$repo" rev-parse HEAD)
export SOURCE_DATE_EPOCH=1796752379 TZ=UTC
: "${DEVKITPRO:?Defina DEVKITPRO com o SDK A64 isolado, conforme docs/Foundation-Switch.md}"
DEVKITPRO=$(realpath "$DEVKITPRO")
export DEVKITPRO
export DEVKITA64="$DEVKITPRO/devkitA64"
export PATH="$DEVKITPRO/tools/bin:$DEVKITA64/bin:$PATH"
test -f "$DEVKITPRO/portlibs/switch/lib/libmbedtls.a"
if test -e "$DEVKITPRO/portlibs/switch/lib/libenet.a"; then
  echo 'Use um SDK isolado sem switch-enet para usar o ENet do cliente.' >&2
  exit 1
fi
work=$(mktemp -d)
echo "Diretório de compilação: $work"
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
