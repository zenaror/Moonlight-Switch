#!/usr/bin/env bash
# Prepare a standalone SDK on Linux x86-64 without installing system packages.
set -euo pipefail
dir=$(mktemp -d "${TMPDIR:-/tmp}/moonlight-a64.XXXXXXXX")
cd "$dir"
digest=da5be4661c9ac4e389f9e5f939e58bff7d32bc60569fa7c14e849d5246881691
if [[ -n ${CAMADA_A64:-} ]]; then
  ln -s "$(realpath "$CAMADA_A64")" sdk.tar.gz
else
  token=$(curl -fsS 'https://auth.docker.io/token?service=registry.docker.io&scope=repository:devkitpro/devkita64:pull' | python3 -c 'import json,sys;print(json.load(sys.stdin)["token"])')
  curl --retry 3 -fsSL -H "Authorization: Bearer $token" "https://registry-1.docker.io/v2/devkitpro/devkita64/blobs/sha256:$digest" -o sdk.tar.gz
  unset token
fi
echo "$digest  sdk.tar.gz" | sha256sum -c -
tar -xzf sdk.tar.gz --exclude='*/libenet*' --exclude='*/include/enet' opt/devkitpro
test -x opt/devkitpro/devkitA64/bin/aarch64-none-elf-g++
test -f opt/devkitpro/portlibs/switch/lib/libmbedtls.a
printf 'export DEVKITPRO=%q\n' "$dir/opt/devkitpro"
