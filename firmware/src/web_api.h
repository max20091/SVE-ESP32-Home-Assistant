#pragma once
// Wi-Fi side: the headless board is the BLE -> LAN bridge. Normal mode
// serves a self-contained fallback dashboard at / plus JSON telemetry at
// /api/state. recovery=true starts only the Wi-Fi/AP OTA server (no BLE, HA,
// settings or telemetry UI).
void web_start(bool recovery = false);
void web_loop();
