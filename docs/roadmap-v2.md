# Version 2: pictures and live video from the car

**Status: idea for later (2026-12-31). Nothing is designed, bought or measured.** Version 1 does not wait for it, and its board does not
change for it. Goal: pictures, then live video, from the car's own cameras, over LTE or the home Wi-Fi.

## In short

- **Version 2 board: ESP32-P4, ESP32-C5 for Wi-Fi 6, and the same LTE modem.** The P4 has two USB ports that work together and an H.264
  encoder. That is what the ESP32-S3 lacks.
- The navigation unit already digitises the camera image to show it. If its software can be changed, it can send the image over the
  **existing USB cable**: no camera tap.
- **The version 1 board can prove the idea first**: pictures, and perhaps a small video.
- Parked consumption should stay close to version 1: the modem dominates it, not the processor.

## The version 2 board

```mermaid
flowchart LR
    CAM["Cameras"] -->|"video"| NAV["Navigation unit"]
    subgraph TCU["Version 2"]
        P4["ESP32-P4<br/>CAN, MQTT, H.264"]
        C5["ESP32-C5<br/>Wi-Fi 6"]
        MOD["LTE modem<br/>EG916Q-GL"]
    end
    NAV <-->|"USB, 12 Mbit/s<br/>P4 is the device"| P4
    P4 <-->|"USB, 480 Mbit/s<br/>P4 is the host: video"| MOD
    P4 <-->|"Serial<br/>commands, wake-up"| MOD
    P4 <-->|"SDIO"| C5
    MOD <-->|"LTE"| SRV["Server"]
    C5 <-->|"Wi-Fi"| HOME["Home network"]

    style TCU fill:transparent,stroke:#2da44e,stroke-width:3px
```

### ESP32-P4

`[VERIFIED: datasheet v0.7, a pre-release]` unless marked:

| Need | What it offers |
|---|---|
| Two USB links at once | One high-speed OTG port (modem) and one full-speed OTG port (navigation unit), plus a USB serial port for programming |
| Video | H.264 baseline encoder, up to 1080p at 30 images/s, and a JPEG codec. Users report lower speeds on some boards `[TO MEASURE]` |
| CAN | Three TWAI controllers |
| Memory | 16 or 32 MB of PSRAM in the chip |
| Cold | -40 to +85 °C |
| Sleep | 12 µA in deep sleep, 1 µA held off, 23 to 150 mA awake, at 3.3 V |

It has no Wi-Fi: hence the second chip. Choose chip revision v3.x: the datasheet of the v1.3 revision is marked end of life.

### Wi-Fi: ESP32-C5 rather than C6

| | ESP32-C5 (first choice) | ESP32-C6 (spare choice) |
|---|---|---|
| Wi-Fi 6 | **2.4 and 5 GHz** | 2.4 GHz only |
| Link to the P4 | SDIO, Espressif's `esp_hosted` | Same, and the chip fitted on common P4 boards |
| Module with an antenna socket | ESP32-C5-WROOM-1U, -40 to +85 °C `[VERIFIED: datasheet]` | `[TO CONFIRM]` |

2.4 GHz carries further through walls, and both have it. 5 GHz helps when the car is close to the house and the 2.4 GHz band is busy. At home, video can go over Wi-Fi
and **cost no cellular data**.

## Video: what the links allow

Calculated, not measured. Data cost at CA$0.03 per MB, the Simbase price noted in [hardware.md](hardware.md).

| Path to the modem | Format | Picture | Cost |
|---|---|---|---|
| Serial, 46 kB/s (**version 1**) | JPEG pictures in a row | 320 × 240, about 4 images/s | About $0.08 per minute |
| Serial (**version 1**) | H.264 at 250 kbit/s, **if the navigation unit can encode it** | 320 × 240 to 640 × 480, 10 to 15 images/s | About $0.06 per minute |
| USB (**version 2**) | H.264 at 1 to 2 Mbit/s | 640 × 480, smooth | About $0.23 to 0.45 per minute |

- **Compression matters more than the USB speed.** With the P4's USB port the limit becomes the network: 5 Mbit/s up at best for this modem.
- **The cable from the navigation unit is the next limit**: 12 Mbit/s, inferred from the endpoint sizes
  ([protocol-navi-usb.md](original-tcu/protocol-navi-usb.md) §10), about 0.5 to 1 MB/s in practice. Raw 640 × 480 video would pass at only 1 to 2
  images/s. The unit must send **at least JPEG**, about 10 to 20 images/s, which the P4 decodes and encodes again in H.264.
- The serial port of version 1 is limited to 460 kbit/s because Quectel advises against more on this card
  `[VERIFIED: hardware design V1.2]`.

## Parked consumption

| Part | Parked |
|---|---|
| Modem | 8.7 mA awake, about 1.8 mA asleep, at 3.3 V `[VERIFIED: Quectel hardware design V1.2]`. **By far the largest** |
| ESP32-P4 | Deep sleep, 12 µA |
| ESP32-C5 | Held off by its enable pin |

So the version 1 scheme ([cellular-wake.md](cellular-wake.md)) should carry over: the P4 sleeps and the modem rings. To prove on a board: leakage
of the supplies, and the wake-up pins. The P4 wakes from deep sleep only by its low-power pins, so choose them first.

During video everything is on, and the navigation unit probably takes the most `[TO MEASURE]`. Hence a time limit when parked, and none
below the 12 V limits of version 1.

## Steps

Each step decides whether the next one is worth doing.

### Step 1: the navigation unit's software

Needs access to the software of the unit. No hardware.

- [ ] **Can a program read the camera image?** In some units the video goes straight to the screen `[TBD]`
- [ ] Can it compress it: JPEG at least, H.264 at best? `[TBD]`
- [ ] Which cameras reach the unit: rear only, or the combined image of the Around View Monitor if the car has it `[TBD]`
- [ ] Can the camera be powered when the car is not in reverse? `[TBD]`
- [ ] Can the unit be woken when the car is parked, and how much current does it take? If not, video works only with the car on `[TO MEASURE]`

If the image cannot be read, see [Other cameras](#other-cameras).

### Step 2: pictures, then a small video, with the version 1 board

Firmware only.

- [ ] A way to carry images over the USB link: probably through the local API of the [gateway](radio-gateway.md)
- [ ] A command in [mqtt.md](mqtt.md) for a picture of 20 to 50 kB: about 0.5 to 1 s to the modem. Video takes its own encrypted connection, not MQTT
- [ ] Commands and alerts keep working during the transfer
- [ ] Measure the time, the data used and the current

**Stop here if the result is good enough.**

### Step 3: trial on a desk with an ESP32-P4 development board

No new board of ours. The modem goes on the mini PCIe to USB adapter already planned for its tests. Common P4 boards carry a C6: fine for this trial.

- [ ] P4 as USB host: detect the modem, open its data channel, recover after an unplug or a modem restart
- [ ] The modem accepts USB data **while** the serial port stays in use `[TO CONFIRM]`
- [ ] Second USB port as device at the same time
- [ ] H.264 speed and quality at 640 × 480
- [ ] `esp_hosted` with a C5: speed, reconnection, and updating the C5 from the P4
- [ ] Deep sleep and wake-up currents

### Step 4: the version 2 board

- [ ] Choose between the bare P4 chip and a ready module `[TBD: modules, price, stock at JLCPCB]`. The bare chip needs several supplies and external
  flash, so a harder layout
- [ ] More layers and controlled 90 Ω pairs for the 480 Mbit/s USB link, as short as possible
- [ ] Keep from version 1: connectors, 12 V input, CAN, modem card and its serial port, modem supply switch, recovery headers
- [ ] Two antennas: LTE as in version 1, and Wi-Fi on two bands. Check the heat in the closed case
- [ ] Port the firmware: same ESP-IDF tools, but new pins, sleep and Wi-Fi link
- [ ] Corrections learned from version 1, then full review and routing checks again

## Rules that do not change

- **Climate, charging and wake-up come before video.** A video fault must never stop them.
- **The modem's serial port stays**, for commands and wake-up. USB carries video, and is disconnected when the car is parked: the modem
  sleeps only if its USB bus is disconnected or suspended `[VERIFIED: hardware design V1.2, §3.2]`, and suspended costs more (2.08 against
  1.83 mA at 3.3 V, LTE-FDD, PF = 64).
- **The reversing image must never suffer.** Nothing is spliced into the camera wires, and the changed software must not delay that image.
- **Privacy**: only on the owner's request, encrypted, to the owner's server. Images show people and places: delete them after a set time.

## Options kept or rejected

| Option | Verdict |
|---|---|
| ESP32-S3 of version 1 as the guard, and a P4 switched on only for video | **Spare plan** if the P4 or its firmware proves hard to make reliable: the version 1 firmware stays as it is, and a video fault cannot touch it |
| ESP32-S3 with a USB host chip on SPI (MAX3421E) | Spare plan for large files without video encoding. Can be tried on J9 and J8 of version 1, in principle |
| USB switch between the navigation unit and the modem | Rejected: each change means a new USB connection |
| USB hub under the navigation unit | Rejected: the processor still cannot talk to the modem through it |

### Other cameras

If the navigation unit keeps its image, the P4 also has a MIPI camera input `[TO CONFIRM: cameras supported]`: an added camera behind the windscreen needs neither the unit nor its USB
cable. It brings a part to mount, a cable, and poor images at night or behind frost.

## Sources

- [ESP32-P4 datasheet](https://documentation.espressif.com/esp32-p4_datasheet_en.html) and
  [the one for revision v1.3](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_datasheet_en.html)
- [ESP32-C5-WROOM-1 and 1U datasheet](https://documentation.espressif.com/esp32-c5-wroom-1_wroom-1u_datasheet_en.html)
- [ESP-Hosted-MCU, Espressif](https://docs.espressif.com/projects/esp-techpedia/en/latest/esp-friends/solution-introduction/multimedia/application-solution/esp-hosted-mcu.html)
- [Encoder speeds reported by users](https://esp32.com/viewtopic.php?p=154181)
- [MAX3421E, Analog Devices](https://www.analog.com/en/products/max3421e.html)
- Quectel EG915Q-NA & EG916Q-GL Mini PCIe hardware design V1.2
