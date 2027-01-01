# SVE Headless Bridge

ESP32-S3 firmware and a Home Assistant custom integration for **SVE / Senergytec**
hybrid solar inverters. The bridge reads inverter telemetry over Bluetooth LE,
serves a JSON API and a small local web UI, and can push live values into Home
Assistant. The inverter transport is BLE-only.

Battery values come from the inverter's own `0x2000` battery block: SOC,
voltage, current, power, temperature and today's charge/discharge energy. The
project does **not** implement a separate battery BMS BLE connection.

- Repository: <https://github.com/max20091/SVE-ESP32-Home-Assistant>
- Browser USB flasher: <https://max20091.github.io/SVE-ESP32-Home-Assistant/>

## Features

- **SVE inverter over BLE**: GATT service `FF10`, write `FF11`, notify `FF12`;
  Modbus RTU slave 1 with read function `0x03`. Decodes PV1/PV2/total, inverter
  temperature, grid, load, backup, smart load, generator, battery SOC/voltage/
  current/power/temperature and energy counters.
- **Home Assistant integration**: the `sve_bridge` custom component polls
  `/api/state` every 2 seconds and creates one device with 31 telemetry sensors,
  4 diagnostic sensors and 2 connectivity binary sensors. No HA token is needed
  for polling.
- **Firmware-side HA push**: optional background task that writes telemetry to
  Home Assistant's REST state API and pulls weather/forecast data. Enabled only
  when a local `SECRET_HA_TOKEN` is compiled in.
- **Local fallback web UI**: `/` serves a self-contained mobile-friendly page
  with live telemetry, BLE on/off control and grouped installer settings,
  independent of Home Assistant. The BLE control works without a login and the
  page has no external assets.
- **Password-protected settings catalog**: 134 settings across 10 groups,
  exposed only after the inverter installer password is verified server-side.
  Reads and writes use the inverter's Modbus `0x03`/`0x06` path; writes are
  host-tested only. The catalog is in
  [protocol/sve-settings-catalog.json](protocol/sve-settings-catalog.json).
- **Browser USB flasher**: static page under `webflash/` using ESP Web Tools
  to write the public firmware and an optional 2.4 GHz Wi-Fi config blob into
  the board's dedicated `wifi` partition.
- **Recovery mode**: after repeated aborted boots the firmware skips BLE, HA
  and weather tasks and starts a minimal Wi-Fi/AP OTA server.

## Repository layout

| Path | Contents |
|---|---|
| `firmware/` | ESP32-S3 PlatformIO project (Arduino-ESP32, NimBLE-Arduino, ArduinoJson) |
| `firmware/lib/protocol/` | Pure C++ SVE Modbus decoder, RTU framing and CRC |
| `firmware/src/` | BLE link, Wi-Fi/HTTP API, fallback UI, weather, HA push, recovery |
| `firmware/test/` | Host (g++) tests and synthetic SVE fixtures |
| `firmware/tools/` | Host test runner, generators, build stamp and web-flasher packager |
| `protocol/` | SVE register maps, settings catalog and protocol references |
| `custom_components/sve_bridge/` | HACS custom integration |
| `tests/` | Python tests for the integration helpers, config flow and setup |
| `webflash/` | Static browser USB flasher and packaged public firmware |
| `.github/workflows/pages.yml` | GitHub Pages deployment of `webflash/` |
| `licenses/` | Full third-party license texts and component mapping |
| `THIRD_PARTY_NOTICES.md` | Third-party credits and license summary |
| `hacs.json` | HACS metadata (minimum Home Assistant 2026.9.0) |

## Build and flash

The PlatformIO project uses:

- platform `espressif32@6.9.0`, board `esp32-s3-devkitc-1`
- 16 MB quad flash and the custom `firmware/partitions.csv` table
- NimBLE-Arduino `1.4.3` and ArduinoJson `7.0.4`
- serial upload at `/dev/ttyACM0`, 460800 baud (adjust for your board)

From `firmware/`:

```bash
pio run -e esp32s3_headless
pio run -e esp32s3_headless -t upload
```

The headless firmware is **sve-s3 0.9**. It is built without a display, touch
controller or SD-card dependency. Generated artifacts (`.pio/`, `tools/out/`
and `include/build_stamp.h`) are ignored and should not be committed.

### Public build

`esp32s3_headless` compiles a local `include/secrets.h` when present and
otherwise falls back to `include/secrets.example.h`. The
`esp32s3_headless_public` environment adds `-DSVE_PUBLIC_BUILD=1`, forcing
`secrets.example.h` in `config.h` so local Wi-Fi, HA tokens and admin
passwords cannot be compiled in.

```bash
cd firmware
pio run -e esp32s3_headless_public
python3 tools/package_webflash.py --build-dir .pio/build/esp32s3_headless_public
```

The packager verifies the partition table and offsets, refuses to package if a
local `secrets.h` value is found in the public application image, copies the
four flash parts and writes `webflash/manifest.json` and
`webflash/build-info.json`. It needs `PLATFORMIO_CORE_DIR` only when your
PlatformIO core is not in the default location.

The packaged image is published in `webflash/fw/` with its current version,
size, build timestamp and SHA-256 in [webflash/build-info.json](webflash/build-info.json).

### Flash layout (16 MB)

| Region | Size | Offset |
|---|---|---|
| Bootloader | 32 KiB | `0x000000` |
| Partition table | 4 KiB | `0x008000` |
| NVS | 20 KiB | `0x009000` |
| OTA data | 8 KiB | `0x00E000` |
| `ota_0` app | 6.25 MiB | `0x010000` |
| `ota_1` app | 6.25 MiB | `0x650000` |
| SPIFFS (unused) | 3.25 MiB | `0xC90000` |
| `wifi` data | 16 KiB | `0xFD0000` |
| coredump | 64 KiB | `0xFF0000` |

The `wifi` partition stores an optional 112-byte config blob (`SVW1` magic,
version 1, SSID/password lengths, NUL-terminated fields and a CRC32). The
browser writes the full 16 KiB partition with `0xFF` padding. Without a valid
blob the firmware falls back to compiled `SECRET_WIFI_SSID`/`SECRET_WIFI_PASS`,
which are empty in the public build.

Changing the partition table requires a USB flash once; OTA updates replace
an app slot only. Leave the installer's **Erase device** unchecked to preserve
NVS and the stored Wi-Fi partition.

## Browser USB flashing

`webflash/` is a static page for desktop Chrome/Edge that flashes the public
`sve-s3 0.9` image over a USB data cable. It can also store a 2.4 GHz Wi-Fi
network in the dedicated `wifi` partition, so no rebuild is needed per network.

1. Open <https://max20091.github.io/SVE-ESP32-Home-Assistant/> (GitHub Pages,
   deployed from `webflash/` by `.github/workflows/pages.yml`) or serve the
   folder on HTTPS/localhost. Do not open `index.html` via `file://`.
2. Choose **Enter Wi-Fi** and type the network name/password, or **Keep
   existing Wi-Fi** to preserve an existing `wifi` partition.
3. Click **Install firmware**, choose the serial port, and leave **Erase device**
   unchecked unless you want a clean install.
4. After reboot the board normally appears at `http://sve-s3.local/`. If it
   cannot join the network it starts the setup AP **SVE-S3-Headless** at
   `http://192.168.4.1/`.

Wi-Fi constraints: 2.4 GHz only, SSID 1..32 UTF-8 bytes, WPA2/WPA3 password
8..63 bytes. The page builds the config blob with CRC32 in the browser and
intercepts the manifest/part fetch, so credentials are sent only to the board.
See [webflash/README.md](webflash/README.md) for the blob format, hosting and
regeneration details.

## Secrets

The project builds before Wi-Fi or Home Assistant is configured. Copy the
example locally and fill it in:

```bash
cp firmware/include/secrets.example.h firmware/include/secrets.h
# edit firmware/include/secrets.h; never commit it
```

- `SECRET_WIFI_SSID` / `SECRET_WIFI_PASS` — compiled 2.4 GHz fallback. A valid
  `wifi` partition blob takes precedence. An empty SSID selects the setup AP
  path.
- `SECRET_HA_URL` / `SECRET_HA_TOKEN` — Home Assistant REST base and long-lived
  token for telemetry push and weather/forecast pull. An empty token disables
  the push task.
- `SECRET_HA_CA_CERT` — optional PEM CA bundle for an `https://` HA URL. HTTPS
  is rejected without it; plain `http://` is allowed only on a trusted LAN.
- `SECRET_WEB_ADMIN_PASS` — admin credential for privileged HTTP routes
  (`/update`, `/api/reboot`, `/api/scan`, `/api/ha`, recovery arm, etc.) sent as
  `X-SVE-Admin`. The BLE on/off control is deliberately open on the LAN. An
  empty value disables header admin auth and recovery OTA. Never commit it.
- `SECRET_WEB_SETTINGS_PASS` — optional local override for the fallback page's
  settings lock. When empty, only the inverter's installer password is
  accepted.

The public environment compiles `secrets.example.h`, so the public image has
no admin password: `X-SVE-Admin` header auth is unavailable and recovery-mode
OTA/reboot remain locked. Normal maintenance then needs an unlocked installer
session; the BLE on/off control remains available without a login. Rebuild with
your own `secrets.h` to enable admin auth and recovery OTA, or let the browser
flasher supply Wi-Fi through the `wifi` partition.

## HTTP API

Default host is `http://sve-s3.local/` (DHCP hostname `sve-s3`). The main
read-only routes are:

- `GET /api/state` — full telemetry snapshot: `inverter` fields, the `battery`
  object (SOC/voltage/current/power/temperature), connection and BLE diagnostics,
  firmware version/build, and HA push status.
- `GET /api/info` — service descriptor and MAC address when available.
- `GET /` — embedded fallback web UI.

Diagnostic and maintenance routes include `/api/scan`, `/api/ble`,
`/api/weather`, `/api/ha`, `/api/probe`, `/api/demo`, the settings endpoints
(`/api/settings/unlock`, `/api/settings`, `/api/settings/write`,
`/api/settings/lock`), recovery endpoints, and `POST /update` for OTA.
`POST /api/ble?inv=1|0` toggles and persists the inverter BLE link without a
login; `/api/ble` also reports its state. Other privileged routes require
`X-SVE-Admin` or an unlocked settings session token; public telemetry and
`/api/info` do not.

## Home Assistant integration (HACS)

The repository root is a HACS integration repository: `hacs.json` and
`custom_components/sve_bridge/` are at the top level.

Requirements: Home Assistant 2026.9.0 or newer, the headless firmware from
this repository, and the board reachable on the same LAN. mDNS must work for
`sve-s3.local`; a DHCP address can be entered instead.

1. Add `https://github.com/max20091/SVE-ESP32-Home-Assistant` in HACS as a
   custom repository of type **Integration**.
2. Install **SVE Bridge** and restart Home Assistant.
3. Open **Settings → Devices & services → Add integration** and choose
   **SVE Bridge**.
4. Enter the bridge host and HTTP port (defaults: `sve-s3.local`, `80`). A
   pasted `http://` address is accepted.
5. The **SVE** device page links to the board's local page. Use **Reconfigure**
   if its address changes.

Entities:

- **31 telemetry sensors**: PV1/PV2/total power and voltages/currents, grid
  voltage/frequency/power, load/backup/smart load/generator power, inverter
  temperature, work mode, battery SOC/voltage/current/power/temperature, and
  energy counters (today and lifetime).
- **4 diagnostic sensors**: firmware, build, inverter frames and inverter errors.
- **2 connectivity binary sensors**: Inverter Connected and Grid Connected.

Battery sensors are fed by the inverter's own battery registers and become
available when the inverter link is up and the corresponding `valid_mask` bit is
set. Sensor entity IDs follow the device name, for example
`sensor.sve_pv_total_power`, `sensor.sve_battery_soc` and
`binary_sensor.sve_inverter_connected`.

Integration metadata in
[custom_components/sve_bridge/manifest.json](custom_components/sve_bridge/manifest.json)
points at this repository, `max20091/SVE-ESP32-Home-Assistant`.

## Tests

From the repository root:

```bash
bash firmware/tools/run_host_tests.sh
node --test webflash/tests/*.test.mjs
python -m pip install -r requirements_test.txt
python -m pytest
```

The current tree passes **188 firmware host checks**, **13 Node tests** and
**26 Home Assistant tests**. The browser page logic is covered by Node tests;
the page was not exercised in a real browser, no serial port was opened and no
hardware was flashed in this SVE-only pass. Validate the first flash and Wi-Fi
join on your own board.

## Limitations and security notes

- The firmware, web server and API use plain HTTP on the local network. Tokens,
  the admin password and telemetry are visible to anyone on that LAN. Do not
  expose the board or Home Assistant to the internet.
- OTA images are gated by the admin header/session but are not
  cryptographically signed; flash encryption and secure boot are not enabled.
- The inverter accepts one BLE client at a time. The firmware holds the link
  permanently by default, so the vendor phone app cannot connect while BLE is
  enabled. The local page can switch BLE off or on, and `/api/ble?inv=1|0` does
  the same without a login.
- Settings writes use Modbus `0x06` with read-back checks but were not exercised
  on live hardware. The settings password is the vendor installer password;
  use a trusted LAN.
- The 134-setting catalog is partially readable on the reference inverter
  model; unsupported rows are shown disabled. Some descriptor units and enum
  labels come from the vendor app and may not be independently verified.
- Because the BLE on/off control is unauthenticated on the LAN, anyone who can
  reach the board can pause telemetry until it is turned back on. Other
  maintenance and settings controls remain protected.
- Some fields remain deliberately undecoded where the vendor app does not
  prove their meaning or scaling (see the protocol notes and `valid_mask`).

## License and credits

Project source is **GPL-3.0-or-later**; see [LICENSE](LICENSE). Third-party
components are credited in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), and
full license texts are in [`licenses/`](licenses/). The firmware is built with
Arduino-ESP32, ESP-IDF, mbedTLS, NimBLE-Arduino and ArduinoJson; the browser
flasher loads ESP Web Tools (Apache-2.0) from jsDelivr.
