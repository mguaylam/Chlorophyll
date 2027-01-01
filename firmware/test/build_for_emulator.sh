#!/usr/bin/env bash
# Builds the firmware for boot_in_qemu.py, without the ADC. Run it in the ESP-IDF container.
set -euo pipefail
cd "$(dirname "$0")/.."
idf.py -B build/emulator -D SDKCONFIG=build/emulator/sdkconfig \
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;test/sdkconfig.emulator" build
