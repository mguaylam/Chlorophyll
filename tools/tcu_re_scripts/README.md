# `tcu_re_scripts/` — original firmware-analysis scripts

The scripts used for the static analysis of the published TCU firmware dump
(SW 06.42R) that is documented in `docs/original-tcu/stock-tcu-*.md`, `docs/evcan-telemetry.md`
and `docs/original-tcu/protocol-navi-usb.md`. They are **original code** (GPLv3 like the rest
of the repository); the firmware they read is **not** in this repository —
point them at a local copy of `nissan-leaf-tcu` → `firmware-06.42/`.

Rules of use:

- Write the results to an analysis directory **outside the repository**
  (default in the docstrings: `out/` under your working directory). The results
  embed decompiled code and derived images and must never be committed — only
  the scripts are tracked, like `tools/ghidra_scripts/`.
- Run them with `python3 -I script.py …` from a directory that contains no
  downloaded files (the dump is untrusted input).
- Before publishing anything derived from the analysis, run
  `privacy_scan.py`: the dump's data zone contains a real owner's provisioning
  record (VIN, IMSI/ICCID, user name, password hash).

Requirements: Python ≥ 3.8 (standard library only), Zword 0.2.6
(`zword` CLI — decompiler), radare2 5.9.8 (`r2` — raw disassembly).

## Pipeline

Each script's docstring gives its exact usage.

| Stage | Scripts | Output |
|---|---|---|
| Image forensics | `fw_regions.py`, `fw_landmarks.py`, `fw_layout.py`, `fw_versions.py`, `fw_base.py`, `fw_absrefs.py`, `fw_classmap.py`, `fw_stats.py` | region profile, CJKT headers, load base, class ranges |
| Images for the decompiler | `mk_images.py DUMP_DIR OUT_DIR` (application, bootloader, EEP and data slices), `mk_elf.py` (ELF32 wrapper, base 0xA0000000), `fw_ram_image.py APP_IMAGE OUT_DIR` (expands the initialised RAM), `fw_funcs.py` (ARM/Thumb function starts), `fw_refs.py` (address reference index), `fw_strings.py` | `funcs_define.txt` for `zword define-function --from`, `refs.tsv`, string lists |
| Decompilation | the Zword sweep over the defined functions and its `sweep-export`, then `sweep_to_c.py` (one pseudocode listing + index), `fw_names.py` / `fw_names2.py` (function names from the firmware's own trace strings), `build_package.py` (searchable HTML index) | `all.c`, `all.idx`, `names.tsv`, `index.html` |
| Navigation | `show.py` (pseudocode by address or name), `ref.py` (who references a string), `callers.py` (call graph), `module_scope.py` (functions per application module) | console |
| Targeted decoders | `parse_coding_init.py`, `coding_table.py`, `coding_site_ids.py`, `coding_id_names.py`, `coding_final.py` (configuration parameters), `switch_cases.py`, `ipc_set_trace.py` (diagnostic write path), `ipc_read_cases.py`, `ipc_read_trace.py` (diagnostic read path), `eep_extract_defaults.py` (factory defaults), `can_parse_dbc.py` (Leaf DBC cross-check) | tables used by the docs |
| Privacy gate | `privacy_scan.py DATA_ZONE_BIN REAL_ZONE_START_HEX FILE…` | non-zero exit on any identifier hit |

Environment variables used by a few scripts instead of hard-coded paths:
`TCU_IMAGE` (raw application image), `TCU_WORK` (analysis directory),
`TCU_CODE_IMAGE`, `TCU_EEP_IMAGE`.

## Limits of the decompiler, worked around by hand

Zword does not model a few ARM32 constructs of this image: jump tables built
with `add pc, pc, rX, lsl 2` (the decompilation stops in front of the table —
`switch_cases.py` decodes the table and the `ipc_*_trace.py` scripts walk the
cases symbolically), interworking returns and some writeback loads. Functions
affected are marked "partial" in the index and were finished from radare2
listings.
