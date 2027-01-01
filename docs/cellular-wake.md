# Waking the parked car over cellular

**Status: written in the firmware, tried with a simulated modem only (2027-01-01). Nothing is measured yet.**

This page describes how an MQTT message reaches a parked, sleeping TCU. The messages themselves are in
[mqtt.md](mqtt.md), the modem in [modem.md](modem.md), the currents in [hardware.md](hardware.md#power-budget).

## The idea

The cellular modem never leaves the network. It holds one MQTT connection open, like a phone waiting for a
notification. Any message on that connection pulls a wire, and the wire wakes the ESP32.

```mermaid
sequenceDiagram
    participant A as App
    participant B as MQTT broker
    participant M as Modem EG916Q-GL
    participant E as ESP32-S3
    participant C as Car (EV-CAN)

    Note over M: Doorbell connected
    Note over E: Deep sleep
    A->>B: publish climate_on on cmd
    B->>M: message (doorbell client)
    M->>E: RI and WAKE# low for 120 ms
    Note over E: Wakes up
    E->>B: connects through the modem, own client, persistent session
    B->>E: climate_on, kept by the broker
    E->>B: result: received
    E->>C: wakes the car, sends the command
    C->>E: climate is on
    E->>B: result: confirmed, state
    Note over E: Back to deep sleep
```

The sender only publishes the command. It never needs to know whether the car sleeps. No SMS, no logic in the broker.

## Who does what

There are **two MQTT clients**, and both use the same modem and SIM card.

| | Doorbell | Car |
|---|---|---|
| MQTT and TLS run in | the modem | the ESP32 |
| Path through the modem | its built-in MQTT client | a plain TCP connection; the modem only carries encrypted bytes |
| Connected | all the time while parked | only when awake |
| Subscribed to | `cmd` | `cmd` |
| Broker session | clean | persistent: QoS 1 commands wait for it |
| What a message does | rings, nothing more | is stored, acknowledged and run |
| Secrets it holds | an account that can only read `cmd` | the car's own account |

A bell that is lost, repeated or early does no harm: the command is waiting in the broker for the second client.

## What stays on while parked

| Part | State | Wakes up on |
|---|---|---|
| Modem | Registered on LTE, connected to the broker. **Awake** (8.7 mA at 3.3 V) or asleep (1.8 mA) `[VERIFIED: Quectel hardware design V1.2]` | Network paging, or DTR low |
| ESP32-S3 | Deep sleep, holding the modem supply on (GPIO10) | RI, WAKE#, modem TXD, CAN, ACC, IGN, timer |
| CAN transceiver | Standby: shows nothing until it recognises a wake-up pattern, then a low level for each dominant level long enough | Any frame at 500 kbit/s contains the pattern `[VERIFIED: TI SLLSFS8A, 7.4.3.1]` |

**Start with the modem awake.** The bell then depends on nothing unproven: about 5 mA for the whole board at 12 V
(estimate). Modem sleep is an optimisation, turned on only after the
[tests](modem.md#tests-on-the-first-board) pass, because one owner could not wake this model with DTR
([52617](https://forums.quectel.com/t/52617)).

## Wires between the modem and the ESP32

| Signal | Card pin | ESP32 | Use |
|---|---|---|---|
| RI | 17 | GPIO11 | Bell, 120 ms low pulse |
| WAKE# | 1 | GPIO9 | Same bell, second path |
| TXD / RXD | 13 / 11 | GPIO18 / GPIO17 | Commands and data, 3.3 V. TXD is also a possible third bell |
| DTR | 31 | GPIO12 | Low: wakes the modem |
| PERST# | 22 | GPIO13, through Q6 | Hardware reset |
| 3.3 V supply | 2, 39, 41, 52 | GPIO10, through Q3, Q1 and Q2 | Cuts the modem completely |

RI and WAKE# pulse only after `AT+QCFG="risignaltype","physical"` `[VERIFIED: Quectel hardware design V1.2]`.
Quectel describes this pulse for the modem's own messages (URC), such as those of its MQTT client. For incoming PPP data, one user
of an EG915 found none ([14166](https://forums.quectel.com/t/14166)).

**TXD as an extra bell** `[TO MEASURE]`: any text the modem sends makes TXD go low, and GPIO18 can wake the ESP32 from deep sleep. That user did
the same with another microcontroller. No change to the board:

- at 115,200 bit/s, each CR or LF holds the line low for about 35 µs, against the 22 µs the ESP32 needs to record the pin (calculated). At 460,800 bit/s it is too short;
- the first bytes are lost. That is fine for a bell: the command waits in the broker;
- the messages must go to the UART ([modem.md](modem.md#what-is-known-about-the-eg916q-gl));
- flow control is only on during a PPP connection: with it, GPIO48 would have to stay low during sleep, or the modem would keep its bytes.

## Life of a parked TCU

```mermaid
stateDiagram-v2
    [*] --> Online: car on or charging
    Online --> Parked: car asleep, state published, doorbell connected
    Parked --> Awake: bell, check-in timer, CAN, ACC or IGN
    Awake --> Parked: queue empty
    Awake --> Online: car on or charging
    Awake --> Saving: 12 V low, long parking or no network
    Saving --> Awake: check-in timer, CAN, ACC or IGN
    Awake --> Stopped: 12 V below 11.6 V
    Stopped --> Awake: CAN, ACC or IGN
```

- **Online**: the ESP32 client stays connected, commands are immediate. No doorbell.
- **Parked**: only the doorbell is connected. The modem sends its own keepalive, about every 10 min `[TO MEASURE: carrier]`.
- **Awake**: the ESP32 connects, empties its queue, runs the commands, checks that the doorbell is still
  connected, then sleeps.
- **Saving**: modem supply cut between check-ins. The TCU is only reachable at those, announced in `link`: a command waits for the next one.
  A stored car stays watched.
- **Stopped**: only the car wakes the TCU up.

| When | Check-ins |
|---|---|
| Parked | every 15 min, and the doorbell |
| No network | every 30 min |
| Not used for 7 days, then 14 days | every hour, then every 6 h |
| 12 V below 12.0 V | every hour |
| 12 V below 11.8 V | once a day. The owner gets an alert, commands are refused |
| 12 V below 11.6 V | none, after a last alert. Without network, it is tried again once a day, three times |

Voltages are at rest: with the car on or awake, a level can only get better. They are about 50, 30 and 20 % of charge for a lead-acid battery. Each level is left 0.3 V above its limit. **No published value
says when a Leaf no longer starts** `[TO MEASURE: car]`.

If the TCU has found no network since the 12 V was connected, it tries less and less often, down to every 6 h (proposal).

While the car is not used, the TCU stays awake for 3 min at most (proposal), whatever the network and the server do, and then 90 s at most for the modem
to get ready.

Before each deep sleep, in this order: publish `state`, `battery` and `link`, leave the broker, end the PPP connection, confirm that the doorbell is
connected and subscribed, check that RI, WAKE# and the modem's TXD are high, arm the timer. If a command rings in between, the ESP32 only sleeps for 5 s.
If the doorbell cannot be armed, the modem is shut down, and only the check-ins are left. A command sent after the ESP32 left the broker and before
the doorbell is subscribed does not ring: it waits for the next check-in.

## When something fails

| Failure | What covers it |
|---|---|
| Bell missed | Check-in about every 15 min: the command waited in the broker |
| Doorbell disconnected, and the modem knows it | Its message wakes the ESP32, which connects it again. After too many rings, only the check-ins are left |
| Connection dead, nobody knows | Seen at the next keepalive or check-in |
| Modem does not answer | PERST#, at most once at first, then after 10 min, 30 min and every hour, as Quectel advises. Supply cut at the next sleep |
| Modem TLS broken (error 579, [several firmware versions](modem.md#what-is-known-about-the-eg916q-gl)) | Update the modem, or use plan B below |
| Broker down | Longer and longer waits, so the 12 V battery is not drained |
| ESP32 firmware stuck | Hardware watchdog |
| Failed update | See [Updates and recovery](#updates-and-recovery) |

## Plan B: all of MQTT in the ESP32

If the modem's own MQTT or TLS client proves unreliable, the ESP32 can do **everything**: MQTT, TLS and the keys. The
modem is then only a radio that holds one TCP connection. One client instead of two, on the same board: only firmware changes.

| | Doorbell (first choice) | Plan B |
|---|---|---|
| ESP32 while parked | Deep sleep | Light sleep: the TLS session must stay in memory |
| Keepalive | Sent by the modem alone | ESP32 wakes for each one |
| Delay after the message arrives | A new connection, 3 to 7 s (estimate) | Almost none |
| Bell | RI and WAKE# on a URC | Not RI with PPP, according to one user: TXD `[TO MEASURE]` |
| Extra current | None | About 0.1 to 0.2 mA at 12 V (estimate) |
| Depends on the modem's MQTT and TLS | Yes | **No** |

Both are to be tried on the first board `[TO MEASURE]`.

## Updates and recovery

| What | Normal way | Emergency way |
|---|---|---|
| **ESP32** | Wi-Fi only, car off and 12 V above 12.2 V (proposal), signed images, two slots with return to the previous one | Header **J4**: serial port, EN and IO0. The chip's boot loader is in ROM, so this works even with an empty or broken flash |
| **Modem** | Difference package from Quectel (DFOTA): the ESP32 receives it over Wi-Fi and passes it on through the serial port | USB, on header **J8**, or on a mini PCIe to USB adapter after removing the card |

About the ESP32, in the [firmware](../firmware/README.md#signing):

- The owner joins the Wi-Fi of the TCU, `Chlorophyll-XXXX`, and opens `http://192.168.4.1`.
  **The first time, this Wi-Fi is open**: no password to look for. The page proposes one, which the owner can change, and the Wi-Fi asks for it
  from then on. Forgotten: it is written on the serial port (J4) each time this Wi-Fi opens.
- Do the first setup at home rather than in a public place: until it is saved, anyone in range can join, and could read the passwords
  typed in the page. The update itself is safe: it must be signed.
- **Updates from GitHub**: at the press of a button, never alone, the TCU looks for the latest [release](../firmware/README.md#releases) through its Wi-Fi
  network, over HTTPS. The phone needs no internet. A file from the phone works too.
- The page takes the settings and the signed firmware. It never shows a saved password. A password is forgotten when its network or broker changes.
- No command starts during an update: they wait for the restart.
- **A new firmware is on trial.** It is kept once it runs for 30 s and reached the broker, or was reached by the page. After 10 min without that, or
  at any crash or 12 V cut before, the previous one comes back.

About the modem:

- **The modem has no Wi-Fi link of its own.** "Over Wi-Fi" means that the ESP32 receives the file. Quectel's guide for this family
  describes loading a package from the host with `AT+QFOTADL` `[TO CONFIRM: read in extracts only, and test on the card]`.
- Quectel makes a package for **one exact pair** of old and new versions, on request to its support. There is no public
  download page known to us.
- Its guide warns that a failed update may not be recoverable. The ESP32 must check the package, the starting version
  (`AT+QGMR`) and the 12 V voltage first, and never cut the supply during the update. Do it rarely, and next to the car.
- A complete image is loaded over USB, from a computer. The ESP32 cannot do that on this board.
- **Limit**: the module's forced download pin (`USB_BOOT`) is not on the mini PCIe connector
  `[VERIFIED: hardware design V1.2, table 5]`. If the modem no longer starts far enough to be seen on USB, replace the card.

**J4**, a six-pin header for a 3.3 V USB to serial adapter:

| J4 | Signal | |
|---|---|---|
| 1 | The board's own 3.3 V | **Leave it open while 12 V is present**: the adapter's 3.3 V would fight the board's converter |
| 2 | GND | |
| 3 / 4 | Board TX / RX | To the adapter's RX / TX, 3.3 V |
| 5 / 6 | EN / IO0 | Reset / boot mode |

The simplest rule: power the board from 12 V and never connect pin 1.

**J8**, a five-pin header on the top edge of the board, soldered by hand, reachable with the card in place:

| J8 | Signal | Level |
|---|---|---|
| 1 | GND | |
| 2 / 3 | USB D− / D+ | USB |
| 4 / 5 | Modem debug TX / RX | **1.8 V only: 3.3 V may damage the modem** |

Do not connect the 5 V of a USB cable: the board feeds the modem from its own 12 V input, and the ESP32 must be running to switch it on.
