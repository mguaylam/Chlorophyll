# firmware/

Original ESP32-S3 firmware for the Chlorophyll TCU, in C++ with [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/) v6.1.1.
Only original code, licensed under GPLv3 like the rest of the repository: never any Nissan or Continental firmware.

**Status: step 4 started.** The whole chain, from `climate_on` to `confirmed`, works **in a simulated world only**. The drivers of the board are
written, and start in an emulator. There, the firmware also gets its settings from its own web page, talks to a real MQTT broker over TLS and
updates itself. **Nothing has run on a real board.**

| Step | Content | State |
|---|---|---|
| 1 | Project, pins of the board, each pin checked | Done |
| 2 | Logic without hardware: commands, expiry, states, safety rules | Done |
| 3 | Simulated car and modem, whole chain from `climate_on` to `confirmed` | Done |
| 4a | Drivers of the board: CAN, 12 V voltage, ACC and IGN, flash, deep sleep | Written, not tried on hardware |
| 4b | Wi-Fi, MQTT, clock | MQTT and clock tried in the emulator, Wi-Fi only compiled |
| 4c | Configuration page, updates | Tried in the emulator, the Wi-Fi access point only compiled |
| 4d | Modem: connection and doorbell | Tried in the emulator with a simulated modem that follows the manuals, never with a real one |
| 4e | Navigation unit: its modem, CARWINGS over HTTPS | Tried in the emulator with a real OpenCARWINGS, USB only compiled |
| 5 | Measurements on the board, then on the car | |

## Build and test

Nothing to install but Podman or Docker: `idf.sh` runs `idf.py` in Espressif's official container.

```bash
firmware/idf.sh build          # firmware
firmware/idf.sh size           # memory used

cmake -S firmware/test/host -B firmware/build/host      # tests on the computer, without ESP-IDF
cmake --build firmware/build/host
ctest --test-dir firmware/build/host --output-on-failure
```

GitHub Actions does the same on each pull request, plus a start in the emulator (`test/boot_in_qemu.py`). That one
needs a build of its own: no ADC, and signed with a throwaway key.
`firmware/test/run_all.sh` runs the same checks on this computer, in the container, and four more. In `test/talk_to_broker.py`, the
firmware in the emulator talks to Mosquitto. They need `openssl` and Python on the computer. The first checks that:

- a command is in flash before the broker is told so, and otherwise comes back after a reconnection;
- a message that is not a command, or is far too long, is refused;
- the TCU says `sleeping`, then leaves cleanly;
- a broker with the wrong certificate gets nothing.

`test/use_the_page.py` plays the phone of the owner: settings of a new TCU, updates that must be refused (not signed, signed by someone else,
damaged), and a 12 V cut while a new firmware is on trial. A small server also plays GitHub: release without a firmware, download cut in the middle,
then a good one. The emulator itself sometimes crashes when the flash is written (`Bad ram pointer`): only then, the test starts again, and says so.

`test/play_the_unit.py` plays the navigation unit: it asks for the VIN, dials, and logs in to a real OpenCARWINGS over HTTPS, in its own container
(1.6 GB, downloaded the first time). It also checks that the unit reaches nothing else, and that the VIN and passwords are not in the log.

`test/play_the_modem.py` plays the cellular modem, its PPP connection and its doorbell. It checks that a command arrives over cellular, that a
lost connection comes back, that the doorbell is armed before deep sleep, and that the Wi-Fi takes over when the modem finds no network.

### Signing

A TCU only accepts updates signed with the same key as the firmware it runs, and **an unsigned firmware does not start**. So there are two ways:

- **Use the releases of this project.** Load `chlorophyll-first-load.bin` once through J4, at address 0. Later, the button *Look for an update* of the
  configuration page finds the next release on GitHub, and installs it through Wi-Fi. Nothing is installed without that button.
- **Build and sign your own**, with your own key. The releases of this project are then refused. For the button to find yours, change
  `CHLOROPHYLL_RELEASES` in `idf.py menuconfig`.

```bash
firmware/sign.sh --new-key     # once. Keep a copy elsewhere: without this key, only J4 can update the TCU
firmware/idf.sh build
firmware/sign.sh               # gives firmware/build/chlorophyll-signed.bin
```

Load `chlorophyll-signed.bin`, not `chlorophyll.bin`, the first time too. No eFuse is burnt: someone with the box open can still load anything.

### Releases

`git tag v1.2.3 && git push origin v1.2.3`, on a commit of `main`, starts `.github/workflows/release.yml`: same checks as a pull request, build,
then signature and publication **once the owner approves it on GitHub**. Hardware releases need another form of tag, and must not be marked as the latest.

To set it up once:

1. Create the key with `firmware/sign.sh --new-key`, and keep a copy offline: GitHub never shows a secret again.
2. In the settings of the repository, *Environments*, create `release`: the owner as *required reviewer*, and only the tags `v*`.
3. `gh secret set SIGNING_KEY --env release < ~/.config/chlorophyll/signing_key.pem`

**Whoever controls that key and the GitHub account can offer a firmware to every TCU that uses the releases**, and a firmware can command the car. Two-factor
authentication on the account is a must. A lost or stolen key cannot be replaced over Wi-Fi with confidence: load a firmware with a new one through J4.

`idf.sh` has no access to the serial port yet, so it cannot program a board. The board is programmed through header J4 (serial port, IO0, EN). The USB port of the ESP32 goes to the car.

### Cellular modem

Off by default. To turn it on, in the configuration page: *A modem with its SIM card is fitted*, the APN if the SIM card does not give it, and
the [account of the doorbell](../docs/mqtt.md#broker-requirements). The SIM card must not ask for a PIN. The log on J4 gives the version of the modem's own firmware.

**On a first board, do not turn it on before the modem's TXD is measured** ([first power-up](../docs/hardware.md#first-power-up)). A special build
only gives the modem its supply: *Only turn the modem on* in `idf.py menuconfig`.

### Navigation unit

Off by default: no real unit has been tried. To turn it on, in the configuration page: VIN, identifier of the factory TCU, address of your
OpenCARWINGS, and the key that your server expects in `Authorization: Bearer`. The log on J4 gives the name of each AT command that the
firmware refused, without its content: **with a real unit, this is the first thing to note**. Design: [radio-gateway.md](../docs/radio-gateway.md).

## Structure

```
firmware/
├── main/                 # entry point, connects the parts together
├── components/
│   ├── board/            # pins and their safe state
│   ├── drivers/          # CAN bus, car inputs, flash, deep sleep, modem, Wi-Fi, MQTT, web page, updates: thin, the decisions are in core
│   └── core/             # every decision, without any ESP-IDF header
│       ├── command       # messages of the cmd topic
│       ├── unit_modem    # AT commands of the navigation unit
│       ├── gateway       # where its requests may go, and how they are rewritten
│       ├── presence      # the periodic byte that the car expects from its TCU
│       ├── queue         # commands waiting, kept across restarts
│       ├── rules         # expiry, 12 V battery, car on, number of commands
│       ├── leaf          # what the bus says about the car
│       ├── leaf_command  # wake, send, confirm. The only code that can make a frame to send
│       ├── messages      # result, state and link topics
│       ├── link          # cellular or Wi-Fi
│       ├── modem_dialog  # AT commands for the cellular modem: connection, doorbell, power off
│       ├── parking       # what stays on during deep sleep, and the next check-in
│       ├── wake          # what ends deep sleep, contacts that bounce
│       ├── kept          # memory that survives a crash, believed only if it is whole
│       ├── settings      # broker, Wi-Fi, certificate: what the owner enters
│       ├── departure     # says "sleeping", leaves the broker, gets the modem ready, then sleeps
│       ├── tx_line       # frames on their way to the bus, one at a time
│       ├── tcu           # ties the parts together, one command at a time
│       ├── wifi_choice   # which Wi-Fi network to try, and when to leave it
│       ├── page          # what the configuration page receives and shows
│       └── service       # when to update, whether to keep it, when the configuration is open
├── test/
│   ├── host/             # tests on the computer, simulation.hpp: car, modem, Wi-Fi and broker
│   ├── build_for_emulator.sh
│   ├── boot_in_qemu.py   # start in the emulator
│   ├── talk_to_broker.py # the emulator and a real broker, with emulator_with_network.py
│   ├── play_the_modem.py # a cellular modem, its network and its doorbell
│   ├── play_the_unit.py  # the navigation unit and a real OpenCARWINGS, with unit_network.py and opencarwings.py
│   ├── use_the_page.py   # the configuration page and updates, in the emulator
│   └── run_all.sh        # everything GitHub Actions checks and more, on this computer
├── partitions.csv        # two slots of 4 MB, to return to the previous version after a bad update
├── sdkconfig.defaults    # every setting that differs from ESP-IDF's, with the reason
├── sign.sh               # signs the firmware, for the first load and for updates
└── idf.sh                # idf.py in the container
```

`sdkconfig` is generated: change `sdkconfig.defaults`, then delete `sdkconfig`.

## The simulated world

`test/host/simulation.hpp` plays a parked Leaf, the modem, a Wi-Fi network and the broker, and goes through hours of deep sleep in a fraction of a second.
Messages take time, and those on their way are lost with the connection, at deep sleep and when the power is cut.
The tests check, among others:

- a parked night: about 40 check-ins and **not one frame** to the car;
- the 12 V cut at any moment of a command, every 70 ms: it runs at most once, and its end always reaches the broker;
- an old command after two hours without network: `expired`, the heater stays off;
- a lost bell, no cellular, a planned command without network, a car that does not answer, a flash that fails;
- a car stored all winter: watched, then left alone before the 12 V battery is empty;
- a flood of commands or rings, or a connection that comes and goes: the TCU still sleeps.

The simulated car does what the docs say. What they mark as unknown, such as the frame that wakes a 2015 car, stays to be tested on the car.

Not written yet: the `alert` topic, except the two alerts about the 12 V battery.

## Rules

- **Logic apart from hardware.** Code that decides includes no ESP-IDF header and is tested on the computer. Code that touches the
  chip stays thin.
- **The car decides when to talk.** Only a command of the owner may wake the car. Otherwise, the TCU only sends the periodic byte of the
  factory one, and only while the car says that it stays awake ([rules](../docs/leaf-2015.md#rules-for-the-replacement)). The rest of the time, the
  CAN controller is in listen-only mode: neither frames nor acknowledgements. During deep sleep and at start, the transceiver is in standby too.
  The driver only takes a `TxFrame`, and only a command or this periodic byte can make one.
- **Measured, not guessed.** Memory at each build, start time and free memory in the log. Currents and wake-up times on the first
  board: less than 5 mA on average in standby ([hardware.md](../docs/hardware.md#power-budget)).
- **Pins** are in one table, [pins.hpp](components/board/include/board/pins.hpp), compared with the PCB file by a test. Reasons,
  datasheets and circuit problems: [esp32-pins.md](../docs/esp32-pins.md).
- Code and comments in English.

Design: [mqtt.md](../docs/mqtt.md), [cellular-wake.md](../docs/cellular-wake.md), [leaf-2015.md](../docs/leaf-2015.md).
