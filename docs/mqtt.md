# MQTT design

**Status: chosen design (2026-12-29). Nothing is implemented or measured yet**, so the
messages may still change. Chlorophyll talks **MQTT directly** for everything about the
car, instead of the original CARWINGS protocol on
port 55230. The car is hidden entirely behind MQTT topics: the server and the apps
never see a CAN frame. The original protocol stays documented in
[protocol-server.md](protocol-server.md) as a reference. The navigation unit's online
services take a separate path: [radio-gateway.md](radio-gateway.md).

## Why

- Readable messages, and a design we control on both ends.
- Any standard broker and any MQTT client work, without a custom server.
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
| `alert` | from the car | 1 | no | Something worth a notification |
| `location` | from the car | 1 | yes | Last known position, with its time |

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
  sets its own wake-up for that time, so it works even without network at that moment.
  Repeating timers belong to the client, which sends each command in advance.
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
[evcan-telemetry.md](evcan-telemetry.md). Range, outside temperature and odometer can be
added once confirmed on the car.

### `link`

```json
{"v": 1, "status": "sleeping", "next_check_in": "2026-12-29T19:22:00Z"}
```

`online`, `sleeping` (published before each planned disconnection) or `lost` (the
MQTT last will). Apps should show the next check-in, so that a normal wait does not
look like a failure.

### `alert`

```json
{"v": 1, "type": "charge_finished", "at": "2026-12-29T23:05:10Z"}
```

`charge_finished`, `charge_interrupted`, `not_plugged_in` (the reminder of the original
TCU) or `battery_12v_low`.

### `location`

```json
{"v": 1, "at": "2026-12-29T19:12:41Z", "lat": 45.5, "lon": -73.6, "source": "radio"}
```

Kept on its own topic because it is the most private data: it can be turned off, or
hidden from some accounts. `source` is `radio` (the navigation unit's
`+XNAD_NAVI_Info_sent`, how often is `[TO MEASURE]`) or `gnss` (the modem's receiver,
which needs its own antenna).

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
5. Firmware updates must be signed, and keys stored encrypted.

Signing each command in the app, so that a compromised broker could not invent one, is
`[TBD]`.

## Server side

- **The broker is independent.** Any standard one will do, and the TCU knows nothing
  about the clients behind it: apps, home automation or scripts all use the same topics.
- OpenCARWINGS serves the navigation unit only ([radio-gateway.md](radio-gateway.md)).

## Next steps

1. Write a simulated car in Python that replays the 2015 captures.
2. Measure a real check-in: duration, current, and data used `[TO MEASURE]`.
3. Write the ESP32-S3 firmware against the same messages.
