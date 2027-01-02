# MQTT design

**Status: chosen design (2026-12-30). Nothing is implemented or measured yet**, so the
messages may still change. Chlorophyll talks **MQTT directly** for everything about the
car, instead of the original CARWINGS protocol on
port 55230. The car is hidden entirely behind MQTT topics: the server and the apps
never see a CAN frame. The original protocol stays documented in
[protocol-server.md](original-tcu/protocol-server.md) as a reference. The navigation unit's online
services take a separate path: [radio-gateway.md](radio-gateway.md).

## Why

- Readable messages, and a design we control on both ends.
- Any standard broker and any MQTT client work, without a custom server.
- Encryption with TLS; the original protocol is raw TCP.
- No dependency on SMS, which the stock TCU needs to be woken.
- The whole chain can be tested on a desk, with a simulated car replaying the public
  2015 captures ([leaf-2015.md](leaf-2015.md)).

## How the car stays reachable: a doorbell

Goal: publish a command, and it works. The sender does not know, or care, whether the car
sleeps. There is no separate wake-up signal: **the command itself wakes the TCU**.

```
Home Assistant ── climate_on ──► broker ──► modem: wakes the ESP32
                                    └─────► ESP32: reads the command and runs it
```

The modem keeps one MQTT connection open while parked and only rings. The ESP32 then connects as a **second client**, with a
persistent session, and finds the command waiting in the broker. Wires, states, failures, plan B and updates:
**[cellular-wake.md](cellular-wake.md)**.

- The doorbell account may only read `cmd`. It must **not** subscribe to `#`: the car would wake itself up with its own `state` and `link`.
- **Safety net**: the ESP32 also connects by itself at a fixed interval. Keep it shorter than the usual expiry of a command.

| Situation | Connection |
|---|---|
| Driving or charging | ESP32 connected permanently, commands are immediate |
| Parked | Doorbell, keepalive about 10 min. Check-in about every 15 min `[TO MEASURE]` |
| Parked for several days, or 12 V battery low | Modem off, check-in every hour, then less often, then none: [thresholds](cellular-wake.md) |

**Neither the doorbell nor a check-in touches the CAN bus.** Only a real command wakes the car.

Expected delay: 1 to 4 s to reach the modem, then 3 to 7 s for the ESP32 to connect.
Both are estimates `[TO MEASURE]`. A connection that died without notice is only seen after up
to 1.5 × the keepalive. Standby current: [hardware.md](hardware.md#power-budget).

### Without cellular: Wi-Fi

The ESP32's own client can also go through Wi-Fi: up to twenty known networks, at home for example. Same broker, same topics: the sender sees no difference.

- **Cellular first.** Wi-Fi is turned on after 45 s without cellular, and left once cellular has been steady for 2 min. A connection that comes and goes counts as not working.
  So does one through which the broker does not answer for 60 s: if there is a Wi-Fi network, it is used for the next 30 min.
- **Which network**: the strongest one of ours. If the owner accepts it (off by default), then the open ones in range, one after the other. A
  network only counts if the broker answers through it, within 20 s (30 s for ours): this leaves out the pages that ask for a password or a
  click. It is then put aside for 5 min. The choice only lasts until the TCU sleeps: a parked car looks again at each check-in, for 90 s at most
  if nothing answers.
- **On an open network**, its owner sees the addresses of the servers and how much is sent, not what: every connection is encrypted and checks
  the certificate. Some networks forbid automatic use: it is for the owner to judge.
- **The doorbell is in the modem.** With Wi-Fi only, a parked car answers at its check-ins, about every 30 min, not at once.
- **Updates and configuration use Wi-Fi only**, never cellular. There is no button on the board, so the configuration opens by itself, for 10 min:
  - **not configured yet**: at the first start, and each time the car is on;
  - **on request**: `configure` command, for example a button in an app;
  - **car on and no network for 10 min**: the settings may be wrong.

  After a change of settings or an update, it opens once more, to show the result. It is a Wi-Fi access point, open until the first setup, then with the password chosen there, and a web page: any phone will do, without an app. It is never open all
  the time: listening takes roughly 30 mA from the 12 V battery `[ESTIMATE]`, against about 2.5 mA for a sleeping TCU.

### Alternatives

| Option | Why it is not the first choice |
|---|---|
| All of MQTT and TLS in the ESP32, the modem only holds the TCP connection | The ESP32 must wake for every keepalive. **Plan B, same board** |
| Modem's MQTT client alone, message passed to the ESP32 | The command is lost if the ESP32 is still starting |
| Check-ins only | Up to one interval of delay. **Fallback** if the doorbell proves unreliable |
| SMS as a bell | Needs a plan with SMS |
| Command service on the server, resending until `received` | One more program to maintain. Add it only if tests show many missed bells |

## Topics

Prefix: `chlorophyll/<car_id>/`. `car_id` is a random identifier, **never the VIN**.

| Topic | Direction | QoS | Retained | Content |
|---|---|---|---|---|
| `cmd` | to the car | 1 | **no** | One command |
| `result` | from the car | 1 | no | Progress of a command |
| `state` | from the car | 1 | yes | Last known state of the car, with its time |
| `link` | from the car | 1 | yes | Whether the TCU can be reached, and when |
| `battery` | from the car | 1 | yes | Voltage of the 12 V battery while parked, with its time |
| `alert` | from the car | 1 | no | Something worth a notification |
| `location` | from the car | 1 | yes | Last known position, with its time |

Payloads are JSON in UTF-8. Times are UTC, ISO 8601. Unknown fields are ignored, and
`v` is the version of the format.

### `cmd`

```json
{"action": "climate_on", "expires_at": "2026-12-29T19:30:00Z"}
```

| Action | Effect |
|---|---|
| `climate_on` / `climate_off` | Remote climate |
| `charge_start` | Start charging |
| `refresh` | Wake the car and read fresh values |
| `configure` | Open the configuration for 10 min. Never touches the car |

- These are **intentions, never CAN frames**. There is no raw CAN topic.
- `expires_at` is required. An expired command is refused, so an old request cannot
  start the heater hours later. The sender fills it in: a Home Assistant button does it with a
  template. The TCU first sets its clock from the network, and refuses commands until then.
- `not_before` (optional) plans a command, for example preheating at 06:45. The TCU
  sets its own wake-up for that time, so it works even without network at that moment.
  Repeating timers belong to the client, which sends each command in advance.
- `v` may be left out of a command: it then means 1.
- A command takes 512 bytes at most, and `id` is a text of 64 bytes at most.
- `id` (optional, recommended) is copied into `result`, to match the two. Two commands with the same action, the same `expires_at` and no `id`
  are the same command: the second one is dropped. Receiving a command twice (QoS 1
  allows it) is harmless: the TCU remembers the last ones, and asking for heating twice is the same as once.
- The TCU **stores the command before acknowledging it** to the broker, so that a crash cannot lose it.
- The TCU also keeps the **last result** of a command until the broker has it. It may arrive late, or twice, always the same.
- Commands run in the order received. Publish them all with QoS 1 from the same client.
- There is no `charge_stop`: the factory TCU has no such request
  ([leaf-2015.md](leaf-2015.md)). Door commands are left out on purpose.

### `result`

```json
{"v": 1, "id": "7f3c9a", "status": "confirmed", "at": "2026-12-29T19:12:41Z"}
```

`received` → `sent` → `confirmed`, or `failed`, `expired`, `rejected` with a `reason`.

| `reason` | Meaning |
|---|---|
| `bad_message`, `unknown_action`, `unsupported_version` | The command could not be read. A missing or wrong `expires_at` is a `bad_message` |
| `clock_not_set` | The TCU does not know the time yet, so it cannot tell whether the command expired |
| `battery_12v_low` | Below 11.8 V for 2 s, and until 12.1 V, or the voltage could not be read |
| `car_on` | Climate and charge requests are refused while the ignition is on. `refresh` and `configure` work |
| `too_many_commands` | More than 6 in a row, then one every 30 min (proposal) |
| `too_far_ahead` | `expires_at` is more than 48 h ahead (proposal). Such commands could hold the queue forever |
| `storage_failed` | The TCU cannot write to its flash, so it could not avoid running the command twice. If the flash works again after a restart, the command may still run until it expires |
| `queue_full` | 8 commands are already waiting, or 5 planned ones |
| `interrupted` | The TCU restarted while running it. It is not run again |
| `no_answer` | The car stayed silent. If `sent` came first, the request was sent all the same: the car may still have obeyed |
| `car_asleep` | The car went to sleep twice before the end |
| `not_confirmed` | Sent, but the car did not show the change within 30 s `[TO MEASURE]` |

`confirmed` means that **the car itself** shows the expected change on the CAN bus,
not only that the command was sent.

### `state`

```json
{"v": 1, "at": "2026-12-29T19:12:41Z", "soc": 53.4, "gids": 118, "soh": 82,
 "plugged": true, "charging": true, "quick_charging": false, "line_voltage": 100,
 "minutes_to_full": {"100v": 630, "200v": 240, "200v_6kw": 180},
 "climate": false, "ready": false, "battery_12v": 12.6}
```

`at` is when the values were **read from the car**, not when they were published. A
missing field means unknown. The bus sources are in
[evcan-telemetry.md](evcan-telemetry.md).

These are the values that the factory TCU sent to Nissan:

| Field | Meaning |
|---|---|
| `soc`, `gids`, `soh` | Charge in %, energy left (1 GID = 80 Wh), health of the battery in % |
| `plugged` | `false` needs a charger that says so: a few seconds after the cable is pulled out, or the car switched off |
| `charging`, `quick_charging` | `quick_charging` comes from two public sources, and was never seen in a capture `[TO CONFIRM]` |
| `line_voltage` | 0, 100 or 200: the kind of outlet, not a measurement. 120 V gives 100 |
| `minutes_to_full` | For each kind of outlet, whether or not the car is plugged in |
| `climate` | Remote heating or cooling |
| `ready`, `gear` | Ready to drive; `P`, `R`, `N` or `D`, absent when the car is off |

Not published, because their place on the bus is not known: expected consumption of the air conditioning, average consumption with and without it,
6 kW charger fitted. Capacity bars are left out: they are `soc` and `soh` in coarser steps. The position has [its own topic](#location), not written yet.

Range, outside temperature and odometer can be
added once confirmed on the car.

### `link`

```json
{"v": 1, "status": "sleeping", "next_check_in": "2026-12-29T19:22:00Z"}
```

`online`, `sleeping` (published before each planned disconnection) or `lost` (the
MQTT last will of the ESP32). A TCU that dies asleep stays `sleeping`: apps must treat an overdue
`next_check_in` as lost. Apps should show the next check-in, so that a normal wait does not
look like a failure. Without `next_check_in`, none is planned (12 V battery empty), or the TCU does not know the time.

### `battery`

```json
{"v": 1, "at": "2026-12-29T19:12:41Z", "battery_12v": 12.6}
```

Published once each time the TCU wakes up, check-ins included, with the car at rest: the owner can follow a stored car. It is not in `state`,
which is retained: a message with only the voltage would erase the last known charge of the car.

### `alert`

```json
{"v": 1, "type": "charge_finished", "at": "2026-12-29T23:05:10Z"}
```

The two messages of the factory TCU, with `soc` if it is known:

- **`charge_finished`**, about 10 s after the charge stops, with `quick` for a quick charger. Not sent when the cable is pulled out below 90 %
  (proposal). A power cut, or the end of the car's own timer, looks the same to the TCU: check `soc`.
- **`not_plugged_in`**, once after each use of the car, when it goes to sleep without a cable. The factory TCU waited for a time set by the
  owner; here the client decides, for example "at home, after 9 pm, and `plugged` is still false".

And two about the 12 V battery: `battery_12v_low` (below 11.8 V) or `battery_12v_empty` (below 11.6 V: last message before the TCU stops). The last two carry
`battery_12v` in volts, and are sent once each time the level is reached, with the car at rest.

### `location`

```json
{"v": 1, "at": "2026-12-29T19:12:41Z", "lat": 45.5, "lon": -73.6, "source": "radio"}
```

Kept on its own topic because it is the most private data: it can be turned off, or
hidden from some accounts. `source` is `radio` (the navigation unit's
`+XNAD_NAVI_Info_sent`, how often is `[TO MEASURE]`) or `gnss` (the modem's receiver,
which needs its own antenna).

## Broker requirements

No logic runs in the broker: it stores and delivers. Mosquitto is enough.

- **TLS, with the certificate checked by both clients.** Set the modem to check it
  (`AT+QSSLCFG`, `seclevel` 1 or 2): do not rely on its default.
- **A private certificate authority** for the car, rather than Let's Encrypt, whose short-lived
  certificates and changing chain would have to be followed by a parked car.
- Two accounts per car, as above. Clients may publish on `cmd`, never on the other topics.
- Persistent session for the ESP32 (clean session = 0), kept longer than the longest check-in
  interval, so that QoS 1 commands wait for it. The doorbell needs none.
- Queues must survive a restart. Mosquitto writes them every 30 min by default: save on every change.
- Maximum keepalive of the broker above the modem's, or the modem is refused.
- If the broker lost the session anyway, the command gets no `result`. The app must
  then report it as expired, not as done.

## Safety rules, enforced in the TCU

They hold even if the server is wrong or compromised:

1. Follow the bus rules of [leaf-2015.md](leaf-2015.md): never transmit on a sleeping
   bus except to run a command, and stop when the car asks for sleep.
2. Limit how often commands and wake-ups can happen. A doorbell that rings too often is ignored until the next check-in.
3. Refuse commands when the 12 V battery is too low (11.8 V, proposal).
4. Accept only the actions listed above.
5. Firmware updates must be signed: [done](../firmware/README.md#signing). Settings and keys must be stored encrypted: **not done yet**, and it burns
   an eFuse. Until then, someone who opens the box can read the Wi-Fi and broker passwords.

Signing each command in the app, so that a compromised broker could not invent one, is
`[TBD]`.

## Server side

- **The broker is independent.** Any standard one will do, and the TCU knows nothing
  about the clients behind it: apps, home automation or scripts all use the same topics.
- **Home Assistant** publishes on `cmd` and shows `result`: "waiting", then "received", then "done".
- **Where it runs**: a small rented server keeps the car reachable when the home connection is down.
  At home, it takes an open port and a public address. Cloudflare Tunnel and Tailscale do not
  suit the car: the modem cannot run their client.
- OpenCARWINGS serves the navigation unit only ([radio-gateway.md](radio-gateway.md)).

## Next steps

1. Write a simulated car in Python that replays the 2015 captures.
2. Run the [modem tests](modem.md#tests-on-the-first-board) on the first board `[TO MEASURE]`.
3. Write the ESP32-S3 firmware against the same messages.
