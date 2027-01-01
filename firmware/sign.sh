#!/bin/sh
# Signs the firmware built by idf.sh. A TCU only accepts updates signed with the same key as the firmware it runs, the
# first one included: load the signed file through J4 too.
#   firmware/sign.sh --new-key     once. Then save the key elsewhere: without it, only J4 can update the TCU
#   firmware/sign.sh               after each build, gives build/chlorophyll-signed.bin
# The key stays out of the repository: ~/.config/chlorophyll/signing_key.pem, or $CHLOROPHYLL_SIGNING_KEY.
set -eu
cd "$(dirname "$0")"
key=${CHLOROPHYLL_SIGNING_KEY:-${XDG_CONFIG_HOME:-$HOME/.config}/chlorophyll/signing_key.pem}

if [ "${1:-}" = --new-key ]; then
    [ ! -e "$key" ] || { echo "there is already a key: $key" >&2; exit 1; }
    mkdir -p "$(dirname "$key")"
    (umask 077 && openssl genrsa -out "$key" 3072)
    echo "new key: $key"
    exit
fi
[ -f "$key" ] || { echo "no key: $key. Create it with --new-key" >&2; exit 1; }
[ -f build/chlorophyll.bin ] || { echo "nothing to sign: run idf.sh build" >&2; exit 1; }

image=docker.io/$(grep -o 'espressif/idf:[^ ]*' ../.github/workflows/firmware.yml)
if command -v podman >/dev/null; then
    engine="podman run --userns=keep-id --security-opt label=disable"
else
    engine="docker run --user $(id -u):$(id -g)"
fi
# shellcheck disable=SC2086  # the options must be split
$engine --rm --network none -e HOME=/tmp -v "$PWD/build:/build" -v "$(realpath "$key"):/key.pem:ro" "$image" \
    espsecure sign-data --version 2 --keyfile /key.pem --output /build/chlorophyll-signed.bin /build/chlorophyll.bin
echo "signed: $PWD/build/chlorophyll-signed.bin"
