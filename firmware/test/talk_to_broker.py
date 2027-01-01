#!/usr/bin/env python3
"""The firmware, in the emulator, talks to a real Mosquitto over TLS.

Run it on the computer, after test/build_for_emulator.sh. Needs Podman or Docker, and openssl. It checks what the
simulation has to believe: that a command is in flash before the broker is told so, that it waits in the broker
otherwise, and that the TCU says goodbye. There is no car in the emulator, so its commands get no answer from it.
"""

import contextlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import traceback
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta, timezone
from pathlib import Path

FIRMWARE = Path(__file__).parents[1]
BROKER = "docker.io/library/eclipse-mosquitto:2@sha256:339bc867f81aff6a22c106563858b2b52612b38e4aa783d8a8e018202168d984"  # 2.1.4
IDF = "docker.io/" + re.search(r"espressif/idf:\S+", (FIRMWARE / "../.github/workflows/firmware.yml").read_text())[0]
ENGINE = shutil.which("podman") or shutil.which("docker")
USER = ["--userns=keep-id"] if ENGINE.endswith("podman") else ["--user", f"{os.getuid()}:{os.getgid()}"]
ADDRESS = "10.0.2.2"  # of the broker, seen from the emulator
CAR = "test-car"

BROKER_CONFIG = """
listener 8883
cafile /test/ca.pem
certfile /test/broker.pem
keyfile /test/broker.key
listener 1883 127.0.0.1
allow_anonymous true
log_type all
"""


def make_certificates(folder: Path) -> None:
    def openssl(*arguments: str) -> None:
        subprocess.run(["openssl", *arguments], cwd=folder, check=True, capture_output=True)

    for name in ("ca", "stranger"):
        openssl("req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes", "-days", "2",
                "-subj", f"/CN={name}", "-keyout", f"{name}.key", "-out", f"{name}.pem")  # fmt: skip
    openssl("req", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes", "-subj", f"/CN={ADDRESS}",
            "-keyout", "broker.key", "-out", "broker.csr")  # fmt: skip
    (folder / "san").write_text(f"subjectAltName=IP:{ADDRESS},DNS:{ADDRESS},IP:10.9.9.9,DNS:10.9.9.9\n")
    openssl("x509", "-req", "-in", "broker.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-days", "2",
            "-extfile", "san", "-out", "broker.pem")  # fmt: skip


class EmulatorCrashed(Exception):
    """QEMU itself stopped, as it sometimes does when the firmware writes to its flash. The firmware is not the cause."""


class PortTaken(Exception):
    """Two containers that started together got the same free port."""


class World:
    """A broker, and a TCU that starts."""

    def __init__(self, folder: Path, ca: str = "ca.pem", flash: str = "normal", more: dict | None = None):
        self.name = f"chlorophyll-test-{folder.name}"
        (folder / "mosquitto.conf").write_text(BROKER_CONFIG)
        self.folder, self.mount = folder, ["--security-opt", "label=disable", "-v", f"{folder}:/test"]
        settings = {"car_id": CAR, "access_password": "of the page", "wifi": [{"ssid": "none"}], "broker_host": ADDRESS, "time_server": ADDRESS,
                    "broker_ca": (folder / ca).read_text(), **(more or {})}  # fmt: skip
        (folder / "settings.json").write_text(json.dumps(settings))
        for attempt in range(3):
            try:
                self.start_broker()
                break
            except PortTaken:
                print("port taken, another try", flush=True)
                self.stop("broker")
                if attempt == 2:
                    raise
        self.start_tcu(flash)

    def start_broker(self) -> None:
        self.broker = self.start("broker", [*self.mount, *USER, "-p", "127.0.0.1::8080", "-p", "127.0.0.1::8081",
                                            "-p", "127.0.0.1::8883", "--sysctl", "net.ipv4.ip_unprivileged_port_start=0", BROKER,
                                            "mosquitto", "-c", "/test/mosquitto.conf"])  # fmt: skip
        self.wait_for(self.broker, "running", 20)

    def start_tcu(self, flash: str) -> None:
        self.tcu = self.start("tcu", [*self.mount, *USER, "-e", "HOME=/tmp", "--network", f"container:{self.name}-broker",
                                      "-v", f"{FIRMWARE.parent.resolve()}:/chlorophyll", IDF, "python",
                                      "/chlorophyll/firmware/test/emulator_with_network.py", "/test", flash])  # fmt: skip

    def start(self, name: str, arguments: list[str]) -> Path:
        log = Path(tempfile.mkstemp(prefix=f"chlorophyll-{name}-")[1])
        command = [ENGINE, "run", "--rm", "--name", f"{self.name}-{name}", *arguments]
        subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log.open("w"), stderr=subprocess.STDOUT)
        return log

    def published(self, port: int) -> str:
        """Where a port of the emulator is, on this computer."""
        done = subprocess.run([ENGINE, "port", f"{self.name}-broker", str(port)], capture_output=True, text=True, check=True)
        return done.stdout.split()[0]

    def stop(self, *names: str) -> None:
        for name in names or ("tcu", "opencarwings", "broker"):
            subprocess.run([ENGINE, "rm", "-f", "-t", "1", f"{self.name}-{name}"], capture_output=True)

    def wait_for(self, log: Path, text: str, seconds: float, count: int = 1) -> str:
        end = time.monotonic() + seconds
        while (content := log.read_text(errors="replace")).count(text) < count:
            if "Address already in use" in content:
                raise PortTaken(content)
            if time.monotonic() > end:
                raise AssertionError(f"not seen: {text!r}\n{content[-3000:]}")
            time.sleep(0.2)
        return content

    def publish(self, message: str) -> None:
        self.client("mosquitto_pub", "-q", "1", "-t", f"chlorophyll/{CAR}/cmd", "-m", message)

    def client(self, *command: str) -> str:
        done = subprocess.run([ENGINE, "exec", f"{self.name}-broker", *command], capture_output=True, text=True)
        return done.stdout

    def retained(self, topic: str) -> dict:
        return json.loads(self.client("mosquitto_sub", "-t", f"chlorophyll/{CAR}/{topic}", "-C", "1", "-W", "3") or "{}")

    def listen(self) -> Path:
        log = Path(tempfile.mkstemp(prefix="chlorophyll-results-")[1])
        command = [ENGINE, "exec", f"{self.name}-broker", "mosquitto_sub", "-q", "1", "-t", f"chlorophyll/{CAR}/result"]
        subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log.open("w"), stderr=subprocess.STDOUT)
        return log


@contextlib.contextmanager
def world(folder: Path, **options):
    made = World(folder, **options)
    try:
        yield made
    except Exception as error:
        if "qemu-system-xtensa: Bad ram pointer" in made.tcu.read_text(errors="replace"):
            raise EmulatorCrashed from error
        raise
    finally:
        made.stop()


def command(**fields) -> str:
    expires = datetime.now(timezone.utc) + timedelta(hours=1)
    return json.dumps({"expires_at": expires.strftime("%Y-%m-%dT%H:%M:%SZ"), **fields})


def a_command_from_end_to_end(folder: Path) -> None:
    with world(folder) as w:
        w.wait_for(w.tcu, "mqtt: connected", 60)
        results = w.listen()
        w.wait_for(w.broker, f"chlorophyll/{CAR}/result", 10)
        assert w.retained("link")["status"] == "online"

        w.publish(command(action="climate_on", id="first"))
        w.publish("not a command")
        w.publish("x" * 5000)
        seen = w.wait_for(results, '"status"', 45, count=5)
        answers = [json.loads(line) for line in seen.splitlines()]
        statuses = [(a.get("id"), a["status"], a.get("reason")) for a in answers]
        assert statuses[0] == ("first", "received", None), statuses
        end = ("first", "failed", "no_answer")
        assert ("first", "sent", None) in statuses and statuses[-1] == end, statuses
        assert [s[2] for s in statuses].count("bad_message") == 2, statuses
        age = datetime.now(timezone.utc) - datetime.fromisoformat(answers[-1]["at"])
        assert abs(age) < timedelta(minutes=1), f"clock: {age}"

        broker = w.wait_for(w.broker, f"Received DISCONNECT from chlorophyll-{CAR}", 60)
        assert broker.count(f"Received PUBACK from chlorophyll-{CAR}") == 3, broker[-3000:]
        link = w.retained("link")
        assert link["status"] == "sleeping" and "next_check_in" in link, link


def a_command_that_cannot_be_stored(folder: Path) -> None:
    with world(folder, flash="full") as w:
        w.wait_for(w.tcu, "mqtt: connected", 90)
        w.publish(command(action="climate_on", id="lost"))
        w.wait_for(w.tcu, "queue not saved", 10)
        sent = f"Sending PUBLISH to chlorophyll-{CAR} (d1, q1, r0"
        broker = w.wait_for(w.broker, sent, 30)  # again, after a reconnection
        assert f"Received PUBACK from chlorophyll-{CAR}" not in broker, broker[-3000:]


def a_broker_with_another_certificate(folder: Path) -> None:
    with world(folder, ca="stranger.pem") as w:
        w.wait_for(w.tcu, "Error transport connect", 60)
        assert f"as chlorophyll-{CAR}" not in w.broker.read_text()
        assert "mqtt: connected" not in w.tcu.read_text(errors="replace")


def passes(scenario, attempts: int = 3) -> bool:
    with tempfile.TemporaryDirectory(prefix="chlorophyll-") as name:
        make_certificates(Path(name))
        os.chmod(name, 0o755)
        try:
            scenario(Path(name))
            print(f"{scenario.__name__}: ok", flush=True)
            return True
        except EmulatorCrashed:
            print(f"{scenario.__name__}: the emulator itself crashed", flush=True)
            if attempts == 1:
                return False
        except Exception:  # one scenario must not hide the others
            print(f"{scenario.__name__}: FAILED\n{traceback.format_exc()}", flush=True)
            return False
    return passes(scenario, attempts - 1)


def run(*scenarios) -> None:
    with ThreadPoolExecutor() as pool:  # each one has its own broker and its own TCU
        sys.exit(not all(list(pool.map(passes, scenarios))))


if __name__ == "__main__":
    run(a_command_from_end_to_end, a_command_that_cannot_be_stored, a_broker_with_another_certificate)
