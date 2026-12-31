# firmware/

Original ESP32-S3 firmware for the Chlorophyll TCU, in C++ with [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/) v6.1.1.
Only original code, licensed under GPLv3 like the rest of the repository: never any Nissan or Continental firmware.

**Status: step 3 of 4.** The whole chain, from `climate_on` to `confirmed`, works **in a simulated world only**. On the ESP32, the firmware
starts in an emulator and puts the pins in a safe state, nothing more. Nothing has run on a real board.

| Step | Content | State |
|---|---|---|
| 1 | Project, pins of the board, each pin checked | Done |
| 2 | Logic without hardware: commands, expiry, states, safety rules | Done |
| 3 | Simulated car and modem, whole chain from `climate_on` to `confirmed` | Done |
| 4 | Drivers: CAN, modem, MQTT, Wi-Fi, sleep, updates. Then measurements on the board | |

## Build and test

Nothing to install but Podman or Docker: `idf.sh` runs `idf.py` in Espressif's official container.

```bash
firmware/idf.sh build          # firmware
firmware/idf.sh size           # memory used

cmake -S firmware/test/host -B firmware/build/host      # tests on the computer, without ESP-IDF
cmake --build firmware/build/host
ctest --test-dir firmware/build/host --output-on-failure
```

GitHub Actions does the same on each pull request, plus a start in the emulator (`test/boot_in_qemu.py`).
`firmware/test/run_all.sh` runs the same checks on this computer, in the container.

`idf.sh` has no access to the serial port yet, so it cannot program a board. The board is programmed through header J4 (serial port, IO0, EN). The USB port of the ESP32 goes to the car.

## Structure

```
firmware/
├── main/                 # entry point, connects the parts together
├── components/
│   ├── board/            # pins and their safe state
│   └── core/             # every decision, without any ESP-IDF header
│       ├── command       # messages of the cmd topic
│       ├── queue         # commands waiting, kept across restarts
│       ├── rules         # expiry, 12 V battery, car on, number of commands
│       ├── leaf          # what the bus says about the car
│       ├── leaf_command  # wake, send, confirm. The only code that can make a frame to send
│       ├── messages      # result, state and link topics
│       ├── link          # cellular or Wi-Fi
│       ├── parking       # what stays on during deep sleep, and the next check-in
│       ├── tcu           # ties the parts together, one command at a time
│       └── service       # when to update, when the configuration is open
├── test/
│   ├── host/             # tests on the computer, simulation.hpp: car, modem, Wi-Fi and broker
│   ├── boot_in_qemu.py   # start in the emulator
│   └── run_all.sh        # everything GitHub Actions checks, on this computer
├── partitions.csv        # two slots of 4 MB, to return to the previous version after a bad update
├── sdkconfig.defaults    # every setting that differs from ESP-IDF's, with the reason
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

Not written yet, they come with the drivers:

- the `alert` topic, except the two alerts about the 12 V battery;
- the `link` topic. Two points to settle: `next_check_in` is only known in `plan_sleep()`, too late to publish it, and a stopped TCU has none.

## Rules

- **Logic apart from hardware.** Code that decides includes no ESP-IDF header and is tested on the computer. Code that touches the
  chip stays thin.
- **No CAN frame without a real command.** The transceiver starts in standby, where it hears but cannot transmit. The CAN driver will
  only take a `TxFrame`, and only a running command can make one. The factory TCU's periodic `46`/`86` is therefore not
  sent, although it may avoid stored fault codes ([leaf-2015.md](../docs/leaf-2015.md)).
- **Measured, not guessed.** Memory at each build, start time and free memory in the log. Currents and wake-up times on the first
  board: less than 5 mA on average in standby ([hardware.md](../docs/hardware.md#power-budget)).
- **Pins** are in one table, [pins.hpp](components/board/include/board/pins.hpp), compared with the PCB file by a test. Reasons,
  datasheets and circuit problems: [esp32-pins.md](../docs/esp32-pins.md).
- Code and comments in English.

Design: [mqtt.md](../docs/mqtt.md), [cellular-wake.md](../docs/cellular-wake.md), [leaf-2015.md](../docs/leaf-2015.md).
