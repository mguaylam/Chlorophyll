# Original TCU — platform, flash layout, software map

Reference description of the **original** TCU (Continental "Novanto", type GNOV1N,
SW 06.42R) as recovered from the published flash dump. It is the "what the
factory box actually does" baseline that the replacement's behaviour is checked
against. Chlorophyll does not reproduce this platform — it replaces it — but
every interface the car and the navigation unit see is defined here.

> **Provenance.** All facts come from a full-image static analysis of the public
> dump `nissan-leaf-tcu` → `firmware-06.42/` (16 MB NOR window, SHA-256
> `9be9a1a0…`), done locally on 2026-12-28 with the Zword decompiler and
> radare2. Markers: `[VERIFIED: bytes @0x…]` = read from the image,
> `[VERIFIED: decomp @0x…]` = read in the decompiled code (addresses are the
> function's entry, ARM/Thumb code at 0xA0000000+). The dump is the **MY2013 EU**
> variant; this project's unit is MY2015 NAM — application code is expected to be
> near-identical, regional differences possible `[TO CONFIRM: compare with the
> owner's unit when readable]`. No firmware bytes are redistributed here.

Related pages: [stock-tcu-coding.md](stock-tcu-coding.md) (configuration and
provisioning) · [stock-tcu-power-wake.md](stock-tcu-power-wake.md) ·
[stock-tcu-session.md](stock-tcu-session.md) · [stock-tcu-sms.md](stock-tcu-sms.md) ·
[stock-tcu-ev-apps.md](stock-tcu-ev-apps.md) · [protocol-navi-usb.md](protocol-navi-usb.md) ·
[evcan-telemetry.md](../evcan-telemetry.md).

## 1. Hardware architecture

The unit is built around two processors plus power supervision:

| Part | Role | Evidence |
|---|---|---|
| **Infineon PMB8876 "S-GOLD2"** — ARM926EJ-S (ARMv5TE, ARM + Thumb-1 code), with the 2G/GPRS modem, USB device controller and (optionally) GPS on the same die | Application processor: telematics application, server protocol, navi USB link, SMS, diagnostics | `[VERIFIED: bytes — platform string "DRV_CASNAD2_NBG_V08.00.00 SMARTI_PM SGOLD2" @0xA0020C00; AT identification "+CGMM: … MODEL=SGOLD2 NAD", "+CGMR: NOVANTO_NAD_05D" in the dump]` |
| **Freescale HCS12X MC9S12XEQ512VAL** (512 KB flash), called **"S12"** in the firmware | Always-on companion: owns the CAN bus (reads EV-CAN, sends the remote-command frames), power/wake control, GPIO/high-side outputs, immobilizer line; linked to the application processor over a UART ("usif_s12") | `[VERIFIED: strings + decomp — "usif_s12" IPC stack, EVCAN function-code dispatcher @0xA03E74A0, S12 state report @0xA03F795C]`; part number `[TO CONFIRM: MyNissanLeaf "TCU Teardown" thread 34309, 2023]` |
| PIC microcontroller (power supervisor) | Cuts/restores the application processor's supply on request from the S12 | `[TO CONFIRM: single trace string "Powering down via PIC/S12"]` |

Memory map `[VERIFIED: bytes + decomp]`: NOR flash mapped at **0xA0000000**;
on-chip RAM used by the application at **0xB0000000+** (e.g. coding store
0xB0013080, 0xB03B2660). Little-endian.

Consequences for the replacement: the ESP32-S3 takes over both processors'
jobs — CAN and power management (S12) and the application/baseband side (modem
via the external LTE module, USB device for the navi, no phone stack).

## 2. Flash layout

The published "fulldump" is the **upper 16 MB window** read at 0xA1000000. The
application image exists twice (two installation slots, FOTA backup) and is
byte-identical in both `[VERIFIED: bytes]`. Offsets below are relative to the
start of a slot (= 0xA1000000 for slot 1); the running copy sits at
0xA0000000 + the same offsets.

| Offset | Size | Content | Evidence |
|---|---|---|---|
| 0x0000000 | 0x30 | boot block: `b 0xA0000F48`, tag "USBL" | `[VERIFIED: bytes]` |
| 0x0000030 | — | CJKT header `(w0=0x82000, w1=~w0, entry=0xA000006C)` of the **USB download bootloader** "ifwd_cas_nad_2_bootloader" 2.0 (DWD = Infineon download-wire debugger style loader) | `[VERIFIED: bytes @0xA0000030, strings @0xA0002BC2]` |
| 0x0000050 | 72,574 B | bootloader code (388 functions; reset 0xA000006C, USB entry 0xA0000F48) | `[VERIFIED: decomp]` |
| 0x0020000 | 1,318,060 B | application segment 1 "program1" — CJKT header `(w0=0x2000, entry=0xA0180CD8)` | `[VERIFIED: bytes]` |
| 0x161CAC | 4,280,503 B | application segment 2 "program2" (same header) | `[VERIFIED: bytes]` |
| 0x576D63 | — | end of the application | `[VERIFIED: bytes]` |
| 0x690000 | 28,904 B | "program3": standalone boot stage — CJKT header `(w0=0x82000, entry 0xA0690020)`; sets FIQ/IRQ/ABT/UND stacks, I/D caches, then runs an **LZMA range decoder** (largest function 0xA068143E) | `[VERIFIED: decomp @0xA068143E]`; purpose (compressed-image/FOTA loader) `[TO CONFIRM: inference]` |
| 0x71D726… | 0x200 each | **EEP zone**: sectors of 0x200 bytes, each record starts `F0 FF <8-char name>` and may continue over several sectors: `eep_con` (console parameters, blank in the image), `eep_cod` (coding parameters = factory defaults + placeholder VIN), `eep_nvm` (record-based NVM), then log sectors | `[VERIFIED: bytes]` — details in [stock-tcu-coding.md](stock-tcu-coding.md) |
| 0x760000…0x7ED518 | — | **data zone**: NVM record store (factory-default connection records + a real unit's provisioning record and logs) | `[VERIFIED: bytes]` — the real unit's identifiers are personal data and are never copied into this repository |

CJKT header format: three words `w0, ~w0, entry` — an integrity marker and the
entry point `[VERIFIED: bytes on four headers]`.

## 3. Software stack

| Layer | What | Evidence |
|---|---|---|
| OS | **Nucleus PLUS** real-time kernel | `[VERIFIED: strings]` |
| Application framework | **IBM Rhapsody OXF C++** (generated state machines, vtable dispatch, trace strings `Class::method:` and `<State> State enter/exit`) | `[VERIFIED: strings + decomp]` |
| TCP/IP | **lwIP** + **c-ares** (DNS by host name, TCP keepalive) | `[VERIFIED: strings + decomp @0xA03678A8]` |
| Modem | 2G GSM/GPRS stack ("ms-l3-src", "ms-gprs-l1-src"), 3GPP TS 27.007 AT set plus Infineon `+X…` extensions | `[VERIFIED: strings]` |
| USB | Comneon/Infineon USB **device** stack: composite "2 CDC and 1 MS", CDC-ACM on bulk endpoints + trace interface | `[VERIFIED: UTF-16 string descriptors]` — see [protocol-navi-usb.md](protocol-navi-usb.md) |
| Compression | LZMA (boot stage) | `[VERIFIED: decomp]` |
| Phone heritage | The baseband firmware is a Samsung/Comneon feature-phone stack (camera, MP3, Bluetooth AT commands…) — dead code in the TCU | `[VERIFIED: strings]` |

## 4. Application module map

Trace strings are laid out per source file, so their addresses locate each
module `[VERIFIED: strings — first string of each module]`. "Use" marks what
matters to Chlorophyll.

| Address | Module | Role | Use |
|---|---|---|---|
| 0xA0248B20 | `Bsp*` (Pid, Nvm, NvmFFS, Nwa, SimMgmt, Socket, Sms, Call, Audio, Positioning) | platform services | replaced |
| 0xA024A0D4 | `BubDiag`, `BubSrv` (0xA027CCB8) | back-up battery supervision | out of scope |
| 0xA024AB1C | `TamperingSrv`, `GpsAntennaDiag`, `GsmAntennaDiag` | anti-theft diagnostics | out of scope |
| 0xA024F858 | `GeoFencing`, `MotionSrv` (0xA02812EC), `SVTApp` (0xA02527F0), `ImmobApp` (0xA0267200), `TrackingService` (0xA0299F60), `CImmobSrv` (0xA02EBF14), `IpcSrvImmobilizer` (0xA028DC6C) | stolen-vehicle tracking / immobilizer | out of scope |
| 0xA0255D8C | `ECALL` | emergency call (voice) | out of scope |
| 0xA0259B0C | `ConnSrv` | server connection state machine, send queue | **model** |
| 0xA025E4EC | `PwrMgmt`, `PowerManagementSrv` (0xA0281FE4) | power/wake state machine | **model** |
| 0xA02608F0 | `Selftest`, `RecoverySrv` (0xA0260FB8), `MaintModeApp` (0xA0261A44), `HealthCheckSrv` (0xA02BC998), `DiagContinuous` (0xA0285360) | self-tests, diagnostics | reference |
| 0xA0268600 | `AcpWarningReporter` | DTC → server warnings | optional |
| 0xA026DA08 | `EvAcpHandler` | navi info → server report; EV message handling | **model** |
| 0xA026DF20 | `EvBatteryHeat`, `EvChargeApp` (0xA026EA90), `EvApp` (0xA026F50C), `EvStopRmdApp` (0xA02709AC), `EvPluginRmdApp` (0xA0271730), `EvAcApp` (0xA0271B78) | EV applications: remote A/C, charge start, battery heat, plug-in and charge-stop reminders | **model** |
| 0xA0274078 | `RecordBuffer`, `BufferData`/`AcpMsg` (0xA02A521C) | event history, message builder | **model** |
| 0xA027C30C | `AcpSmsClient`, `PrioActivationSrv` | SMS provisioning and wake-up activation | **trigger only** |
| 0xA0284364 | `SmsSrv` | SMS distribution to clients | **trigger only** |
| 0xA029472C | `AcpEvHisReporter` | periodic/event reporting decision | **model** |
| 0xA02B3760 | `AcpConnSetupSrv` | GPRS/connection setup from SMS parameters | stock only |
| 0xA02BE548 | `FotaSrv`, `FotaApp` | firmware update from server | out of scope |
| 0xA02C9694 | EVCAN application side | requests to the S12 for EV-CAN commands | **model** |
| 0xA02D0C9C | `AcpSms` (SVT SMS), `NovFile` | — | out of scope |
| 0xA02D0F5C | `AcpMsg` block builders | server message field encoders | **model** |
| 0xA03D1A6C | IPC stack "usif_s12" (MDF framing, checksum) | link to the S12 | replaced by direct CAN |
| 0xA03E72DC | S12 IPC services (`EvcSrv` 0xA03E74A0, state report 0xA03F795C), EVCAN signal handlers 0xA03F7AD8–0xA03F8A28 | vehicle signals | **signal catalogue** |
| 0xA0407C00–0xA040BC00 | IPC diagnostics get/set (configuration write/read) | provisioning path | stock only |

### Initialised RAM

The initial content of the RAM (0xB0000000, 78,316 bytes) is stored compressed
at 0xA057161C and expanded at start-up by 0xA0021784, driven by a region table at
0xA056B238 `[VERIFIED: disasm + bytes — the expansion ends exactly at the end of
the source]`. It holds tables that code references only by RAM address, such as
the navi command names. `tools/tcu_re_scripts/fw_ram_image.py` rebuilds it
(update 2026-12; earlier notes called it unrecoverable).

## 5. Version identification

- Version block @0xA05629C6: `(C) Continental AG 2003-2011 | May 10 2012 |
  03052012 | _51R_V26 | 18:35:29 | NISSAN_EV_DCM | NISSAN | 06.42R | BUB ACC
  GEOFNC IPC RTC TRKSVC … | CODING_SRV | SIMMGT_SRV …` — build date, project,
  customer, version and the feature-flag list `[VERIFIED: bytes]`.
- Platform build id `cas2_21.41.23:NOVANTO_NAD_51R` @0xA055CAB3 `[VERIFIED: bytes]`.

## 6. The S12 firmware is not available — and not needed

The published dump contains no HCS12/S12X code: every non-erased region of the
16 MB image was mapped (slots 1–2 application, boot stage, EEP zone, data zone,
the first 64 KB of slot 3 = a copy of the bootloader plus libc/AT strings), and
the baseband has no S12 flashing routine — only "Get S12 Version", "Write First
LogZone to S12", "Re-Initial S12 EEPROM and write Signature"
`[VERIFIED: bytes + strings]`. It is not upstream either (06.27 and Ficosa
gen-2 images carry no MCU blob) and no public dump exists
`[VERIFIED: search 2026-12-28]`.

What the baseband side gives instead is complete: the **IPC catalogue** (every
signal the S12 delivers and every command the baseband can issue — see
[evcan-telemetry.md](../evcan-telemetry.md)), which is all the application ever
sees of the car. The raw CAN identifiers live in the S12 and are taken from
public Leaf CAN documentation (OVMS, `leaf_can_bus_messages`) — see
[evcan-telemetry.md](../evcan-telemetry.md). Reading a chip directly (BDM header
present, works only if unsecured) remains possible `[TO MEASURE]` but is not on
the critical path.

## 7. What this means for the replacement

- Two processors collapse into one: the ESP32-S3 must do the S12's job (CAN
  acquisition, wake handling, command frames) and the application's job
  (protocol, reporting).
- Everything in rows marked "replaced" or "out of scope" has no counterpart in
  Chlorophyll; rows marked "model" are the behaviours specified in the other
  `stock-tcu-*` pages.
- The factory wake/power model (S12 always-on, baseband mostly asleep) maps
  onto ESP32 deep sleep + LTE modem sleep — see
  [stock-tcu-power-wake.md](stock-tcu-power-wake.md) and [hardware.md](../hardware.md).
