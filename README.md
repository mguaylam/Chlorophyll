<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/svg/logo-dark.svg">
    <img src="brand/svg/logo-light.svg" alt="Chlorophyll" width="520">
  </picture>
</p>

# Chlorophyll — Open-source TCU for the Nissan Leaf AZE0 (2015)

![3D view of the draft circuit board: vehicle connectors at the front, LTE modem card and ESP32-S3 at the back](docs/images/board-3d.png)

*Computer rendering of the draft board (rev A). It has not been built yet.*

**Status: designed and simulated, not built yet. Nothing has run in a car.** See the [roadmap](#roadmap).

Replacement TCU (Telematics Control Unit) for the Nissan Leaf AZE0, based on an
ESP32-S3 + LTE modem. The original TCU (type GNOV1N, Continental) is 2G-only,
and the Nissan CARWINGS / NissanConnect EV backend it talked to is gone — so
the factory telematics are dead either way. This project replaces the modem
with LTE and the backend with self-hosted, open software.

Goal: a home-built TCU with remote climate, charging and battery status over LTE, while
remaining compatible with the original navigation unit. The car is
reached through **MQTT** ([docs/mqtt.md](docs/mqtt.md)), even parked: the modem stays connected and
wakes the TCU when a command arrives ([docs/cellular-wake.md](docs/cellular-wake.md)). The navigation unit's online
services go through an **HTTPS gateway** ([docs/radio-gateway.md](docs/radio-gateway.md)).

## Target architecture

```mermaid
flowchart TB
    subgraph CAR["Nissan Leaf"]
        BAT["12 V battery"]
        NAV["Navigation unit"]
        ECU["Vehicle computers<br/>VCM, HVBAT, OBC"]
        TCU["Chlorophyll<br/>ESP32-S3 + LTE modem<br/>EG916Q-GL"]
    end
    SRV["MQTT broker"]
    OCW["OpenCARWINGS<br/>and other sites"]

    BAT -->|"12 V (M67)"| TCU
    ECU <-->|"EV-CAN (M67)"| TCU
    NAV <-.->|"USB (M68), phase 2"| TCU
    TCU <-->|"LTE, MQTT + TLS"| SRV
    TCU <-.->|"LTE, HTTPS, phase 2"| OCW

    style CAR fill:transparent,stroke:#2da44e,stroke-width:2px
    style TCU stroke:#2da44e,stroke-width:3px
```

Details: [docs/architecture.md](docs/architecture.md)

## Roadmap

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/roadmap-dark.svg">
  <img src="docs/images/roadmap-light.svg" alt="Roadmap arrow. Done: original studied, board designed, firmware logic. Now: parts and checks. Next: first board, version 1, radio online, version 2." width="100%">
</picture>

| | Step | What it means |
|---|---|---|
| ✅ | **Original studied** | Firmware analysed, connectors and CAN messages documented, old server protocol rebuilt in Python |
| ✅ | **Board designed** | Circuit, layout and 3D model, checked on paper and in simulation |
| ✅ | **Firmware logic** | From `climate_on` to `confirmed`, in a simulated car |
| 🟢 | **Parts and checks** (now) | Buy and check the modem, try the connectors in the car, last review, then order the board |
| ⬜ | **First board** | Drivers for CAN, modem, MQTT, Wi-Fi and sleep. Measurements on a desk |
| ⬜ | **Version 1** (phase 1) | In the car: remote climate, charge control, battery state and range over LTE |
| ⬜ | **Radio online** (phase 2, research) | The navigation unit's services through the [HTTPS gateway](docs/radio-gateway.md), by emulating the original [USB link](docs/protocol-navi-usb.md). Not yet shown to work on hardware |
| ⬜ | **Version 2** (idea) | Pictures and live video, on a new board: [roadmap-v2.md](docs/roadmap-v2.md) |

## Documentation

Two families of pages: **how Chlorophyll works** (architecture, protocols,
hardware) and **what the original TCU does** (`stock-tcu-*`,
`firmware-findings`, `evcan-telemetry`, `protocol-navi-usb`) — the reference
behaviour the replacement is designed against, recovered from the published
firmware dump by full-image decompilation and from public Leaf CAN sources.

| Document | Contents |
|---|---|
| [architecture.md](docs/architecture.md) | System overview |
| [mqtt.md](docs/mqtt.md) | **How Chlorophyll talks to the outside**: MQTT topics, messages, waking the parked car |
| [cellular-wake.md](docs/cellular-wake.md) | **How a message wakes the parked car**: doorbell, states, failures, plan B, updates and recovery |
| [modem.md](docs/modem.md) | LTE modem: why the Quectel EG916Q-GL, where to buy it, tests on the first board |
| [radio-gateway.md](docs/radio-gateway.md) | Navigation unit online: CARWINGS and new software over HTTPS |
| [protocol-server.md](docs/protocol-server.md) | Original TCU ↔ server protocol (port 55230), reference |
| [protocol-navi-usb.md](docs/protocol-navi-usb.md) | TCU ↔ AV unit USB link (AT +XNAD) |
| [leaf-2015.md](docs/leaf-2015.md) | **Start here for the car**: what is certain, probable and unknown on a 2015 Leaf |
| [evcan-telemetry.md](docs/evcan-telemetry.md) | EV-CAN frames to read and command frames to send, with sources |
| [pinout.md](docs/pinout.md) | M67 / M68 / M113 connectors |
| [esp32-pins.md](docs/esp32-pins.md) | ESP32-S3 pins of our board, checked one by one, and **circuit problems to settle before ordering** |
| [hardware.md](docs/hardware.md) | Proposed BOM, power budget |
| [roadmap-v2.md](docs/roadmap-v2.md) | Idea for later: pictures and live video, with an ESP32-P4 and Wi-Fi 6 |
| [stock-tcu-platform.md](docs/stock-tcu-platform.md) | Original TCU: hardware platform, flash layout, software map |
| [stock-tcu-coding.md](docs/stock-tcu-coding.md) | Original TCU: configuration parameters, factory defaults, provisioning over UDS |
| [stock-tcu-power-wake.md](docs/stock-tcu-power-wake.md) | Original TCU: power/wake state machine, wake budget, timers |
| [stock-tcu-session.md](docs/stock-tcu-session.md) | Original TCU: server session — triggers, timers, reporting, packet fields |
| [stock-tcu-ev-apps.md](docs/stock-tcu-ev-apps.md) | Original TCU: EV applications, event → report, EV block bit layout |
| [stock-tcu-sms.md](docs/stock-tcu-sms.md) | Original TCU: SMS wake-up trigger and provisioning messages |
| [tcu-board.md](docs/tcu-board.md) | Original board: parts, dimensions, open measurements |
| [firmware-findings.md](docs/firmware-findings.md) | What the firmware dump reveals (strings + decompilation log) |
| [reverse-engineering.md](docs/reverse-engineering.md) | Methodology and credits |
| [brand/](brand/README.md) | Logo, colours and typeface, ready to reuse |

**Epistemic stance**: every technical claim in this documentation carries a
status marker — `[VERIFIED: source]`, `[TO CONFIRM: source]`, `[TO MEASURE]`
or `[TBD]`. Anything without a `VERIFIED` marker must not be taken for
granted. Do not wire anything based on a `[TO CONFIRM]`.

## Legal notice

- This project **does not redistribute any proprietary firmware** from
  Nissan/Continental. Analyses rely on work published in third-party
  repositories, referenced in [references/](references/README.md), never
  copied here.
- All code in this repository is original.
- **Use at your own risk.** Working on a vehicle's wiring and CAN bus can
  damage the vehicle or create a safety hazard. No warranty.
- Sustainability / right-to-repair project, **not affiliated with Nissan**,
  Continental, or any manufacturer. Trademarks belong to their owners.

## Credits

- [developerfromjokela](https://github.com/developerfromjokela) — TCU reverse
  engineering ([nissan-leaf-tcu](https://github.com/developerfromjokela/nissan-leaf-tcu))
  and the [OpenCARWINGS](https://github.com/developerfromjokela/opencarwings) server.
- Mickey Shkatov and the DEF CON 25 team — foundational work on Leaf
  telematics security.
- The [MyNissanLeaf](https://mynissanleaf.com) community — years of collective
  documentation.

## License

[GPLv3](LICENSE). Deliberate choice: this project exists to extend the life of
vehicles whose manufacturer abandoned their services. Copyleft guarantees that
any improvement or derivative (commercial included) stays open and benefits
Leaf owners, rather than being closed off. If you want to embed this code in a
closed product, this is not the right repository.
