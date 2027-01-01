# Helping with Chlorophyll

Thanks for having a look! You do not need to be an expert: a photo, a doubt or a "this looks wrong" already helps.

**Where we are:** the board and the firmware logic are designed and partly checked in simulation. **Nothing has been built, and nothing has
run in a car.** Mistakes are still cheap to fix, so now is the best time to find them.

AI tools are used for much of the design, code and documentation. They make confident mistakes, so **review by real people matters a lot**.

## Ways to help

| You know about | What would help | Open first |
|---|---|---|
| **Circuit boards** | Review the power supply, routing, CAN and USB before we order | [Schematic (PDF)](hardware/chlorophyll-tcu/chlorophyll-tcu.pdf), [picture](docs/images/board-3d.png), [open checks](hardware/README.md#before-ordering) |
| **Your own Leaf** | Tell us whether your telematics box looks like ours | [Check your Leaf](docs/check-your-leaf.md) |
| **CAN bus** | Confirm or correct the messages, share what you measured | [The 2015 Leaf](docs/leaf-2015.md), [EV-CAN messages](docs/evcan-telemetry.md) |
| **CARWINGS, USB** | How the navigation unit talks to the original box | [USB link](docs/original-tcu/protocol-navi-usb.md), [HTTPS gateway](docs/radio-gateway.md) |
| **Firmware** | Review the logic, help with the ESP32-S3 drivers | [firmware/](firmware/README.md) |

The KiCad 10 project is `hardware/chlorophyll-tcu/chlorophyll-tcu.kicad_pro`. Its schematic and board are written by Python scripts, which
overwrite changes made in KiCad. For a circuit change, describe it in an issue: no need to redraw anything.

## Reporting something

Open an [issue](https://github.com/mguaylam/Chlorophyll/issues). Say where (file, part or page) and what bothers you. That is enough.
A source or a measurement helps: a datasheet page, a link, or the model year, the tool used and the value read.

## Changing something

1. Fork the repository and create a branch. Keep one subject per pull request.
2. Write in plain English, code comments included.
3. Mark how sure each technical claim is: `[VERIFIED: source]`, `[TO CONFIRM: source]`, `[TO MEASURE]` or `[TBD]`. "We do not know" is
   a good answer.
4. Only submit work you may share under the [GPLv3](LICENSE).

For firmware changes, run the tests from the root of the repository. They need CMake, Python 3 and a C++23 compiler, no board and no ESP-IDF:

```bash
cmake -S firmware/test/host -B firmware/build/host
cmake --build firmware/build/host
ctest --test-dir firmware/build/host --output-on-failure
```

With Podman or Docker, `firmware/test/run_all.sh` also builds the firmware and starts it in an emulator.

## Please do not post

- Your VIN, IMEI, ICCID (SIM card number), the serial number of your unit, your login or your location. Check photos **and** CAN captures.
- Firmware from Nissan, Continental or anyone else, or code copied from it.
- Pages or pictures from the service manual. Giving the page number is fine.

## Safety

**Do not wire anything to a car, or send anything on its CAN bus, because these documents say so.** Much of it is not verified. A mistake can
damage the car, drain its 12 V battery or make it unsafe. Reading documents and photos is already a real help.
