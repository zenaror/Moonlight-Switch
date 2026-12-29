#!/usr/bin/env bash
# Bundle a normal isolated build with its own committed documentation and notices.
set -euo pipefail
export LC_ALL=C TZ=UTC
client=$(realpath "${1:?Informe o diretório client impresso pelo script de compilação}")
out=$(realpath -m "${2:?Escolha um diretório de saída novo}")
cd "$client"
test -s build/switch/Moonlight.nro
git diff --exit-code HEAD --
queue=build/switch/extern/foundation-common/RtpVideoQueue.c
if [[ ! -s "$queue" || -e "$queue.original" ]] ||
   grep -Eq '\+\+arrivals|laboratoryDiscard' "$queue" ||
   grep -aqE 'LAB (Timeout|samples|cut|\{\} s [|] Single)' build/switch/Moonlight.nro ||
   compgen -G 'build/switch/TEST-ONLY-*.nro' >/dev/null; then
    echo "Use uma árvore de distribuição separada dos ensaios de perda." >&2
    exit 1
fi
mkdir "$out"
mkdir -p "$out/switch/Moonlight-Foundation" "$out/docs/licenses"
cp build/switch/Moonlight.nro "$out/switch/Moonlight-Foundation/Moonlight-Foundation.nro"
git rev-parse HEAD > "$out/REVISION"
git submodule status --recursive | sed -E 's/ \(.*\)$//' > "$out/submodules.txt"
# Include only the public guides and changelog from this commit.
for doc in docs/Foundation-Switch.md docs/Foundation-integration.md docs/Foundation-changelog.md; do
    git show "HEAD:$doc" > "$out/$doc"
    test -s "$out/$doc"
done
cp LICENSE "$out/"
cp resources/material/LICENSE.txt "$out/docs/licenses/material.txt"
cp extern/borealis/LICENSE "$out/docs/licenses/borealis.txt"
cp extern/borealis/NOTICE "$out/docs/licenses/borealis-NOTICE.txt"
vendor=extern/borealis/library/lib/extern
headers=extern/borealis/library/include/borealis/extern
for part in fmt nanovg tweeny yoga; do
    cp "$vendor/$part/LICENSE" "$out/docs/licenses/$part.txt"
done
cp "$vendor/switch-libpulsar/LICENSE.md" "$out/docs/licenses/switch-libpulsar.txt"
cp "$vendor/nanovg/deko3d/framework/LICENSE" "$out/docs/licenses/nanovg-deko3d.txt"
cp "$headers/nanovg/LICENSE.txt" "$out/docs/licenses/nanovg-headers.txt"
# Some pinned headers carry their attribution in the source itself.
sed -n '1,/^\*\//p' "$headers/tinyxml2/tinyxml2.h" > "$out/docs/licenses/tinyxml2.txt"
sed -n '1,/^$/p; /Copyright.*Hoehrmann/,+1p' "$headers/nanovg/fontstash.h" > "$out/docs/licenses/fontstash.txt"
for part in stb_dxt stb_image stb_truetype; do
    sed -n '/^This software is available under 2 licenses/,$p' "$headers/nanovg/$part.h" > "$out/docs/licenses/$part.txt"
done
for part in curl dav1d deko3d expat ffmpeg jansson json libnx mbedtls opus png zlib zstd; do
    git show "HEAD:docs/licenses/foundation/$part.txt" > "$out/docs/licenses/$part.txt"
done
git show HEAD:docs/licenses/foundation/sources.md > "$out/docs/licenses/sources.md"
cp extern/CImg/Licence_*.txt "$out/docs/licenses/"
cp extern/mdns/LICENSE "$out/docs/licenses/mdns.txt"
cp extern/moonlight-common-c/LICENSE.txt "$out/docs/licenses/moonlight-common-c.txt"
for part in enet nanors; do
    cp "extern/moonlight-common-c/$part/LICENSE" "$out/docs/licenses/$part.txt"
done
for notice in "$out"/docs/licenses/*; do test -s "$notice"; done
timestamp=$(git log -1 --format=%ct)
cd "$out"
sha256sum switch/*/*.nro docs/*.md docs/licenses/* LICENSE submodules.txt REVISION > SHA256SUMS
sha256sum -c SHA256SUMS
find . -type f -exec chmod 0644 {} + -exec touch -d "@$timestamp" {} +
find . -type f ! -name '*.zip' -printf '%P\n' | sort | zip -q -X Moonlight-Foundation.zip -@
unzip -tq Moonlight-Foundation.zip
sha256sum Moonlight-Foundation.zip
