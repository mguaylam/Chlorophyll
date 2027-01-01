#!/usr/bin/env bash
# Runs on this computer the same checks as GitHub Actions: host tests with memory error detection, build for
# the ESP32-S3, start in the emulator. Then two more: the emulator against a real broker, and its configuration page. Needs Podman or Docker,
# Python and openssl.
set -euo pipefail
cd "$(dirname "$0")/.."

IMAGE=docker.io/$(grep -o 'espressif/idf:[^ ]*' ../.github/workflows/firmware.yml)
ENGINE=$(command -v podman || command -v docker)
USER_ARGS=(--user "$(id -u):$(id -g)")
[[ $ENGINE == *podman ]] && USER_ARGS=(--userns=keep-id)

in_container() {
    "$ENGINE" run --rm "${USER_ARGS[@]}" --security-opt label=disable -e HOME=/tmp \
        -v "$(realpath ..)":/chlorophyll -w /chlorophyll/firmware "$IMAGE" bash -c "$1"
}

host_tests() {
    in_container 'cmake -S test/host -B /tmp/host -G Ninja -DSANITIZE=ON >/dev/null &&
        cmake --build /tmp/host && ctest --test-dir /tmp/host -j8 --output-on-failure'
}

firmware() {
    in_container 'git config --global --add safe.directory /chlorophyll
        set -o pipefail
        idf.py build 2>&1 | tee /tmp/build.log || exit 1
        ! grep "unknown kconfig symbol" /tmp/build.log && idf.py size'
}

emulator() {
    in_container 'git config --global --add safe.directory /chlorophyll
        test/build_for_emulator.sh && python test/boot_in_qemu.py'
}

LOGS=$(mktemp -d)
host_tests >"$LOGS/host-tests" 2>&1 & HOST=$!
firmware >"$LOGS/firmware" 2>&1 & FIRMWARE=$!
wait $FIRMWARE && BUILT=0 || BUILT=$?  # not at the same time: both fetch the components
emulator >"$LOGS/emulator" 2>&1 & EMULATOR=$!

failed=0
wait $HOST && echo "host tests: passed" || { failed=1; tail -40 "$LOGS/host-tests"; echo "host tests: FAILED"; }
[[ $BUILT == 0 ]] && echo "firmware: built" || { failed=1; tail -40 "$LOGS/firmware"; echo "firmware: FAILED"; }
if wait $EMULATOR; then
    echo "emulator: started"
    python3 test/talk_to_broker.py >"$LOGS/broker" 2>&1 & BROKER=$!
    python3 test/use_the_page.py >"$LOGS/page" 2>&1 & PAGE=$!
    wait $BROKER && echo "broker: passed" || { failed=1; tail -40 "$LOGS/broker"; echo "broker: FAILED"; }
    wait $PAGE && echo "page and updates: passed" || { failed=1; tail -40 "$LOGS/page"; echo "page and updates: FAILED"; }
else
    failed=1; tail -40 "$LOGS/emulator"; echo "emulator: FAILED"
fi
echo "logs: $LOGS"
exit $failed
