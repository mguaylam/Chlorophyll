# LTE modem: choice and first tests

**Chosen card (2026-12-30): Quectel EG916Q-GL Mini PCIe**, LTE Cat 1 bis, worldwide bands, version **with GNSS**.
Spare choices with the same pins and holes: EG915Q-NA (North America only) and EG25-GL.
Nothing has been bought or measured yet. How it wakes the car: [cellular-wake.md](cellular-wake.md).

## Why this one

- It stays near the 5 mA standby target **even if it never sleeps**. The bell does not depend on modem sleep, a point
  that nobody seems to have measured with an MQTT connection open.
- One card for every region: the same board can serve Leafs in North America, Europe or Japan
  `[TO CONFIRM: connectors of the cars sold elsewhere]`.
- It is sold as a plug-in card at a low price. If it disappoints, another card goes in the same socket.

| Card, at 3.3 V | Asleep on LTE | Awake, idle | Remarks |
|---|---|---|---|
| **EG916Q-GL** `[VERIFIED: Quectel hardware design V1.2]` | 1.3 to 1.8 mA | **8.7 mA** | Worldwide. Measured with USB disconnected, as on our board |
| EG915Q-NA `[VERIFIED: same document]` | 1.4 to 1.8 mA | 8.1 mA | North America. Telus and Bell listed for its family |
| EG25-GL `[VERIFIED: Quectel brochure V8.6]` | 2.4 mA | 22 mA | Worldwide, with 3G and 2G. Lists Telus. Must sleep. The hardware design gives 4.6 mA with USB suspended |
| SIM7600G-H `[VERIFIED: SIMCom PCIE V1.03]` | 4.6 mA | 17.5 mA | Does not fit this board. Must sleep; two owners of a board wired in a similar way were stuck at about 20 mA ([13](https://github.com/Xinyuan-LilyGO/T-SIM7600X/issues/13), [142](https://github.com/Xinyuan-LilyGO/T-SIM7600X/issues/142)) |
| Telit LE910Q1 | `[TBD]` | `[TBD]` | About US$29, in stock, more bands. Not chosen: guide not public, UART probably on other pins at 1.8 V, as on the LE910Cx |

**LTE-M** (Quectel BG95, Walter board) was considered. It saves much only when the modem listens less often, which delays
a command by up to 80 s. For an answer in seconds it uses about as much as the chosen card.

## What is known about the EG916Q-GL

| Point | State |
|---|---|
| Asleep, still receives TCP and UDP | `[VERIFIED: Quectel hardware design V1.2, 3.1]` |
| Built-in MQTT and TLS | `[VERIFIED: same document]` |
| RI and WAKE# pulse low for 120 ms on a message, with `AT+QCFG="risignaltype","physical"` | `[VERIFIED: same document, 4.5]` |
| Sleep: `AT+QSCLK=1`, DTR high or open, no active USB | `[VERIFIED: same document, 3.2]` |
| Pins: same table as the EG915Q-NA; every pin the board uses matches | `[VERIFIED: same document, table 5]` |
| LTE bands 1, 2, 3, 4, 5, 7, 8, 12, 13, 18, 19, 20, 25, 26, 28, 66 and 34, 38, 39, 40, 41. No 71 | `[VERIFIED: Quectel specification]` |
| IC (Canada), FCC, PTCRB, GCF | `[VERIFIED: specification of the bare module]`, card `[TO CONFIRM]` |
| Verizon, AT&T, T-Mobile | `[VERIFIED: Quectel brochure V8.6]` |
| **Telus, Bell, Rogers** | **Not listed**: no listing of this model found (searched again on 2026-12-31) `[TO CONFIRM: try the SIM card]` |
| Sleeps with a connection open | Reported by one user of an EG915 of unknown version, in PPP mode ([14166](https://forums.quectel.com/t/14166), read through an automatic extract on 2026-12-31) `[TO MEASURE]` |
| RI on incoming **PPP data** | **No pulse found** by the same user, who woke the microcontroller from the modem's TXD line instead. Quectel documents the pulse for its own messages (URC) only (V1.2, 4.5) |

- Quectel asks for at least **470 µF, low ESR**, on the 3.3 V input (V1.2, 3.4). C38 does it: Panasonic `6TPE470MI`,
  polymer, 18 mΩ. The 347 µF of ceramic stay next to it; ceramic alone loses capacity under voltage.
- Table 23 gives 1.8 V logic levels without naming the pins, while table 5 and the UART section say 3.3 V
  `[TO MEASURE: level of TXD on the card]`. Until then, the ESP32 must not drive the modem's inputs:
  [GPIO17, 48 and 12 stay floating](hardware.md#first-power-up).
- **Three possible bells**: RI, WAKE# and TXD. TXD already reaches GPIO18, which can wake the ESP32: see
  [cellular-wake.md](cellular-wake.md#wires-between-the-modem-and-the-esp32). None is proven on this card `[TO MEASURE]`.
- **Messages on the right port**: they must come out on the UART, not on USB. The firmware asks for it at each start, with
  `AT+QURCCFG="urcport","uart1"` `[VERIFIED: Quectel AT commands V1.1]`.
- **TLS of the modem**: version 1.2 at most, and a short list of ciphers `[VERIFIED: Quectel SSL V1.3]`. With a broker certificate that uses an
  elliptic curve key, as in many recent set-ups, check that one of them fits `[TO MEASURE]`. An RSA key is the safe choice.
- **Not said in the manuals** `[TO MEASURE]`: whether the doorbell stays connected during a PPP connection. The firmware works in both cases: it
  asks before each sleep, and connects the doorbell again if needed.

Known problems:

| Problem | Way out |
|---|---|
| TLS failing with error 579 on firmware `EG916QGLLGR01A05M04`; Quectel answered with a newer one ([55800](https://forums.quectel.com/t/55800)) | Ask for a newer firmware, update it, or let the ESP32 do the TLS ([plan B](cellular-wake.md#plan-b-all-of-mqtt-in-the-esp32)) |
| Same error on `A0.300` and `A0.301` ([60303](https://forums.quectel.com/t/60303), read through an automatic extract). On A0.301, one user's MQTT over TLS worked while plain TLS sockets and HTTPS failed; on A0.300, MQTT over TLS failed too | One user reports it gone with **A0.304**. Note the exact version (`AT+QGMR`) and test MQTT over TLS before ordering the PCB |
| Waking it with DTR reported as failing, no published solution ([52617](https://forums.quectel.com/t/52617)) | Leave it awake. The board can also reset it (PERST#) or cut its supply |

## Buying it

Read on 2026-12-30:

| Seller | Card | Price |
|---|---|---|
| [HiTech Wireless, AliExpress](https://www.aliexpress.com/item/1005011832310300.html) | EG916Q-GL, choose "MINI PCIE" and "with GNSS" | CA$54.68, shipping to Canada included, before taxes |
| [Wireless Netware](https://www.shop.wirelessnetware.ca/quectel/596-eg25-gl-mini-pcie-4752224002587.html) (Canada) | EG25-GL, the spare choice | US$95, 165 in stock |
| [Wivia](https://www.wivia.com/p/productid-661/quectel-eg915q-na-minipcie) | EG915Q-NA, `EG915QNALG-N03-MN0AA` | On request |

- The expected part number is `EG916QGLLG-N03-MN0AA` `[TO CONFIRM: seller]`. `SGNSA` and `SNNSA` are chips to solder: they do not fit.
- AliExpress sellers are not authorised distributors. Check the model and firmware on arrival (`ATI`, `AT+QGMR`).
- A **mini PCIe to USB adapter with a SIM slot** (a few dollars) checks the card, the firmware and the SIM card from a computer.
  It is also the easiest way to load a firmware. On it, before ordering the PCB:
  1. note the full firmware version (`AT+QGMR`);
  2. register on the network with the real SIM card;
  3. connect to the broker with the modem's own MQTT **over TLS**, and receive a message.

**Have the card in hand, and checked, before ordering the PCB.**

## Tests on the first board

No separate test bench: the first assembled board is the test. A multimeter in series with the 12 V supply is
enough for the currents. Start with the [first power-up](hardware.md#first-power-up).

1. **Network.** The modem registers with the chosen SIM card. Note the firmware version (`AT+QGMR`).
2. **Awake.** Parked, connected to the broker, sleep off, ESP32 asleep. Expected: about 5 mA at 12 V.
3. **Asleep.** Same with `AT+QSCLK=1`, over 30 min or more. Expected: about 2.5 mA at 12 V.
4. **Wake-up.** Publish after 1, 5, 30 and 120 min of silence. Pass: every message in less than 10 s. Do it with sleep off, then on.
   Note which of RI, WAKE# and TXD move.
5. **Carrier.** Keepalive of 5, 10 then 15 min, one night each. Pass: no lost connection at 10 min.
6. **Failures.** 6 h without network, then one week unattended. Pass: it recovers alone.

| If this fails | Then |
|---|---|
| 1 | Try the EG915Q-NA or the EG25-GL, same board |
| 3 | Leave the modem awake |
| 4, with sleep off | Plan B: MQTT in the ESP32. Then check-ins at a fixed interval, about every 10 min |
