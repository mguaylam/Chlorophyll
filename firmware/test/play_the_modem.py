#!/usr/bin/env python3
"""Plays the cellular modem: its AT commands, its PPP connection to a broker, and its doorbell.

Run it on the computer, after test/build_for_emulator.sh, like talk_to_broker.py. In the emulator, a serial port leads to this
script. The answers follow the manuals of the EG916Q-GL, not a recording of a real one: there is none yet.
"""

import contextlib
import json
import re
import select
import socket
import struct
import threading
import time
import traceback
from pathlib import Path

from talk_to_broker import ADDRESS, CAR, World, command, run, world
from unit_network import (ACK, ACKED, ECHO, ECHOED, FIN, IPCP, IPV4, LCP, NAK, PSH, REJECT, REQUEST, RST, SYN, TERMINATE,
                          TERMINATED, Line, Ppp, _sum)  # fmt: skip

BROKER = "10.9.9.9"  # only reachable through the modem
OWN, GIVEN, NAME_SERVER = (socket.inet_aton(text) for text in ("10.64.0.1", "10.64.0.2", "10.64.0.3"))


class Connection:
    """One TCP connection of the TCU, continued by a real one from this computer."""

    def __init__(self, carrier: "Carrier", port: int, to: bytes, to_port: int, first: int):
        self.carrier, self.port, self.to, self.to_port = carrier, port, to, to_port
        self.expected, self.sent, self.acknowledged = first + 1, 1001, 1001
        self.window, self.waiting, self.progress = 0, b"", time.monotonic()
        self.socket = socket.create_connection(carrier.broker, 5)
        self.segment(SYN | ACKED, options=struct.pack("!BBH", 2, 4, 1400), at=1000)

    def segment(self, flags: int, data: bytes = b"", options: bytes = b"", at: int | None = None) -> None:
        at = self.sent if at is None else at
        head = struct.pack("!HHIIBBHHH", self.to_port, self.port, at, self.expected, (5 + len(options) // 4) << 4,
                           flags, 8192, 0, 0) + options  # fmt: skip
        pseudo = self.to + GIVEN + struct.pack("!HH", 6, len(head) + len(data))
        self.carrier.send_from(self.to, 6, head[:16] + struct.pack("!H", _sum(pseudo + head + data)) + head[18:] + data)

    def on_segment(self, segment: bytes) -> bool:
        at, acknowledged = struct.unpack("!II", segment[4:12])
        flags, self.window = segment[13], struct.unpack("!H", segment[14:16])[0]
        if flags & RST:
            return False
        if acknowledged > self.acknowledged:
            self.waiting = self.waiting[acknowledged - self.acknowledged :]
            self.acknowledged, self.progress = acknowledged, time.monotonic()
        data = segment[(segment[12] >> 4) * 4 :]
        if at == self.expected and data:
            self.socket.sendall(data)
            self.expected += len(data)
        if at + len(data) == self.expected and flags & FIN:
            self.expected += 1
            self.segment(ACKED | FIN)
            return False
        if data:
            self.segment(ACKED)
        return True

    def pump(self) -> bool:
        if len(self.waiting) < 8000 and select.select([self.socket], [], [], 0)[0]:
            data = self.socket.recv(4096)
            if not data:
                self.segment(ACKED | FIN)
                return False
            self.waiting += data
        if self.sent > self.acknowledged and time.monotonic() - self.progress > 2:
            self.sent, self.progress = self.acknowledged, time.monotonic()  # lost on the way
        while (start := self.sent - self.acknowledged) < len(self.waiting):
            piece = self.waiting[start:][:1000]
            if start + len(piece) > self.window:
                break
            self.segment(ACKED | PSH, piece)
            self.sent += len(piece)
            self.progress = time.monotonic()
        return True


class Carrier(Ppp):
    """The other end of the PPP connection: gives an address, the time, and the way to the broker."""

    def __init__(self, line: Line, broker: tuple[str, int]):  # not the one of Ppp: here, the TCU asks
        self.line, self.broker, self.own, self.peer = line, broker, OWN, GIVEN
        self.identifier, self.ended, self.agreed = 0, False, set()
        self.connections: dict[int, Connection] = {}
        self._control(LCP, REQUEST, self._next(), b"")

    def _on_packet(self, protocol: int, data: bytes) -> None:
        if protocol == IPV4:
            return self.on_ip(data)
        if protocol not in (LCP, IPCP):
            return None
        code, identifier, size = struct.unpack("!BBH", data[:4])
        data, options = data[4:size], []
        while code == REQUEST and len(data) >= 2:
            options.append(data[: data[1]])
            data = data[data[1] :]
        if code == REQUEST and protocol == LCP:
            if refused := [option for option in options if option[0] in (7, 8)]:
                return self._control(LCP, REJECT, identifier, b"".join(refused))
            self._control(LCP, ACK, identifier, b"".join(options))
        elif code == REQUEST:
            right = {3: GIVEN, 0x81: NAME_SERVER, 0x83: NAME_SERVER}
            if unknown := [option for option in options if option[0] not in right]:
                return self._control(IPCP, REJECT, identifier, b"".join(unknown))
            wrong = [bytes([o[0], 6]) + right[o[0]] for o in options if o[2:] != right[o[0]]]
            self._control(IPCP, NAK if wrong else ACK, identifier, b"".join(wrong or options))
            if not wrong:
                self._control(IPCP, REQUEST, self._next(), b"\x03\x06" + OWN)
        elif code == ECHO:
            self._control(LCP, ECHOED, identifier, b"\0" * 4)
        elif code == TERMINATE:
            self._control(LCP, TERMINATED, identifier, b"")
            self.ended = True
        return None

    def send_from(self, source: bytes, protocol: int, data: bytes) -> None:
        head = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(data), self._next(), 0, 64, protocol, 0, source, GIVEN)
        self.send(IPV4, head[:10] + struct.pack("!H", _sum(head)) + head[12:] + data)

    def on_ip(self, packet: bytes) -> None:
        size = (packet[0] & 15) * 4
        to, data = packet[16:20], packet[size : struct.unpack("!H", packet[2:4])[0]]
        port, to_port = struct.unpack("!HH", data[:4])
        if packet[9] == 17 and to_port == 123:
            now = time.time() + 2208988800  # NTP counts from 1900
            stamp = struct.pack("!II", int(now), int(now % 1 * 2**32))
            answer = struct.pack("!BBbb12x", 0x24, 1, 0, -20) + stamp + data[8:][40:48] + stamp + stamp
            self.send_from(to, 17, struct.pack("!HHHH", 123, port, 8 + len(answer), 0) + answer)
        if packet[9] != 6 or socket.inet_ntoa(to) != BROKER:
            return
        if data[13] & SYN:
            self.connections[port] = Connection(self, port, to, to_port, struct.unpack("!I", data[4:8])[0])
        elif port in self.connections and not self.connections[port].on_segment(data):
            del self.connections[port]

    def poll(self) -> None:
        super().poll()
        self.connections = {port: one for port, one in self.connections.items() if one.pump()}


class Modem:
    def __init__(self, w: World, registered: bool = True):
        self.world, self.registered = w, registered
        self.commands: list[str] = []
        self.files: dict[str, bytes] = {}
        self.calls, self.drop, self.stopped, self.failure = 0, False, False, ""
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def _run(self) -> None:
        try:
            self.line = Line(self.world.published(8081))
            self.line.socket.settimeout(0.02)
            while not self.stopped:
                self.line.more()
                while b"\r" in self.line.received and not self.stopped:
                    text, _, self.line.received = self.line.received.partition(b"\r")
                    self.on_command(text.decode("latin-1").strip("\n"))
        except (AssertionError, OSError) as error:
            self.failure = "" if self.stopped else repr(error)
        except Exception:
            self.failure = traceback.format_exc()

    def say(self, *lines: str) -> None:
        self.line.socket.sendall("".join(f"\r\n{line}\r\n" for line in lines).encode())

    def on_command(self, text: str) -> None:
        self.commands.append(text)
        if text == "ATD*99#":
            return self.call()
        if text.startswith("AT+QFUPL="):
            name, size = re.fullmatch(r'AT\+QFUPL="(.+)",(\d+),\d+', text).groups()
            self.say("CONNECT")
            while len(self.line.received) < int(size):
                self.line.more()
            self.files[name], self.line.received = self.line.received[: int(size)], self.line.received[int(size) :]
            return self.say(f"+QFUPL: {size},1a2b", "OK")
        before = {"AT+CPIN?": "+CPIN: READY", "AT+CGMR": "EG916QGLAAR01A01M08",
                  "AT+CEREG?": f"+CEREG: 0,{1 if self.registered else 2}"}  # fmt: skip
        after = {"AT+QMTOPEN=": "+QMTOPEN: 0,0", "AT+QMTCONN=": "+QMTCONN: 0,0,0", "AT+QMTSUB=": "+QMTSUB: 0,1,0,1",
                 "AT+QPOWD": "POWERED DOWN"}  # fmt: skip
        if text.startswith("AT+QMTCLOSE"):
            return self.say("ERROR")
        first = [before[text]] if text in before else []
        return self.say(*first, "OK", *[line for start, line in after.items() if text.startswith(start)])

    def call(self) -> None:
        self.calls += 1
        self.say("CONNECT 150000000")
        host, port = self.world.published(8883).split(":")
        carrier = Carrier(self.line, (host, int(port)))
        while not (carrier.ended or self.drop or self.stopped):
            carrier.poll()
        self.drop = False
        self.say("NO CARRIER")


@contextlib.contextmanager
def modem_in(w: World, **options):
    modem = Modem(w, **options)
    try:
        yield modem
    except Exception as error:
        raise AssertionError(f"modem: {modem.failure or 'no failure'}, last heard {modem.commands[-12:]}") from error
    finally:
        modem.stopped = True
        modem.thread.join(5)


def cellular(**more) -> dict:
    return {"cellular": True, "apn": "internet", "broker_user": "car", "doorbell_user": "bell", "doorbell_password": "silver-bell-42", **more}


def a_command_over_cellular(folder: Path) -> None:
    with world(folder, more=cellular(wifi=[], broker_host=BROKER, time_server=BROKER)) as w, modem_in(w) as modem:
        w.wait_for(w.tcu, "mqtt: connected", 60)
        assert "through cellular" in w.tcu.read_text(errors="replace")
        modem.drop = True  # the connection of the carrier, not only the one to the broker
        w.wait_for(w.tcu, "mqtt: connected", 60, count=2)
        assert modem.calls == 2, modem.calls

        results = w.listen()
        w.wait_for(w.broker, f"chlorophyll/{CAR}/result", 10)
        w.publish(command(action="climate_on", id="far"))
        seen = w.wait_for(results, '"no_answer"', 45)
        assert [json.loads(line)["status"] for line in seen.splitlines()][0] == "received", seen

        w.wait_for(w.broker, f"Received DISCONNECT from chlorophyll-{CAR}", 60)
        w.wait_for(w.tcu, "doorbell ready", 30)
        w.wait_for(w.tcu, "sleep: modem on", 10)
        assert w.retained("link")["status"] == "sleeping"
        assert list(modem.files.values()) == [(folder / "ca.pem").read_bytes()], modem.files
        assert f'AT+QMTOPEN=0,"{BROKER}",8883' in modem.commands
        assert f'AT+QMTSUB=0,1,"chlorophyll/{CAR}/cmd",1' in modem.commands
        assert "silver-bell-42" not in w.tcu.read_text(errors="replace")


def no_network_then_wifi(folder: Path) -> None:
    with world(folder, more=cellular()) as w, modem_in(w, registered=False) as modem:
        w.wait_for(w.tcu, "mqtt: connected", 90)  # at ADDRESS, next to the emulator
        assert "through Wi-Fi" in w.tcu.read_text(errors="replace")
        assert modem.calls == 0 and ADDRESS in (folder / "settings.json").read_text()
        w.wait_for(w.tcu, "sleep: modem off", 120)
        assert modem.commands[-1] == "AT+QPOWD=1", modem.commands[-3:]


if __name__ == "__main__":
    run(a_command_over_cellular, no_network_then_wifi)
