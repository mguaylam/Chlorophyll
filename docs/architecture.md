# Architecture

Overview of the replacement TCU and its four interfaces.

## Role of the original TCU

The original TCU (type GNOV1N, SW 06.42R, HW 95048, made by Continental)
`[VERIFIED: owner's unit label]` provides:

- the 2G cellular link to the CARWINGS/NissanConnect servers — always the
  TCP client, logon first, a command is executed only when the response's
  command byte has bit 7 set (update 2026-12) `[VERIFIED: decomp — see
  [stock-tcu-session.md](original-tcu/stock-tcu-session.md)]`;
- telemetry upload (SOC, charging, position) `[VERIFIED: decomp — report
  bodies and EV block layout in
  [stock-tcu-ev-apps.md](original-tcu/stock-tcu-ev-apps.md)]`;
- reception of remote commands (pre-heating/cooling, charge start) and their
  execution through the S12 on the vehicle bus `[VERIFIED: decomp — see
  [stock-tcu-ev-apps.md](original-tcu/stock-tcu-ev-apps.md)]`;
- services shown on the navigation unit through an internal USB link
  `[VERIFIED: decomp — see [protocol-navi-usb.md](original-tcu/protocol-navi-usb.md)]`.

A full reference of the original unit — platform, configuration, power and
wake-up, server session, EV applications, SMS — is in the `docs/original-tcu/stock-tcu-*.md`
pages; entry point [stock-tcu-platform.md](original-tcu/stock-tcu-platform.md).

## Chosen architecture (update 2026-12-29)

**MQTT for the car, HTTPS for the navigation unit.** The old protocols stop at the ESP32.

```mermaid
flowchart LR
    CAN["Vehicle<br/>(EV-CAN)"]
    NAV["Navigation unit<br/>(USB)"]
    TCU["Chlorophyll<br/>ESP32-S3 + LTE"]
    MQ["MQTT broker"]
    APP["Any MQTT client"]
    OCW["OpenCARWINGS<br/>and other sites"]

    CAN <--> TCU
    NAV <-->|"AT, HTTP"| TCU
    TCU <-->|"MQTT + TLS"| MQ
    MQ <--> APP
    TCU <-->|"HTTPS"| OCW
```

| Path | Carries | Page |
|---|---|---|
| MQTT over TLS | Battery, charging, climate, timers, alerts, position | [mqtt.md](mqtt.md), [cellular-wake.md](cellular-wake.md) |
| HTTP turned into HTTPS | CARWINGS and new Clarion software | [radio-gateway.md](radio-gateway.md) |

The two are independent: the car works over MQTT without the navigation unit,
and the unit never gets access to the CAN bus or to MQTT.

## The four interfaces of the replacement

### 1. Power (M67 connector)

Permanent 12V battery feed (B+), ground, ACC and IGN signals on M67 terminals
1/2/3/4 `[VERIFIED: 2015 Leaf NAM SM, AV-538/AV-590]`. Details and pinout:
[pinout.md](pinout.md). Key constraint: standby power draw compatible with
the small 12V battery — see [hardware.md](hardware.md).

### 2. Vehicle bus (EV-CAN)

The TCU sits on the EV-CAN, available directly on **M67 terminals 9 (CAN H)
and 10 (CAN L)** `[VERIFIED: 2015 Leaf NAM SM, AV-538]` — so power, ignition
sensing and the vehicle bus all come through the one connector the original
TCU already uses. Frame IDs to read for telemetry (VCM / HVBAT / OBC), the
bitrate, and the listen-only verification plan are in
[evcan-telemetry.md](evcan-telemetry.md); the frames were cross-checked in
2026-12 against two public Leaf CAN sources. The command frames (0x56E) and the
wake sequence for a 2015 car are listed there too. A capture at M67 is useful but
**not a prerequisite** for a first version (update 2026-12).

### 3. Cellular (LTE)

The 2G modem is replaced by an LTE modem on a plug-in mini PCIe card (see [hardware.md](hardware.md)).
The chosen card is the Quectel EG916Q-GL ([modem.md](modem.md)). It carries MQTT over TLS, stays connected while parked and
wakes the ESP32 when a message arrives ([cellular-wake.md](cellular-wake.md)). It also carries
the navigation unit's HTTPS ([radio-gateway.md](radio-gateway.md)). The original protocol used port 55230
`[TO CONFIRM: opencarwings code]`. Protocol: [protocol-server.md](original-tcu/protocol-server.md).
The original roof antenna (M113) is the main one, with a small LTE antenna in the case as the
second. Reception in LTE is `[TO MEASURE]`.

### 4. Navigation unit (USB, M68 connector)

USB 1.0 link between the TCU and the AV unit, driven by AT `+XNAD_*` commands
`[TO CONFIRM: nissan-leaf-tcu repo]`. Details: [protocol-navi-usb.md](original-tcu/protocol-navi-usb.md).
The command layer (`+XNAD` grammar, indications, the navi's info message) was
recovered from the firmware in 2026-12; what remains open is physical (USB
descriptors, which CDC port) plus one design consequence: the original unit
also acts as the navi's **dial-up data bearer**, which the replacement has
to emulate ([radio-gateway.md](radio-gateway.md)). Phase 2 only; phases 0–1 do not
depend on it.

## Phase breakdown

| Phase | Interfaces used | Hardware required |
|---|---|---|
| 0 | None (simulated car ↔ MQTT broker) | None |
| 1 | Power + EV-CAN + LTE | ESP32-S3, CAN transceiver, LTE modem |
| 2 | + navi USB, HTTPS gateway | + USB OTG (native on ESP32-S3) |

## Design principle

The replacement TCU is **passive by default**: it listens to the EV-CAN and
only transmits frames for explicitly requested commands (A/C, charge), plus,
unless the owner turns it off, the factory TCU's periodic 0x56E while the car keeps the bus awake
(rules in [leaf-2015.md](leaf-2015.md)). Any
transmitting behavior must be validated with the vehicle parked before any
real-world test.

## To verify

- ~~Does the original TCU transmit on the EV-CAN?~~ Yes: one byte on 0x56E every
  100 ms while the bus is awake, silent otherwise `[VERIFIED: 2015 capture, see
  leaf-2015.md]` (update 2026-12).
- Does the AV unit tolerate the TCU being absent from the USB link (graceful
  degradation)? OVMS reports that on 2013–2016 cars unplugging the TCU only
  disables the telematics features — GPS, maps, radio, Bluetooth and the
  microphone keep working `[TO CONFIRM: OVMS vehicle_nissanleaf docs]`;
  still `[TO MEASURE: unplug M68 and observe]`
- Removing the original TCU stores DTCs, reportedly without a warning light
  `[TO CONFIRM: owners, see leaf-2015.md]`.
