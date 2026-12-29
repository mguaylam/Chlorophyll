# MQTT design

**Status: design proposal (2026-12-29), nothing implemented or measured yet.**
Chlorophyll will talk **MQTT directly** instead of the original CARWINGS protocol on
port 55230. The car is hidden entirely behind MQTT topics: the server and the apps
never see a CAN frame. The original protocol stays documented in
[protocol-server.md](protocol-server.md) as a reference.

## Why

- Readable messages, and a design we control on both ends.
- Standard brokers (Mosquitto) and Home Assistant work without a custom server.
- Encryption with TLS; the original protocol is raw TCP.
- No dependency on SMS, which the stock TCU needs to be woken.
- The whole chain can be tested on a desk, with a simulated car replaying the public
  2015 captures ([leaf-2015.md](leaf-2015.md)).

## How the car stays reachable: check-ins

While parked, everything sleeps. The TCU wakes at a fixed interval, connects to the
broker, takes any waiting command, publishes its status and sleeps again. The broker
keeps commands in the meantime.

| Situation | Connection |
|---|---|
| Driving or charging | Permanent, commands are immediate |
| Parked | Check-in every **10 min** (configurable) |
| Parked for several days, or 12 V battery low | Every hour, then less often (thresholds `[TBD]`) |

**A check-in never touches the CAN bus.** Only a real command wakes the car.

Estimated average on the 12 V battery `[TO MEASURE]`, assuming 10 s at 200 mA (3.3 V)
per check-in, 80 % converter efficiency and the modem idling at 4.6 mA in between:

| Interval | Average current | Average wait |
|---|---|---|
| 5 min | about 4 mA | 2 to 3 min |
| 10 min | about 3 mA | 5 min |

The target is below 5 mA ([hardware.md](hardware.md)).

Possible later additions, without changing the messages: an SMS used only as a
doorbell ("check the broker now"), or a connection kept open while asleep.

## Topics

Prefix: `chlorophyll/<car_id>/`. `car_id` is a random identifier, **never the VIN**.

| Topic | Direction | QoS | Retained | Content |
|---|---|---|---|---|
| `cmd` | to the car | 1 | **no** | One command |
| `result` | from the car | 1 | no | Progress of a command |
| `state` | from the car | 1 | yes | Last known state of the car, with its time |
| `link` | from the car | 1 | yes | Whether the TCU can be reached, and when |

Payloads are JSON in UTF-8. Times are UTC, ISO 8601. Unknown fields are ignored, and
`v` is the version of the format.

### `cmd`

```json
{"v": 1, "id": "7f3c9a", "action": "climate_on", "expires_at": "2026-12-29T19:30:00Z"}
```

| Action | Effect |
|---|---|
| `climate_on` / `climate_off` | Remote climate |
| `charge_start` | Start charging |
| `refresh` | Wake the car and read fresh values |

- These are **intentions, never CAN frames**. There is no raw CAN topic.
- `expires_at` is required. An expired command is refused, so an old request cannot
  start the heater hours later. The TCU also refuses every command while its own
  clock is not set.
- `not_before` (optional) plans a command, for example preheating at 06:45. The TCU
  sets its own wake-up for that time.
- `id` is unique. The TCU remembers the latest ones and runs each only once, because
  QoS 1 may deliver a message twice.
- There is no `charge_stop`: the factory TCU has no such request
  ([leaf-2015.md](leaf-2015.md)). Door commands are left out on purpose.

### `result`

```json
{"v": 1, "id": "7f3c9a", "status": "confirmed", "at": "2026-12-29T19:12:41Z"}
```

`received` → `sent` → `confirmed`, or `failed`, `expired`, `rejected` with a `reason`.
`confirmed` means that **the car itself** shows the expected change on the CAN bus,
not only that the command was sent.

### `state`

```json
{"v": 1, "at": "2026-12-29T19:12:41Z", "soc": 53.4, "gids": 118, "soh": 82,
 "plugged": true, "charging": false, "climate": true, "battery_12v": 12.6}
```

`at` is when the values were **read from the car**, not when they were published. A
missing field means unknown. The bus sources are in
[evcan-telemetry.md](evcan-telemetry.md); location is not included for now.

### `link`

```json
{"v": 1, "status": "sleeping", "next_check_in": "2026-12-29T19:22:00Z"}
```

`online`, `sleeping` (published before each planned disconnection) or `lost` (the
MQTT last will). Apps should show the next check-in, so that a normal wait does not
look like a failure.

## Broker requirements

- TLS, with the certificate checked by the TCU. One account per car, allowed to use
  only its own topics.
- Persistent session (MQTT 5: Clean Start = 0) with an expiry longer than the longest
  check-in interval, so that QoS 1 commands wait for the car. Queues must survive a
  broker restart.
- If the broker lost the session anyway, the command gets no `result`. The app must
  then report it as expired, not as done.

## Safety rules, enforced in the TCU

They hold even if the server is wrong or compromised:

1. Follow the bus rules of [leaf-2015.md](leaf-2015.md): never transmit on a sleeping
   bus except to run a command, and stop when the car asks for sleep.
2. Limit how often commands and wake-ups can happen.
3. Refuse commands when the 12 V battery is too low (threshold `[TBD]`).
4. Accept only the actions listed above.

## Server side

- **First**: Mosquitto and Home Assistant.
- **OpenCARWINGS**: it has no MQTT support as of commit `0307653`. The proposal is
  an MQTT bridge built together with its author, who suggested MQTT
  ([issue #1](https://github.com/mguaylam/Chlorophyll/issues/1)), rather than a new
  server.
- The navigation unit's own online services are separate: it expects an internet
  connection through the TCU ([protocol-navi-usb.md](protocol-navi-usb.md)).

## Next steps

1. Agree on topics and payloads with OpenCARWINGS.
2. Write a simulated car in Python that replays the 2015 captures.
3. Measure a real check-in: duration, current, and data used `[TO MEASURE]`.
4. Write the ESP32-S3 firmware against the same messages.
