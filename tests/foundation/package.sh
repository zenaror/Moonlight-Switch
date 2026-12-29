#!/usr/bin/env bash
# Run with a fresh scratch directory from run.sh. No SDK or real NRO needed.
set -euo pipefail
here=$(cd "$(dirname "$0")/../.." && pwd)
client="${1:?scratch folder}/client"
build="$client/build/switch"
queue="$build/extern/foundation-common/RtpVideoQueue.c"
mkdir -p "$(dirname "$queue")"
git -C "$client" init -q
git -C "$client" -c core.hooksPath=/dev/null -c user.name=Fixture -c user.email=fixture@example.invalid -c commit.gpgSign=false \
    commit -q --allow-empty -m 'Isolated package check'
printf 'normal\n' > "$queue"
reject() {
    local dest="$1/package"
    if bash "$here/scripts/foundation-package.sh" "$client" "$dest" > "$1/log" 2>&1; then
        echo 'Unexpectedly accepted a lab build' >&2
        exit 1
    fi
    test ! -e "$dest"
    grep -q 'árvore de distribuição' "$1/log"
}
# The NRO may have been renamed, leaving no sibling marker or source edit.
printf '\0NRO0\0LAB RTP gaps {}\0' > "$build/Moonlight.nro"
reject "$1"
printf '\0NRO0\0LAB {} s | Single\0' > "$build/Moonlight.nro"
reject "$1"
printf '\0NRO0\0' > "$build/Moonlight.nro"
touch "$build/TEST-ONLY-foo.nro"
reject "$1"
mv "$build/TEST-ONLY-foo.nro" "$1/marker"
printf 'laboratoryDiscard(data)\n' > "$queue"
reject "$1"
echo "PASS packaging exclusions"
