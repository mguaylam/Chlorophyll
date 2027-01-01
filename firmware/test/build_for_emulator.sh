#!/usr/bin/env bash
# Builds the firmware for the emulator, without the ADC and signed with a key of its own. Run it in the ESP-IDF container.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/emulator
[[ -f build/emulator/signing.pem ]] || espsecure generate-signing-key --version 2 build/emulator/signing.pem
rm -f build/emulator/sdkconfig  # or a change of the defaults would be ignored
idf.py -B build/emulator -D SDKCONFIG=build/emulator/sdkconfig \
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;test/sdkconfig.emulator" build
