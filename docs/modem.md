# LTE modem: choice and first tests

**Chosen card (2026-12-30): Quectel EG915Q-NA Mini PCIe**, LTE Cat 1 bis. Spare choices with the same pins:
Quectel EG25-GL and EG916Q-GL Mini PCIe. Nothing has been bought or measured yet.

## Why this one

It is the only card found that stays near the 5 mA standby target **even if it never sleeps**. The design
([mqtt.md](mqtt.md)) no longer depends on a point that nobody seems to have measured: a modem asleep
with an MQTT connection open.

| Card, at 3.3 V | Asleep on LTE | Awake, idle | Remarks |
|---|---|---|---|
| **EG915Q-NA** `[VERIFIED: Quectel Mini PCIe hardware design]` | 1.4 to 1.8 mA | **8.1 mA** | Measured with USB disconnected, as on our board |
| EG25-GL `[VERIFIED: Quectel brochure V8.6]` | 2.4 mA | 22 mA | Must sleep. The hardware design gives 4.6 mA with USB suspended |
| SIM7600G-H `[VERIFIED: SIMCom PCIE V1.03]` | 4.6 mA | 17.5 mA | Must sleep; two owners of a board wired in a similar way were stuck at about 20 mA ([13](https://github.com/Xinyuan-LilyGO/T-SIM7600X/issues/13), [142](https://github.com/Xinyuan-LilyGO/T-SIM7600X/issues/142)) |
| Telit LE910Q1 | `[TBD]` | `[TBD]` | About US$29, in stock, more bands. Not chosen: guide not public, UART probably on other pins at 1.8 V, as on the LE910Cx |

**LTE-M** (Quectel BG95, Walter board) was considered. It saves much only when the modem listens less often, which delays
a command by up to 80 s. For an answer in seconds it uses about as much as the EG915Q-NA.

## What is known about the EG915Q-NA

| Point | State |
|---|---|
| Asleep, still receives TCP and UDP | `[VERIFIED: Quectel Mini PCIe hardware design, 3.3]` |
| Built-in MQTT and TLS | `[VERIFIED: same document]` |
| RI and WAKE# pulse low for 120 ms on a message, with `AT+QCFG="risignaltype","physical"` | `[VERIFIED: same document, 3.10]` |
| Sleep: `AT+QSCLK=1`, DTR high or open, no active USB | `[VERIFIED: same document, 3.4.1]` |
| LTE bands 2, 4, 5, 12, 13, 66. No 7, no 71 | `[VERIFIED: Quectel specification]` |
| Certified in Canada (IC) and the USA (FCC), PTCRB | `[VERIFIED: Quectel specification V1.6]` |
| Verizon, AT&T, T-Mobile | `[VERIFIED: Quectel specification V1.6]` |
| Telus and Bell | Listed by the 2026 brochure for the EG915Q family, without the version `[TO CONFIRM]` |
| Rogers | Not listed `[TO CONFIRM]` |
| Sleeps with a connection open, and data wakes the microcontroller | Reported by one user of an EG915 of unknown version ([14166](https://forums.quectel.com/t/14166)) `[TO MEASURE]` |

Checked again on 2026-12-30 against the official hardware design V1.2: every pin the board uses matches.

- The EG916Q-GL has the same pin table, in the same document `[VERIFIED: V1.2, table 5]`.
- Quectel asks for at least **470 µF, low ESR**, on the 3.3 V input (V1.2, 3.4). The board has 347 µF nominal of ceramic there,
  and less in use, since ceramic loses capacity under voltage. The highest average current is 780 mA `[TO DECIDE: add a 470 µF capacitor]`.
- Table 23 gives 1.8 V logic levels without naming the pins, while the UART section says 3.3 V twice
  `[TO MEASURE: level of TXD on the card, before connecting it]`.

Known problems, on its sister the EG916Q-GL:

- TLS failing with error 579, solved by a newer firmware ([55800](https://forums.quectel.com/t/55800)). Ask for a recent one.
  Otherwise the ESP32 can do the TLS itself.
- Waking it with DTR reported as unreliable ([52617](https://forums.quectel.com/t/52617)). The firmware must be able to
  reset the modem (PERST#) or cut its supply; the board allows both.

## Buying it

On 2026-12-30 Quectel's own page showed no stock at Future, Mouser, DigiKey, Avnet and SOS electronic.
[Wivia](https://www.wivia.com/p/productid-661/quectel-eg915q-na-minipcie) (part number
`EG915QNALG-N03-MN0AA`, price on request) and [YCICT](https://www.ycict.com/eg915q-na-mini-pcie.html)
($62.18) showed it in stock `[TO CONFIRM: seller reliability, version with GNSS, firmware]`.

**Have the card in hand before ordering the PCB.**

## Tests on the first board

No separate test bench: the first assembled board is the test. A multimeter in series with the 12 V supply is
enough for the currents.

1. **Network.** The modem registers with the chosen SIM card. Note the firmware version (`AT+QGMR`).
2. **Awake.** Parked, connected to the broker, sleep off, ESP32 asleep. Expected: about 5 mA at 12 V.
3. **Asleep.** Same with `AT+QSCLK=1`, over 30 min or more. Expected: about 2.5 mA at 12 V.
4. **Wake-up.** Publish after 1, 5, 30 and 120 min of silence. Pass: every message in less than 10 s.
5. **Carrier.** Keepalive of 5, 10 then 15 min, one night each. Pass: no lost connection at 10 min.
6. **Failures.** 6 h without network, then one week unattended. Pass: it recovers alone.

| If this fails | Then |
|---|---|
| 3 | Leave the modem awake |
| 4 | Check-ins at a fixed interval, about every 10 min |
| 1 | Try the EG25-GL, same board |
