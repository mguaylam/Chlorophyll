"""Runs the firmware in the emulator, with settings in its flash and a time server next to it.

Started by talk_to_broker.py, in the ESP-IDF container. From inside the emulator, this container is 10.0.2.2.
"""

import csv
import http.server
import os
import socket
import ssl
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

BUILD = Path(__file__).parents[1] / "build" / "emulator"
NVS_OFFSET, NVS_SIZE = 0x9000, 0x10000  # partitions.csv
NVS_TOOL = Path(os.environ.get("IDF_PATH", "/opt/esp/idf")) / "components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py"


def serve_time() -> None:
    """Smallest NTP server there is: it gives the time of this computer."""
    server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server.bind(("127.0.0.1", 123))
    while True:
        request, client = server.recvfrom(256)
        now = time.time() + 2208988800  # NTP counts from 1900
        stamp = struct.pack("!II", int(now), int(now % 1 * 2**32))
        server.sendto(struct.pack("!BBbb12x", 0x24, 1, 0, -20) + stamp + request[40:48] + stamp + stamp, client)


class Releases(http.server.BaseHTTPRequestHandler):
    """Answers like GitHub, from the folder "release" of the test: the file "tag", and the firmware."""

    folder: Path
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        tag_file, asset = self.folder / "tag", self.folder / "chlorophyll-signed.bin"
        tag = tag_file.read_text() if tag_file.exists() else ""
        if self.path == "/releases/latest":
            self.send_to(f"/releases/tag/{tag}" if tag else "/releases")
        elif tag and asset.exists() and self.path == f"/releases/download/{tag}/{asset.name}":
            self.send_to("/asset?signature=" + "x" * 900)
        elif self.path.startswith("/asset?"):
            content = asset.read_bytes()
            self.send_response(200)
            self.send_header("Content-Length", str(len(content)))
            self.end_headers()
            cut = self.folder / "cut"
            self.wfile.write(content[: len(content) // 2] if cut.exists() else content)
            self.close_connection = cut.exists()
        else:
            self.send_error(404)

    def send_to(self, path: str) -> None:
        self.send_response(302)
        self.send_header("Location", f"https://{self.headers['Host']}{path}")
        self.send_header("Content-Length", "0")
        self.end_headers()


def serve_releases(folder: Path) -> None:
    Releases.folder = folder
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 9443), Releases)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(BUILD / "releases.pem", BUILD / "releases.key")
    server.socket = context.wrap_socket(server.socket, server_side=True)
    server.serve_forever()


def make_nvs(folder: Path, settings: Path, full: bool) -> bytes:
    def generate(junk: list[int]) -> bytes | None:
        rows = [["key", "type", "encoding", "value"], ["tcu", "namespace", "", ""],
                ["settings", "file", "binary", settings], ["junk", "namespace", "", ""]]  # fmt: skip
        for number, size in enumerate(junk):
            (folder / f"junk{size}").write_bytes(os.urandom(size))
            rows.append([f"j{number}", "file", "binary", folder / f"junk{size}"])
        with open(folder / "nvs.csv", "w", newline="") as file:
            csv.writer(file).writerows(rows)
        image = folder / "nvs.bin"
        image.unlink(missing_ok=True)
        done = subprocess.run([sys.executable, NVS_TOOL, "generate", folder / "nvs.csv", image, hex(NVS_SIZE)],
                              capture_output=True)  # fmt: skip
        return image.read_bytes() if done.returncode == 0 and image.exists() else None

    junk: list[int] = []
    image = generate(junk)
    assert image, "settings do not fit in the flash"
    for size in (3900, 1000, 200, 32) if full else ():
        while bigger := generate([*junk, size]):
            image = bigger
            junk.append(size)
    return image


def make_flash(folder: Path, flash: Path, state: str) -> None:
    subprocess.run(["esptool", "--chip", "esp32s3", "merge-bin", "--pad-to-size", "16MB", "-o", flash, "@flash_args"],
                   cwd=BUILD, check=True, stdout=subprocess.DEVNULL)  # fmt: skip
    with open(flash, "r+b") as file:
        if state != "empty":
            file.seek(NVS_OFFSET)
            file.write(make_nvs(folder, folder / "settings.json", state == "full"))
    if (folder / "stranger-signing.pem").exists():
        subprocess.run(["espsecure", "sign-data", "--version", "2", "--keyfile", folder / "stranger-signing.pem",
                        "--output", folder / "stranger.bin", BUILD / "chlorophyll-unsigned.bin"],
                       check=True, stdout=subprocess.DEVNULL)  # fmt: skip


def main() -> None:
    """Flash: normal, full, empty (a new TCU), or kept from the last time, as after a 12 V cut."""
    folder, state = Path(sys.argv[1]), sys.argv[2]
    flash = folder / "flash.bin"
    if state != "kept":
        make_flash(folder, flash, state)
    after_restart = [] if state in ("empty", "kept") else ["-no-reboot"]
    threading.Thread(target=serve_time, daemon=True).start()
    threading.Thread(target=serve_releases, args=(folder / "release",), daemon=True).start()
    subprocess.run(["qemu-system-xtensa", "-M", "esp32s3", "-nographic", *after_restart, "-serial", "mon:stdio",
                    "-serial", "tcp:0.0.0.0:8081,server=on,wait=off",
                    "-nic", "user,model=open_eth,hostfwd=tcp::8080-:80", "-drive", f"file={flash},if=mtd,format=raw"],
                   stdin=subprocess.DEVNULL)  # fmt: skip


if __name__ == "__main__":
    main()
