"""Starts the built firmware in Espressif's emulator and checks that it reaches the safe state.

Run it in the ESP-IDF container, after test/build_for_emulator.sh: the emulator has no ADC, and would wait for it
for ever. The rest is the same code. It proves that the image, the partitions and the settings
are good. It proves nothing about the pins, the timing or the PSRAM: the emulator has no board around the
chip, and it crashes with an octal PSRAM (9.2.2), so the firmware runs without one here.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

BUILD = Path(__file__).parents[1] / "build" / "emulator"
TIMEOUT_S = 30
READY = "main: free memory"
FAILURES = ("abort()", "Guru Meditation", "ESP_ERROR_CHECK failed", "Rebooting")


def boot(flash: Path) -> bool:
    merge = ["esptool", "--chip", "esp32s3", "merge-bin", "--pad-to-size", "16MB", "-o", flash, "@flash_args"]
    subprocess.run(merge, cwd=BUILD, check=True, stdout=subprocess.DEVNULL)
    qemu = ["timeout", str(TIMEOUT_S), "qemu-system-xtensa", "-M", "esp32s3", "-nographic", "-no-reboot",
            "-serial", "mon:stdio", "-drive", f"file={flash},if=mtd,format=raw"]  # fmt: skip
    run = subprocess.Popen(qemu, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, errors="replace")  # fmt: skip
    try:
        for line in run.stdout:
            print(line, end="")
            if READY in line:
                return True
            if any(failure in line for failure in FAILURES):
                return False
        return False
    finally:
        run.terminate()
        run.wait()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        ok = boot(Path(folder) / "flash.bin")
    print("boot: ok" if ok else "boot: FAILED")
    sys.exit(not ok)
