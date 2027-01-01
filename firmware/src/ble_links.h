#pragma once
#include <stdint.h>
#include "telemetry.h"

// BLE central for the SVE/Senergytec inverter (service FF10, write FF11,
// notify FF12). Runs in its own FreeRTOS task; publishes into a mutex-protected
// Telemetry that the web/HA tasks copy.
struct BleStatus {
  bool inv_connected = false;
  uint32_t inv_frames = 0, inv_errors = 0, inv_last_ms = 0, inv_attempts = 0;
  char inv_name[20] = {0};
  int8_t inv_rssi = 0;              // last seen advertised RSSI (0 = unknown)
  uint32_t inv_seen_ms = 0;
  uint16_t inv_mtu = 0;
  uint16_t inv_conn_interval = 0;   // 1.25 ms units
  uint32_t inv_poll_ms = 0;         // last request-to-reply time
  uint32_t inv_cmd_ok = 0, inv_cmd_fail = 0;   // one-shot read/write commands
  char inv_cmd_last[64] = {0};      // outcome of the newest command
  // Manual inverter selection (persisted in NVS). The bridge still has only
  // one BLE link at a time; manual mode just pins which address it may use.
  bool manual_selected = false;
  char selected_addr[18] = {0};
  uint8_t selected_addr_type = 0;
  uint8_t inv_addr_type = 0;         // address type of the currently bound link
};

// One advertisement seen by the last scan (for /api/scan and serial logs).
struct BleDeviceInfo {
  char addr[18];
  char name[24];
  int16_t rssi;
  uint8_t addr_type;
  bool adv_inverter;  // advertises FF10/FF11 or name matches the SVE app pattern
};

// Copies up to `max` entries from the most recent scan; returns the count.
int ble_scan_snapshot(BleDeviceInfo* out, int max);

// Manual inverter selection. Selection changes are applied by the BLE task at
// its next safe point: the current link is dropped before the new address is
// tried, so the bridge never holds two inverter connections. The BLE task also
// persists the choice in NVS; selecting automatic clears the stored address.
bool ble_select_inverter(const char* addr, uint8_t addr_type);
bool ble_select_auto();

// On-demand picker scan, executed by the BLE task even while a link is up.
// State: 0 idle, 1 queued, 2 running, 3 done, 4 failed.
bool ble_picker_scan_start();
int ble_picker_scan_state();

// Millis() of the last successful inverter frame (0 = never), for UI staleness.
uint32_t ble_inverter_last_ms();

// GATT probe, executed BY the BLE task (a second task touching the stack while
// scanning/connecting makes every connect fail).
void ble_probe_request(const char* addr);
int  ble_probe_state();          // 0 idle, 1 queued, 2 running, 3 done
const char* ble_probe_result();  // JSON, valid when state == 3
void ble_probe_clear();

// Inverter BLE link (SVE inverter; BLE and inverter Wi-Fi are alternative links).
void ble_set_inverter_enabled(bool on);
bool ble_inverter_enabled();
// Burst mode: short sampling window, long quiet period (frees inverter Wi-Fi);
// off by default so the BLE link stays connected once selected.
void ble_set_inverter_burst(bool on);
bool ble_inverter_burst();

void ble_start();
BleStatus ble_status();
// Copies the latest telemetry under the shared mutex.
Telemetry ble_snapshot();

// One-shot inverter register commands, executed by the BLE task at the next
// safe point. They are serialized with normal polling and use the same
// characteristic and response assembler. `count` is in 16-bit registers.
// Reads return raw big-endian words; writes require the echo frame.
bool ble_inverter_read_registers(uint16_t addr, uint16_t count, uint16_t* out,
                                 uint32_t timeout_ms = 1200);
bool ble_inverter_write_register(uint16_t addr, uint16_t value,
                                 uint32_t timeout_ms = 1000);
