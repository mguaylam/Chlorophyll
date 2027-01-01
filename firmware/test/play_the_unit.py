#!/usr/bin/env python3
"""Plays the navigation unit of the car: the modem it expects, its PPP connection, and its CARWINGS requests, which reach a
real OpenCARWINGS over HTTPS.

Run it on the computer, after test/build_for_emulator.sh, like talk_to_broker.py. In the emulator, a serial port replaces
the USB cable. The messages follow what OpenCARWINGS reads, not a recording of a real unit: there is none yet.
"""

import random
import zlib
from pathlib import Path

from talk_to_broker import ADDRESS, World, run, world
from unit_network import Line, Ppp, Tcp, ask

OPENCARWINGS = "ghcr.io/developerfromjokela/opencarwings@sha256:4d1fd98f59ae121209e0b994b03d1b4c5c7e9a69c6450f3a83d31c2a40f50f99"
VIN, DCM_ID, KEY = "SJNFAAZE0U0000000", "123456789012", "key-of-the-car"
CARWINGS = "http://biz.nissan-gev.com/WARCondelivbas/it-m_gw10/"  # as in every car
HEADERS = {"User-Agent": "NISSAN CARWINGS", "Content-Type": "application/x-carwings-nz", "Connection": "Keep-Alive"}


def unit_settings(folder: Path, ca: str = "ca.pem", **more) -> dict:
    return {"navigation": True, "vin": VIN, "dcm_id": DCM_ID, "carwings_host": ADDRESS, "carwings_port": 8443,
            "carwings_key": KEY, "carwings_ca": (folder / ca).read_text(), **more}  # fmt: skip


def start_opencarwings(w: World) -> Path:
    (w.folder / "opencarwings.py").write_text((Path(__file__).parent / "opencarwings.py").read_text())
    (w.folder / "broker.key").chmod(0o644)  # a key of this test, read by another user in that container
    return w.start("opencarwings", [*w.mount, "--network", f"container:{w.name}-broker", "-e", f"CAR_KEY={KEY}",
                                    "-e", f"CAR_VIN={VIN}", OPENCARWINGS, "python", "/test/opencarwings.py"])  # fmt: skip


def dial(w: World) -> Ppp:
    w.wait_for(w.tcu, "mqtt: connected", 60)
    line = Line(w.published(8081))
    line.command("ATE0")
    assert "OK" in line.command('AT+CGDCONT=1,"IP","internet"')
    line.command("ATD*99***1#", "CONNECT\r\n")
    return Ppp(line)


def message(application: str, password: str, files: dict[str, bytes]) -> bytes:
    sent = "".join(f'<send_data id_type="file" id="{name}"/>' for name in files)
    xml = f"""<?xml version="1.0" encoding="UTF-8"?><carwings version="2.2">
        <aut_inf navi_id="NAVI00000001" tel="" dcm_id="{DCM_ID}" sim_id="" vin="{VIN}" user_id="driver"
            password="{zlib.crc32(password.encode() + b"evtelematics"):08X}"/>
        <bs_inf><sftwr_ver navi="1" map="1" dcm="1"/><navi_set t_zone="-5.00" lang="use"/></bs_inf>
        <srv_inf><app name="{application}">{sent}</app></srv_inf><op_inf><timing req="normal"/></op_inf></carwings>"""
    contents = {"request.xml": xml.encode(), **files}
    names = b"".join(name.encode() + b"\0" + len(data).to_bytes(4, "big") for name, data in contents.items())
    plain = names + b"".join(contents.values())
    plain = len(contents).to_bytes(4, "big") + len(plain).to_bytes(4, "big") + plain
    packed = zlib.compress(plain)
    packet = len(plain).to_bytes(4, "big") + len(packed).to_bytes(4, "big") + packed
    return packet + zlib.crc32(packet).to_bytes(4, "big")


def unpacked(answer: bytes) -> bytes:
    assert answer.startswith(b"resume_id:"), answer[:200]
    packet = answer[30:]
    assert zlib.crc32(packet[:-4]).to_bytes(4, "big") == packet[-4:], "damaged on the way"
    return zlib.decompress(packet[8:-4])


def a_unit_reaches_opencarwings(folder: Path) -> None:
    with world(folder, more=unit_settings(folder)) as w:
        server = start_opencarwings(w)
        w.wait_for(w.tcu, "mqtt: connected", 60)
        line = Line(w.published(8081))
        line.command("ATE0")
        assert f'VIN:"{VIN}"' in line.command("AT+XNAD_DCM_Params_VIN?")
        assert f'DCM_ID:"{DCM_ID}"' in line.command("AT+XNAD_DCM_Params_DCM_ID?")
        assert "OK" in line.command('AT+XNAD_DCM_Params_NAVI_ID="NAVI00000001"')
        assert "ERROR" in line.command("AT+SOMETHING=1")
        line.command("ATD*99#", "CONNECT\r\n")
        ppp = Ppp(line)
        w.wait_for(server, "Listening on TCP address", 60)

        status, answer = ask(ppp, "POST", CARWINGS, message("AP", "car-login", {}), HEADERS)
        assert status == 200, (status, answer[:300])
        assert b'<aut_inf sts="ok"/>' in unpacked(answer), unpacked(answer)
        status, answer = ask(ppp, "POST", CARWINGS, message("AP", "wrong", {}), HEADERS)
        assert status == 200 and b'sts="ng"' in unpacked(answer), (status, answer[:300])

        channels = message("DJ", "car-login", {"REQ.001": bytes.fromhex("0120 01 00 0101 00")})
        for _ in range(3):
            status, answer = ask(ppp, "POST", CARWINGS, channels, HEADERS)
            assert status == 200 and b'<app name="DJ">' in unpacked(answer), (status, answer[:300])
        big = message("AP", "car-login", {"PHOTO.001": random.randbytes(60_000)})  # the size has 16 bits
        status, answer = ask(ppp, "POST", CARWINGS, big, HEADERS)
        assert status == 200 and b'sts="ok"' in unpacked(answer), (status, answer[:300])

        ppp.hang_up()
        line.received = b""
        assert "OK" in line.command("AT")
        line.command("ATD*99#", "CONNECT\r\n")  # and again
        status, _ = ask(Ppp(line), "POST", CARWINGS, message("AP", "car-login", {}), HEADERS)
        assert status == 200, status

        log = w.tcu.read_text(errors="replace")
        assert "refused command: somethings" in log
        for secret in (VIN, KEY, "car-login", "NAVI0000"):
            assert secret not in log, f"{secret} in the log"


def a_unit_goes_nowhere_else(folder: Path) -> None:
    # The certificate of the server comes from another authority than the one of the settings.
    with world(folder, more=unit_settings(folder, ca="stranger.pem", other_sites=True)) as w:
        server = start_opencarwings(w)
        ppp = dial(w)
        w.wait_for(server, "Listening on TCP address", 60)
        assert ask(ppp, "POST", CARWINGS, b"x", HEADERS)[0] == 502
        assert "POST" not in server.read_text(), server.read_text()[-2000:]

        for address in ("192.168.1.1", "10.0.2.2", "router.local"):
            assert ask(ppp, "GET", f"http://{address}/")[0] == 403, address
        for address, port in (("10.0.2.2", 8883), ("10.0.2.2", 1883), ("10.64.64.64", 443)):
            assert Tcp(ppp, address, port).state == "refused", (address, port)


if __name__ == "__main__":
    run(a_unit_reaches_opencarwings, a_unit_goes_nowhere_else)
