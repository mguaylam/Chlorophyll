# Bench test: does the modem really sleep while connected?

**To do before ordering the PCB.** The whole "instant command" design
([mqtt.md](mqtt.md)) rests on a point that no datasheet states and that nobody seems to
have published: a SIM7600 asleep, with an Internet connection open, that wakes the ESP32
when a message arrives. If it fails, the same board still works with periodic check-ins.

## What is known

| Point | State |
|---|---|
| Asleep, the card still receives TCP and UDP | `[VERIFIED: SIMCom PCIE V1.03, 5.3.3]`, but SIMCom's sleep notes only list calls and SMS |
| 4.6 mA asleep on LTE, 17.5 mA awake and idle, at 3.3 V | `[VERIFIED: SIMCom PCIE V1.03]`, without mention of an open connection |
| Built-in MQTT client: TLS up to 1.2, several topics, keepalive sent by the modem | `[VERIFIED: SIMCom MQTT manual V1.01, AT manual V3.00]` |
| RI pulses on any message of the modem once `AT+CFGRI=1` is set (off by default) | `[VERIFIED: AT manual V3.00]` |
| WAKE# goes low and stays low until `AT+CRIRS` | Behaviour `[VERIFIED: SIMCom PCIE V1.03, 3.5]`; the command is missing from recent AT manuals `[TO MEASURE]` |
| RI and WAKE# react to an MQTT message while asleep | `[TO MEASURE]` |
| Time before the carrier drops a silent connection | Not published in Canada `[TO MEASURE]` |

**Main risk:** the card ties the modem's USB supply to its own supply, so it cannot be cut.
SIMCom's sleep note asks to cut it when the USB host cannot suspend. A LilyGO board with the
same connection stayed at 20 to 25 mA until its owner removed one part. If the card behaves
that way, standby goes over the 5 mA target.

## Equipment

| Item | Approximate price, US$ |
|---|---|
| SIM7600G-H **PCIE** card, the one meant for the car (reused later) | 40 to 100, stock is scarce |
| mini PCIe adapter with **UART, RI, DTR and WAKE# reachable** | 10 to 30 |
| ESP32-S3 development board | 15 |
| LTE antennas, SIM card | 20 |
| Current meter that averages (Nordic PPK2, 1 A limit). A multimeter is cheaper and less precise | 90 to 100 |

Prices are estimates. A LilyGO SIM7600 board can test the messages, but not the sleep
current of the PCIE card.

## Steps

Stop at the first failure: each step depends on the one before.

1. **Sleep, no connection.** USB lines open, `AT+CSCLK=1`, DTR high. Pass: 6 mA or less at 3.3 V.
2. **Sleep, connection open.** Once with the modem's MQTT client subscribed to `cmd`, once with
   a plain TCP connection. Average over 30 min or more. Pass: 8 mA or less at 3.3 V.
3. **Wake-up.** `AT+CFGRI=1`. Publish after 1, 5, 30, 60 and 120 min of silence; record RI, WAKE#
   and the delay. Pass: every message in less than 10 s.
4. **Repeat.** 100 messages at random times. Pass: 100 wake-ups of the ESP32.
5. **Carrier.** Keepalive of 5, 10, 15, 30 then 60 min, one night each. Pass: 10 min or more without loss.
6. **Failures.** 6 h without network, then one week unattended. Pass: it recovers alone, and
   10 mA or less at 3.3 V during the outage.

Note the firmware version (`AT+CGMR`): users report old versions where MQTT over TLS did not work.
