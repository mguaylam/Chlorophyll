# references/

External resources. **Nothing proprietary is mirrored here** — links only.
Do not commit firmware images, service manual PDFs, or captures to this
repository.

## Upstream projects

| Resource | Link | Notes |
|---|---|---|
| nissan-leaf-tcu | https://github.com/developerfromjokela/nissan-leaf-tcu | TCU reverse engineering, firmware analysis. Primary upstream reference. Proprietary binaries live there, not here. Full-image analysis used commit `0839d9de` (2026-10-15): `firmware-06.42/` 16 MB dump, SHA-256 `9be9a1a00145c98793cd4ef61df2886f0b1fc467510a22c28a1b13d581ea420a` (MY2013 EU unit, SW 06.42R). Its `CAN.md` and the configurator profile `configapp-android/…/nissanleaftelematics/profiles/Continental2012.kt` document the UDS service used to configure a stock TCU (see docs/original-tcu/stock-tcu-coding.md). |
| OpenCARWINGS | https://github.com/developerfromjokela/opencarwings | Self-hosted CARWINGS-compatible server. Source of truth for the server protocol. Includes `test_server.py` (Phase 0 oracle). |

## Vehicle documentation

| Resource | Link / location | Notes |
|---|---|---|
| 2015 Leaf NAM service manual | AM-0ZE0-U0-0002-15, rev. June 2014 — owned copy, not redistributable | Sections used so far: AV (TELEMATICS SYSTEM: wiring diagram AV-529+, connector tables AV-538/540, DTC/circuit diagnosis AV-585..591), PG (harness connector list PG-53) |
| OVMS — Nissan Leaf plugin | https://github.com/openvehicles/Open-Vehicle-Monitoring-System-3/tree/master/vehicle/OVMS.V3/components/vehicle_nissanleaf | Source code (`src/vehicle_nissanleaf.cpp`) and `docs/index.rst` for the 2011–2017 Leaf: CAN decode, remote-command frames on 0x56E, wake-up sequence, "EV System Activation Request", TCU-unplugged procedure. Commit `bdad08e7` (2026-12-27), MIT licence. Used in docs/evcan-telemetry.md. |
| leaf_can_bus_messages | https://github.com/dalathegreat/leaf_can_bus_messages | AZE0 / ZE0 / ZE1 DBC files (`EV-can_AZE0.dbc`, `CAR-can_AZE0.dbc`, QC-CAN), README with the OBD diagnostic CAN pairs. Commit `6eca0f8d` (2026-07-06), GPL-3.0. Used in docs/evcan-telemetry.md. |
| esp32-obd-dongle | https://github.com/kk6axq/esp32-obd-dongle | ESP32 TCU replacement tested on one 2015 Leaf (`firmware/leaf-tcu/`): command sequence and field notes. Commit `7b075ba`, GPL-3.0. |
| NissanLeafCANData | https://github.com/ukoda/NissanLeafCANData | Raw CAN captures of a US 2015 Leaf with its factory TCU (`2015_AZE0/danjulio/`, CRTD format). Commit `fec9053`, no licence file: do not copy the data here. |
| Nissan Leaf car-hacking wiki — TCU page | https://nissanleaf.carhackingwiki.com/index.php/Telematics_Control_Unit_(TCU) | Third-party M67 (NAM) pin table, labelled for the "4G TCU variant" — differs from the service manual, see docs/pinout.md `[TO CONFIRM]` |
| MyNissanLeaf forum | https://mynissanleaf.com | CAN bus docs, TCU threads, 12V battery drain data. Cite specific threads in docs/ when used. |
| LeafSpy field docs | `[TBD: pin exact links as IDs are confirmed]` | Optional third cross-check before promoting an EV-CAN offset to VERIFIED. |

## Original TCU hardware

| Resource | Link | Notes |
|---|---|---|
| FCC filing LHJGNOV1N | https://fcc.report/FCC-ID/LHJGNOV1N | 2G TCU (GNOV1N), Continental NOVANTO platform. Upstream notes: Freescale MC9S12XEQ512 (CAN) + Infineon PMB8876 (baseband/app), Nucleus RTOS `[TO CONFIRM: nissan-leaf-tcu device/README.md]` — confirmed by the firmware analysis, see docs/original-tcu/stock-tcu-platform.md |
| TCU teardown thread | https://mynissanleaf.com/threads/tcu-teardown.34309/ | UART pinout (majbthrd, 2023); MCU marked MC9S12XEQ512VAL with a standard BDM header `[TO CONFIRM: forum post]` |

## Security research

| Resource | Link | Notes |
|---|---|---|
| DEF CON 25 — "Driving down the rabbit hole" | https://www.youtube.com/watch?v=5QBOmr_ZyLo | Mickey Shkatov, Jesse Michael, Oleksandr Bazhaniuk |

## Hardware datasheets

| Resource | Link | Notes |
|---|---|---|
| ESP32-S3-WROOM-1 | https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf | MCU module |
| Quectel EG915Q-NA Mini PCIe, hardware design | https://www.quectel.com/product/lte-cat-1-bis-eg915q-na-mini-pcie/ | LTE modem chosen. V1.2, also covers the EG916Q-GL; needs a Quectel account, like the 3D model ([copy of the manual](https://manuals.plus/quectel/eg915q-na-mini-pcle-manual)) |
| Quectel EG800Q and EG91xQ series: AT commands V1.1, MQTT V1.3, SSL V1.3, PPP V1.0 | https://www.quectel.com/download-zone/ | What the [firmware](../firmware/README.md) says to the modem. They cover the EG916Q-GL; need a Quectel account |
| Quectel EG915Q series, specification V1.6 | https://quectel.com/content/uploads/2024/03/Quectel_EG915Q_Series_LTE_Standard_Specification_V1.6.pdf | Bands, certifications |
| Quectel EG2x-GL Mini PCIe, hardware design V1.1 | https://www.quectel.com/content/uploads/2025/04/Quectel_EG2x-GL_Mini_PCIe_Hardware_Design_V1.1.pdf | Spare modem EG25-GL, card dimensions |
| Quectel product brochure V8.6 (2026) | https://www.quectel.com/content/uploads/2026/05/Quectel_Product_Brochure_V8.6.pdf | Carrier approvals, currents |
| SIMCom SIM7600 mini PCIe | https://files.waveshare.com/upload/6/69/SIM7600_Series_PCIE_Hardware_Design_V1.03.pdf | Former modem candidate |
| TCAN1043A-Q1 | https://www.ti.com/lit/ds/symlink/tcan1043a-q1.pdf | CAN transceiver |

## Local PDF copies

Third-party PDFs are copyrighted, so they are kept in `references/pdf/`, which is
**ignored by git**: a fresh clone does not contain them. Download them again from
the links below. Back the folder up separately.

| File in `references/pdf/` | Source | Used for |
|---|---|---|
| `hirose-gt25h2-40dp-2.2h-10-drawing.pdf` | https://www.hirose.com/en/product/p/CL0775-0090-3-10 (browser only) | M67 replacement: dimensions, PCB pattern, lead order |
| `hirose-gt25h2-40dp-2.2h-10-spec.pdf` | same page | Ratings, vibration, lock strength |
| `hirose-gt25h2-40dp-2.2h-10.stp` | same page, STEP download | 3D fit check in the case |
| `hirose-gt25-catalog.pdf` | same page, series catalogue, Dec. 2026 | GT25 family, ratings |
| `te-multilock-025-catalog.pdf` | https://www.corsa-technic.com/item_docs/MLC025-CAT.pdf | M67 alternative, p. 5-55 |
| `te-1318384-2-product.pdf` | https://datasheet.octopart.com/1318384-2-TE-Connectivity-datasheet-179938884.pdf | M67 alternative |
| `sumitomo-nh-series.pdf` | https://prd.sws.co.jp/components/series/pdf/en/nh.pdf | Probable harness-side connector |
| `sumitomo-nh-series-octopart.pdf` | https://datasheet.octopart.com/8240-0180-Sumitomo-Electric-datasheet-181251224.pdf | Same series, other edition |
| `simcom-sim7600-pcie-hardware-design-v1.03.pdf` | https://files.waveshare.com/upload/6/69/SIM7600_Series_PCIE_Hardware_Design_V1.03.pdf | Former mini PCIe LTE modem candidate |
| `espressif-esp32-s3-wroom-1-datasheet.pdf` | https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf | MCU module |
| `ti-tcan1043a-q1-datasheet.pdf` | https://www.ti.com/lit/ds/symlink/tcan1043a-q1.pdf | Candidate CAN transceiver |
| `st-vn800ps-datasheet.pdf` | https://www.st.com/resource/en/datasheet/vn800ps-e.pdf | High-side driver on the original board |

## Citation rule

Every fact imported into `docs/` must cite its source here (or inline) and
carry a status marker — see
[docs/original-tcu/reverse-engineering.md](../docs/original-tcu/reverse-engineering.md). For facts read
in the firmware, the inline marker names the function address
(`[VERIFIED: decomp @0xA0xxxxxx]`, SW 06.42R) and the dump is the one pinned
above.
