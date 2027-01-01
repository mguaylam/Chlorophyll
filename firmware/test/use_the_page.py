#!/usr/bin/env python3
"""The configuration page of the firmware, in the emulator: settings, then updates.

Run it on the computer, after test/build_for_emulator.sh, like talk_to_broker.py. The emulator has no radio: the
access point itself, and the rule that only its phones reach the page, are not tested.
"""

import http.client
import json
import subprocess
import time
from pathlib import Path

from talk_to_broker import ADDRESS, CAR, ENGINE, FIRMWARE, World, run, world

BUILD = FIRMWARE / "build" / "emulator"
MARK = {"X-Chlorophyll": "1"}
SECRET, ACCESS = "a secret one", "another secret"


class Page:
    def __init__(self, tcu: World):
        self.address = tcu.published(8080)

    def ask(self, method: str, path: str, body: bytes | str | None = None, headers: dict = MARK) -> tuple[int, str]:
        connection = http.client.HTTPConnection(self.address, timeout=20)
        try:
            connection.request(method, path, body, headers)
            answer = connection.getresponse()
            return answer.status, answer.read().decode()
        finally:
            connection.close()

    def error(self, *request, **options) -> str:
        status, answer = self.ask(*request, **options)
        assert status >= 400, (request[:2], status, answer)
        return json.loads(answer)["error"]

    def wait(self, seconds: float, **expected) -> dict:
        end, status = time.monotonic() + seconds, {}
        while time.monotonic() < end:
            try:
                status = json.loads(self.ask("GET", "/status")[1])
                if all(status[name] == value for name, value in expected.items()):
                    return status
            except (OSError, http.client.HTTPException):
                pass
            time.sleep(0.3)
        raise AssertionError(f"not seen: {expected}, last: {status}")


def a_new_tcu_gets_its_settings(folder: Path) -> None:
    with world(folder, flash="empty") as w:
        page = Page(w)
        status = page.wait(40, configured=False)
        assert status["battery_mv"] == 12600 and not status["connected"], status
        code, text = page.ask("GET", "/")
        assert code == 200 and "<h1>Chlorophyll</h1>" in text and text.rstrip().endswith("</html>"), (code, text[-200:])

        settings = {"car_id": CAR, "access_password": ACCESS, "wifi": [{"ssid": "none", "password": SECRET}], "broker_host": ADDRESS,
                    "time_server": ADDRESS, "broker_ca": (folder / "ca.pem").read_text()}  # fmt: skip
        good = json.dumps(settings)
        w.wait_for(w.tcu, "access point open, without password", 1)
        without = json.dumps({name: value for name, value in settings.items() if name != "access_password"})
        assert page.error("POST", "/settings", without) == "access_password"
        assert page.error("POST", "/settings", good, headers={}) == "wrong_page"
        assert page.error("POST", "/settings", good, headers={**MARK, "Host": "evil.example"}) == "wrong_host"
        assert page.error("GET", "/settings", headers={"Host": "evil.example"}) == "wrong_host"
        assert page.error("POST", "/settings", "{") == "json"
        assert page.error("POST", "/settings", json.dumps({**settings, "car_id": "a/#"})) == "car_id"
        assert page.error("POST", "/settings", "x" * 30000) == "too_long"
        assert page.error("POST", "/firmware", b"x") in ("not_a_firmware", "wrong_signature")
        assert page.ask("POST", "/settings", good)[0] == 200

        page.wait(40, configured=True, connected=True)  # it opened again by itself after the restart
        text = page.ask("GET", "/settings")[1]
        assert SECRET not in text and ACCESS not in text and json.loads(text)["wifi"] == [{"ssid": "none", "password_set": True}], text
        assert page.ask("POST", "/settings", json.dumps({"time_server": "10.0.2.3"}))[0] == 200
        w.wait_for(w.tcu, "mqtt: connected", 40, count=2)
        now = json.loads(page.ask("GET", "/settings")[1])
        assert now["time_server"] == "10.0.2.3" and now["wifi"][0]["password_set"] and now["broker_host"] == ADDRESS, now


def a_firmware_update(folder: Path) -> None:
    subprocess.run(["openssl", "genrsa", "-out", folder / "stranger-signing.pem", "3072"], check=True, capture_output=True)
    with world(folder, flash="empty") as w:
        page = Page(w)
        assert not page.wait(40, configured=False)["on_trial"]
        good = (BUILD / "chlorophyll.bin").read_bytes()
        damaged = bytearray(good)
        damaged[len(good) // 2] ^= 1
        unsigned = (BUILD / "chlorophyll-unsigned.bin").read_bytes()
        # In this order: a good signature left in the slot by an earlier attempt would make the unsigned one good.
        for refused in (unsigned, (folder / "stranger.bin").read_bytes(), bytes(damaged)):
            assert page.error("POST", "/firmware", refused) == "wrong_signature"
        assert page.error("POST", "/firmware", b"\0" * 100000) == "not_a_firmware"
        first_slot, second_slot = "partition at offset 0x20000", "partition at offset 0x420000"
        assert second_slot not in w.wait_for(w.tcu, first_slot, 1)

        # The 12 V is cut before anyone reached the new firmware: the previous one comes back.
        assert page.ask("POST", "/firmware", good)[0] == 200
        w.wait_for(w.tcu, second_slot, 20)
        w.wait_for(w.tcu, "main: free memory", 20, count=2)
        w.stop("tcu")
        w.start_tcu("kept")
        assert second_slot not in w.wait_for(w.tcu, "main: free memory", 30)

        # Reached by the page, it is kept, even after a cut.
        page.wait(20, on_trial=False)
        assert page.ask("POST", "/firmware", good)[0] == 200
        w.wait_for(w.tcu, second_slot, 20)
        page.wait(20, on_trial=True)
        assert page.error("POST", "/firmware", good) == "on_trial"
        page.wait(45, on_trial=False)
        w.stop("tcu")
        w.start_tcu("kept")
        assert first_slot not in w.wait_for(w.tcu, "main: free memory", 30)


if __name__ == "__main__":
    run(a_new_tcu_gets_its_settings, a_firmware_update)
