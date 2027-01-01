# SVE installer password, settings catalog and web auth

Revision: 2027-01-01 — expanded from eight common settings to a 134-setting
catalog and verified read-only on sve-s3 0.4. Static evidence is from the SVE
Tech app bundle (env/work/extract/sve/decompiled.js, not redistributed here).
Live verification used read-only BLE frames; no setting write was sent to the
inverter.

## Scope and safety

- The headless firmware exposes **134** installer settings in ten groups. The
  source of truth is `protocol/sve-settings-catalog.json`;
  `firmware/tools/gen_settings_catalog.py` generates
  `firmware/lib/protocol/settings_catalog_data.inc`. Every catalog row carries
  `setter_evidence` and `descriptor_evidence` line numbers in the app bundle
  (the bundle is not redistributed).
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

Total: **134 settings, 114 read successfully, 20 unavailable on this unit.**
The 20 unavailable rows are shown disabled by the page:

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
| 0x2186 / 1 | ok |
| 0x21B4 / 3 | Modbus exception |
| 0x21BD / 1 | Modbus exception |
| 0x2520 / 1 | Modbus exception |
| 0x2540 / 1 | Modbus exception |
| 0x2567 / 6 | Modbus exception |
| 0x256D / 6 | Modbus exception |
| 0x5000 / 42 | ok |
| 0x5101 / 1 | ok |
| 0x5104 / 1 | ok |
| 0x510E / 11 | ok |

The rejection is a Modbus exception response (the parser reports
`BadFunction`; function 0x83 rather than a length/CRC error). The app can use
different blocks for other models; this unit does not serve these ranges.
A full `GET /api/settings` took about 3.5 s while the telemetry loop was
running.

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

### Encoding rules

- `number`: display value = raw / scale. The scale comes from the descriptor
  unit (for example 0.1 V steps → scale 10, 0.01 Hz → scale 100, 0.1 % →
  scale 10). Values that cannot be represented on the step or exceed uint16
  are rejected.
- `time`: raw = hour × 256 + minute; API display value is integer minutes
  since midnight (0-1439). The page displays HH:MM and posts minutes.
- `enum`: raw must be one of the options in the catalog; `bool`: 0 or 1.
- Bounds come from the app descriptors where known. Range limits are not
  enforced by the firmware beyond type, option, time and uint16 checks.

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

Not implemented as writes: 32-bit values (the app sends two 0x06 frames), block
writes for ASCII/communication settings, and settings outside the 134-row
catalog. The page Save action writes immediately; settings marked `sensitive`
ask for browser confirmation first. The write path was **not tested against
the live inverter**.

## Web API and authentication

- `GET /api/settings` (header `X-SVE-Token`) returns
  `{ok,locked,inverter_connected,groups,block_errors,settings}`. Each setting
  carries `id,label,group,group_label,type,value,unit,step,options,sensitive,
  `available` and, when unavailable, `error` (`read_failed` or
  `decode_failed`). `groups` is in UI order. `block_errors` entries include
  `start,words,block,error,detail`. Historical `value` is omitted when
  unavailable.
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
- Maintenance routes (`/update`, `/api/reboot`, `/api/recovery/arm`,
  `/api/recovery/clear`, BLE/link toggles, `/api/scan`, `/api/probe`, `/api/ha`)
  require either `X-SVE-Admin: <SECRET_WEB_ADMIN_PASS>` or, in normal mode, a
  valid `X-SVE-Token`. The admin password does **not** unlock `/api/settings`.
  Credentials are only accepted in headers, never in URLs. `SECRET_WEB_ADMIN_PASS`
  also protects the fallback AP (WPA2) when 8..63 characters; otherwise a
  random per-device AP password is persisted in NVS and printed on serial.
- The page keeps the token only in a JS variable and sessionStorage; it never
  stores the password. Search, group filtering, time inputs, disabled
  unavailable rows and the sensitive-confirmation prompt are implemented in
  `firmware/src/web_ui.h`.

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
- The reference catalog also records 31 deferred addresses (communication/
  ASCII/DNS, 32-bit time-power groups, 32-bit grid times, moving-average
  voltage) and the full 208-row setter extraction. Those are not exposed.
 - The security hardening above is in the local sve-s3 0.5 build (host/build
   verified only; the board was off-network, so it was not flashed or live-tested
   for this revision). Limitations: the installer password on this unit is short
   and the page is plain HTTP, with no TLS or signed OTA image; only appropriate
   on a trusted LAN. Some descriptor units and option labels come from the app
   and have not been independently validated on hardware. Writes remain untested
   on live hardware by owner instruction.
