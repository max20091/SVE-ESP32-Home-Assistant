# Third-party notices

The project's own source code is licensed under **GPL-3.0-or-later** (see
`LICENSE`), except where noted below. Third-party components remain under
their own licenses. This file credits the third-party components used by the
firmware, browser flasher, Home Assistant integration and development tools.
Full license texts for the redistributed and runtime components are under
[`licenses/`](licenses/).

## Included in the compiled firmware images

The images in `webflash/fw/` (and local PlatformIO builds of `sve-s3 0.17`)
contain object code from the components below. PlatformIO downloads their
sources at build time; they are not vendored in this repository.

| Component | Version | License | Upstream |
|---|---|---|---|
| **Arduino-ESP32** | 2.0.17 (`espressif32` 6.9.0) | LGPL-2.1 | https://github.com/espressif/arduino-esp32 |
| **ESP-IDF** | 4.4.7 (bundled with Arduino-ESP32) | Apache-2.0 | https://github.com/espressif/esp-idf |
| **mbedTLS** | 2.28.7 (bundled with Arduino-ESP32) | Apache-2.0 | https://github.com/Mbed-TLS/mbedtls |
| **NimBLE-Arduino** | 1.4.3 | Apache-2.0 | https://github.com/h2zero/NimBLE-Arduino |
| **ArduinoJson** | 7.0.4 | MIT | https://github.com/bblanchon/ArduinoJson |

This includes the Arduino bootloader and `boot_app0.bin` from Arduino-ESP32.
The library sources are available from the upstream projects; the pinned
framework is selected by `firmware/platformio.ini`.

## Browser flasher

- **ESP Web Tools** 10.5.2 — Apache-2.0 —
  https://github.com/esphome/esp-web-tools
  The page loads it from jsDelivr at runtime; it is not copied into this
  repository. ESP Web Tools 10.5.2 declares these direct runtime
  dependencies: `@improv-wifi/serial-sdk` 3.0.0 (Apache-2.0),
  `@material/web` ^2.5.0 (Apache-2.0), `esptool-js` ^0.7.0 (Apache-2.0),
  `lit` ^3.2.1 (BSD-3-Clause) and `tslib` ^2.8.1 (0BSD). The published
  packages also bundle transitive dependencies such as `@lit/context`
  (BSD-3-Clause), `pako` (MIT AND Zlib) and `atob-lite` (MIT). These
  packages are delivered from jsDelivr and are not copied into this
  repository; their license texts are in [`licenses/`](licenses/).
  The local `webflash/` source (the page, install logic, manifest helper
  and Wi-Fi blob builder) is original project code.

## Home Assistant integration and tests

The custom component in `custom_components/sve_bridge/` is source-only. Home
Assistant Core and its runtime libraries are installed separately by the user.
Home Assistant Core declares `probatio` and `aiohttp` as its own dependencies.

| Component | Version tested | License | Upstream |
|---|---|---|---|
| **Home Assistant Core** | 2026.10.4 (minimum 2026.10.0) | Apache-2.0 | https://github.com/home-assistant/core |
| **probatio** | 0.13.0 — imported by `config_flow.py` | MIT | https://github.com/frenck/probatio |
| **aiohttp** | 3.14.5 — provided by Home Assistant | Apache-2.0 AND MIT (bundled llhttp) | https://github.com/aio-libs/aiohttp |
| **pytest-homeassistant-custom-component** | 0.13.375 — test harness | MIT | https://github.com/MatthewFlamm/pytest-homeassistant-custom-component |
| **habluetooth** | 7.1.2 — test dependency | Apache-2.0 | https://github.com/bluetooth-devices/habluetooth |
| **pytest** | 9.0.3 — test runner | MIT | https://github.com/pytest-dev/pytest |
| **pytest-asyncio** | 1.x — test runner plugin | Apache-2.0 | https://github.com/pytest-dev/pytest-asyncio |

These packages are not redistributed in this repository. The test-only pins
are in `requirements_test.txt`.

## Protocol reference projects

These open-source projects were consulted as protocol references and prior art
while reverse-engineering the inverter protocol. No source files from either
project are bundled in this repository.

- **esphome-lumentree** by Sebastian Muszynski (syssi) — Apache-2.0 —
  https://github.com/syssi/esphome-lumentree
  Used as a reference for the Lumentree/SVE register map and BLE framing.
- **lumentreeHA** by ngoviet — MIT —
  https://github.com/ngoviet/lumentreeHA
  Used as a reference for register-map cross-checks and Home Assistant prior
  art. Its license text is in `licenses/MIT-lumentreeHA.txt`.

## Weather and time services

- **Open-Meteo** forecast API — https://open-meteo.com/ — data under
  CC BY 4.0 (https://open-meteo.com/en/license). The firmware reads the solar
  forecast through Home Assistant.
- **NTP** (pool.ntp.org) for wall-clock time.

## Vendor applications and protocol documentation

- **SVE/Senergytec inverter protocol** (BLE Modbus-RTU register map):
  independently transcribed from static analysis of the vendor *SVE Tech*
  React Native/Hermes app. No APK or extracted vendor code is redistributed
  here.

The SVE Tech application is copyrighted vendor software. No APK files or
extracted application code are included in this repository. The protocol
specifications in `protocol/` are independently written transcriptions and
notes.

## SVE brand images

The integration brand images in `custom_components/sve_bridge/brand/` are
derived from the SVE logo published at
<https://sve.vn/wp-content/uploads/2025/10/SVE-Technology.svg>. SVE and the SVE
logo are the property of their respective owner and are used here to identify
compatible SVE/Senergytec equipment.

## Build and test tooling

These tools are used to build or test the project and are not redistributed:

- **PlatformIO Core** 6.2.0 — Apache-2.0 — https://github.com/platformio/platformio-core
- **Espressif esptool** 4.5.1 — GPL-2.0 — https://github.com/espressif/esptool
- **Node.js** 26 — MIT — https://github.com/nodejs/node (runs the browser-side tests)
- **bash, GCC** and the Python standard library are used by the local build and
  host-test scripts.

These tools are not redistributed; the license names above are for attribution
and their full texts are available from the upstream projects.

## License texts

See [`licenses/README.md`](licenses/README.md) for the component-to-license
mapping. The project itself is licensed under GPL-3.0-or-later; see `LICENSE`.
