# references/

External resources. **Nothing proprietary is mirrored here** — links only.
Do not commit firmware images, service manual PDFs, or captures to this
repository.

## Upstream projects

| Resource | Link | Notes |
|---|---|---|
| nissan-leaf-tcu | https://github.com/developerfromjokela/nissan-leaf-tcu | TCU reverse engineering, firmware analysis. Primary upstream reference. Proprietary binaries live there, not here. Full-image analysis used commit `0839d9de` (2026-10-15): `firmware-06.42/` 16 MB dump, SHA-256 `9be9a1a00145c98793cd4ef61df2886f0b1fc467510a22c28a1b13d581ea420a` (MY2013 EU unit, SW 06.42R). Its `CAN.md` and the configurator profile `configapp-android/…/nissanleaftelematics/profiles/Continental2012.kt` document the UDS service used to configure a stock TCU (see docs/stock-tcu-coding.md). |
| OpenCARWINGS | https://github.com/developerfromjokela/opencarwings | Self-hosted CARWINGS-compatible server. Source of truth for the server protocol. Includes `test_server.py` (Phase 0 oracle). |

## Vehicle documentation

| Resource | Link / location | Notes |
|---|---|---|
| 2015 Leaf NAM service manual | AM-0ZE0-U0-0002-15, rev. June 2014 — owned copy, not redistributable | Sections used so far: AV (TELEMATICS SYSTEM: wiring diagram AV-529+, connector tables AV-538/540, DTC/circuit diagnosis AV-585..591), PG (harness connector list PG-53) |
| OVMS — Nissan Leaf plugin | https://github.com/openvehicles/Open-Vehicle-Monitoring-System-3/tree/master/vehicle/OVMS.V3/components/vehicle_nissanleaf | Source code (`src/vehicle_nissanleaf.cpp`) and `docs/index.rst` for the 2011–2017 Leaf: CAN decode, remote-command frames on 0x56E, wake-up sequence, "EV System Activation Request", TCU-unplugged procedure. Commit `bdad08e7` (2026-12-27), MIT licence. Used in docs/evcan-telemetry.md. |
| leaf_can_bus_messages | https://github.com/dalathegreat/leaf_can_bus_messages | AZE0 / ZE0 / ZE1 DBC files (`EV-can_AZE0.dbc`, `CAR-can_AZE0.dbc`, QC-CAN), README with the OBD diagnostic CAN pairs. Commit `6eca0f8d` (2026-07-06), GPL-3.0. Used in docs/evcan-telemetry.md. |
| Nissan Leaf car-hacking wiki — TCU page | https://nissanleaf.carhackingwiki.com/index.php/Telematics_Control_Unit_(TCU) | Third-party M67 (NAM) pin table, labelled for the "4G TCU variant" — differs from the service manual, see docs/pinout.md `[TO CONFIRM]` |
| MyNissanLeaf forum | https://mynissanleaf.com | CAN bus docs, TCU threads, 12V battery drain data. Cite specific threads in docs/ when used. |
| LeafSpy field docs | `[TBD: pin exact links as IDs are confirmed]` | Optional third cross-check before promoting an EV-CAN offset to VERIFIED. |

## Original TCU hardware

| Resource | Link | Notes |
|---|---|---|
| FCC filing LHJGNOV1N | https://fcc.report/FCC-ID/LHJGNOV1N | 2G TCU (GNOV1N), Continental NOVANTO platform. Upstream notes: Freescale MC9S12XEQ512 (CAN) + Infineon PMB8876 (baseband/app), Nucleus RTOS `[TO CONFIRM: nissan-leaf-tcu device/README.md]` — confirmed by the firmware analysis, see docs/stock-tcu-platform.md |
| TCU teardown thread | https://mynissanleaf.com/threads/tcu-teardown.34309/ | UART pinout (majbthrd, 2023); MCU marked MC9S12XEQ512VAL with a standard BDM header `[TO CONFIRM: forum post]` |

## Security research

| Resource | Link | Notes |
|---|---|---|
| DEF CON 25 — "Driving down the rabbit hole" | https://www.youtube.com/watch?v=5QBOmr_ZyLo | Mickey Shkatov, Jesse Michael, Oleksandr Bazhaniuk |

## Hardware datasheets

| Resource | Link | Notes |
|---|---|---|
| ESP32-S3-WROOM-1 | https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf | MCU module |
| SIMCom A7670 | `[TBD: exact variant first — see docs/hardware.md]` | LTE Cat-1 modem |
| SN65HVD230 | https://www.ti.com/lit/ds/symlink/sn65hvd230.pdf | CAN transceiver |

## Citation rule

Every fact imported into `docs/` must cite its source here (or inline) and
carry a status marker — see
[docs/reverse-engineering.md](../docs/reverse-engineering.md). For facts read
in the firmware, the inline marker names the function address
(`[VERIFIED: decomp @0xA0xxxxxx]`, SW 06.42R) and the dump is the one pinned
above.
