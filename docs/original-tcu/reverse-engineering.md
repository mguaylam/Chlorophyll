# Reverse engineering — methodology and credits

This project writes **no proprietary firmware to disk in this repository** and
redistributes none. The analysis work below either references third-party
publications, or describes methodology applied locally by the project owner on
firmware extracted from their own unit (or on the public dump referenced in
[references/](../../references/README.md)).

## Prior work (credits)

- **[nissan-leaf-tcu](https://github.com/developerfromjokela/nissan-leaf-tcu)**
  (developerfromjokela) — firmware dumps, protocol notes, groundwork for
  [OpenCARWINGS](https://github.com/developerfromjokela/opencarwings). The
  primary upstream reference for this project.
- **Mickey Shkatov and the DEF CON 25 team** — Leaf telematics security
  research.
- **MyNissanLeaf community** — CAN bus documentation, TCU removal reports, 12V
  battery drain data.
- **[Open Vehicles Monitoring System](https://github.com/openvehicles/Open-Vehicle-Monitoring-System-3)**
  (OVMS) and **[leaf_can_bus_messages](https://github.com/dalathegreat/leaf_can_bus_messages)**
  — public Leaf CAN-bus documentation used for the vehicle-bus side.

See [references/](../../references/README.md) for the full link list.

## Methodology

Each technique below feeds the docs with facts carrying explicit status
markers.

### 1. Strings and static analysis

- `strings` on the firmware images published upstream → inventory of AT
  commands (`+XNAD*`, `+XPOW`, `+XDNS`…), URLs, config keys, error messages.
  Done — see [firmware-findings.md](firmware-findings.md). Key result: the app
  processor delegates all CAN to a separate S12 MCU, so the EV-CAN IDs are not
  in this dump.
- Output: existence of a feature is `[VERIFIED: firmware strings]`; its
  interpretation stays `[TO CONFIRM]` until corroborated by a second source.

### 2. Full-image decompilation

Done (2026-06 for targeted functions with Ghidra; 2026-12 for the whole image
with Zword). The flash image is wrapped in a minimal ELF (base 0xA0000000),
function starts are discovered from BL/BLX targets, prologues and vtable
pointers, and every function is decompiled with **Zword** (ARMv5TE, ARM +
Thumb-1). 39,238 functions: 26,399 complete, 12,839 partial — the decompiler
does not model a few ARM32 constructs (switch tables `add pc, pc, rX, lsl 2`,
interworking returns), so those functions are finished by hand from radare2
disassembly. Names come from the firmware's own debug trace strings
(`Class::method: …`), so `ConnSrv__sendNextQueuedMsg @0xA033CDB0` is a real
function of the real `ConnSrv` class, not a guess.

- Facts read directly in the decompiled code are marked
  `[VERIFIED: decomp @0xA0xxxxxx]` (address = function entry, SW 06.42R).
  Facts read from the image itself (headers, strings, tables) are
  `[VERIFIED: bytes @0x…]`.
- An *interpretation* of decompiled code (what a field means, why a branch is
  taken) is `[TO CONFIRM: inference — …]` until corroborated by the trace
  strings, the public server code, or a capture.
- A navigable index of all functions (annotated pseudocode, per-function pages)
  is built locally. **Decompiled output and the proprietary image never enter
  this repository** (`.gitignore`); only the original scripts that produce the
  analysis are tracked, under `tools/tcu_re_scripts/` — see
  [tools/README.md](../../tools/README.md).

### 3. Server-side reading

- The OpenCARWINGS code is the cleanest source for the server protocol
  (port, packet types, password hash). Reading the code yields facts marked
  `[TO CONFIRM: opencarwings code]`, upgraded to `[VERIFIED: opencarwings
  code + test]` once exercised against `test_server.py` (Phase 0).
- Where the stock TCU's behaviour (from decompilation) and the OpenCARWINGS
  parser disagree, both are documented side by side — see
  [stock-tcu-session.md](stock-tcu-session.md) / [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md). The replacement's wire
  contract is OpenCARWINGS; the stock behaviour matters for interoperating
  with stock TCUs and for filing upstream issues.

### 4. Public CAN documentation

- The S12 firmware that holds the raw CAN identifiers is not available, so the
  vehicle-bus side is taken from public Leaf CAN documentation (OVMS source
  code and the `leaf_can_bus_messages` DBC files) and cross-checked between
  the two: `[VERIFIED: OVMS … ]`, `[TO CONFIRM: …]` when only one source has
  it. The firmware still contributes the authoritative list of *signals* the
  factory TCU consumes — see [evcan-telemetry.md](../evcan-telemetry.md).

### 5. Live capture (when hardware is available)

- **EV-CAN sniffing** with the original TCU in place: which frames does it
  read, which (if any) does it send.
- **USB sniffing** of the TCU ↔ AV unit link (logic analyzer): init sequence,
  USB descriptors, `+XNAD_*` traffic.
- Output: facts marked `[VERIFIED: capture <date>]` with the capture method
  noted. Raw captures stay out of the repo (see .gitignore) since they may
  contain identifiers (VIN, IMEI, IMSI).

### 6. Bench measurements

- Multimeter on M67/M68 before any wiring.
- Current measurements for the power budget.
- Output: facts marked `[VERIFIED: measured <date>]`.

## Data hygiene

The published dump's data zone holds a real owner's provisioning record (VIN,
IMSI/ICCID, user name, password hash). Analysis scripts read it only through
masking code, nothing from it is quoted in this repository, and a scan for
those identifiers (`tools/tcu_re_scripts/privacy_scan.py`) is run on every
change before it is pushed. Never paste data-zone bytes, coding read-outs or
captures into the docs.

## Marker discipline

| Marker | Meaning |
|---|---|
| `[VERIFIED: source]` | Corroborated by a primary source or measured |
| `[TO CONFIRM: source]` | Claimed by the cited source, not yet corroborated |
| `[TO MEASURE]` / `[TO MEASURE: tool]` | Needs a physical measurement |
| `[TBD]` | Unknown — no reliable claim available yet |

Rule: a fact is promoted to `VERIFIED` only with the source or measurement
recorded next to it. Never silently delete a marker — when a later pass
resolves one, the text says so ("Update 2026-12: …") and names the new source.
