# SVE installer password, settings catalog and web auth

Revision: 2027-01-02 — added 56 SolarTouch 6.17.9 hybrid-menu settings
(power limit/energy management, reactive power, peak shaving, other hybrid) and
the six-slot 0x2600 time-base scheduler, live read-only verified on sve-s3
0.15. Earlier revision: 2027-01-01 — expanded from eight common settings to a
134-setting catalog and verified read-only on sve-s3 0.4. Static evidence is
from the SVE Tech app bundle (env/work/extract/sve/decompiled.js, not
redistributed here). Live verification used read-only BLE frames; no setting
write was sent to the inverter.

## Scope and safety

- The headless firmware exposes **190** installer settings in fourteen groups,
  plus the six-slot 0x2600 time-base scheduler through `/api/scheduler`. The
  source of truth is `protocol/sve-settings-catalog.json`;
  `firmware/tools/gen_settings_catalog.py` generates
  `firmware/lib/protocol/settings_catalog_data.inc`. The original rows carry
  `setter_evidence` and `descriptor_evidence` line numbers in the app bundle;
  the 2027-01-02 hybrid rows cite the SolarTouch 6.17.9 local menu scan (the
  bundle is not redistributed).
- The password comparison is done on the ESP32 using the value in the
  inverter's installer-password register, not a hardcoded default.
- Read/unlock was verified live on 2027-01-01. The Modbus 0x06 write frame and
  echo parser are covered by host unit tests. **No write was sent to the live
  inverter** (owner instruction), so the first real Save is unverified on
  hardware. A write is immediately followed by a read-back of its block; a
  mismatch is reported as a failure.
- The settings page is plain HTTP on the LAN. Do not expose it to the internet.
- The vendor app has a hardcoded superadmin bypass at decompiled.js 1523752.
  This firmware deliberately does **not** accept that bypass.

## Installer password register

| Item | Value | Evidence |
|---|---|---|
| Register | 0x303F (12351 decimal), INVERTER_PASSWORD | 447055 |
| Read request | 0x03, start 0x303F, count 8 → 01 03 30 3F 00 08 7B 00 | readDirective 490983; getInverterpassword 522619 |
| Data | 8 registers = 16 ASCII bytes; NUL bytes stripped | 522633-522719; getAscii 490577-490588 |
| App login | compares the trimmed entered password with the stored ASCII string | 1523450-1523835 |
| Bypass in vendor app | literal superadmin is also accepted | 1523752 |

Example app request builder: readDirective(ADDRESS.INVERTER_PASSWORD, 8)
(522646-522652), then parseReadResult(..., {offset:16, dataType:ASCII})
(522693-522708). The 0x303F password register is not part of the settings
catalog and this firmware never writes it.

## Settings catalog

The app's setter functions (starting at decompiled.js 536865) and the address
tables (447055-447096) define 164 writable addresses for this first pass.
Descriptors supply labels, units and options; the main descriptor table is
1384000-1398500 and the option tables start at 447102. Group membership and
readability on the owner's HB-SVE 1P/6K Plus (live, 2027-01-01):

| Group id | Label | Settings | Readable live |
|---|---|---:|---:|
| main | Main | 1 | 1 |
| time_of_use | Time of use | 28 | 26 |
| battery | Battery | 35 | 31 |
| backup | Backup | 7 | 7 |
| generator | Generator | 15 | 15 |
| smart_load | Smart load | 20 | 6 |
| inverter | Inverter | 5 | 5 |
| grid | Grid | 15 | 15 |
| protection | Protection | 7 | 7 |
| parallel | Parallel | 1 | 1 |
| power_limit | Power limit | 18 | 18 |
| reactive_power | Reactive power | 29 | 29 |
| peak_shaving | Peak shaving | 4 | 4 |
| other_hybrid | Other hybrid | 5 | 5 |

Total: **190 settings, 170 read successfully on sve-s3 0.15, 20 unavailable on
this unit.**
The 20 unavailable rows are hidden by default. Ticking **Show unavailable
settings** in the filter bar reveals them (disabled) so they can be inspected:

- **time_of_use (2)**: storage_discharge_end_soc_time3 (0x217E),
  storage_discharge_end_voltage_time3 (0x217F).
- **battery (4)**: battery_charge_efficiency (0x21B4),
  battery_rate_temperature (0x21B5),
  battery_temperature_compensated_capacity (0x21B6),
  battery_temperature_compensated_voltage (0x21BD).
- **smart_load (14)**: smart_load_port_b/c and the port B/C start/end power,
  SOC, voltage and always-on fields at 0x2520-0x2572.

These rows are not omitted: the page lists them with values unavailable so a
different firmware/model variant can still expose them. The full reference
extraction from the app (208 settable rows, 238 addresses, including groups
not implemented in the firmware yet) is in
`env/work/findings/sve-settings-catalog.json` and `.md`.

### Read block plan and live result

Reads are sequential Modbus 0x03 requests; the firmware uses these blocks and
maps returned words into catalog rows. Blocks rejected by the inverter
produce a `block_errors` entry; settings newly covered by a rejected block are
`available:false` with `error:read_failed`.

| Start / words | Result on HB-SVE 1P/6K Plus |
|---|---|
| 0x202F / 1 | ok |
| 0x2100 / 125 | ok |
| 0x2168 / 24 | Modbus exception; 0x2168-0x217C already read by 0x2100/125 |
| 0x2180 / 6 | ok |
| 0x2186 / 5 | ok (covers 0x2186-0x218A) |
| 0x21B4 / 3 | Modbus exception |
| 0x21BD / 1 | Modbus exception |
| 0x2520 / 1 | Modbus exception |
| 0x2540 / 1 | Modbus exception |
| 0x2567 / 6 | Modbus exception |
| 0x256D / 6 | Modbus exception |
| 0x30B0 / 13 | ok |
| 0x30EE / 10 | ok |
| 0x5000 / 42 | ok |
| 0x5030 / 2 | ok |
| 0x5033 / 17 | ok |
| 0x5059 / 9 | ok |
| 0x5101 / 1 | ok |
| 0x5104 / 1 | ok |
| 0x510E / 11 | ok |
| 0x5121 / 1 | ok |

The rejection is a Modbus exception response (the parser reports
`BadFunction`; function 0x83 rather than a length/CRC error). The app can use
different blocks for other models; this unit does not serve these ranges.
A full `GET /api/settings` on 0.15 took about 4.2 s while the telemetry loop
was running, returning 190 settings, 170 available and 7 block errors.

The original eight end-user settings remain in the catalog and were live-read
again during the 134-row test:

| id | Register | App descriptor | Type | Unit |
|---|---|---|---|---|
| work_mode | 0x2100 | StorageWorkMode | enum | — |
| grid_charge | 0x2115 | BatteryGridChargeEnable | bool | — |
| grid_charge_power | 0x2116 | BatteryMaximumGridChargePower | number | W |
| grid_charge_soc | 0x2117 | BatteryCapacityOfGridChargeEnd | number | % |
| max_charge_power | 0x2118 | BatteryMaximumChargePower | number | W |
| charge_end_soc | 0x2119 | BatteryCapacityOfChargeEnd | number | % |
| max_discharge_power | 0x211A | BatteryMaximumDischargePower | number | W |
| discharge_end_soc | 0x211B | BatteryCapacityOfDishargeEnd | number | % |

Work mode values (447115-447116):

| Value | Label |
|---|---|
| 0 | Self-used |
| 1 | Feed-in priority |
| 2 | Time-based control |
| 3 | Backup charge |
| 4 | Battery discharge |
| 5 | Backup load |

## SolarTouch 6.17.9 hybrid settings

The 2027-01-02 release adds 56 settings from the SolarTouch local hybrid menu.
All 56 were read successfully on sve-s3 0.15. The catalog JSON carries the exact
ids, labels, addresses, scales, signed flags, word counts, ranges and options;
the main points are:

### Power limit / energy management (`power_limit`, 18 rows)

- `0x30B0` meter Modbus address; `0x30B1` digital meter type; `0x30B2`
  direction; `0x30B3` power limit function; `0x30B4` CT ratio; `0x30B5` sensor
  position; `0x30B6` adjustment period (s); `0x30B7`/`0x30B8` decrease/increase
  points (W); `0x30B9`/`0x30BA` active power limit (u32, W, high word first);
  `0x30BB` abnormal-communication power (%); `0x30BC` shutdown at 0% (0/1).
- Generation: `0x30EE` control (0..3), `0x30EF`/`0x30F0` hard limit (u32, W),
  `0x30F1`/`0x30F2` soft limit (u32, W).
- Export: `0x30F3` control (0..3), `0x30F4`/`0x30F5` hard limit (u32, W),
  `0x30F6`/`0x30F7` soft limit (u32, W).
- Live values include function=2 (CT sensor), meter type=8
  (CHINT/DDSU666), modbus=1, adjustment=1 s, hard/soft generation and export
  limits=6000 W, and active power limit=0.
- `0x30F8` meter IP is an ASCII field and is not exposed by the numeric
  catalog. `0x3089`/`0x308E`/`0x2194` are plant-type-4 rows and were not added.

### Reactive power (`reactive_power`, 29 rows)

- `0x5030` mode: 0 pure active, 1 cosφ, 2 constant reactive power, 3 cosφ(P),
  4 Q(U), 9 Q(P). Live mode=1.
- `0x5031` power factor = signed int16 / 1000 (range -1..1). Live=1.0.
- `0x5033` settling time (s). `0x5121` constant reactive power = signed
  int16 / 100, range -100..100%.
- `0x5059` cosφ(P) curve type 0..3.
- `0x5034`-`0x5037` cosφ(P) power nodes (%), `0x5038`-`0x503B` PF nodes
  (signed /1000), `0x503C`-`0x503F` Q(U) voltage nodes (%),
  `0x5040`-`0x5043` Q(U) reactive nodes (signed /10), `0x505A`-`0x505D` Q(P)
  active nodes (%), `0x505E`-`0x5061` Q(P) reactive nodes (signed /10).
  Live values include PF nodes [1, 1, 1, -0.9], Q(U) voltage
  [93, 97, 103, 107]%, and Q(U) reactive [48.4, 0, 0, -48.4]%.
- The app hides some reactive rows under conditions, but the listed addresses
  are live-readable and are exposed by the bridge.

### Peak shaving and other hybrid

- Peak shaving (`peak_shaving`, 4): `0x2187` grid peak shaving enable,
  `0x2188` hesitation time (s), `0x2189` battery discharge time (s), `0x218A`
  generator peak shaving enable. All live 0.
- Other hybrid (`other_hybrid`, 5): `0x2140` buzzer enable (live 0), `0x2143`
  parallel mode (live 0), `0x214D` parallel battery connection type (0 parallel,
  1 independence), `0x2159` AC coupling enable (live 0), `0x215A` RS485 device
  (0..10). Model-gated Maxwell/Edison and plant-type-4 rows are excluded.

### Six-slot time-base scheduler (`0x2600`)

The six-slot scheduler is not a scalar catalog row. Each slot is eight
big-endian 16-bit registers at `0x2600 + 8*slot`, exposed through
`GET /api/scheduler` and `POST /api/scheduler/write` after installer unlock.
The live 0x2600 block read all 48 words. The live slot 1 sample is:

    07F4 0C00 0000 0000 0000 0014 01C2 0000

Decoded as mode 0 (Close), cycle 1 (every week), all seven weekdays, start
12:00, end 00:00, power 0 W, SOC target 20%, voltage word 450 (45.0 V), no
date. `0x214C` time-based control and `0x2124` capacity mode were both 0.

| Word | Meaning |
|---|---|
| +0 | mode bits 0..1 (0 Close, 1 Charge, 2 Discharge), cycle bits 2..3 (0 Once, 1 EveryWeek), weekday mask bits 4..10 with bit 4=Monday ... bit 10=Sunday |
| +1 | start time HH*256 + MM |
| +2 | end time HH*256 + MM |
| +3/+4 | power in W, high word first (u32) |
| +5 | end SOC (%) in capacity mode 0 |
| +6 | end battery voltage raw 0.1 V in capacity mode 1 |
| +7 | date: 0 = none, otherwise day bits 0..4, month bits 5..8, year=2020+bits 9..13 |

The API returns both target fields (`soc`, `voltage` raw/10) and the UI shows
the one selected by `capacity_mode`. Writes accept a partial slot update
(`slot`, `mode`, `cycle`, `days`, `start_minutes`, `end_minutes`,
`power_watts`, `soc`, `voltage`, `date`), preserve omitted fields, read the
block first, write only changed words, and verify the full slot by read-back.
The UI always confirms scheduler writes. A slot is marked unavailable if mode,
cycle, times, or a non-zero date cannot be decoded.

### Encoding rules

- `number`: display value = raw / scale. The scale comes from the descriptor
  unit (for example 0.1 V steps → scale 10, 0.01 Hz → scale 100, 0.1 % →
  scale 10). Two-word rows (`words:2`) are read high word first and decode as
  u32 (or i32 if `signed`); signed 16-bit rows decode as two's-complement.
  Ranges in `min`/`max` are enforced on write where present.
- `time`: raw = hour × 256 + minute; API display value is integer minutes
  since midnight (0-1439). The page displays HH:MM and posts minutes.
- `enum`: raw must be one of the options in the catalog; `bool`: 0 or 1.
- Bounds come from the app descriptors where known. Rows without `min`/`max`
  are still limited only by type, option, time, and signed/word width checks.

## Write protocol

The app uses Modbus function 0x06 (single register write) for scalar settings
(BLE_DIRECTIVE.WRITE = 6 at 447039; writeDirective 491285-491324):

    request: [01][06][regHi][regLo][valHi][valLo][crcLo][crcHi]
    example 0x2119 = 90: 01 06 21 19 00 5A D2 0A

The inverter replies with the standard 8-byte echo. The app's setSomeOptions
validates each echoed value (491398-491487; response parsing 490283-490311).
The firmware checks slave address, function 0x06, CRC, echoed register and
value, then reads the containing block and requires the register to equal the
requested raw word. Function 0x06 and 0x10 echoes are both 8 bytes; the Modbus
assembler detects them before applying the read byte-count formula.

Two-word settings use two 0x06 frames, high word first. The firmware pre-reads
the containing block, writes only words that differ, and verifies every word by
read-back. The six-slot scheduler follows the same rule for changed slot words.
Not implemented as writes: ASCII/communication settings and settings outside the
190-row catalog plus the scheduler. The page Save action writes immediately;
settings marked `sensitive` and scheduler slots ask for browser confirmation
first. The write path was **not tested against the live inverter**.

## Web API and authentication

- `GET /api/settings` (header `X-SVE-Token`) returns
  `{ok,locked,inverter_connected,groups,block_errors,settings}`. Each setting
  carries `id,label,group,group_label,type,value,unit,step,options,sensitive,
  `min`/`max` when a range is declared, `available` and, when unavailable,
  `error` (`read_failed` or `decode_failed`). Two-word and signed values are
  still plain JSON numbers in `value`. `groups` is in UI order.
  `block_errors` entries include `start,words,block,error,detail`. Historical
  `value` is omitted when unavailable.
- Locked read/write returns 401. The inverter being offline returns 503. All
  read blocks failing returns 502 (`read_failed`). Invalid id/value returns
  400.
- `POST /api/settings/unlock`, JSON `{"password":"..."}`: one server-side
  compare with the 16-byte ASCII value from 0x303F (trimmed; NULs removed).
  Success returns a 32-hex-character token generated from `esp_random()`. The
  token lives in RAM only, never in flash, and idle-expires after 600 s.
  Password and token comparisons use the constant-time helper in
  `firmware/lib/protocol/security_utils.cpp`.
- Five failed unlock attempts trigger a 30 s lockout; subsequent lockout rounds
  double it up to 5 minutes, and the level resets after a successful unlock or
  10 minutes without a failure. `SECRET_WEB_SETTINGS_PASS` in the git-ignored
  `include/secrets.h` is an optional local override; it is empty in the shipped
  example and final image. When non-empty, either the override or the inverter
  password unlocks the page.
 - `POST /api/settings/write` requires JSON and the token;
  `POST /api/settings/lock` invalidates the session token. The settings routes are
  not CORS-enabled. Unlock and write require `Content-Type: application/json`
  (exact media type; parameters such as charset are allowed). State-changing
  routes are POST-only and all responses send no-store, nosniff, DENY,
  no-referrer and restrictive CSP headers.
- `GET /api/scheduler` (same token) returns
  `{ok,locked,available,capacity_mode,time_base_control,slots}`. Each slot has
  `slot,available,mode,cycle,days,start_minutes,end_minutes,power_watts,soc,
  voltage,date,date_raw`; `date` is empty for no date. An undecodable slot is
  returned with `available:false,error:"decode_failed"`.
- `POST /api/scheduler/write` JSON body: `slot` (1..6) plus any of `mode`,
  `cycle`, `days` (array of 0..6, 0=Monday), `start_minutes`, `end_minutes`,
  `power_watts`, `soc`, `voltage` (display V, 0.1 V steps), and `date`
  (`YYYY-MM-DD`, empty/-- clears). Omitted fields are preserved. The handler
  pre-reads, writes only changed words, verifies the full slot, and returns
  `{ok:true,slots:[updated_slot]}`. Like settings writes, it is host-tested
  only until the owner permits a live write.
- Maintenance routes (`/update`, `/api/reboot`, `/api/recovery/arm`,
  `/api/recovery/clear`, BLE/link toggles, `/api/scan`, `/api/probe`, `/api/ha`)
  require either `X-SVE-Admin: <SECRET_WEB_ADMIN_PASS>` or, in normal mode, a
  valid `X-SVE-Token`. The admin password does **not** unlock `/api/settings`.
  Credentials are only accepted in headers, never in URLs. `SECRET_WEB_ADMIN_PASS`
  also protects the fallback AP (WPA2) when 8..63 characters; otherwise a
  random per-device AP password is persisted in NVS and printed on serial.
- The manual inverter picker routes (`GET /api/inverter`,
  `POST /api/inverter/scan`, `GET /api/inverter/scan`,
  `POST /api/inverter/select`) are intentionally open on the LAN like the
  simple BLE on/off control. They only choose which single inverter the bridge
  links to and never write inverter registers. The two POST routes require
  `Content-Type: application/json`. `POST /api/inverter/scan` queues the
  five-second scan and returns 202 immediately, so Home Assistant polling is not
  blocked; `GET /api/inverter/scan` reports `scan_state` and, when done, only
  SVE-like advertisements plus the currently connected inverter, not every
  nearby BLE device. Manual selections are stored in NVS keys `inv_addr`,
  `inv_type` and `inv_manual` in namespace `sve`; selecting automatic
  removes them.
- The page keeps the token only in a JS variable and sessionStorage; it never
  stores the password. Search, group filtering, the Show unavailable settings
  toggle, time inputs, disabled unavailable rows and the sensitive-confirmation
  prompt are implemented in `firmware/src/web_ui.h`.

## Verification summary (2027-01-01)

- Host tests: 231 checks pass, including catalog id/address uniqueness, block
  coverage, scaled-value encode/decode, time packing, enum/bool validation and
  the auth/parsing helpers (constant-time compare, media type, MAC, bounded
  integers and switches).
- Live sve-s3 0.4, build 2027-01-01 01:40:05: locked GET 401; unlock with the
  real installer password 200 and a 32-character token; GET 200 with 134
  settings, 114 available, 7 block errors; lock 200 and subsequent GET 401.
  No 0x06 frame was sent to the inverter.
- Earlier on 0.3, the eight end-user settings were read using a single
  contiguous 0x2100/28 request and lock behavior was verified. The expanded
  build uses the smaller live-safe block split above.
- The reference catalog also records the deferred original addresses
  (communication/ASCII/DNS, old multiword time-power groups, 32-bit grid
  times, moving-average voltage) and the full 208-row setter extraction. Those
  remain unexposed; the 2027-01-02 pass adds only the selected hybrid-menu
  registers plus the structured scheduler.
 - The security hardening above is in the local sve-s3 0.5 build (host/build
   verified only; the board was off-network, so it was not flashed or live-tested
   for this revision). Limitations: the installer password on this unit is short
   and the page is plain HTTP, with no TLS or signed OTA image; only appropriate
   on a trusted LAN. Some descriptor units and option labels come from the app
   and have not been independently validated on hardware. Writes remain untested
   on live hardware by owner instruction.

## Verification summary (2027-01-02, sve-s3 0.15)

- The host suite passes 290 checks, including signed 16-bit and u32 catalog
  encoding, min/max validation, full-word block coverage and the scheduler
  bit/date/time packing tests.
- OTA verified sve-s3 0.15 build 2027-01-02 04:30:50 on the live bridge with
  inverter connected and zero inverter errors immediately before the settings
  checks. No inverter register was written.
- Authenticated read-only `GET /api/settings` returned 190 settings in 14
  groups, 170 available and 7 block errors. All 56 new hybrid rows were
  available; the 20 unavailable rows are the same pre-existing rows. The call
  took about 4.2 s. Live values include `0x30B3=2`, `0x30F0=6000`,
  `0x5030=1`, `0x5031=1.0`, `0x2187=0`, `0x2140=0`, `0x2143=0` and
  `0x2159=0`.
- `GET /api/scheduler` returned six available slots with `capacity_mode=0`
  and `time_base_control=0` in about 0.6 s. Slot 1 decoded to mode 0
  (Close), cycle 1, all weekdays, start 12:00, end 00:00, power 0, SOC 20,
  voltage 45.0 V and no date. Slots 2-6 decoded as mode 0, cycle 0, no days,
  no times and SOC 20.
- No `/api/settings/write` or `/api/scheduler/write` request was sent to the
  live inverter.

Revision: 2027-01-02b — clarified that all 56 new rows are readable live and
recorded the 0.15 read-only verification.
