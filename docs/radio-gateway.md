# Radio gateway: CARWINGS and internet over HTTPS

**Status: written and tried in the emulator with a real OpenCARWINGS (2027-01-01). Never with a real navigation unit:**
the USB side is only compiled, and what the unit really sends is unknown. Off by default, in the
[configuration page](../firmware/README.md#navigation-unit).
The navigation unit (Clarion) gets its online services back through the ESP32, which
**turns its plain HTTP into HTTPS**. The car's own data does not use this path: it goes
over [MQTT](mqtt.md).

## Why a gateway

- The navigation unit cannot do SSL: its CARWINGS requests are plain HTTP, to
  `http://biz.nissan-gev.com/WARCondelivbas/it-m_gw10/`
  `[TO CONFIRM: OpenCARWINGS docs, commit 0307653]`. OpenCARWINGS has owners change this address inside the unit.
  **Not needed here**: the gateway recognises the path, whatever the host name. They carry the VIN,
  the login and often the position.
- The original TCU was its modem ([protocol-navi-usb.md](original-tcu/protocol-navi-usb.md) §8), so
  all of this traffic already goes through us.
- New software written for the Clarion gets encryption without having to do TLS itself.

## How it works

```mermaid
flowchart LR
    NAV["Navigation unit"]
    subgraph ESP["ESP32"]
        AT["AT commands<br/>+ PPP"]
        GW["HTTP to HTTPS<br/>gateway"]
        API["Local API<br/>(later)"]
    end
    OCW["OpenCARWINGS<br/>self-hosted"]
    WEB["Other HTTPS sites"]
    MQ["MQTT broker"]

    NAV <-->|"USB"| AT
    AT <--> GW
    AT <-.-> API
    GW <-->|"HTTPS"| OCW
    GW <-->|"HTTPS"| WEB
    API <-.->|"MQTT + TLS"| MQ
```

1. The unit talks to a modem with AT commands, dials `*99#`, and gets an IP link (PPP).
2. It asks for the address of a name: the ESP32 always answers with its own. So the unit sends its HTTP request to the ESP32, which
   reads the host name. No packet of the unit is ever passed on to the internet or to the Wi-Fi of the house.
3. The ESP32 opens an HTTPS connection and **checks the server's certificate**.
4. The answer goes back to the unit as plain HTTP, over the USB cable only.

The gateway does not need to understand the CARWINGS XML or binary files inside.

| Request from the unit | What the ESP32 does |
|---|---|
| CARWINGS, known by its path `/WARCondelivbas/` | Sends it to the owner's OpenCARWINGS, with `Authorization: Bearer <key of the car>` |
| Other HTTP site | Blocked by default. If the owner allows it, sent over HTTPS, never in clear |
| An IP address, a name without a dot, `.local`, another port | Blocked: it could be the network of the house |
| HTTPS made by an application | Not possible yet |
| Connection coming from the internet | Never accepted |

Limits:

- Redirects to `https://` can be rewritten, links inside web pages cannot in general.
  This suits APIs, not web browsing.
- TLS uses a lot of memory: two requests at once, the next four wait `[TO MEASURE]`.
- Expiry dates of certificates are not checked, neither here nor for MQTT.
- The navigation unit must count on its modem while ACC is on: the TCU then stays awake, unless the 12 V battery is below 11.8 V.
- The ESP32 sees this traffic in clear. It must never log its content.

## What CARWINGS provides

The unit **always asks first**; the server can never push anything to it. Services as
implemented by OpenCARWINGS `[VERIFIED: opencarwings@0307653, tculink/carwings_proto/]`:

| Code | Service | Mostly |
|---|---|---|
| `AP` | Login | both ways |
| `DJ` | Channels: text, spoken text, images, weather, destinations, route plans | to the car |
| `CP` | Charging stations, with free and busy plugs when the data source knows them | to the car |
| `GLS` | Place search | to the car |
| `PI` | Driving data: trips, energy, charges, fault codes | from the car |

- **Custom channels** show up to two slides from a web address chosen by the owner:
  an easy way to show the owner's own data on the original screen, on request only.
- No road-traffic layer for the map was found. A channel can still read out a summary.

## What goes where

| Data | Path |
|---|---|
| Battery, charging, climate, timers, alerts | MQTT |
| Channels, routes, search, stations, driving history | HTTPS gateway |
| Identity, position and time, plug-in reminder setting | AT commands, handled by the ESP32 |

What MQTT does not carry is mainly the unit's own driving history and
fault codes. OpenCARWINGS exposes them through its API.

**OpenCARWINGS features that expect the original TCU will not work** without a small
program copying the MQTT state into it: battery page, remote buttons, its timers, and
the ABRP channel, which needs the state of charge.

## Local API (later)

A small HTTP API on the ESP32, for software running on the Clarion:

- read the car state, and receive notifications published over MQTT;
- no MQTT account or other password stored in the unit;
- **read-only at first**.

It is the way to get real alerts on the screen, which CARWINGS cannot do. Its format is
`[TBD]`, ideally agreed with the people writing Clarion software.

## Security rules

1. **The unit is not trusted**, since it may run third-party code: no access to the CAN
   bus, the MQTT account or the keys.
2. Certificates are always checked. No silent fallback to HTTP.
3. The OpenCARWINGS server accepts CARWINGS requests only over HTTPS with the car's key.
   Its ports 80 and 55230 stay closed to the internet; 55230 is not used at all. **The key is for the owner's reverse proxy to check**:
   OpenCARWINGS ignores it.
4. Internet access for the unit can be switched off and has a data limit.

## Open points

- The unit's boot sequence, USB port and dialling behaviour: only a recording on the car
  can settle them `[TO MEASURE]`.
- The CARWINGS address used by this car's unit `[TO MEASURE]`. Only its path has to match.
- Memory and speed of PPP, HTTP and TLS together on the ESP32-S3-WROOM-1-N16R8
  `[TO MEASURE]`. **This can be tested on a desk**, with a computer playing the unit, as
  [play_the_unit.py](../firmware/test/play_the_unit.py) does in the emulator.
  Its 8 MB of PSRAM need ECC turned on above 65 °C ([hardware.md](hardware.md)).
