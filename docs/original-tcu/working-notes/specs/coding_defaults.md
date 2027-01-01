# TCU coding store ("EEP-COD") — flash layout and factory defaults (06.42R)

Status: complete for the eep_cod partition; eep_con / eep_nvm / SIM areas partly open (§8).
Evidence tags: [D] read in bytes/disassembly/pseudocode (address or file offset given),
[I] inferred (from what is stated), [?] not determined.

## 1 Summary

The coding parameters live in the flash "EEP zone" as 0x200-byte records named
`eep_con`, `eep_cod`, `eep_nvm` (plus auxiliary management records). `eep_cod`
(0xa54 bytes of logical content) is the RAM partition PART[0] that the 193
`CodingItemInfo` descriptors point into: coding item `offset` == offset in
`eep_cod` content. A compile-time factory template of `eep_cod` (0xa54 B) and
`eep_nvm` (0x2120 B) is embedded in the application at 0xA04F5CD0..0xA04F8844 and
is written to the EEP area by the diag "f49 / Program all factory data" handler
(BGT__x 0xA042DCA0 → 0xA03D3BB4). The `eep_cod` record in the published dump is
byte-identical to that template except its CRC field, so the dump is a factory
template and every table below is a genuine factory default. All server/APN/DNS/
user/password strings are empty in the template (they are written by dealer
coding / provisioning). Key wake/power defaults: periodic wakeup enabled but
interval 0xFFFF min (effectively off), NAD-always-on max 0xFFFF min, max NAD
activations 120, GPRS idle 3 min, SMS sending timeout 20 s, max SMS retries 3.

## 2 Flash/EEP layout

EEP zone in the published dump = `eep_slot1.bin` (= dump 0x700000..0x770000;
file offsets below are eep_slot1.bin offsets, dump offset = file + 0x700000;
the EEP zone spans file ~0x2d724..0x36724; slot 2 carries the identical copy ⇒
factory template [D NOTES §6, dump compare]). Sequence of
0x200-byte sectors, first sector of each record marked `f0 ff` + 8-char name [D
od 0x2d724, 0x2db24, 0x2e924]:

| file off | name | record |
|---|---|---|
| 0x2d724 | eep_con | console params, content size 0xa4, blank (zeros) in dump [D] |
| 0x2d924 | (mgr) | auxiliary record, marker `30 fc ff ff ...` [D; purpose ?] |
| 0x2db24 | eep_cod | coding params, 6 sectors 0x2db24..0x2e724 [D] |
| 0x2e724 | (mgr) | auxiliary record `30 fc ff ff 01 03 20 21 ...` + id list 0x108..0x119 [D] |
| 0x2e924 | eep_nvm | NVM items, 17 sectors ..0x30b24 [D] |
| 0x30f24.. | (blank) | f0 ff + erased; zone ends, BLACKBOX/EVENT_LOGS at 0x40d24+ [D] |

Sector format [D, verified by byte-fitting against the app template]:
- bytes 0x00..0x02: marker `f0 ff` (manager records differ: `30 fc ff ff`);
- first sector of a record: bytes 0x02..0x32 = header {name[8] NUL-padded +
  0x28 reserved, all zero except name};
- payload: first sector bytes 0x32..0x200 = 0x1ce content bytes; continuation
  sectors bytes 0x02..0x200 = 0x1fe content bytes each (i.e. only the marker is
  skipped). Content offset of sector k≥1 = 0x1ce + (k-1)*0x1fe [D — fitted
  from `be d7`@0x2ddea=content 0x292, `03`@0x2def1=content 0x399,
  `d5 29`@0x2e534=content 0x9d4, `0f`×16@0x2eab2=nvm content 0x15c,
  "3 0 0 1"@0x2ed0a=nvm content 0x3b2: K advances exactly +2 per sector].
- Last sector of a record: unused tail = padding (zeros; 0xFF in erased parts).

## 3 Block and item format

Partition content begins with a 4-byte header: `06 00` (u16 = 6, record type
"coding" [I: same constant in RAM template; console/nvm records differ]) and a
u16 checksum: flash has `1c 19` (=0x191c LE) where the RAM template has `00 00`
[D 0x2db56 vs 0xa04f5cd0]. CRC algorithm [?]: CRC16-CCITT/XMODEM/ARC over
content[4..0xa54], content[2..], and full-content-with-zeroed-field all
mismatch (script eep_extract_defaults.py) — open item.

Item serialisation is FIXED-OFFSET, not TLV: item i sits at content offset
`offset` (u8/u16/u32 little-endian, strings NUL-terminated in fixed-size
fields). There is no per-item id/length in flash — the id→offset map is compiled
into the 193 descriptors at RAM 0xB03B2660 (ctor sub_a0180598, static-init
0xA017AD88..0xA0180598 [D NOTES §7]). The first 0x19 bytes are header + VIN:
content[0x4..0x15] = VIN placeholder `VIN45678901234567` [D 0x2db5a]. VIN has no
descriptor in the 193-item table; the diag VIN service addresses it by offset [D
NOTES §12]. NVM (eep_nvm) content, in contrast, IS record-based: per-id
allocation table {u32 id, u32 offset, u32 size} at 0xA04F8844 (0x100@0x5504
0xa54 = whole eep_cod; 0x101@0x5f5c size 1; 0x102@0x5f5d size 0xa; 0x103@0x5f68
0x14; 0x104@0x5f7c 0x28; 0x105@0x5fa4 1; ... ids 0x100..0x119+) [D].

## 4 RAM partition mapping

Runtime: `BspNvm::read/write` (0xa027af90 / 0xa027b268) resolve partition p via a
12-byte-entry table (g_a027b13c, initial value 0xA04F8844 → the {id,offset,size}
table above; entry: valid-id, type, base offset, size) and read flash linearly at
base+offset [D pseudocode BspNvm__read]. Partition descriptor list
{name, u16 area offset, template ptr, size} at 0xA04F8D54:
eep_con {off 0x5460, size 0xa4, template 0xb00062f8 (.data)},
eep_cod {off 0x5504, size 0xa54, template 0xa04f5cd0},
eep_nvm {off 0x5f58, size 0x2120, template 0xa04f6724}, terminator 0 [D od
0x4f8d50]. Logical area offsets: eep_con [0x5460,0x5504), eep_cod [0x5504,0x5f58),
eep_nvm [0x5f58,0x8078) — they are consecutive; sub_a03D3BB4 writes the two
contiguous templates (0x2b74 = 0xa54+0x2120) in one call to EEP offset 0x5504 [D
literals 0xa03d3bf0: 0x2b74, 0x5504, 0xa04f5cd0; 0x5504+0xa54 = 0x5f58 = eep_nvm
offset ✓].
The "static EEP area" used by the sector writer sub_a03ac8e4 is a separate
0x1c00-byte region at CPU 0xa07fe000 (+ journal 0xa07ffffe, backup 0xa07c0000
size 0x1d64) [D literal pool 0xa03acb2c] — outside the captured dump; the
dump's zone maps to it by the CPU→dump relation [?].
Coding descriptors: valuePtr = PART[0] + offset with PART[0] = *(0xB0013080) →
RAM copy of eep_cod content, so coding offset == eep_cod content offset [D
literal 0xb0013080 in static-init pool 0xa017bd50; NOTES §7]. PART[4] ids
0x101/0x103/0x104 (+0/+1/+2) and PART[8] ids 0x102 (+0x79, 11 B), 0x105 (+0x18,
20 B), 0x1b3 SIM PIN (+0, 9 B) point into eep_nvm / SIM areas [D NOTES §7;
exact bases ?].

Validation (content offset → flash file offset, [D] bytes shown):
| item | content off | flash file off | bytes |
|---|---|---|---|
| VIN (placeholder, 17 B) | 0x004..0x015 | 0x2db5a | `56 49 4e 34..37` = "VIN45678901234567" |
| 0x146 POW_NAD_ALWAYS_ON_MAX_TIME u16 | 0x072 | 0x2dbc8 | `ff ff` |
| 0x147 POW_MAX_NAD_ACTIVATIONS u16 | 0x074 | 0x2dbca | `78 00` (120) |
| 0x14a POW_PERIODIC_WAKUP_TIME u16 | 0x076 | 0x2dbcc | `ff ff` |
| SERVER_HOST_NAME 0x64 str[256] | 0x192 | 0x2dce8 | all `00` (no default) |
| 0x190 GPRS_IDLE_TIMEOUT u8 | 0x399 | 0x2def1 | `03` |
| 0x1f1 TCU_ACTIVATED u8 | 0xa27 | 0x2e587 | `01` |
Full-image check: eep_cod record (6 sectors, 0x2db24..) vs template 0xa04f5cd0:
differences only at content 0x2..0x3 (CRC `1c 19` vs `00 00`) and content 0xa32
(0x1f8 NAD_POWER_ACT: flash 0x00, template 0x01) [D script diff].

## 5 Default image (compile-time template)

Extent: 0xA04F5CD0..0xA04F8844 in slot1_code.bin/application (0x2b74 bytes) [D
find "VIN45678901234567"@0x4f5cd4]. Layout: [0,0xa54) = eep_cod template
(starts `06 00 00 00` + VIN, CRC field zero), [0xa54,0xa54+0x2120) = eep_nvm
template (ends with 0x20-byte trailer `f0 0f a5 5a | 00 00 00 00 | c0 4e 00 00
| ... | 3c` at template offset 0x2100 — magic/size fields [?]) [D runs script].
Pointer 0xa04f5cd0 is referenced from: 0xa03d3bb4 (defaults writer, literal
0xa03d3bf8), 0xa0163664 (init region), and the descriptor table 0xa04f8d6c [D
refs.tsv].
Install path: diag shell command `f49` ("Program all factory data", handler BGT__x
0xA042DCA0): on argument 1 it calls 0xA03D3BB4 which copies the 0x2b74-byte
template to EEP offset 0x5504 via sub_a0219f24 (EEP-area writer), prints
"Setting of EEP dynamic defaults succeeded./FAILED!", then reinitialises
("BGT: Re-initialization is finished!", "Use <f49 1> to commit re-initialization")
[D pseudocode 0xa042dca0, strings 0xa042dd2c, 0xa03d3c24]. The per-item dynamic
re-writer ("Update EEP Dynamic Coding Item %s" / NVM Item, static layout table at
RAM 0xb0011f28, 33 entries + 33×20-byte dynamic descriptors) is sub_a043ff74
("static EEP-WRITE OK!/FAILED"), driven from the eeps/static-write diag command
0xa042d71c [D ref.py, callers]. Normal coding-session commits go through
BspNvm::write → sub_a03ac8e4 (erase-copy-verify area writer) [D callers list].
Automatic first-boot install of defaults: [?] — no caller of the defaults writer
outside the f49 handler was found; the dump unit already carries the template.

## 6 Default-value table (highlights)

Full machine-readable table: `coding_defaults.tsv` (191 rows = coding_final.tsv).
Values below are from the eep_cod template == flash record (both agree unless
noted). All multi-byte numbers little-endian [D: 0x147 `78 00` = the code's clamp
max 0x78=120 at 0xa02e6a50; 0x212/0x213 `2c 01` = 300].

Wake / power / timers (consumer 0xa02e6a50: value × 60000 ms for 0x146/0x14a,
value × 60 s for 0x14a-sec copy and 0x1f0; range checks 1..0xFFFF pass, so
0xFFFF is a legal "maximum" value [D literal pool 0xa02e6d78 = 0xffff,
0xa02e6db4 = 0xea60]):
| id | name | off | default | meaning |
|---|---|---|---|---|
| 0x146 | POW_NAD_ALWAYS_ON_MAX_TIME | 0x72 | 65535 (0xFFFF) | minutes; ≈45.5 days ⇒ feature effectively unbounded |
| 0x147 | POW_MAX_NAD_ACTIVATIONS | 0x74 | 120 (0x0078) | activation budget; code rejects >120 and falls back to 120 |
| 0x14a | POW_PERIODIC_WAKUP_TIME | 0x76 | 65535 (0xFFFF) | minutes; ≈45.5 days ⇒ periodic wakeup effectively off |
| 0x14b | PERIODIC_WAKEUP_FROM_OFF_MODE | 0x9f6 | 1 | enabled flag (fallback on read failure is also 1) |
| 0x14c | WAITING_TIME_FOR_SMS | 0x9f7 | 3 | |
| 0x1ef | (min time for NAOM) | 0xa20 | 60 | |
| 0x1f0 | TRACKING_MIN_TIME_FOR_OFM | 0xa22 | 30 | minutes (×60 s in code); read-fail fallback 1800 [D 0xa02e7378] |
| 0x190 | GPRS_IDLE_TIMEOUT | 0x399 | 3 | |
| 0x20d | SMS_SENDING_TIMEOUT | 0x172 | 20 | |
| 0x211 | MAX_SMS_RETRIES | 0x176 | 3 | |
| 0x212 | ACP_REPLY_TIMEOUT | 0x178 | 300 (2c 01) | |
| 0x213 | VAS_CHKTMR_THRESHOLD | 0xa4e | 300 (2c 01) | |
| 0x186 | EVT_HISTORY_REPORTING_INTERVAL_FACTOR_IGN_OFF | 0x9fc | 4 | |
| 0x188 | EVT_HISTORY_REPORTING_TIMEOUT_FACTOR | 0x9fe | 28 (1c 00) | |
| 0x193 | EVT_HISTORY_REPORTING_INTERVAL_IGN_ON | 0xa04 | 300 (2c 01) | |
| 0x144 | BAT_UNDERVOLTAGE_TEST_INTERVAL_FACTOR | 0xa24 | 1 (01 00) | |
| 0x143 | VEHICLE_BATTERY_UNDERVOLTAGE | 0x9f5 | 10 | |
| 0x141 | BUB_UNDERVOLTAGE | 0x9f4 | 3 | |
| 0x142 | BUB_UNDERVOLTAGE_TEST_INTERVAL_FACTOR | 0xa1a | 1 (01 00) | |
| 0x154 | GPS_UNAVAILABLE_TIMEOUT | 0xa28 | 0 | |
| 0x1f1 | TCU_ACTIVATED | 0xa27 | 1 | both sources agree |
| 0x1f3 | AUDIO_TYPE | 0xa2d | 0 | |
| 0x1f7 | POWER_MODE | 0xa31 | 0 | |
| 0x1f8 | NAD_POWER_ACT | 0xa32 | template 1 / flash 0 | only byte that differs between sources |

Other equipment/feature defaults (nonzero in template): GPS_INTERNAL_GPS_
EQUIPPED 0x11e=1 @0x22; IML_OUTPUT_ENABLED 0x137=1 @0x4d; BUB_EQUIPPED 0x132=0
@0x48; BUB_OVER_TEMPERATURE 0x134=80 @0x4a; BUB_TEMP_TEST_PERIOD 0x135=2;
BUB_COOL_DOWN_TIME 0x136=10; TCU_OVERTEMPERATURE 0x112=85 @0x9f3;
TCU_TEMP_TEST_INTERVAL_FACTOR 0x113=1 @0xa1c; GEOFENCE_RADIUS 0x124=50 @0x68;
GEOFENCE_INTERVAL_FACTOR 0x125=1; GEOFENCE_RADIUS 0x189=1 @0xa00;
GEOFENCE_INTERVAL_FACTOR 0x18a=300 @0xa02; ALARM_MIN_HIJACK_BUTTON_ACTIVATION
0x160=3; ALARM_MIN_ALARM_SYSTEM_ACTIVATION 0x16a=30; MIN_TAMP_ALARM_ACTIVATION
0x16f=30; ACC_OUTPUT_RANGE 0x12f=40 @0x34; ACC_CONFIG_PARAM 0x12e=2; antenna
test interval factors 0x110/0x11d=5; session ids 0x11 @0x9fa = 420 (a4 01);
0x220/0x221/0x222 = 0x7FFFFFFF each. (See TSV for every row.)

## 7 Items without defaults in these sources

- Empty strings in the template (all zero): SERVER_HOST_NAME 0x64 @0x192 (256 B),
  APN 0x61 @0x49a, GPRS_USER_ID 0x62 @0x59a, GPRS_PASSWORD 0x63 @0x69a, DNS1
  0x19a @0x79a, DNS2 0x19b @0x89a, SMS_NUMBER 0x202 @0x104 (21 B), 0x196 user id
  @0x39a, Ecall/Bcall numbers 0x200/0x201, PAC host name and other CONN_NOx
  buffers — all `empty` [D TSV]. On a virgin unit they are written by dealer
  coding / provisioning (NOTES §12/§13; the data-zone provisioning values are out
  of scope here).
- SERVER_PORT 0x65 @0x292 = `be d7` — non-zero template value: LE 0xd7be = 55230
  (BE 0xbed7 = 48855; consumer endianness [?] — all other u16 items are LE).
- PART[4] ids 0x101,0x103,0x104 and PART[8] ids 0x102,0x105,0x1b3 (SIM PIN —
  credential-like: "empty / 9 chars") live outside eep_cod; per-item defaults not
  decoded here — eep_nvm template bytes exist at 0xA04F6724 [D], allocation via
  table 0xA04F8844 [D]; dump's eep_nvm additionally holds runtime records that
  differ from the template [D diff script].
- Dynamic ids 0x10e (IMEI) / 0x117 (IMSI): no descriptor, served by
  Imei/simMgmt services [D NOTES §7].
- NAVI_ID / DCM_ID (hint "0x27 14 B / 0x5B 4 B / 0x5A 8 B"): not in the
  193-descriptor coding table [D grep coding_final.tsv, coding_id_names.tsv];
  they belong to the IPC-diag USER_COLLATION store (NOTES §12) — storage [?],
  likely NVM; no default found in eep_cod/eep_con.

## 8 Open items

1. CRC16 algorithm/range of the partition header field (observed 0x191c for the
   template; RAM copy keeps 0x0000) [?].
2. Meaning of `06 00` (guessed record type 6 = coding) and of the eep_nvm
   template trailer `f0 0f a5 5a ... c0 4e ... 3c` [?].
3. Auxiliary `30 fc ff ff` records at 0x2d924 / 0x2e724 (contain id lists
   0x101..0x106 / 0x108..0x119 as u16 pairs — likely write counters or record
   directories) [?].
4. Exact CPU↔dump address relation for the EEP zone (static area 0xa07fe000 vs
   dump 0x700000+) and whether the bootloader auto-installs the template on
   first boot [?].
5. PART[4]/PART[8] base values (pointer table *(0xB0013080)) — .data initial
   values are in the data image, not read here (privacy rule) [?].
6. Endianness confirmation for SERVER_PORT consumer.

## 9 Evidence

Addresses (slot1_code.bin = application.bin + 0x20000; addresses = 0xA0000000+off):
- Template: 0xA04F5CD0 (eep_cod default, 0xa54 B), 0xA04F6724 (eep_nvm default,
  0x2120 B), end 0xA04F8844; placeholder VIN 0xA04F5CD4.
- Partition descriptor table 0xA04F8D54 ({name,u16 off,template,size} ×16 B,
  entries eep_con/eep_cod/eep_nvm + 0 terminator); record-name strings
  0xa056a159/0xa056a161/0xa056a169.
- NVM id allocation table 0xA04F8844 ({id,off,size} ×12 B).
- Defaults writer 0xA03D3BB4 (literals 0xa03d3bf0..: len 0x2b74, EEP off 0x5504,
  src 0xa04f5cd0); f49 handler BGT__x 0xA042DCA0 (strings "BGT: Re-initialization
  is finished!", "Program all factory data"); static writer sub_a03ac8e4
  (literals 0xa03acb2c: area 0xa07fe000, 0xa07ffffe, 0xa07c0000, size 0x1d64);
  dynamic-item rewriter 0xa043ff74 (layout table *(0xa04400a0) = 0xb0011f28,
  buffer 0xb038f530); per-item session writer 0xa043eb98 (startCodingSession
  0xa03d4f28 / commit 0xa03d4dcc).
- Wake consumer CODING_ID_POW_MAX_NAD_ACTIVATIONS__x 0xa02e6a50 (id literals
  0xa02e6d08..=0x147/0x146/0x14a/0x14b/0x1f7; caps: 0x78 for 0x147, 0xffff for
  0x146/0x14a; ×60000 ms; ×60 s; fallbacks 120 / read-fail 1 for 0x14b / 3 for
  0x14c / 1800 for 0x1f0).
- Flash (eep_slot1.bin file offsets): eep_con 0x2d724, mgr 0x2d924, eep_cod
  0x2db24 (header f0 ff "eep_cod" @0x2db24; content `06 00 1c 19` @0x2db56; VIN
  @0x2db5a), mgr 0x2e724, eep_nvm 0x2e924, zone end 0x30f24+0x200.
- Scripts: scripts/eep_extract_defaults.py (extraction, flash/template diff, CRC
  attempts; reuses the masking logic of the failed scripts/coding_defaults.py).
- Output: coding_defaults.tsv, 191 item rows (idx, id, name, offset, length,
  default_value, source, evidence).
