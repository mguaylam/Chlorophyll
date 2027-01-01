# tools/

Host-side tooling. Python ≥ 3.11, code and comments in English.

## `tcu_re_scripts/` — original firmware-analysis scripts

The dependency-free scripts behind `docs/original-tcu/stock-tcu-*.md`: image forensics,
Zword pipeline (ELF wrapper, function discovery, sweep export, naming from
trace strings, navigable index), navigation helpers, the targeted decoders
(coding parameters, diagnostic write/read paths, factory defaults, DBC
cross-check) and the privacy gate run before anything is published. They read
the public firmware dump, which is not in this repository, and write to an
analysis directory outside it. Pipeline and usage: 
[tcu_re_scripts/README.md](tcu_re_scripts/README.md).

## `carwings/` — CARWINGS protocol client (Phase 0)

An original Python implementation of the **TCU side** of the CARWINGS
protocol, derived from reading the OpenCARWINGS server source
(opencarwings@3927dad). It builds the binary packets a TCU sends and parses
the server's responses. See
[docs/original-tcu/protocol-server.md](../docs/original-tcu/protocol-server.md) for the byte layout and
its verification status.

```
carwings/
├── crc.py        # password hash (CRC-32 over password + "evtelematics")
├── protocol.py   # packet build/parse: INIT (type 1), DATA (type 3), responses
└── client.py     # TcuClient: TCP socket that impersonates a TCU
tests/
├── test_crc.py                  # hash vectors
├── test_protocol.py             # packet round-trip via spec re-implementations
└── test_upstream_conformance.py # round-trip via the *real* upstream code (opt-in)
examples/
└── fake_tcu.py   # connect to a server and run a logon + telemetry
```

### Run the tests

```bash
cd tools
python -m venv .venv && .venv/bin/pip install -e '.[dev]'
.venv/bin/python -m pytest
```

The default run is hermetic; `test_upstream_conformance.py` skips unless you
point it at local clones of the reference repos, which makes it re-verify our
byte layout against the upstream parser instead of our own re-implementations:

```bash
git clone https://github.com/developerfromjokela/opencarwings      # 3927dad
git clone https://github.com/developerfromjokela/nissan-leaf-tcu    # test_server
CHLOROPHYLL_OPENCARWINGS_DIR=…/opencarwings \
CHLOROPHYLL_NISSAN_LEAF_TCU_DIR=…/nissan-leaf-tcu \
    .venv/bin/python -m pytest tests/test_upstream_conformance.py -v
```

### What Phase 0 validated (2026-06-11)

- **Password hash**: matches OpenCARWINGS for known vectors
  (`""` → `5E90EF87`, `test` → `5F53E6C7`, …).
- **Packet framing**: against `nissan-leaf-tcu/scripts/test_server.py`, a ZE0
  logon (`01 02 00…`) is recognized and answered with the exact
  `02 00 00 08 28 02 00 90` "charge status" response, which our parser decodes
  correctly. (test_server keys on the ZE0 prefix only, so an AZE0 packet
  `01 92 00…` is received but not auto-answered — expected, not a bug.)
- **Authoritative decode**: our AZE0 INIT and DATA packets, fed through the
  real `opencarwings.tculink.gdc_proto.parser.parse_gdc_packet`, decode back
  to the exact identity (VIN, TCU ID, unit ID, ICCID, SW version, username,
  password hash), GPS fix, and telemetry (SOC, GIDs, SOH, plug/charge/AC
  flags) we encoded.

### Try it against a live server

```bash
# Terminal 1 — reference server from the nissan-leaf-tcu repo:
python nissan-leaf-tcu/scripts/test_server.py
# Terminal 2:
cd tools && PYTHONPATH=. .venv/bin/python examples/fake_tcu.py 127.0.0.1 55230
```

Or point `fake_tcu.py` at a local OpenCARWINGS `tcuserver` with a registered
car's identity to see telemetry appear in its UI.

### Known limits / TODO

- The EV-info body encoder covers the high-value fields; charge-time
  estimates and battery-heater bits are left zeroed until checked against a
  real capture `[TBD]`.
- No remote-command execution (no modem/SMS) — that is Phase 1.
- `ServerResponse.accepted` (bit 7 of the command byte) means "authenticated,
  execute" — the meaning the stock TCU implements. It was called `success`
  with the opposite sense until 2026-12; see "Command byte" in
  [docs/original-tcu/protocol-server.md](../docs/original-tcu/protocol-server.md).
- `pip install -e '.[dev]'` currently fails on package discovery with recent
  setuptools; `pip install pytest` in the venv and `PYTHONPATH=. python -m
  pytest` from `tools/` works.

## Possible later additions

- EV-CAN log decoder (candump → telemetry).
- USB capture analyzer for the `+XNAD*` link (Phase 2).
