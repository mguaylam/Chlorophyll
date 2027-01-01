#!/usr/bin/env bash
# Builds the firmware for the emulator, without the ADC and signed with a key of its own. Run it in the ESP-IDF container.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/emulator
[[ -f build/emulator/signing.pem ]] || espsecure generate-signing-key --version 2 build/emulator/signing.pem
if [[ ! -f build/emulator/releases.pem ]]; then
    (
        cd build/emulator
        new_key=(-newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes)
        openssl req -x509 "${new_key[@]}" -days 3650 -subj "/CN=Releases of the test" -keyout releases-ca.key -out releases-ca.pem
        openssl req "${new_key[@]}" -subj /CN=10.0.2.2 -keyout releases.key -out releases.csr
        openssl x509 -req -in releases.csr -CA releases-ca.pem -CAkey releases-ca.key -CAcreateserial -days 3650 \
            -extfile <(echo "subjectAltName=IP:10.0.2.2,DNS:10.0.2.2") -out releases.pem
    ) 2>/dev/null
fi
rm -f build/emulator/sdkconfig  # or a change of the defaults would be ignored
idf.py -B build/emulator -D SDKCONFIG=build/emulator/sdkconfig \
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;test/sdkconfig.emulator" build
