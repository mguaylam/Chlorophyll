"""The network side of a navigation unit, as small as possible: PPP over a serial line, DNS, TCP and HTTP/1.1.

Only good for a test. The line loses nothing, so a lost packet is sent again after a second and that is all."""

import random
import socket
import struct
import time

LCP, IPCP, IPV4 = 0xC021, 0x8021, 0x0021
REQUEST, ACK, NAK, REJECT, TERMINATE, TERMINATED, ECHO, ECHOED = 1, 2, 3, 4, 5, 6, 9, 10
FIN, SYN, RST, PSH, ACKED = 1, 2, 4, 8, 16


def _fcs(data: bytes) -> int:
    value = 0xFFFF
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = value >> 1 ^ (0x8408 if value & 1 else 0)
    return value ^ 0xFFFF


def _sum(data: bytes) -> int:
    data += b"\0" * (len(data) % 2)
    total = sum(struct.unpack(f"!{len(data) // 2}H", data))
    while total >> 16:
        total = (total & 0xFFFF) + (total >> 16)
    return total ^ 0xFFFF


class Line:
    """The serial port of the unit, here a socket of the emulator."""

    def __init__(self, address: str):
        host, port = address.rsplit(":", 1)
        end = time.monotonic() + 30
        while True:
            try:
                self.socket = socket.create_connection((host, int(port)), 5)
                self.socket.settimeout(0.05)
                # The container engine accepts before the emulator listens, then closes.
                if self._read() is not None:
                    break
            except OSError:
                pass
            assert time.monotonic() < end, "no serial port"
            time.sleep(0.3)
        self.received = b""

    def _read(self) -> bytes | None:
        try:
            return self.socket.recv(4096) or None
        except TimeoutError:
            return b""

    def more(self) -> None:
        data = self._read()
        assert data is not None, "serial port closed"
        self.received += data

    def command(self, text: str, *ends: str, seconds: float = 5) -> str:
        """Sends an AT command, gives back what comes before one of these ends."""
        ends = ends or ("OK\r\n", "ERROR\r\n")
        self.received = b""
        self.socket.sendall(text.encode() + b"\r")
        return self.until(*ends, seconds=seconds)

    def until(self, *ends: str, seconds: float = 5) -> str:
        end_time = time.monotonic() + seconds
        while time.monotonic() < end_time:
            for end in ends:
                place = self.received.find(end.encode())
                if place >= 0:
                    place += len(end)
                    text, self.received = self.received[:place], self.received[place:]
                    return text.decode("latin-1")
            self.more()
        raise AssertionError(f"none of {ends} in {self.received!r}")


class Ppp:
    def __init__(self, line: Line):
        self.line, self.own, self.peer, self.dns = line, b"\0" * 4, b"\0" * 4, b"\0" * 4
        self.packets: list[bytes] = []
        self.agreed: set[tuple[int, str]] = set()
        self.ended = False
        self.identifier = 0
        self._negotiate(LCP, lambda: b"")
        self._negotiate(IPCP, lambda: b"\x03\x06" + self.own + b"\x81\x06" + self.dns)

    def _negotiate(self, protocol: int, options) -> None:
        end, again = time.monotonic() + 15, 0.0
        while not {(protocol, "ours"), (protocol, "theirs")} <= self.agreed:
            assert time.monotonic() < end, f"PPP: {protocol:04x} not agreed"
            if (protocol, "ours") not in self.agreed and (time.monotonic() > again or self.changed):
                self._control(protocol, REQUEST, self._next(), options())
                again, self.changed = time.monotonic() + 1, False
            self.poll()

    changed = False

    def _next(self) -> int:
        self.identifier = self.identifier % 255 + 1
        return self.identifier

    def _control(self, protocol: int, code: int, identifier: int, data: bytes) -> None:
        self.send(protocol, struct.pack("!BBH", code, identifier, len(data) + 4) + data)

    def send(self, protocol: int, data: bytes) -> None:
        frame = b"\xff\x03" + struct.pack("!H", protocol) + data
        frame += struct.pack("<H", _fcs(frame))
        escaped = b"".join(bytes([0x7D, b ^ 0x20]) if b < 0x20 or b in (0x7D, 0x7E) else bytes([b]) for b in frame)
        self.line.socket.sendall(b"\x7e" + escaped + b"\x7e")

    def poll(self) -> None:
        self.line.more()
        *frames, self.line.received = self.line.received.split(b"\x7e")
        for frame in frames:
            if b"NO CARRIER" in frame:
                self.ended = True
            parts = frame.split(b"\x7d")
            plain = parts[0] + b"".join(bytes([part[0] ^ 0x20]) + part[1:] for part in parts[1:] if part)
            if len(plain) < 6 or _fcs(plain[:-2]) != struct.unpack("<H", plain[-2:])[0]:
                continue
            plain = plain[:-2].removeprefix(b"\xff\x03")
            self._on_packet(struct.unpack("!H", plain[:2])[0], plain[2:])
        if b"NO CARRIER" in self.line.received:
            self.ended = True

    def _on_packet(self, protocol: int, data: bytes) -> None:
        if protocol == IPV4:
            self.packets.append(data)
            return
        if protocol not in (LCP, IPCP):
            return
        code, identifier, size = struct.unpack("!BBH", data[:4])
        data = data[4:size]
        options, rest = [], data
        while code in (REQUEST, NAK, REJECT) and len(rest) >= 2:
            options.append(rest[: rest[1]])
            rest = rest[rest[1] :]
        if code == REQUEST:
            # Compressed headers are not for us.
            refused = [option for option in options if protocol == LCP and option[0] in (7, 8)]
            if refused:
                return self._control(protocol, REJECT, identifier, b"".join(refused))
            self.peer = next((option[2:] for option in options if protocol == IPCP and option[0] == 3), self.peer)
            self.agreed.add((protocol, "theirs"))
            self._control(protocol, ACK, identifier, data)
        elif code == ACK:
            self.agreed.add((protocol, "ours"))
        elif code == NAK and protocol == IPCP:
            self.own = next((option[2:] for option in options if option[0] == 3), self.own)
            self.dns = next((option[2:] for option in options if option[0] == 0x81), self.dns)
            self.changed = True
        elif code == ECHO:
            self._control(protocol, ECHOED, identifier, b"\0" * 4)
        elif code == TERMINATE:
            self._control(protocol, TERMINATED, identifier, b"")

    def hang_up(self) -> None:
        self._control(LCP, TERMINATE, self._next(), b"")
        end = time.monotonic() + 10
        while not self.ended:
            assert time.monotonic() < end, "PPP: still connected"
            self.poll()

    def send_ip(self, protocol: int, to: bytes, data: bytes) -> None:
        head = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(data), self._next(), 0, 64, protocol, 0, self.own, to)
        self.send(IPV4, head[:10] + struct.pack("!H", _sum(head)) + head[12:] + data)

    def take(self, protocol: int, port: int) -> bytes | None:
        """The next packet for this port, without its IP header."""
        for packet in self.packets:
            size = (packet[0] & 15) * 4
            if packet[9] == protocol and struct.unpack("!H", packet[size + 2 : size + 4])[0] == port:
                self.packets.remove(packet)
                return packet[size : struct.unpack("!H", packet[2:4])[0]]
        return None

    def resolve(self, name: str) -> str:
        port = random.randrange(20000, 60000)
        question = b"".join(bytes([len(part)]) + part.encode() for part in name.split(".")) + b"\0\0\1\0\1"
        query = b"\x12\x34\1\0\0\1\0\0\0\0\0\0" + question
        end, again = time.monotonic() + 10, 0.0
        while time.monotonic() < end:
            if time.monotonic() > again:
                self.send_ip(17, self.dns, struct.pack("!HHHH", port, 53, 8 + len(query), 0) + query)
                again = time.monotonic() + 1
            self.poll()
            if answer := self.take(17, port):
                return socket.inet_ntoa(answer[-4:])
        raise AssertionError(f"no address for {name}")


class Tcp:
    def __init__(self, ppp: Ppp, to: str, port: int = 80):
        self.ppp, self.to, self.port = ppp, socket.inet_aton(to), port
        self.own_port = random.randrange(20000, 60000)
        self.sent = self.acknowledged = random.randrange(1 << 30)
        self.expected, self.window, self.received, self.state = 0, 0, b"", "opening"
        end, again = time.monotonic() + 5, 0.0
        while self.state == "opening":
            if time.monotonic() > again:
                self._segment(SYN, options=struct.pack("!BBH", 2, 4, 1400))
                again = time.monotonic() + 1
            self.poll()
            if time.monotonic() > end:
                self.state = "refused"

    def _segment(self, flags: int, data: bytes = b"", options: bytes = b"", at: int | None = None) -> None:
        at = self.sent if at is None else at
        head = struct.pack("!HHIIBBHHH", self.own_port, self.port, at, self.expected, (5 + len(options) // 4) << 4,
                           flags, 8192, 0, 0) + options  # fmt: skip
        pseudo = self.ppp.own + self.to + struct.pack("!HH", 6, len(head) + len(data))
        self.ppp.send_ip(6, self.to, head[:16] + struct.pack("!H", _sum(pseudo + head + data)) + head[18:] + data)

    def poll(self) -> None:
        self.ppp.poll()
        while segment := self.ppp.take(6, self.own_port):
            at, acknowledged = struct.unpack("!II", segment[4:12])
            flags, self.window = segment[13], struct.unpack("!H", segment[14:16])[0]
            data = segment[(segment[12] >> 4) * 4 :]
            if flags & RST:
                self.state = "refused" if self.state == "opening" else "broken"
                return
            if self.state == "opening" and flags & SYN:
                self.sent = self.acknowledged = acknowledged
                self.expected, self.state = at + 1, "open"
                self._segment(ACKED)
                continue
            self.acknowledged = max(self.acknowledged, acknowledged)
            if at == self.expected:
                self.received += data
                self.expected += len(data)
                if flags & FIN:
                    self.expected += 1
                    self.state = "ended"
            if data or flags & FIN:
                self._segment(ACKED)

    def send(self, data: bytes) -> None:
        start, end, again = self.sent, time.monotonic() + 30, time.monotonic() + 2
        while self.acknowledged < start + len(data):
            if self.state in ("broken", "refused"):
                return
            while self.sent < start + len(data) and self.sent - self.acknowledged + 1000 <= max(self.window, 1000):
                piece = data[self.sent - start :][:1000]
                self._segment(ACKED | PSH, piece)
                self.sent += len(piece)
            self.poll()
            if time.monotonic() > again and self.acknowledged < self.sent:
                self._segment(ACKED | PSH, data[self.acknowledged - start :][:1000], at=self.acknowledged)
                again = time.monotonic() + 2
            assert time.monotonic() < end, "TCP: not acknowledged"

    def read_all(self, seconds: float) -> bytes:
        end = time.monotonic() + seconds
        while self.state == "open":
            assert time.monotonic() < end, f"TCP: still open after {self.received[:300]!r}"
            self.poll()
        if self.state == "ended":
            self._segment(ACKED | FIN)
        return self.received


def ask(ppp: Ppp, method: str, url: str, body: bytes = b"", headers: dict | None = None, seconds: float = 30) -> tuple[int, bytes]:
    """As the unit does: the name, the connection, the request."""
    host, _, path = url.removeprefix("http://").partition("/")
    connection = Tcp(ppp, ppp.resolve(host) if not host[0].isdigit() else socket.inet_ntoa(ppp.peer))
    assert connection.state == "open", connection.state
    lines = [f"{method} /{path} HTTP/1.1", f"Host: {host}", *(f"{name}: {value}" for name, value in (headers or {}).items())]
    if body:
        lines.append(f"Content-Length: {len(body)}")
    connection.send("\r\n".join([*lines, "", ""]).encode() + body)
    head, _, answer = connection.read_all(seconds).partition(b"\r\n\r\n")
    assert head, "no answer"
    return int(head.split()[1]), answer
