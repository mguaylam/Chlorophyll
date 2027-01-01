# Version 2: camera pictures and a fast modem link

**Status: idea for later (2026-12-31). Nothing is designed, bought or measured.** Version 1 does not wait for it, and its board does not
change for it. Goal: ask for a picture from the car's own cameras, and receive it over LTE.

## In short

- The navigation unit already digitises the camera image to show it. If its software can be changed, it could compress a picture and
  send it over the **existing USB cable**: no camera tap, no video converter.
- On the version 1 board, the slow part is then the serial port to the modem: about one second for a 50 kB picture. **That is enough for
  pictures**, so version 1 hardware can prove the idea.
- Version 2 adds a **second USB port, for the modem only**. It is worth building only if larger files or faster image sequences are wanted.

## Today and version 2

```mermaid
flowchart LR
    CAM["Cameras"] -->|"video"| NAV["Navigation unit"]
    NAV <-->|"USB, 12 Mbit/s"| ESP["ESP32-S3"]
    ESP <-->|"Serial, 460 kbit/s<br/>commands, MQTT, wake-up"| MOD["LTE modem"]
    ESP <-->|"SPI"| HOST["USB host chip<br/>version 2"]
    HOST <-->|"USB, 12 Mbit/s<br/>large transfers"| MOD
    MOD <-->|"LTE"| SRV["Server"]

    style HOST stroke:#2da44e,stroke-width:3px,stroke-dasharray:5
```

| Link | Limit | 50 kB picture |
|---|---|---|
| Navigation unit to ESP32 (USB) | 12 Mbit/s, inferred from the endpoint sizes ([protocol-navi-usb.md](protocol-navi-usb.md) §10). About 0.5 to 1 MB/s in practice (estimate) | About 0.1 s |
| ESP32 to modem, serial, **version 1** | 460 kbit/s: Quectel advises against more, because of the transistor level shifters on the card `[VERIFIED: hardware design V1.2, UART notes]`. About 46 kB/s | **About 1.1 s** |
| ESP32 to modem, USB, **version 2** | About 200 to 500 kB/s (estimate) `[TO MEASURE]` | About 0.1 to 0.25 s |
| Modem to network (LTE Cat 1 bis) | 5 Mbit/s up at best `[VERIFIED: hardware design V1.2]`, so about 600 kB/s | Depends on the network |

## Why one USB port is not enough

A USB link has one host, and devices that answer it. The navigation unit is a host, the modem is a device. The ESP32-S3 would have to be a device
for one and a host for the other at the same time, with a single USB OTG controller.

| Option | Verdict |
|---|---|
| **USB host chip on SPI**, such as the MAX3421E | **First choice.** Both links work together, and the rest of the board stays the same |
| USB switch between the two | Rejected: each change means a new USB connection, which can take longer than the picture itself |
| USB hub under the navigation unit | Rejected: the ESP32 still cannot talk to the modem through it, and the navigation unit would have to be on and do the sending |
| ESP32-P4, which has two USB OTG controllers | Kept in reserve: needs a second chip for Wi-Fi `[TO CONFIRM: datasheet]`, and a new board and firmware port |

What is known of the MAX3421E: full-speed host, SPI up to 26 MHz, 3.3 V, -40 to +85 °C
`[VERIFIED: manufacturer's datasheet, read in extracts only]`. Adafruit publishes an example with the ESP32-S3 as device on its own port and as host
through this chip, using the TinyUSB library. Its use with a Quectel modem is not shown anywhere we know of `[TO CONFIRM]`.

## Steps

Each step decides whether the next one is worth doing.

### Step 1: the navigation unit's software

Needs access to the software of the unit. No hardware.

- [ ] **Can a program read the camera image?** In some units the video goes straight to the screen. If so, this path stops here `[TBD]`
- [ ] Which cameras reach the unit: rear only, or the combined image of the Around View Monitor if the car has it `[TBD]`
- [ ] Can the camera be powered when the car is not in reverse? `[TBD]`
- [ ] Can the unit be woken when the car is parked, and how much current does it take? If not, pictures work only with the car on `[TO MEASURE]`

### Step 2: pictures with the version 1 board

Firmware only.

- [ ] A way to carry a picture over the USB link: probably through the local API of the [gateway](radio-gateway.md)
- [ ] A command and a topic in [mqtt.md](mqtt.md), with a size limit. Start with JPEG, 640 × 480, 20 to 50 kB
- [ ] Commands and alerts must keep working during the transfer: send in small pieces
- [ ] Measure the total time and the data used

**Stop here if the result is good enough.**

### Step 3: trial of the USB host chip, without a new board

The version 1 board has what a small add-on needs, in principle `[TO CONFIRM: full wiring]`:

| From | Signals | Use |
|---|---|---|
| J9 | 3.3 V, GND | Supply `[TO CONFIRM: current available]` |
| J9 | GPIO39, 40, 41, 42 | SPI: clock, data out, data in, chip select |
| J9 | GPIO6 | Interrupt. Not for chip select: it goes low for about 60 µs at power-up ([esp32-pins.md](esp32-pins.md)) |
| J8 | Pins 2 and 3, and GND | Modem USB D− and D+. **Leave pins 4 and 5 alone: 1.8 V** |

- [ ] The chip's reset: no pin is left for it, so tie it to the board's reset or use its software reset
- [ ] Detect the modem, open its data channel, and recover after an unplug, a modem restart or a failed transfer
- [ ] Measure the real speed. **Go on only if it is at least 4 times the serial port**
- [ ] Measure the sleep current (below)

This uses all of J9: no other add-on at the same time.

### Step 4: the version 2 board

- [ ] USB host chip, its crystal and protection parts on the board
- [ ] Modem USB pair at 90 Ω, short, with J8 kept for recovery. Quectel recommends a common mode choke and series resistors near the card
- [ ] A way to isolate the host chip when a computer is connected to J8: never two hosts on the pair
- [ ] New free pins for a header: J9 loses its five signals
- [ ] Corrections learned from version 1
- [ ] Full review and routing checks again

## Rules that do not change

- **The serial port stays the main link**: commands, MQTT and wake-up. If the USB part fails, the TCU works as in version 1.
- **Waking and sleeping come first.** The modem sleeps only if its USB bus is disconnected or suspended
  `[VERIFIED: hardware design V1.2, §3.2]`. Suspended costs more than disconnected: 2.08 against 1.83 mA at 3.3 V in the same conditions
  (LTE-FDD, PF = 64). So disconnect it when the car is parked.
- **The reversing image must never suffer.** Nothing is spliced into the camera wires, and the changed software must not delay that image.
- **Privacy**: pictures only on the owner's request, encrypted, sent to the owner's server. They show people and places: delete them after a
  set time.

## Other way: an added camera

If step 1 fails, a small camera module behind the windscreen, with its own ESP32, can send pictures over Wi-Fi or through J9. It does not depend
on the navigation unit, but adds a part, a supply to control, and poor images at night or behind frost. Live video is not a goal of either way.

## Sources

- Quectel EG915Q-NA & EG916Q-GL Mini PCIe hardware design V1.2
- [MAX3421E, Analog Devices](https://www.analog.com/en/products/max3421e.html)
- [USB Host FeatherWing with MAX3421E, Adafruit](https://learn.adafruit.com/adafruit-usb-host-featherwing-with-max3421e?view=all)
- [ESP32-P4 datasheet, Espressif](https://documentation.espressif.com/esp32-p4_datasheet_en.html)
