# Documentation

New here? Read [architecture.md](architecture.md), then [leaf-2015.md](leaf-2015.md). Where the project stands: the
[roadmap](../README.md#roadmap).

Want to help? [CONTRIBUTING.md](../CONTRIBUTING.md).

## Chlorophyll, our replacement

| Document | Contents |
|---|---|
| [architecture.md](architecture.md) | System overview |
| [mqtt.md](mqtt.md) | **How it talks to the outside**: MQTT topics, messages, waking the parked car |
| [cellular-wake.md](cellular-wake.md) | **How a message wakes the parked car**: doorbell, states, failures, plan B, updates and recovery |
| [radio-gateway.md](radio-gateway.md) | Navigation unit online: CARWINGS and new software over HTTPS |
| [hardware.md](hardware.md) | Parts, power budget, modem choice |
| [modem.md](modem.md) | LTE modem: why the Quectel EG916Q-GL, where to buy it, tests on the first board |
| [esp32-pins.md](esp32-pins.md) | ESP32-S3 pins of our board, checked one by one, and the circuit problems found |
| [roadmap-v2.md](roadmap-v2.md) | Idea for later: pictures and live video, with an ESP32-P4 and Wi-Fi 6 |

Building it: [hardware/](../hardware/README.md) for the board and the case, [firmware/](../firmware/README.md) for the code.

## The car

| Document | Contents |
|---|---|
| [leaf-2015.md](leaf-2015.md) | **Start here for the car**: what is certain, probable and unknown on a 2015 Leaf |
| [check-your-leaf.md](check-your-leaf.md) | **For Leaf owners**: does your telematics box match ours? |
| [evcan-telemetry.md](evcan-telemetry.md) | EV-CAN frames to read and command frames to send, with sources |
| [pinout.md](pinout.md) | M67, M68 and M113 connectors |
| [tcu-board.md](tcu-board.md) | Original board and case: parts, dimensions, open measurements. Our board takes its shape from it |

## The original TCU

What the factory unit does, recovered from a published firmware dump and public sources: the behaviour our design is compared with.
In [original-tcu/](original-tcu/).

| Document | Contents |
|---|---|
| [stock-tcu-platform.md](original-tcu/stock-tcu-platform.md) | Hardware platform, flash layout, software map |
| [stock-tcu-coding.md](original-tcu/stock-tcu-coding.md) | Configuration parameters, factory defaults, provisioning over UDS |
| [stock-tcu-power-wake.md](original-tcu/stock-tcu-power-wake.md) | Power and wake state machine, wake budget, timers |
| [stock-tcu-session.md](original-tcu/stock-tcu-session.md) | Server session: triggers, timers, reporting, packet fields |
| [stock-tcu-ev-apps.md](original-tcu/stock-tcu-ev-apps.md) | EV applications, event to report, EV block bit layout |
| [stock-tcu-sms.md](original-tcu/stock-tcu-sms.md) | SMS wake-up trigger and provisioning messages |
| [protocol-server.md](original-tcu/protocol-server.md) | TCU to server protocol (port 55230) |
| [protocol-navi-usb.md](original-tcu/protocol-navi-usb.md) | USB link between the TCU and the navigation unit (AT `+XNAD`) |
| [firmware-findings.md](original-tcu/firmware-findings.md) | What the firmware dump reveals: strings and decompilation log |
| [reverse-engineering.md](original-tcu/reverse-engineering.md) | Method and credits |
| [working-notes/](original-tcu/working-notes/NOTES.md) | Raw notes behind these pages, kept as they were written. Where they differ, trust the pages above |

## How sure are we?

Every technical claim carries a marker: `[VERIFIED: source]`, `[TO CONFIRM: source]`, `[TO MEASURE]` or `[TBD]`. Anything
without a `VERIFIED` marker must not be taken for granted. Do not wire anything based on a `[TO CONFIRM]`.
