# ESP32-S3 pins of the TCU board

Each pin of the ESP32-S3-WROOM-1U-N16R8 (same pins as the WROOM-1) used by the board, checked on 2026-12-31 against the schematic, the PCB file
and the datasheets. **On paper only: no board exists yet.** The table in the firmware is
[pins.hpp](../firmware/components/board/include/board/pins.hpp); a test compares it with the PCB file at each change.

Sources: ESP32-S3 datasheet v2.2, ESP32-S3 technical reference manual (TRM) v1.8, WROOM-1 datasheet v1.8, Quectel Mini PCIe
hardware design V1.2, TI SN65HVD230 datasheet SLOS346O (replaced since by the TCAN3414, SLLSFS8A: same level on the mode pin,
but in standby its output shows nothing before a wake-up pattern).

## Problems found, while the PCB can still change

Problems 1 to 6 are **corrected in the schematic and on the PCB** since 2026-12-31. Voltages and times are calculated or simulated
(ngspice, approximate transistor models), not measured.

| # | Problem | Correction | To check on the first board |
|---|---|---|---|
| 1 | GPIO6 (CAN TXD) and GPIO7 (CAN RS) can both go **low for about 60 µs when the chip gets power** (datasheet, table 2-2): a pulse on the car's bus each time the 12 V is connected | CAN TXD moved to **GPIO47**, which has no such pulse. **R58**, 10 kΩ, keeps it recessive while the ESP32 does not drive it, deep sleep included. TI advises 1 to 10 kΩ | No pulse on the bus at power-up |
| 2 | C14, between the gate and the output of the modem switch (Q1, Q2), turned the switch on at power-up: 1.7 to 2.6 V on the "off" modem and a peak of about 1.3 A in simulation | **C39**, 1 µF between the gate and 3.3 V: less than 1 mV in simulation, even with the weakest gate threshold and C39 20 % low. The modem is on after 15 ms, and off about 0.3 s after GPIO10 goes low | Modem supply at power-up |
| 3 | The pull-ups R35 (RI) and R54 (WAKE#) fed up to 33 µA each into a modem without supply | Both go to **`+3V3_MODEM`** | |
| 4 | Nothing discharged the modem supply and its 820 µF, so cutting it might not restart the modem | **R55**, 4.7 kΩ to ground: 0.7 mA while the modem is on, below 0.5 V after 7 to 9 s | Cut for 12 s or more |
| 5 | A CAN bit (10 µs at most) is shorter than the 22 µs that the ESP32 needs to record which pin woke it (TRM, table 10.4-3, note 2) | **`CAN_WAKE_N`** on GPIO8: D12, R56 and C40 hold it low during a frame and a little after. In simulation, at least 80 µs for the shortest frame, and 29 µs at 85 °C with the highest leakage listed for D12. R57, 1 kΩ, keeps C40 from delaying `CAN_RXD`: 10 ns instead of 80. **D12 must be a small Schottky such as the BAT54W**: a power one (B5819W) leaks enough when hot to recharge C40 too early. The TCAN3414 starts showing the bus later in the frame: 39 µs or more calculated, D12's leakage when hot not included | Wake-up on the first frame, cold and hot |
| 6 | The modem's flow control was not connected. Quectel recommends it. Bytes could be lost at high speed, or while the ESP32 sleeps lightly (plan B) | Modem pin 25 (`RTS`, an **output**) to GPIO16, and GPIO48 to modem pin 23 (`CTS`, an **input**), each through 120 Ω (R59, R60): Quectel hardware design V1.2, pin table and figure 5. With a resistor on both lines, the firmware can exchange them if a card has them the other way round. Off in the modem by default, `AT+IFC` turns it on | Both directions, with `AT+IFC` on |
| 7 | VN800PS, not fitted: needs 3.25 V to switch on (ST datasheet), while the ESP32 only guarantees 2.64 V. The 12 V output for 2011-2012 cars might not switch on | **Not applied.** A transistor in front if this option is ever used | |

## Pins in use

"At start" is the state set by the firmware, before any driver runs.

| GPIO | Pad | Net | Use | At start | Checked |
|---|---|---|---|---|---|
| 0 | 27 | `ESP_IO0` | Boot mode, header [J4](cellular-wake.md#updates-and-recovery) | left alone | Strapping pin, 10 kΩ to 3.3 V: normal start. Low with GPIO46 low: serial programming |
| 1 | 39 | `VBAT_SENSE` | 12 V battery / 11 | off | ADC1 channel 0, usable with Wi-Fi on. 16 V gives 1.45 V: use the 6 dB range, 1.6 V at most. Digital input off, since the voltage sits between 0 and 1 |
| 2 | 38 | `ACC_N` | ACC, low when on | input | RTC pin. 100 kΩ to 3.3 V |
| 4 | 4 | `IGN_N` | IGN, low when on | input | Same |
| 5 | 5 | `CAN_RXD` | From the transceiver | input | Always driven. In standby: high until a wake-up pattern, then low for each dominant level longer than the filter time (0.5 to 1.8 µs) `[VERIFIED: TI SLLSFS8A, 7.4.3.1]` |
| 7 | 7 | `CAN_RS` | Transceiver standby | high | High: standby, **cannot transmit**, and only reports wake-ups. To read frames, set it low. R40 keeps it high without firmware |
| 8 | 12 | `CAN_WAKE_N` | Wake-up on CAN traffic | input | RTC pin. Low during a frame and up to 0.3 ms after. Problem 5 |
| 9 | 17 | `MODEM_WAKE_N` | Message bell | input | RTC pin. Open collector on the modem, R54 to the modem supply |
| 10 | 18 | `MODEM_PWR_EN` | Modem supply | low | RTC pin, so it can be held in deep sleep. R11 keeps it off at reset. Problem 2 |
| 11 | 19 | `MODEM_RI` | Message bell | input | RTC pin. R35 to the modem supply |
| 12 | 20 | `MODEM_DTR` | Low: wakes the modem | off | The modem pulls it up. Off while the modem has no supply |
| 13 | 21 | `MODEM_RST` | High: resets the modem | low | R36 keeps it low. Hold high 150 to 460 ms |
| 14 | 22 | `HSD_IN` | 12 V output, not fitted | pull-down | Would float otherwise |
| 15 | 8 | `HSD_STATUS` | Same | pull-down | Same |
| 17 | 10 | `MODEM_RXD_MCU` | UART1 TX, to the modem | off | Direct UART1 pin, 460 kbit/s at most (Quectel). Off while the modem has no supply |
| 18 | 11 | `MODEM_TXD_MCU` | UART1 RX, from the modem. Possible third bell | off | Direct UART1 pin. RTC pin, so it can wake the chip: see [cellular-wake.md](cellular-wake.md#wires-between-the-modem-and-the-esp32). High for about 60 µs at power-up, through 120 Ω: harmless |
| 16 | 9 | `MODEM_RTS_MCU` | UART1 CTS, from the modem's RTS | off | Low: the modem can receive. Problem 6 |
| 48 | 25 | `MODEM_CTS_MCU` | UART1 RTS, to the modem's CTS | off | Low: the modem may send. Off while the modem has no supply. Problem 6 |
| 19 | 13 | `USB_DN` | Navigation unit | off | Fixed by the chip. See below |
| 20 | 14 | `USB_DP` | Navigation unit | off | Same |
| 21 | 23 | `VBUS_SENSE` | 5 V of the navigation unit | input | 5 V gives 2.98 V, and 4.16 V is the lowest value read as 1 for certain. No ADC on this pin |
| 38 | 31 | `LED_A` | Status LED | low | Not an RTC pin: the LED is off in deep sleep |
| 47 | 24 | `CAN_TXD_MCU` | To the transceiver | high | Recessive. No pulse at power-up, R58 pulls it up. Problem 1 |
| 6 | 6 | `EXP_IO6` | Expansion header J9 | off | RTC pin, so a module can wake the chip. **Goes low for about 60 µs at power-up**: not for a signal that starts something. ADC1 |
| 39 to 42 | 32 to 35 | `EXP_IO39` to `EXP_IO42` | Expansion header J9 | off | Not RTC pins: no wake-up from deep sleep. Any digital use: serial port, I²C, SPI. Also the chip's JTAG pins |
| 43 / 44 | 37 / 36 | `PROG_TX` / `PROG_RX` | Console and programming, J4 | left alone | UART0. Pin 1 of J4 is the board's 3.3 V: [leave it open](cellular-wake.md#updates-and-recovery) |

- **Free**: 3, 45 and 46, all strapping pins.
- **Do not use**: 35, 36 and 37, taken by the PSRAM of the N16R8. The board leaves them open, as well as 3, 45 and 46, whose
  default levels suit both normal start and serial programming.

## Rules for the firmware

- **First board**: GPIO17, 48 and 12 stay floating until the modem's TXD is measured at 3.3 V ([first power-up](hardware.md#first-power-up)).
- **Waking up**: ACC, IGN, CAN_WAKE_N, RI and WAKE# are all active low, with resistors on the board. One EXT1 group ("any low") covers them.
  The modem's TXD (GPIO18) is in it too, as a third message bell: a Quectel forum user saw no RI pulse for data on an open connection
  `[TO MEASURE]`. The first bytes are lost, which does not matter for a bell. Its pulses are not made longer: keep the UART at 115,200
  bit/s or less before sleep, where a line end holds TXD low for about 35 µs (22 needed). Count a wake-up without a recorded pin as a
  ring, and turn off the other messages of the modem before sleep: each one would ring.
  A pin that is already low would wake the chip at once: leave it out of the group. This is the case of ACC and IGN with the car on, and
  of RI, WAKE# and TXD with the modem off.
- **After three crashes in a row**, the TCU rests for an hour, modem off: a faulty firmware must not empty the 12 V battery.
- **After deep sleep**, GPIO10 must be high **before** its hold is released, or each message would cut the modem.
- **12 V voltage**: read it with the factory calibration of the ADC, which is in the eFuses.
- **Before deep sleep**, wait until `CAN_WAKE_N` is high, but not for ever: if the bus stays busy with the car off, sleep without this pin in the group,
  with a timer to add it again.
- **Flow control**: only during a PPP connection. It is turned off in the modem too before deep sleep: TXD is a bell, and GPIO48, which is not an
  RTC pin, would have to stay low. Before a light sleep (plan B), set GPIO48 high so that the modem keeps its bytes until the ESP32 is awake.
- **Cutting the modem**: shut it down with its AT command first. Wait 12 s after GPIO10 goes low before turning it on again. This also
  applies after a crash or an update, which cut it without notice.
- **USB**: at each reset, wake-ups from deep sleep included, the chip shows its own USB serial port to the navigation unit, until the firmware
  detaches it. It also pushes a little current towards the unit's 5 V through U5. So detach first, and read `VBUS_SENSE` only after.
  The unit could also use this port to restart the chip. An eFuse can turn it off for good, but it cannot be undone `[TBD]`.
- **Time**: there is no 32 kHz crystal. The internal clock drifts with temperature, so set the clock again from the network at
  each check-in, and wake up early for a planned command `[TO MEASURE]`.
