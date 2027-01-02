# Protocol specifications and references

This directory documents the SVE/Senergytec inverter protocol used by the
firmware. Everything here was transcribed by static analysis of the vendor
Android app; no app package or extracted app code is redistributed.

| File | What it is | Provenance |
|---|---|---|
| `sve-registers.md` | SVE/Senergytec inverter BLE Modbus register map, framing and field decode, with app line citations | Static analysis of the SVE Tech React Native bundle; `0x2016` SOH from SolarTouch 6.17.9 |
| `sve-registers.json` | Machine-readable version of the SVE register map | Same analysis; revised for SolarTouch `0x2016` SOH |
| `sve-settings.md` | Installer password register, 190-setting advanced catalog, read blocks, Modbus `0x06` write/echo protocol, web auth model | Static analysis of the SVE Tech bundle; read-only live checks on a reference inverter |
| `sve-settings-catalog.json` | Machine-readable 190-setting catalog used to generate the firmware (labels, groups, registers, types, units, options, sensitivity) | Static analysis of the SVE Tech bundle; labels/overrides curated for the firmware |

Synthetic SVE inverter frames used by the host tests are built in
`firmware/test/fixtures.h` (Modbus RTU `0x03` responses for the `0x1010`,
`0x1300`, `0x2000` and `0x1A00` blocks). They are not device captures.

## Quick protocol summary

### Inverter BLE

- GATT service `FF10`, write characteristic `FF11`, notify `FF12`
  (full 128-bit UUIDs `0000ff10-0000-1000-8000-00805f9b34fb` etc.).
- Modbus RTU, slave address `0x01`, function `0x03` (read holding
  registers), CRC16-Modbus little-endian on the wire. The default telemetry
  path is read-only. The password-protected settings page can additionally
  send function `0x06` for the 190-setting catalog; see `sve-settings.md` and
  `sve-settings-catalog.json`.
- Blocks read by the firmware: `0x1010` (104 words, PV1/PV2/total, inverter
  temperature and work mode), `0x1300` (126 words, grid/load/backup/smart/gen),
  `0x2000` (55 words, battery values reported by the inverter), `0x1001`
  (15 words, AC output phases), `0x1A00` (48 words, model/serial/firmware),
  `0x1B10` (24 words, model-name continuation), plus `0x2100` (98 words)
  and `0x209A` (1 word) on the slow cycle.
- Writes: only via an unlocked settings session, one register at a time
  (`0x06`), followed by a block read-back. The write path is host-tested but
  was not exercised on the live inverter.
- Battery readings come from the inverter's `0x2000` block (SOC 0x2000,
  voltage 0x2006, current 0x2007, power 0x2009, charge/discharge energy
  0x200B/0x200F, SOH 0x2016, temperature 0x201B). They are inverter telemetry,
  not a separate battery BMS protocol. The SOH word comes from the SolarTouch
  6.17.9 mapping; see `sve-registers.md`.

The firmware uses only the BLE Modbus path for telemetry; cloud mode is not
implemented.

## Verification status

- Host tests: `firmware/tools/run_host_tests.sh` — 205 checks pass, including
  the generated settings catalog (coverage, unique ids/addresses, encoding of
  scaled values, time packing and enum validation), the browser Wi-Fi config
  blob (magic/version, lengths, reserved bytes, CRC32) and the security helpers
  (constant-time comparison, media-type/MAC/int parsing, switch validation).
- Integration tests: 73 `pytest` tests, strict `mypy`, and 21 Node
  `webflash` tests pass.
- Battery SOH (`0x2016`) was live-validated on an HB-SVE 1P/6K Plus (DSP
  340404) using the SolarTouch 6.17.9 mapping: 100 %, with the SOH valid bit
  set. The SVE Tech app's `0x2291` `BATTERY_SOH__1` read returns Modbus
  exception `0x02` on this inverter.
- Live BLE against a real SVE inverter decoded identity, grid, load, battery
  and energy fields (PV values were zero at night).
- PV/grid energy counters were live-validated: 0x1021 total PV is raw kWh;
  0x1027 today PV is raw Wh (/1000 = kWh); 0x1306/0x1308 grid lifetime
  import/export and 0x1332/0x1334 today import/export are /100 kWh. Load today
  (0x1336), battery charge today (0x200B) and battery discharge today (0x200F)
  use the same /100 kWh scaling.
- Normal-load total energy (0x1310) was live-validated as /100 kWh. It is
  exposed as `sensor.sve_load_energy_total`.
- Inverter temperature (BasicTemperature, 0x101C) was live-validated as signed
  raw °C; the app treats -30 as unavailable. It is exposed as
  `sensor.sve_inverter_temperature`.
- Password-protected settings read/unlock were live-validated: after unlocking
  with the inverter installer password, `GET /api/settings` returned all 134
  catalog descriptors, 114 available values and 20 unavailable rows on the
  reference HB-SVE 1P/6K Plus unit; 7 read blocks (0x2168/24, 0x21B4/3,
  0x21BD/1, 0x2520/1, 0x2540/1, 0x2567/6 and 0x256D/6) were rejected by the
  inverter with a Modbus exception, and lock immediately restored 401. No
  setting write was sent. The 0x06 frame/echo format and echo validation are
  covered by host tests.
- Fields not proven by the app are left with their valid bit clear.

The SVE-only **sve-s3 0.12** BLE-only build passes the host, integration and
Node test suites and has been OTA-flashed and verified on an HB-SVE 1P/6K Plus
inverter (SOH 100 %, `inv_errors` 0).

## Privacy

No real device serial numbers, account credentials, tokens or owner identifiers
are stored in this directory. Synthetic identities are used in fixtures.

## License

The original documentation and data in this directory are GPL-3.0-or-later
(see `../LICENSE`). Third-party credits and full license texts are in
[`../THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md) and
[`../licenses/`](../licenses/).

## Open-source references

The protocol work was cross-checked against
[esphome-lumentree](https://github.com/syssi/esphome-lumentree) (Apache-2.0) and
[lumentreeHA](https://github.com/ngoviet/lumentreeHA) (MIT). No source files
from either project are bundled in this repository.
