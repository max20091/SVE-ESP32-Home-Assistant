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

<!-- ha-marketplace:exclude-start -->
[![Open your Home Assistant instance and open SVE Bridge in the Marketplace.](https://my.home-assistant.io/badges/marketplace_repository.svg)](https://my.home-assistant.io/redirect/marketplace_repository/?owner=max20091&repository=SVE-ESP32-Home-Assistant&category=integration)
<!-- ha-marketplace:exclude-end -->

## Features

- **SVE inverter over BLE**: GATT service `FF10`, write `FF11`, notify `FF12`;
  Modbus RTU slave 1 with read function `0x03`. Decodes PV1/PV2/total, inverter
  temperature, grid, load, backup, smart load, generator, battery SOC/SOH/
  voltage/current/power/temperature, energy counters, per-phase AC/grid/
  generator/backup values, power factor, reactive and peak power, BMS limits/
  status and battery totals.
- **Home Assistant integration**: the `sve_bridge` custom component polls
  `/api/state` every 2 seconds and creates one device with 93 telemetry sensors,
  11 diagnostic sensors (disabled by default) and 2 connectivity binary sensors.
  It supports mDNS/zeroconf discovery, reconfiguration, translated entity names
  and exceptions, custom icons and downloadable diagnostics. No HA token is
  needed for polling.
- **Firmware-side HA push**: optional background task that writes telemetry to
  Home Assistant's REST state API and pulls weather/forecast data. Enabled only
  when a local `SECRET_HA_TOKEN` is compiled in.
- **Local fallback web UI**: `/` serves a self-contained mobile-friendly page
  with live telemetry, BLE on/off control, a manual inverter picker and grouped
  installer settings, independent of Home Assistant. The BLE control and picker
  work without a login and the page has no external assets.
- **Manual inverter picker, one active link**: the local page scans for nearby
  SVE/Senergy inverters and can pin one by BLE address. The choice is stored in
  NVS across reboots. Automatic mode keeps the original first-inverter
  discovery; manual mode retries only the pinned address and never falls back to
  another unit. The bridge holds exactly one inverter BLE connection at a time
  either way.
- **Password-protected settings catalog**: 190 settings across 14 groups,
  exposed only after the inverter installer password is verified server-side.
  This includes the SolarTouch hybrid-menu power-limit/energy-management,
  reactive-power, peak-shaving and other-hybrid pages, plus a six-slot
  time-base scheduler editor backed by `/api/scheduler`. Reads and writes use
  the inverter's Modbus `0x03`/`0x06` path; writes are host-tested only. The
  catalog is in [protocol/sve-settings-catalog.json](protocol/sve-settings-catalog.json).
- **Browser USB flasher**: static page under `webflash/` using ESP Web Tools
  to write the public firmware and an optional 2.4 GHz Wi-Fi config blob into
  the board's dedicated `wifi` partition. It also links to the local OTA page
  for boards already running 0.11 or newer.
- **Local Wi-Fi OTA**: firmware 0.11+ serves a self-contained `/ota` page that
  fetches the matching public release from GitHub Pages and installs it through
  the authenticated `/update` endpoint after the inverter installer password is
  entered. Only the ESP32 application is replaced; partition changes still need
  USB.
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
| `custom_components/sve_bridge/` | Marketplace/HACS custom integration, Platinum-ready implementation |
| `custom_components/sve_bridge/quality_scale.yaml` | Integration quality scale rule status |
| `tests/` | Python tests for helpers, config/discovery/reconfigure flows, diagnostics and setup |
| `pyproject.toml` | Strict mypy and coverage configuration |
| `webflash/` | Static browser USB flasher and packaged public firmware |
| `.github/workflows/pages.yml` | GitHub Pages deployment of `webflash/` |
| `.github/workflows/tests.yml` | Integration tests, coverage and strict mypy in CI |
| `.github/workflows/validate.yml` | Marketplace validation action in CI |
| `.github/workflows/hassfest.yml` | Home Assistant hassfest validation in CI |
| `licenses/` | Full third-party license texts and component mapping |
| `THIRD_PARTY_NOTICES.md` | Third-party credits and license summary |
| `hacs.json` | Marketplace metadata (minimum Home Assistant 2026.10.0) |

## Build and flash

The PlatformIO project uses:

- platform `espressif32@6.9.0`, board `esp32-s3-devkitc-1`
- default 16 MB quad flash with `firmware/partitions.csv`; smaller targets use
  `firmware/partitions_4mb.csv` and `firmware/partitions_8mb.csv`
- NimBLE-Arduino `1.4.3` and ArduinoJson `7.0.4`
- serial upload at `/dev/ttyACM0`, 460800 baud (adjust for your board)
- no PSRAM requirement; the 4 MB and 8 MB targets are for N4R2/N8R2 or no-PSRAM
  modules

From `firmware/`:

```bash
# 16 MB default
pio run -e esp32s3_headless
pio run -e esp32s3_headless -t upload

# 4 MB target (N4R2 or 4 MB no-PSRAM module)
pio run -e esp32s3_headless_4mb
pio run -e esp32s3_headless_4mb -t upload

# 8 MB target (N8R2 or 8 MB no-PSRAM module)
pio run -e esp32s3_headless_8mb
pio run -e esp32s3_headless_8mb -t upload
```

The headless firmware is **sve-s3 0.18**. It is built without a display, touch
controller or SD-card dependency. Generated artifacts (`.pio/`, `tools/out/`
and `include/build_stamp.h`) are ignored and should not be committed.

### Public build

`esp32s3_headless` compiles a local `include/secrets.h` when present and
otherwise falls back to `include/secrets.example.h`. The public environments add
`-DSVE_PUBLIC_BUILD=1`, forcing `secrets.example.h` in `config.h` so local Wi-Fi,
HA tokens and admin passwords cannot be compiled in.

Build and package each browser target in sequence. Each build updates
`include/build_stamp.h`, so package a target immediately after its own build
to keep the embedded stamp and the manifest/build-info aligned:

```bash
cd firmware
# 16 MB (manifest.json / build-info.json / fw/)
pio run -e esp32s3_headless_public
python3 tools/package_webflash.py --target 16mb --build-dir .pio/build/esp32s3_headless_public

# 8 MB (manifest-8mb.json / build-info-8mb.json / fw-8mb/)
pio run -e esp32s3_headless_8mb_public
python3 tools/package_webflash.py --target 8mb --build-dir .pio/build/esp32s3_headless_8mb_public

# 4 MB (manifest-4mb.json / build-info-4mb.json / fw-4mb/)
pio run -e esp32s3_headless_4mb_public
python3 tools/package_webflash.py --target 4mb --build-dir .pio/build/esp32s3_headless_4mb_public
```

The packager selects the matching partition CSV and expected offsets for
`--target`, verifies the partition table, refuses to package if a local
`secrets.h` value is found in the public application image, requires the
configured firmware version and build stamp to be present in the application
image, copies the four flash parts and writes a target-specific manifest and
build-info. The 16 MB
target keeps `webflash/manifest.json`, `webflash/build-info.json` and
`webflash/fw/`; 8 MB uses `manifest-8mb.json`, `build-info-8mb.json` and
`fw-8mb/`; 4 MB uses `manifest-4mb.json`, `build-info-4mb.json` and
`fw-4mb/`. It needs `PLATFORMIO_CORE_DIR` only when your PlatformIO core is
not in the default location.

The web flasher has a manual 16 MB / 8 MB / 4 MB selector; flash size is not
auto-detected. Each selected target serves its own image and metadata, with
version, size, build timestamp and SHA-256 in the target's `build-info`.

### Flash layout (16 MB)

| Region | Size | Offset |
|---|---|---|
| Bootloader | 32 KiB | `0x000000` |
| Partition table | 4 KiB | `0x008000` |
| NVS | 20 KiB | `0x009000` |
| OTA data | 8 KiB | `0x00E000` |
| `ota_0` app | 7.875 MiB | `0x010000` |
| `ota_1` app | 7.875 MiB | `0x7F0000` |
| `wifi` data | 16 KiB | `0xFD0000` |
| coredump | 64 KiB | `0xFF0000` |

### Flash layout (4 MB and 8 MB)

| Region | 4 MB offset / size | 8 MB offset / size |
|---|---|---|
| Bootloader | `0x000000` / 32 KiB | `0x000000` / 32 KiB |
| Partition table | `0x008000` / 4 KiB | `0x008000` / 4 KiB |
| NVS | `0x009000` / 20 KiB | `0x009000` / 20 KiB |
| OTA data | `0x00E000` / 8 KiB | `0x00E000` / 8 KiB |
| `ota_0` app | `0x010000` / 1.75 MiB | `0x010000` / 3.75 MiB |
| `ota_1` app | `0x1D0000` / 1.75 MiB | `0x3D0000` / 3.75 MiB |
| `wifi` data | `0x390000` / 16 KiB | `0x790000` / 16 KiB |
| coredump | `0x394000` / 64 KiB | `0x794000` / 64 KiB |

All three layouts keep two OTA slots and omit a SPIFFS/LittleFS partition. The
16 MB layout gives the former 3.25 MiB SPIFFS space to its OTA slots, making
each 7.875 MiB. The 4 MB target uses about 62.8% of its 1.75 MiB app slot; the
8 MB target uses about 29.3% of its 3.75 MiB app slot.

The `wifi` partition stores an optional 112-byte config blob (`SVW1` magic,
version 1, SSID/password lengths, NUL-terminated fields and a CRC32). The
firmware locates the partition by name, so the blob format is identical across
layouts. The browser flasher adds the selected target's Wi-Fi partition at its
layout-specific offset (16 MB: `0xFD0000`, 8 MB: `0x790000`, 4 MB:
`0x390000`) with `0xFF` padding. Without a valid blob the firmware falls back
to compiled `SECRET_WIFI_SSID`/`SECRET_WIFI_PASS`, which are empty in the
public build.

Changing the partition table requires a USB flash once; OTA updates replace
an app slot only. Leave the installer's **Erase device** unchecked to preserve
NVS and the stored Wi-Fi partition.

## Browser USB flashing

`webflash/` is a static page for desktop Chrome/Edge that flashes the public
**16 MB, 8 MB or 4 MB** `sve-s3 0.18` image selected on the page over a USB data
cable. It can also store a 2.4 GHz Wi-Fi network in the dedicated `wifi`
partition, so no rebuild is needed per network. The page cannot detect flash
size; select the layout printed on the ESP32-S3 module.

1. Open <https://max20091.github.io/SVE-ESP32-Home-Assistant/> (GitHub Pages,
   deployed from `webflash/` by `.github/workflows/pages.yml`) or serve the
   folder on HTTPS/localhost. Do not open `index.html` via `file://`.
2. Select the module flash size (**16 MB**, **8 MB** or **4 MB**) in the setup
   panel. ESP Web Tools detects the chip family, but not the flash size.
3. Choose **Enter Wi-Fi** and type the network name/password, or **Keep
   existing Wi-Fi** to preserve an existing `wifi` partition.
4. Click **Install firmware**, choose the serial port, and leave **Erase device**
   unchecked unless you want a clean install.
5. After reboot the board normally appears at `http://sve-s3.local/`. If it
   cannot join the network it starts the setup AP **SVE-S3-Headless** at
   `http://192.168.4.1/`.

Wi-Fi constraints: 2.4 GHz only, SSID 1..32 UTF-8 bytes, WPA2/WPA3 password
8..63 bytes. The page builds the config blob with CRC32 in the browser and
intercepts the manifest/part fetch, so credentials are sent only to the board.
See [webflash/README.md](webflash/README.md) for the blob format, hosting and
regeneration details.

## Updating over Wi-Fi (OTA)

Firmware 0.11 and newer includes its own update page at
`http://sve-s3.local/ota` (also linked from the dashboard and from the GitHub
Pages flasher). Open it from a phone or computer on the same LAN, enter the
inverter installer password to unlock a settings session, and click **Install**.
The page:

1. reads `ota_target` from `/api/info` so a 16 MB, 8 MB or 4 MB board gets its
   matching release;
2. fetches `build-info*.json` and the matching `firmware.bin` from this GitHub
   Pages site;
3. checks the downloaded size against the release metadata;
4. uploads the image to the bridge's `POST /update` with the unlocked session
   token; and
5. polls until the bridge reboots with the new version and build.

The bridge's `/ota` page can fetch GitHub Pages because Pages sends
`Access-Control-Allow-Origin: *`. A page on GitHub Pages itself cannot POST to
the bridge's local HTTP `/update` (mixed content, CORS/Private Network Access
and the session token), so the public flasher only launches the local page.

Only the ESP32 application slot is replaced; the solar inverter's firmware is
not touched. The bridge must be able to reach GitHub Pages, and the inverter
must be online for the installer password check. Boards older than 0.11 do not
have `/ota`: update them once over USB or with an authenticated `/update`
upload, then use the local page for later releases. Partition-table or
bootloader changes still require USB.

One authenticated upload installs the first OTA-capable release on an older
16 MB board (use `webflash/fw-8mb/firmware.bin` or `webflash/fw-4mb/firmware.bin`
for the other layouts):

```bash
BOARD=http://sve-s3.local
read -rsp 'Inverter installer password: ' SVE_PW; echo
export SVE_PW
TOKEN=$(python3 -c 'import json,os; print(json.dumps({"password": os.environ["SVE_PW"]}))' \
  | curl -fsS -X POST "$BOARD/api/settings/unlock" \
      -H 'Content-Type: application/json' --data @- \
  | python3 -c 'import json,sys; print(json.load(sys.stdin)["token"])')
unset SVE_PW
curl -fsS -H "X-SVE-Token: $TOKEN" \
  -F firmware=@webflash/fw/firmware.bin "$BOARD/update"
```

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
  object (SOC/SOH/voltage/current/power/temperature), connection and BLE diagnostics,
  firmware version/build, and HA push status. The current BLE target is reported
  as `inv_addr`; `inv_manual`, `inv_selected_addr` and `inv_selected_type`
  describe the persisted picker choice.
- `GET /api/info` — service descriptor and target flash layout (`ota_target`:
  `16mb`, `8mb`, `4mb` or `unknown`). The local OTA page uses it to select the
  matching release.
- `GET /` — embedded fallback web UI.
- `GET /ota` — self-contained local firmware update page (firmware 0.11+).

Diagnostic and maintenance routes include `/api/scan`, `/api/ble`,
`/api/weather`, `/api/ha`, `/api/probe`, `/api/demo`, the settings endpoints
(`/api/settings/unlock`, `/api/settings`, `/api/settings/write`,
`/api/settings/lock`), the scheduler endpoints (`/api/scheduler`,
`/api/scheduler/write`), recovery endpoints, and `POST /update` for OTA.
The local `/ota` page uses `/api/settings/unlock`, `/api/info`, `/api/state`
and `/update` to install a release.
`POST /api/ble?inv=1|0` toggles and persists the inverter BLE link without a
login; `/api/ble` also reports its state. The manual picker uses four open
LAN routes that only change the bridge's link target and never write inverter
registers: `GET /api/inverter` reports the mode and connected address;
`POST /api/inverter/scan` starts a five-second BLE scan and returns `202`
immediately; `GET /api/inverter/scan` reports `scan_state` and, when done,
only SVE-like advertisements plus the currently connected inverter; and
`POST /api/inverter/select` accepts `{"addr":"AA:BB:CC:DD:EE:FF","type":0}`
or `{"auto":true}`. The two POST routes require
`Content-Type: application/json`. Other privileged routes require
`X-SVE-Admin` or an unlocked settings session token; public telemetry and
`/api/info` do not.

## Home Assistant integration (Marketplace / HACS)

The repository root is a custom integration repository for the Home Assistant
Marketplace (and older HACS releases): `hacs.json` and
`custom_components/sve_bridge/` are at the top level. The integration talks
only to the ESP32 bridge's local HTTP API.

### Supported devices

- The ESP32-S3 board running the headless firmware from this repository
  (`sve-s3 0.18` at the time of writing).
- SVE / Senergytec hybrid inverters that expose the SVE BLE GATT service
  `FF10` (write `FF11`, notify `FF12`) and the Modbus RTU register map
  documented in [`protocol/`](protocol/).
- The integration was built against the owner's SVE inverter. Other inverter
  models in the SVE family may work if they use the same BLE service and
  register map; they have not been verified.

Not supported: inverters that do not expose the SVE BLE service/register map,
a separate battery BMS BLE connection, and vendor cloud accounts. Battery
values come from the inverter's own battery registers.

### Supported functionality

 - **93 telemetry sensors**: PV1/PV2/total power and voltages/currents, grid
  voltage/frequency/power, load/backup/smart load/generator power, inverter
  temperature, work mode, battery SOC/SOH/voltage/current/power/temperature,
  energy counters (today and lifetime), power factor, reactive and peak power,
  per-phase load/grid/inverter/AC output/generator/backup values, battery count
  and totals, BMS charge/discharge limits, and self-consumption/
  self-sufficiency percentages.
 - **11 diagnostic sensors** (disabled by default): firmware, build, inverter
  frames, inverter errors, BMS status/warning/protect, current alarms, battery
  error code and BMS error bits. Enable them from the entity settings if needed.
- **2 connectivity binary sensors**: Inverter connected and Grid connected.
- **Grid connected** comes from bit 13 of the inverter's `0x104A` status word
  (0 = grid working, 1 = grid none). It is **unknown** until the bridge has read
  that word; it is never inferred from grid voltage or power.
 - **Work mode** comes from the hybrid enum at `0x2100` (0 = Self-used, up to 5).
  It is not read from `0x104A`, which is a HYB status bitfield, and the
  app's `0xFFFF` sentinel is reported as 0.
 - **Battery SOH** comes from the 16-bit word at `0x2016` in the inverter's
  readable `0x2000` battery block. SolarTouch 6.17.9 maps that word to
  `batterySOH` (`T[147]` in its BLE state parser) and shows it for non-lead-acid
  batteries. The bridge publishes `battery.soh` only when the word is 0–100%;
  values outside that range leave the SOH valid bit clear. No separate battery
  BMS connection is used.
- **Discovery**: the bridge advertises the mDNS service `sve-s3._http._tcp`;
  Home Assistant offers it for confirmation. Existing entries are updated to
  the newly discovered host/port when the unique bridge identity matches.
- **Reconfigure**: change the bridge host/port without creating a new entry.
- **Diagnostics**: downloadable diagnostics include coordinator state and
  redact the bridge ID, MAC address and inverter serial.

The integration is read-only. It registers no service actions, triggers,
conditions or options flow. Inverter setting writes remain on the bridge's own
installer page; the device page links to it.

### Requirements

- Home Assistant 2026.10.0 or newer.
- The headless ESP32-S3 firmware from this repository, reachable on the same
  LAN as Home Assistant.
- mDNS/multicast working on the LAN for `sve-s3.local` and automatic discovery;
  otherwise use the board's LAN IP address.

### Installation

<!-- ha-marketplace:exclude-start -->
Install from the repository link:

- **Home Assistant 2026.11 or newer (Marketplace):** open
  [SVE Bridge in the Marketplace](https://my.home-assistant.io/redirect/marketplace_repository/?owner=max20091&repository=SVE-ESP32-Home-Assistant&category=integration)
  and choose **Install**, or add
  `https://github.com/max20091/SVE-ESP32-Home-Assistant` with **Add from link**.
- **HACS on Home Assistant before 2026.11:** add
  `https://github.com/max20091/SVE-ESP32-Home-Assistant` as a custom repository
  of type **Integration**, then install **SVE Bridge**.
- **Manual:** copy `custom_components/sve_bridge` into the Home Assistant
  configuration directory and restart Home Assistant.

<!-- ha-marketplace:exclude-end -->

After the integration is installed:

1. Restart Home Assistant if the installer asks for it (Marketplace installs
   with a config flow load immediately; manual installs and updates need a
   restart).
2. Open **Settings → Devices & services → Add integration** and choose
   **SVE Bridge**. If the bridge is discovered through mDNS, confirm the
   discovered device instead.
3. Enter the bridge host and HTTP port (defaults: `sve-s3.local`, `80`).
4. The **SVE** device page links to the board's local page.

The integration verifies `/api/info` and `/api/state` before creating an entry,
and uses the inverter serial (falling back to the bridge MAC) as the unique ID.

### Installation parameters

| Parameter | Default | Description |
|---|---|---|
| Host | `sve-s3.local` | Hostname or IP address of the ESP32 bridge. A pasted `http://` address is also accepted. |
| Port | `80` | HTTP port of the bridge web server. The firmware default is `80`. |

There is no options flow. Use **Reconfigure** on the integration entry to change
the host or port; the integration verifies that the same bridge identity answers
before saving.

### Data updates

The integration polls `GET /api/state` every 2 seconds, matching the headless
firmware's telemetry cadence. Each sensor requires the inverter link to be up
and, when the firmware reports one, its `valid_mask` bit to be set. If the
bridge is unreachable, returns a non-200 response, invalid JSON or an
unexpected payload, the coordinator logs the failure and marks entities
unavailable; polling continues so entities recover automatically.

Battery sensors are fed by the inverter's own battery registers. Sensor entity
IDs follow the device name, for example `sensor.sve_pv_total_power`,
`sensor.sve_battery_soc` and `binary_sensor.sve_inverter_connected`.

### Removal

1. Open **Settings → Devices & services → SVE Bridge** and delete the
   integration entry. This removes its entities and device from Home Assistant.
2. If installed from the Marketplace or HACS, remove **SVE Bridge** from the
   Marketplace (or HACS) panel and restart Home Assistant if prompted.
3. If installed manually, delete `custom_components/sve_bridge` from the Home
   Assistant configuration directory and restart Home Assistant.

No firmware change is required. The bridge keeps running independently.

### Use cases

- Track live PV production, battery SOC and grid import/export on a dashboard.
- Feed the energy sensors into Home Assistant's Energy dashboard.
- Notify when the inverter loses grid power or when the battery SOC crosses a
  threshold.
- Combine the bridge telemetry with Home Assistant weather/forecast automations.

### Example automation

Notify when the inverter reports that grid power is lost:

```yaml
automation:
  - alias: SVE grid disconnected
    triggers:
      - trigger: state
        entity_id: binary_sensor.sve_grid_connected
        to: off
    actions:
      - action: notify.persistent_notification
        data:
          title: Grid lost
          message: The SVE inverter reports grid power is disconnected.
```

Notify when the battery SOC falls below 20%:

```yaml
automation:
  - alias: SVE battery SOC low
    triggers:
      - trigger: numeric_state
        entity_id: sensor.sve_battery_soc
        below: 20
    actions:
      - action: notify.persistent_notification
        data:
          title: Battery SOC low
          message: The SVE battery is at or below 20% SOC.
```

Adjust entity IDs if you renamed them.

### Troubleshooting

- **Cannot connect during setup**: confirm the board is powered and on the same
  LAN, test `http://sve-s3.local/api/state` (or the board's IP) from a computer,
  and verify the host/port. The firmware serves plain HTTP on port 80.
- **Discovery does not find the bridge**: mDNS/multicast may be filtered by the
  network. Check that the bridge hostname starts with `sve-s3` (the discovery
  matcher is `sve-s3*`), and add the integration manually with the board's IP.
- **Entities are unavailable**: the inverter BLE link may be down. The bridge
  only supports one BLE client, so the vendor phone app cannot be connected at
  the same time. Check the bridge's local page and switch BLE back on if needed.
- **A single sensor is unavailable while others work**: the corresponding
  `valid_mask` bit is clear or the inverter did not report that field. See the
  firmware's `/api/state` output on the bridge page.
- **Reconfigure is rejected**: the device at the new address did not report the
  same inverter serial or MAC. Use the bridge's current address or make sure
  the inverter is connected.
- **Need diagnostics for a bug report**: open **Settings → Devices & services →
  SVE Bridge**, open the entry menu, and choose **Download diagnostics**. The
  bridge ID, MAC and inverter serial are redacted automatically.

### Quality scale readiness

The integration is built to satisfy the Home Assistant Integration Quality
Scale rules up through **Platinum**. It implements the required config,
reconfigure and mDNS discovery flows, diagnostics, translated entity names,
icons, exceptions and disabled-by-default diagnostic entities, parallel update
handling, coordinator-based unavailable logging, strict typing and >95% test
coverage. The complete 54-rule status with exemption reasons is recorded in
[`custom_components/sve_bridge/quality_scale.yaml`](custom_components/sve_bridge/quality_scale.yaml).

Home Assistant classifies custom integrations in the **Custom** special tier,
not the scaled Bronze-Silver-Gold-Platinum tiers, so this repository does not
claim an official tier. In line with that, `manifest.json` intentionally has no
`quality_scale` field. The implementation and tests are Platinum-ready for any
future move into Home Assistant Core.

## Tests

From the repository root:

```bash
bash firmware/tools/run_host_tests.sh
node --test webflash/tests/*.test.mjs
python -m pip install -r requirements_test.txt
python -m pytest --cov=custom_components.sve_bridge --cov-report=term-missing
python -m mypy
```

The current tree passes **300 firmware host checks**, **21 Node tests** and
**93 Home Assistant tests**, with **99.37% branch coverage** across the
integration and a clean strict mypy run. The browser page logic is covered by
Node tests; the local `/ota` inline script is syntax-checked and the target/URL
mapping is unit-tested. Live HTTP OTA has been exercised on the reference
bridge; browser USB flashing, serial flashing and the browser OTA upload have
not been validated in this workspace. Validate the first flash, Wi-Fi join and
OTA update on your own board.

## Known limitations

- The Home Assistant integration is read-only and registers no service
  actions, triggers or conditions. Inverter setting writes use the bridge's own
  installer page (linked from the device page); the 190-setting catalog and
  scheduler are described in [protocol/sve-settings.md](protocol/sve-settings.md).
- The inverter accepts one BLE client at a time, and the bridge holds exactly
  one inverter link. It holds that link permanently by default, so the vendor
  phone app cannot connect while BLE is enabled. The local page can switch BLE
  off or on (`/api/ble?inv=1|0` does the same without a login) and can pin one
  inverter by BLE address for automatic reconnect across reboots. With two
  inverters in range, switch the picker target explicitly; the bridge will not
  connect to both or fall back to the other one while a manual pin is active.
- On single-phase models (the model string contains `1P`), Home Assistant
  automatically omits or disables L2/L3 sensors; three-phase models keep them.
- Battery values are read from the inverter's battery registers; no separate
  battery BMS connection is implemented.
- mDNS discovery matches hostnames starting with `sve-s3`; a board with a custom
  hostname must be added manually.
- Settings writes use Modbus `0x06` with read-back checks but were not exercised
  on live hardware.
- The 190-setting catalog is partially readable on the reference inverter
  model; unsupported rows are hidden by default and can be revealed with the
  Show unavailable settings checkbox. Some descriptor units and enum
  labels come from the vendor app and may not be independently verified. The
  six-slot time-base scheduler is read/write through the authenticated API and
  is gated by the inverter's time-based-control switch in the UI.
- Some fields remain deliberately undecoded where the vendor app does not
  prove their meaning or scaling (see the protocol notes and `valid_mask`).
- The local `/ota` page replaces only the application slot and requires a
  matching public target layout, HTTPS access to GitHub Pages and an online
  inverter for the password check. Partition-table and bootloader changes still
  need USB.
- The prebuilt public images compile no admin password, so recovery-mode OTA
  and reboot stay locked (normal maintenance needs an unlocked installer
  session). Recovery from repeated boot failures requires USB flashing unless
  the image is built with a local `SECRET_WEB_ADMIN_PASS`.
- The integration's config-entry identity is the selected inverter's serial
  (falling back to the bridge MAC only if firmware reports one). Using the
  manual picker to switch the bridge to a different inverter can therefore make
  Home Assistant duplicate detection or the reconfigure flow see a different
  device identity. The existing config entry keeps polling the bridge, but
  reconfiguration or re-adding may need the original inverter selected.

## Security notes

- The firmware, web server and API use plain HTTP on the local network. Tokens,
  the admin password and telemetry are visible to anyone on that LAN. Do not
  expose the board or Home Assistant to the internet.
- OTA images are gated by the admin header/session (the local `/ota` page uses
  an unlocked installer session) but are not cryptographically signed. The
  local `/ota` page checks the downloaded byte size and confirms the reported
  version/build after reboot, but neither the page nor the firmware verifies a
  SHA-256 digest or signature before writing. Flash encryption and secure boot
  are not enabled.
- Because the BLE on/off control is unauthenticated on the LAN, anyone who can
  reach the board can pause telemetry until it is turned back on. The manual
  picker routes are also open: anyone on the LAN can pin a different inverter
  address (persisted in NVS) or return the bridge to automatic selection. They
  only change the bridge link and never write inverter registers. Other
  maintenance and settings controls remain protected.
- The settings password is the vendor installer password; use a trusted LAN.

## License and credits

Project source is **GPL-3.0-or-later**; see [LICENSE](LICENSE). Third-party
components are credited in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), and
full license texts are in [`licenses/`](licenses/). The firmware is built with
Arduino-ESP32, ESP-IDF, mbedTLS, NimBLE-Arduino and ArduinoJson; the browser
flasher loads ESP Web Tools (Apache-2.0) from jsDelivr.
