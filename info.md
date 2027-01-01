# SVE Bridge

Local Home Assistant integration for the **SVE / Senergytec** solar inverter
and its ESP32-S3 headless bridge firmware.

Home Assistant polls the bridge's read-only `/api/state` endpoint over the LAN
every 2 seconds. No vendor account, MQTT broker, or Home Assistant long-lived
access token is required.

## Features

 - 93 telemetry sensors: PV1/PV2/total, grid, load, backup/smart/generator power,
  battery SOC/voltage/current/power/temperature from the inverter, inverter
  temperature, work mode, energy counters, per-phase AC/grid/generator/backup
  values, power factor, reactive/peak power, BMS limits and battery totals.
 - 11 diagnostic sensors (disabled by default): firmware, build, inverter frames,
  inverter errors, BMS status/warning/protect, alarms and error codes.
- 2 connectivity binary sensors: inverter and grid.
- UI config flow with automatic validation and duplicate protection.
- mDNS/zeroconf discovery with a confirmation step.
- Reconfigure flow when the bridge's LAN address changes.
- Availability follows the inverter connection state and each field's
  `valid_mask`.
- Translated entity names, exceptions and icons, plus downloadable diagnostics
  that redact the bridge identity.
- Built for the Home Assistant Integration Quality Scale up through Platinum
  (see `custom_components/sve_bridge/quality_scale.yaml`). It remains a custom
  integration, so Home Assistant classifies it as **Custom**, not an official
  scaled tier.
- Read-only telemetry. Inverter setting writes remain on the bridge's own
  installer page; the integration links to it from the device page.
- The board's local page can switch the inverter BLE link on or off without a
  login.

## Requirements

- Home Assistant 2026.10.0 or newer.
- The headless ESP32-S3 firmware from the same repository.
- The board and Home Assistant on the same LAN.

## Install

1. Open
   [SVE Bridge in the Home Assistant Marketplace](https://my.home-assistant.io/redirect/marketplace_repository/?owner=max20091&repository=SVE-ESP32-Home-Assistant&category=integration)
   and choose **Install**. On Home Assistant before 2026.11, add this
   repository in HACS as a custom repository of type **Integration** and
   install **SVE Bridge**.
2. Restart Home Assistant if the installer asks.
3. Open **Settings → Devices & services → Add integration** and choose
   **SVE Bridge**. A bridge discovered through mDNS can be confirmed instead.
4. Enter the bridge host (default `sve-s3.local`) and port (default `80`).

See the repository README for firmware prerequisites, the entity list, and
build/flash instructions.

## Browser installer

The same repository publishes a static browser USB flasher under `webflash/`.
It flashes the public ESP32-S3 firmware and can write a 2.4 GHz Wi-Fi network
into the board's dedicated config partition. It runs in desktop Chrome or Edge
over HTTPS or localhost; see the repository README for steps.

## Credits

Third-party components and full license texts are listed in
`THIRD_PARTY_NOTICES.md` and `licenses/`. The firmware is built with
Arduino-ESP32, ESP-IDF, mbedTLS, NimBLE-Arduino and ArduinoJson; the browser
flasher loads ESP Web Tools (Apache-2.0).
