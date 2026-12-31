# ESP32-S3 pins of the TCU board

Each pin of the ESP32-S3-WROOM-1-N16R8 used by the board, checked on 2026-12-31 against the schematic, the PCB file
and the datasheets. **On paper only: no board exists yet.** The table in the firmware is
[pins.hpp](../firmware/components/board/include/board/pins.hpp); a test compares it with the PCB file at each change.

Sources: ESP32-S3 datasheet v2.2, ESP32-S3 technical reference manual (TRM) v1.8, WROOM-1 datasheet v1.8, Quectel Mini PCIe
hardware design V1.2, TI SN65HVD230 datasheet SLOS346O.

## Problems found, while the PCB can still change

Each proposal is **not applied**: the schematic is unchanged. Voltages and times are calculated, not measured.

| # | Problem | Consequence | Proposal |
|---|---|---|---|
| 1 | GPIO6 (CAN TXD) and GPIO7 (CAN RS) can both go **low for about 60 µs when the chip gets power** (datasheet, table 2-2). RS low turns the CAN driver on, TXD low makes it transmit | A pulse of up to 60 µs may reach the car's bus each time the 12 V is connected: other modules see an error, and it may wake a sleeping car. The firmware cannot prevent it | **Move CAN TXD to GPIO47** (pad 24, free): no such pulse is listed for it |
| 2 | C14, between the gate and the **output** of the modem switch (Q1, Q2), holds the gate near 0 V while the 3.3 V rises: the switch conducts although GPIO10 is low | Each time the 12 V is connected, the "off" modem gets about 2 V, below its 3.0 V minimum, with a current peak while the converter starts. With problem 4, that voltage then stays | **1 µF between `MODEM_G` and `+3V3`**. Turning on then takes about 10 ms more, turning off about 0.3 s. Check with a simulation |
| 3 | Pull-ups R35 (RI) and R54 (WAKE#) go to the permanent 3.3 V | They push up to 33 µA each into a modem without supply. Quectel asks for no current on the pins before it starts (page 15) | **Connect R35 and R54 to `+3V3_MODEM`** |
| 4 | Nothing discharges the modem supply and its 820 µF | Once the modem stops drawing current, the voltage can stay up for an unknown time, so cutting the supply may not restart it | **4.7 kΩ from `+3V3_MODEM` to ground**: 0.7 mA while the modem is on, and below 0.5 V after about 7 s. Cut for 10 s or more |
| 5 | In deep sleep, the wake source of a pin (EXT1) is only recorded if the level lasts more than 3 slow clock cycles, about 22 µs (TRM, table 10.4-3, note 2). A dominant level inside a CAN frame lasts 10 µs at most at 500 kbit/s | Waking up on CAN traffic is not guaranteed by Espressif, and the chip may not know that CAN woke it | **Lengthen the pulse on a second pin**, GPIO8 (free): Schottky diode with its cathode on RXD, 100 kΩ to 3.3 V and 2.2 nF to ground on the other side. Otherwise `[TO MEASURE]` on the first board |
| 6 | The modem's flow control is not connected. Quectel recommends it | Bytes can be lost at high speed, or while the ESP32 sleeps lightly (plan B) | Modem pin 25 (`RTS`, an **output**) to GPIO16, and GPIO48 through 120 Ω to modem pin 23 (`CTS`, an **input**). GPIO48 stays off while the modem has no supply |
| 7 | VN800PS, not fitted: needs 3.25 V to switch on (ST datasheet), while the ESP32 only guarantees 2.64 V | The 12 V output for 2011-2012 cars might not switch on | Nothing now. A transistor in front if this option is ever used |

Priority: 1 and 2, then 3, 4 and 5.

## Pins in use

"At start" is the state set by the firmware, before any driver runs.

| GPIO | Pad | Net | Use | At start | Checked |
|---|---|---|---|---|---|
| 0 | 27 | `ESP_IO0` | Boot mode, header J4 | left alone | Strapping pin, 10 kΩ to 3.3 V: normal start. Low with GPIO46 low: serial programming |
| 1 | 39 | `VBAT_SENSE` | 12 V battery / 11 | off | ADC1 channel 0, usable with Wi-Fi on. 16 V gives 1.45 V: use the 6 dB range, 1.6 V at most. Digital input off, since the voltage sits between 0 and 1 |
| 2 | 38 | `ACC_N` | ACC, low when on | input | RTC pin. 100 kΩ to 3.3 V |
| 4 | 4 | `IGN_N` | IGN, low when on | input | Same |
| 5 | 5 | `CAN_RXD` | From the transceiver | input | RTC pin, always driven, even in standby. Problem 5 |
| 6 | 6 | `CAN_TXD_MCU` | To the transceiver | high | Recessive. Problem 1 |
| 7 | 7 | `CAN_RS` | Transceiver standby | high | High: listens, **cannot transmit**. R40 keeps it high without firmware |
| 9 | 17 | `MODEM_WAKE_N` | Message bell | input | RTC pin. Open collector on the modem, R54. Problem 3 |
| 10 | 18 | `MODEM_PWR_EN` | Modem supply | low | RTC pin, so it can be held in deep sleep. R11 keeps it off at reset, but see problem 2 |
| 11 | 19 | `MODEM_RI` | Message bell | input | RTC pin. Problem 3 |
| 12 | 20 | `MODEM_DTR` | Low: wakes the modem | off | The modem pulls it up. Off while the modem has no supply |
| 13 | 21 | `MODEM_RST` | High: resets the modem | low | R36 keeps it low. Hold high 150 to 460 ms |
| 14 | 22 | `HSD_IN` | 12 V output, not fitted | pull-down | Would float otherwise |
| 15 | 8 | `HSD_STATUS` | Same | pull-down | Same |
| 17 | 10 | `MODEM_RXD_MCU` | UART1 TX, to the modem | off | Direct UART1 pin, 460 kbit/s at most (Quectel). Off while the modem has no supply |
| 18 | 11 | `MODEM_TXD_MCU` | UART1 RX, from the modem | off | Direct UART1 pin. High for about 60 µs at power-up, through 120 Ω: harmless |
| 19 | 13 | `USB_DN` | Navigation unit | off | Fixed by the chip. See below |
| 20 | 14 | `USB_DP` | Navigation unit | off | Same |
| 21 | 23 | `VBUS_SENSE` | 5 V of the navigation unit | input | 5 V gives 2.98 V, and 4.16 V is the lowest value read as 1 for certain. No ADC on this pin |
| 38 | 31 | `LED_A` | Status LED | low | Not an RTC pin: the LED is off in deep sleep |
| 43 / 44 | 37 / 36 | `PROG_TX` / `PROG_RX` | Console and programming, J4 | left alone | UART0 |

- **Free**: 3 (strapping), 8, 16, 39 to 42, 45 and 46 (strapping), 47, 48.
- **Do not use**: 35, 36 and 37, taken by the PSRAM of the N16R8. The board leaves them open, as well as 3, 45 and 46, whose
  default levels suit both normal start and serial programming.

## Rules for the firmware

- **Waking up**: ACC, IGN, CAN RXD, RI and WAKE# are all active low, with resistors on the board. One EXT1 group ("any low") covers them.
  A pin that is already low would wake the chip at once: leave it out of the group. This is the case of ACC and IGN with the car on, and
  of RI and WAKE# with the modem off.
- **An EXT1 wake-up without a recorded pin** most likely comes from CAN (problem 5).
- **USB**: at each reset, wake-ups from deep sleep included, the chip shows its own USB serial port to the navigation unit, until the firmware
  detaches it. It also pushes a little current towards the unit's 5 V through U5. So detach first, and read `VBUS_SENSE` only after.
  The unit could also use this port to restart the chip. An eFuse can turn it off for good, but it cannot be undone `[TBD]`.
- **Time**: there is no 32 kHz crystal. The internal clock drifts with temperature, so set the clock again from the network at
  each check-in, and wake up early for a planned command `[TO MEASURE]`.
