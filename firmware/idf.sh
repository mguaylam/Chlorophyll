#!/bin/sh
# Runs idf.py in the official ESP-IDF container, the same one as GitHub Actions.
# Usage, from anywhere: firmware/idf.sh build
set -eu
image=docker.io/espressif/idf:v6.1.1@sha256:e5b767c64fdfdf427aa14cc7aaa15d24caf2f22c78241c5a3ed18150cfa7f05c
repo=$(cd "$(dirname "$0")/.." && pwd)

if command -v podman >/dev/null; then
    engine="podman run --userns=keep-id --security-opt label=disable"
else
    engine="docker run --user $(id -u):$(id -g)"
fi
# shellcheck disable=SC2086  # the options must be split
exec $engine --rm -e HOME=/tmp -v "$repo:/chlorophyll" -w /chlorophyll/firmware "$image" idf.py "$@"
