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
   grep -Fq '++arrivals' "$queue" ||
   compgen -G 'build/switch/TEST-ONLY-*.nro' >/dev/null; then
    echo "Use uma árvore de distribuição separada dos ensaios de perda." >&2
    exit 1
fi
mkdir "$out"
mkdir -p "$out/switch/Moonlight-Foundation" "$out/docs/licenses"
cp build/switch/Moonlight.nro "$out/switch/Moonlight-Foundation/Moonlight-Foundation.nro"
git rev-parse HEAD > "$out/REVISION"
git submodule status --recursive | sed -E 's/ \(.*\)$//' > "$out/submodules.txt"
# Distribute only the public guides and changelog tracked in this revision.
for doc in docs/Foundation-Switch.md docs/Foundation-integration.md docs/Foundation-changelog.md; do
    if git ls-files --error-unmatch -- "$doc" >/dev/null 2>&1; then
        cp "$doc" "$out/docs/"
    fi
done
test -s "$out/docs/Foundation-Switch.md"
cp LICENSE "$out/"
cp resources/material/LICENSE.txt "$out/docs/licenses/material.txt"
cp extern/borealis/LICENSE "$out/docs/licenses/borealis.txt"
cp extern/CImg/Licence_*.txt "$out/docs/licenses/"
cp extern/mdns/LICENSE "$out/docs/licenses/mdns.txt"
cp extern/moonlight-common-c/LICENSE.txt "$out/docs/licenses/moonlight-common-c.txt"
for part in enet nanors; do
    cp "extern/moonlight-common-c/$part/LICENSE" "$out/docs/licenses/$part.txt"
done
timestamp=$(git log -1 --format=%ct)
cd "$out"
sha256sum switch/*/*.nro docs/*.md docs/licenses/* LICENSE submodules.txt REVISION > SHA256SUMS
sha256sum -c SHA256SUMS
find . -type f -exec chmod 0644 {} + -exec touch -d "@$timestamp" {} +
find . -type f ! -name '*.zip' -printf '%P\n' | sort | zip -q -X Moonlight-Foundation.zip -@
unzip -tq Moonlight-Foundation.zip
sha256sum Moonlight-Foundation.zip
