# references/

External resources. **Nothing proprietary is mirrored here** — links only.
Do not commit firmware images, service manual PDFs, or captures to this
repository.

## Upstream projects

| Resource | Link | Notes |
|---|---|---|
| nissan-leaf-tcu | https://github.com/developerfromjokela/nissan-leaf-tcu | TCU reverse engineering, firmware analysis. Primary upstream reference. Proprietary binaries live there, not here. |
| OpenCARWINGS | https://github.com/developerfromjokela/opencarwings | Self-hosted CARWINGS-compatible server. Source of truth for the server protocol. Includes `test_server.py` (Phase 0 oracle). |

## Vehicle documentation

| Resource | Link / location | Notes |
|---|---|---|
| 2015 Leaf NAM service manual | AM-0ZE0-U0-0002-15, rev. June 2014 — owned copy, not redistributable | Sections used so far: AV (TELEMATICS SYSTEM: wiring diagram AV-529+, connector tables AV-538/540, DTC/circuit diagnosis AV-585..591), PG (harness connector list PG-53) |
| MyNissanLeaf forum | https://mynissanleaf.com | CAN bus docs, TCU threads, 12V battery drain data. Source for the EV-CAN telemetry frame IDs to verify (see docs/evcan-telemetry.md). Cite specific threads in docs/ when used. |
| Leaf CAN-decoder projects / LeafSpy field docs | `[TBD: pin exact links as IDs are confirmed]` | Cross-check source for EV-CAN frame offsets/scaling before promoting to VERIFIED. |

## Original TCU hardware

| Resource | Link | Notes |
|---|---|---|
| FCC filing LHJGNOV1N | https://fcc.report/FCC-ID/LHJGNOV1N | 2G TCU (GNOV1N), Continental NOVANTO platform. Upstream notes: Freescale MC9S12XEQ512 (CAN) + Infineon PMB8876 (baseband/app), Nucleus RTOS `[TO CONFIRM: nissan-leaf-tcu device/README.md]` |
| TCU teardown thread | https://mynissanleaf.com/threads/tcu-teardown.34309/ | UART pinout (majbthrd) |

## Security research

| Resource | Link | Notes |
|---|---|---|
| DEF CON 25 — "Driving down the rabbit hole" | https://www.youtube.com/watch?v=5QBOmr_ZyLo | Mickey Shkatov, Jesse Michael, Oleksandr Bazhaniuk |

## Hardware datasheets

| Resource | Link | Notes |
|---|---|---|
| ESP32-S3-WROOM-1 | https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf | MCU module |
| SIMCom SIM7600 mini PCIe | https://files.waveshare.com/upload/6/69/SIM7600_Series_PCIE_Hardware_Design_V1.03.pdf | LTE modem |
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
| `simcom-sim7600-pcie-hardware-design-v1.03.pdf` | https://files.waveshare.com/upload/6/69/SIM7600_Series_PCIE_Hardware_Design_V1.03.pdf | Candidate mini PCIe LTE modem |
| `espressif-esp32-s3-wroom-1-datasheet.pdf` | https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf | MCU module |
| `ti-tcan1043a-q1-datasheet.pdf` | https://www.ti.com/lit/ds/symlink/tcan1043a-q1.pdf | Candidate CAN transceiver |
| `st-vn800ps-datasheet.pdf` | https://www.st.com/resource/en/datasheet/vn800ps-e.pdf | High-side driver on the original board |

## Citation rule

Every fact imported into `docs/` must cite its source here (or inline) and
carry a status marker — see
[docs/reverse-engineering.md](../docs/reverse-engineering.md).
