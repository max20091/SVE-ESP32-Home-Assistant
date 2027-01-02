// BLE central for the SVE/Senergytec inverter (service FF10, Modbus-RTU on
// write characteristic FF11, notify characteristic FF12).
//
// Design constraints:
//  * The inverter accepts ONE BLE client at a time, so we back off politely.
//  * The inverter is identified by its GATT profile (service FF10), by
//    advertising FF10/FF11, or by the SVE app's name patterns (^BLE... etc.).
//  * Unnamed strangers are probed as a last resort, bounded per scan.
#include "ble_links.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <string.h>

#include "../lib/protocol/inverter.h"
#include "../lib/protocol/modbus.h"
#include "../lib/protocol/security_utils.h"
#include "config.h"

extern "C" {
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
}

namespace {

// SVE/Senergytec inverter GATT (confirmed from the SVE Tech app).
const char* kInvSvc = "0000ff10-0000-1000-8000-00805f9b34fb";
const char* kInvWr = "0000ff11-0000-1000-8000-00805f9b34fb";
const char* kInvNt = "0000ff12-0000-1000-8000-00805f9b34fb";

// Inverter register blocks read over BLE. The decoder is inverter::decode_block
// in lib/protocol/inverter.h; 0x1A00 (identity) is read on connect and then
// only every kInvIdEveryCycles cycles.
struct InvBlock {
  uint16_t start;
  uint16_t words;
};
const InvBlock kInvCycle[] = {
    {0x1010, 104},  // PV1/PV2 + total solar power
    {0x1300, 126},  // grid / load / energy (0x137C generator total needs the 126th word)
    {0x2000, 55},   // battery SOC block
    {0x1001, 15},   // AC output phase V/I/P/F
};
constexpr uint8_t kInvCycleLen = sizeof(kInvCycle) / sizeof(kInvCycle[0]);
// Slower blocks are read before the data cycle every kInvSlowEveryCycles
// cycles. MODEL_NAME_2 is first so it is read immediately after each identity
// refresh and completes the 16-byte MODEL_NAME_1 value.
const InvBlock kInvSlow[] = {
    {0x1B10, 24},  // MODEL_NAME_2: model-name continuation
    {0x2100, 98},  // work mode / self-use
    {0x209A, 1},   // battery count
};
constexpr uint8_t kInvSlowLen = sizeof(kInvSlow) / sizeof(kInvSlow[0]);
constexpr uint8_t kInvSlowEveryCycles = 10;
constexpr uint16_t kInvIdStart = 0x1A00;
constexpr uint16_t kInvIdWords = 48;
constexpr uint8_t kInvIdEveryCycles = 60;
constexpr uint32_t kInvBlockGapMs = 0;
// Ask for the fastest practical BLE connection interval (7.5-15 ms). The
// peripheral may choose a slower value; the negotiated result is reported in
// /api/state as inv_conn_interval (1.25 ms units).
constexpr uint16_t kConnIntervalMin = 6;
constexpr uint16_t kConnIntervalMax = 12;
constexpr uint16_t kConnTimeout = 400;   // 4 s supervision timeout
// Shorter than the initial discovery window: the picker can scan while a link
// is connected and must not stall the poll loop for long.
constexpr uint32_t kPickerScanWindowS = 5;

SemaphoreHandle_t g_mtx;
bool g_inv_enabled = INVERTER_BLE_ENABLE != 0;
bool g_inv_burst = INVERTER_BURST_ENABLE != 0;
uint32_t g_inv_last_ms = 0;
char g_probe_addr[18];
volatile int g_probe_state = 0;
char g_probe_out[1400];
BleDeviceInfo g_scan[16];
int g_scan_n = 0;
Telemetry g_tel;
BleStatus g_st;
volatile int g_pick_scan_state = 0;   // 0 idle, 1 queued, 2 running, 3 done, 4 failed

// Manual selection requests are written by the web task and applied by the BLE
// task. Keeping the mailbox small avoids touching g_inv from two tasks.
SemaphoreHandle_t g_sel_mtx = nullptr;
struct SelectionReq {
  bool pending = false;
  bool clear = false;
  char addr[18] = {0};
  uint8_t addr_type = 0;
};
SelectionReq g_sel;

// ---- receive state ----
modbus::Assembler g_asm;
volatile bool g_inv_ready = false;

// ---- inverter poll scheduler (SVE blocks are read sequentially) ----
uint8_t g_inv_next = 0;      // next entry in kInvCycle
uint8_t g_inv_cycle = 0;     // completed data cycles since last identity read
bool g_inv_want_id = true;   // read 0x1A00 before the next data cycle
uint8_t g_inv_slow_next = 0xFF;  // next entry in kInvSlow; 0xFF = none due

// ---- one-shot inverter command mailbox ----
// The web task may ask the BLE task to read a settings block or write one
// register. Only the BLE task touches NimBLE; the mailbox is protected by a
// mutex and a completion semaphore. state: 0 idle, 1 pending, 2 running, 3 done.
struct InvCmd {
  uint8_t state = 0;
  uint8_t kind = 0;   // 1 read, 2 write
  uint16_t addr = 0;
  uint16_t count = 0;
  uint16_t value = 0;
  uint32_t timeout_ms = 0;
  bool ok = false;
  uint16_t out_n = 0;
  uint16_t out[125] = {0};
  char err[32] = {0};
};
SemaphoreHandle_t g_cmd_mtx = nullptr;
SemaphoreHandle_t g_cmd_done = nullptr;
InvCmd g_cmd;

// SVE app's `bleMatch` regex:
//   ^BLE((?!_))|^PIKO|^Hyb|^SEB|^CPS|^101|^tw lable|^EM|
//   ^.{4}-.*D$|^.{4}-.*P$|^.{4}-.*DH$|^.{4}-.*PH$|^101|^110|^C98
// Names are matched the same way the app does (advertising.localName or name).
bool name_matches_sve(const char* name) {
  if (!name || !name[0]) return false;
  // ^BLE((?!_)): starts with BLE and is not BLE_...
  if (strncmp(name, "BLE", 3) == 0 && name[3] != '_') return true;
  static const char* const kPrefix[] = {"PIKO", "Hyb", "SEB", "CPS", "101",
                                        "tw lable", "EM", "110", "C98"};
  for (const char* p : kPrefix)
    if (strncmp(name, p, strlen(p)) == 0) return true;
  // ^.{4}-.*D$ / P$ / DH$ / PH$: four chars, '-', and a model-code suffix.
  const size_t len = strlen(name);
  if (len >= 6 && name[4] == '-') {
    if (name[len - 1] == 'D' || name[len - 1] == 'P') return true;
    if (len >= 7 && name[len - 1] == 'H' && (name[len - 2] == 'D' || name[len - 2] == 'P')) return true;
  }
  return false;
}

bool adv_is_inverter(NimBLEAdvertisedDevice& d) {
  if (d.haveServiceUUID() && (d.isAdvertisingService(NimBLEUUID(kInvSvc)) ||
                              d.isAdvertisingService(NimBLEUUID(kInvWr))))
    return true;
  char nm[24] = {0};
  if (d.haveName()) snprintf(nm, sizeof nm, "%s", d.getName().c_str());
  return name_matches_sve(nm);
}

void inv_notify(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
  if (g_asm.feed(d, n)) g_inv_ready = true;
}

Telemetry copy_tel() {
  Telemetry t;
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  t = g_tel;
  xSemaphoreGive(g_mtx);
  return t;
}
void store_tel(const Telemetry& t) {
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_tel = t;
  xSemaphoreGive(g_mtx);
}

struct Link {
  NimBLEClient* client = nullptr;
  NimBLERemoteCharacteristic* wr = nullptr;
  bool connected = false;
  bool have_addr = false;
  char addr_str[18] = {0};
  uint8_t addr_type = 0;
  uint32_t next_try = 0;
  uint32_t next_poll = 0;
  uint32_t connected_since = 0;
  uint32_t burst_until = 0;
  uint8_t fail_count = 0;
};
Link g_inv;

void drop(Link& L) {
  if (L.client) {
    L.client->disconnect();
    NimBLEDevice::deleteClient(L.client);
    L.client = nullptr;
  }
  L.wr = nullptr;
  L.connected = false;
  L.fail_count = 0;
  L.next_try = millis() + LINK_BACKOFF_MS;
  g_st.inv_connected = false;
  g_st.inv_name[0] = 0;
  g_st.inv_mtu = 0;
  g_st.inv_conn_interval = 0;
  g_st.inv_addr_type = 0;
}

// Connects to `addr`, checks the profile, subscribes, and binds. Returns true on
// success. Leaves nothing connected on failure.
bool bind(Link& L, NimBLEAddress addr) {
  ++g_st.inv_attempts;
  L.client = NimBLEDevice::createClient();
  L.client->setConnectTimeout(5);
  if (!L.client->connect(addr)) {
    Serial.printf("BLE: inverter connect FAILED %s\n", addr.toString().c_str());
    drop(L);
    return false;
  }
  // Request low-latency parameters immediately after connecting.
  L.client->updateConnParams(kConnIntervalMin, kConnIntervalMax, 0, kConnTimeout);

  NimBLERemoteService* svc = L.client->getService(NimBLEUUID(kInvSvc));
  if (!svc) {
    Serial.printf("BLE: inverter connected but service %s absent\n", kInvSvc);
    drop(L);
    return false;
  }
  NimBLERemoteCharacteristic* w = svc->getCharacteristic(NimBLEUUID(kInvWr));
  NimBLERemoteCharacteristic* n = svc->getCharacteristic(NimBLEUUID(kInvNt));
  if (!w || !n || (!n->canNotify() && !n->canIndicate())) { drop(L); return false; }
  if (!n->subscribe(true, inv_notify)) { drop(L); return false; }

  L.wr = w;
  {
    const uint16_t mtu = L.client->getMTU();
    g_st.inv_mtu = mtu;
    NimBLEConnInfo ci = L.client->getConnInfo();
    const uint16_t interval = ci.getConnInterval();
    g_st.inv_conn_interval = interval;
    Serial.printf("BLE: inverter mtu=%u interval=%u\n",
                  (unsigned)mtu, (unsigned)interval);
  }
  vTaskDelay(pdMS_TO_TICKS(400));   // let the peer finish enabling its notify path
  L.connected = true;
  snprintf(L.addr_str, sizeof L.addr_str, "%s", addr.toString().c_str());
  L.addr_type = addr.getType();
  L.have_addr = true;
  g_st.inv_addr_type = L.addr_type;
  L.next_poll = millis();
  L.connected_since = millis();
  // New inverter link: read base info once, then the three data blocks.
  g_inv_next = 0;
  g_inv_cycle = 0;
  g_inv_want_id = true;
  g_inv_slow_next = 0xFF;
  if (g_inv_burst) L.burst_until = millis() + INVERTER_BURST_MS;
  snprintf(g_st.inv_name, sizeof g_st.inv_name, "%s", addr.toString().c_str());
  g_st.inv_connected = true;
  return true;
}

// Reconnect straight to a previously bound address: no scan, no probing, and it
// works even when the device advertises no service UUID. This is also the only
// way back after a drop for such a device, because the scan filter skips the
// address we already know.
bool try_cached(Link& L) {
  if (!L.have_addr) return false;
  Serial.printf("BLE: reconnecting to cached %s\n", L.addr_str);
  return bind(L, NimBLEAddress(std::string(L.addr_str), L.addr_type));
}

// Advertisement names are arbitrary bytes from nearby devices. Keep them
// printable ASCII so logs and JSON responses are always valid UTF-8.
void sanitize_adv_name(char* s) {
  for (; *s; ++s) {
    const unsigned char c = (unsigned char)*s;
    if (c < 0x20 || c > 0x7e) *s = '?';
  }
}

// Record what a scan saw, so /api/scan and the picker show exactly what the
// board sees. A picker scan only updates the target RSSI when the target is the
// selected/bound inverter; discovery keeps the historical any-inverter update.
int record_scan_results(NimBLEScanResults& res, bool update_target_rssi) {
  const int n = res.getCount();
  g_scan_n = 0;
  for (int i = 0; i < n && g_scan_n < 16; ++i) {
    NimBLEAdvertisedDevice d = res.getDevice(i);
    BleDeviceInfo& e = g_scan[g_scan_n];
    snprintf(e.addr, sizeof e.addr, "%s", d.getAddress().toString().c_str());
    snprintf(e.name, sizeof e.name, "%s", d.haveName() ? d.getName().c_str() : "");
    sanitize_adv_name(e.name);
    e.rssi = (int16_t)d.getRSSI();
    e.addr_type = d.getAddress().getType();
    e.adv_inverter = adv_is_inverter(d);
    const bool target =
        (g_inv.have_addr && strcmp(g_inv.addr_str, e.addr) == 0) ||
        (g_st.manual_selected && strcmp(g_st.selected_addr, e.addr) == 0);
    // Remember how strong the target is: "not connecting" is useless without it.
    if (e.adv_inverter && (update_target_rssi || target)) {
      g_st.inv_rssi = (int8_t)d.getRSSI();
      g_st.inv_seen_ms = millis();
    }
    Serial.printf("BLE:   %s rssi=%d name='%s'%s\n", e.addr, (int)e.rssi, e.name,
                  e.adv_inverter ? " [inv-adv]" : "");
    ++g_scan_n;
  }
  return n;
}

// One scan, then probe candidates until the inverter is bound. Devices that
// advertise the service UUID or an SVE name are tried first; unnamed strangers
// last (bounded), so a nearby phone/watch cannot eat the whole cycle.
void discover() {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->start(SCAN_WINDOW_S, false);
  NimBLEScanResults res = scan->getResults();
  const int n = record_scan_results(res, true);
  Serial.printf("BLE: scan %d devices (inv=%d)\n", n, (int)g_inv.connected);

  auto same_as_bound = [](const Link& L, const std::string& as) {
    return L.have_addr && strcmp(L.addr_str, as.c_str()) == 0;
  };
  auto try_inv = [&](NimBLEAdvertisedDevice& d) {
    if (g_inv.connected) return false;
    const std::string as = d.getAddress().toString();
    if (g_inv.have_addr && !same_as_bound(g_inv, as)) return false;
    if (bind(g_inv, d.getAddress())) { Serial.printf("BLE: inverter bound to %s\n", as.c_str()); return true; }
    return false;
  };

  // pass 1: advertises the service UUID or an SVE inverter name (high confidence)
  for (int i = 0; i < n && !g_inv.connected; ++i) {
    if (g_pick_scan_state == 1) break;   // let a user-requested scan run first
    NimBLEAdvertisedDevice d = res.getDevice(i);
    if (adv_is_inverter(d)) try_inv(d);
  }
  // pass 2: everything else, strongest first (the device we care about is the
  // one physically nearest, not the first one the scanner happened to report).
  int order[32];
  int m = 0;
  for (int i = 0; i < n && m < 32; ++i) order[m++] = i;
  for (int i = 0; i < m; ++i)                       // insertion sort by RSSI desc
    for (int j = i + 1; j < m; ++j)
      if (res.getDevice(order[j]).getRSSI() > res.getDevice(order[i]).getRSSI()) {
        int t = order[i]; order[i] = order[j]; order[j] = t;
      }
  int tried = 0;
  for (int k = 0; k < m && !g_inv.connected && tried < 8; ++k) {
    if (g_pick_scan_state == 1) break;
    NimBLEAdvertisedDevice d = res.getDevice(order[k]);
    const std::string as = d.getAddress().toString();
    // do not re-probe a device that is already bound
    if (g_inv.connected && same_as_bound(g_inv, as)) continue;
    ++tried;
    Serial.printf("BLE: probe %s rssi=%d\n", as.c_str(), (int)d.getRSSI());
    try_inv(d);
  }
  scan->clearResults();
}

// Picker scan: just collect nearby advertisements; never bind or probe here.
bool run_picker_scan() {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->start(kPickerScanWindowS, false);
  NimBLEScanResults res = scan->getResults();
  record_scan_results(res, false);
  scan->clearResults();
  return true;
}

// Apply a selection change from the BLE task only. Dropping the existing link
// before setting the new target keeps the one-inverter limit absolute.
void apply_selection(bool clear, const char* addr, uint8_t addr_type) {
  drop(g_inv);
  store_tel(Telemetry());
  g_inv_last_ms = 0;
  g_st.inv_last_ms = 0;
  g_st.inv_poll_ms = 0;
  g_st.inv_rssi = 0;
  g_st.inv_seen_ms = 0;

  if (clear) {
    g_inv.have_addr = false;
    g_inv.addr_str[0] = 0;
    g_inv.addr_type = 0;
    g_st.manual_selected = false;
    g_st.selected_addr[0] = 0;
    g_st.selected_addr_type = 0;
    Preferences p;
    if (p.begin("sve", false)) {
      p.remove("inv_addr");
      p.remove("inv_type");
      p.remove("inv_manual");
      p.end();
    }
    Serial.println("BLE: inverter selection automatic");
  } else {
    g_inv.have_addr = true;
    snprintf(g_inv.addr_str, sizeof g_inv.addr_str, "%s", addr);
    g_inv.addr_type = addr_type;
    g_st.manual_selected = true;
    snprintf(g_st.selected_addr, sizeof g_st.selected_addr, "%s", addr);
    g_st.selected_addr_type = addr_type;
    Preferences p;
    if (p.begin("sve", false)) {
      p.putString("inv_addr", addr);
      p.putUChar("inv_type", addr_type);
      p.putBool("inv_manual", true);
      p.end();
    }
    Serial.printf("BLE: manual inverter selected %s\n", addr);
  }
  g_inv.next_try = millis();
  g_inv.next_poll = millis();
}

void service_selection() {
  if (!g_sel_mtx) return;
  bool pending = false, clear = false;
  uint8_t addr_type = 0;
  char addr[18] = {0};
  xSemaphoreTake(g_sel_mtx, portMAX_DELAY);
  if (g_sel.pending) {
    pending = true;
    clear = g_sel.clear;
    addr_type = g_sel.addr_type;
    snprintf(addr, sizeof addr, "%s", g_sel.addr);
    g_sel.pending = false;
  }
  xSemaphoreGive(g_sel_mtx);
  if (pending) apply_selection(clear, addr, addr_type);
}

// Read timeout for one block: the SVE app waits round((5 + words) * 4.5) ms
// for an N-word reply; keep a little margin, and never wait long.
uint32_t inv_block_timeout_ms(uint16_t words) {
  const uint32_t t = (uint32_t)(5u + words) * 5u;
  return t < 200u ? 200u : t;
}

// Advance the block/cycle scheduler. On an identity failure, retry it after
// one data cycle instead of waiting the full kInvIdEveryCycles interval.
void inv_advance(bool was_id, bool ok, bool was_slow) {
  if (was_id) {
    g_inv_next = 0;
    g_inv_want_id = false;
    if (!ok) {
      g_inv_cycle = kInvIdEveryCycles - 1;
      g_inv_slow_next = 0xFF;
    } else if (g_inv_cycle % kInvSlowEveryCycles == 0) {
      g_inv_slow_next = 0;
    }
    return;
  }
  if (was_slow) {
    if (!ok) {
      if (++g_inv_slow_next >= kInvSlowLen) g_inv_slow_next = 0xFF;
    } else {
      if (++g_inv_slow_next >= kInvSlowLen) g_inv_slow_next = 0xFF;
    }
    return;
  }
  if (++g_inv_next >= kInvCycleLen) {
    g_inv_next = 0;
    if (++g_inv_cycle >= kInvIdEveryCycles) {
      g_inv_cycle = 0;
      g_inv_want_id = true;
    } else if (g_inv_cycle % kInvSlowEveryCycles == 0) {
      g_inv_slow_next = 0;
    }
  }
}

bool poll_inverter() {
  const bool was_id = g_inv_want_id;
  const bool was_slow = !was_id && g_inv_slow_next != 0xFF;
  uint16_t start, words;
  if (was_id) {
    start = kInvIdStart;
    words = kInvIdWords;
  } else if (was_slow) {
    start = kInvSlow[g_inv_slow_next].start;
    words = kInvSlow[g_inv_slow_next].words;
  } else {
    start = kInvCycle[g_inv_next].start;
    words = kInvCycle[g_inv_next].words;
  }
  const bool cycle_end = !was_id && !was_slow && (g_inv_next + 1 >= kInvCycleLen);
  auto failed = [&]() -> bool {
    ++g_st.inv_errors;
    inv_advance(was_id, false, was_slow);
    g_inv.next_poll = millis() + (cycle_end ? INVERTER_POLL_MS : kInvBlockGapMs);
    return false;
  };

  uint8_t req[modbus::kRequestLen];
  modbus::build_request(0x03, start, words, req);
  g_asm.reset();
  g_inv_ready = false;
  const uint32_t req_t0 = millis();
  // SVE app writes FF11 with response; fall back to write-without-response if
  // the characteristic only advertises that.
  const bool with_resp = g_inv.wr->canWrite();
  if (!g_inv.wr->writeValue(req, sizeof req, with_resp)) return failed();
  const uint32_t timeout = inv_block_timeout_ms(words);
  const uint32_t t0 = millis();
  while (!g_inv_ready && millis() - t0 < timeout) vTaskDelay(pdMS_TO_TICKS(2));
  if (!g_inv_ready) { if (g_asm.stalled()) g_asm.reset(); return failed(); }
  modbus::Response r{};
  if (modbus::parse_response(g_asm.buffer(), g_asm.size(), 0x03, &r) != modbus::ParseError::Ok)
    return failed();
  // A late reply to an earlier request must not be decoded as this block: the
  // polled blocks have distinct byte counts, so require the requested size.
  if (r.data_len != (size_t)words * 2) return failed();
  Telemetry t = copy_tel();
  inverter::Identity id{};
  if (!inverter::decode_block(start, r.data, r.data_len, t, was_id ? &id : nullptr)) return failed();
  t.inverterAgeMs = 1;
  t.uptimeMs = millis();
  store_tel(t);
  ++g_st.inv_frames;
  g_st.inv_last_ms = millis();
  g_inv_last_ms = millis();
  g_st.inv_poll_ms = millis() - req_t0;
  inv_advance(was_id, true, was_slow);
  g_inv.next_poll = millis() + (cycle_end ? INVERTER_POLL_MS : kInvBlockGapMs);
  return true;
}

// Runs one pending command in the BLE task. Returns quickly if none is queued.
void service_inv_cmd() {
  if (!g_cmd_mtx) return;
  uint8_t kind = 0;
  uint16_t addr = 0, count = 0, value = 0;
  uint32_t timeout_ms = 0;
  xSemaphoreTake(g_cmd_mtx, portMAX_DELAY);
  if (g_cmd.state == 1) {
    g_cmd.state = 2;
    kind = g_cmd.kind;
    addr = g_cmd.addr;
    count = g_cmd.count;
    value = g_cmd.value;
    timeout_ms = g_cmd.timeout_ms;
  }
  xSemaphoreGive(g_cmd_mtx);
  if (!kind) return;

  bool ok = false;
  uint16_t words[125] = {0};
  char err[32] = {0};
  if (!g_inv.connected || !g_inv.wr) {
    snprintf(err, sizeof err, "not connected");
  } else if (kind == 1) {
    uint8_t req[modbus::kRequestLen];
    modbus::build_request(0x03, addr, count, req);
    g_asm.reset();
    g_inv_ready = false;
    if (!g_inv.wr->writeValue(req, sizeof req, g_inv.wr->canWrite())) {
      snprintf(err, sizeof err, "ble send failed");
    } else {
      const uint32_t t0 = millis();
      const uint32_t timeout = timeout_ms ? timeout_ms : 1200u;
      while (!g_inv_ready && millis() - t0 < timeout) vTaskDelay(pdMS_TO_TICKS(2));
      if (!g_inv_ready) {
        snprintf(err, sizeof err, "read timeout");
      } else {
        modbus::Response r{};
        const modbus::ParseError pe = modbus::parse_response(g_asm.buffer(), g_asm.size(), 0x03, &r);
        if (pe != modbus::ParseError::Ok) {
          if (g_asm.size() >= 3 && g_asm.buffer()[1] == 0x83) {
            snprintf(err, sizeof err, "read frame err=%u exc=%u", (unsigned)pe,
                     (unsigned)g_asm.buffer()[2]);
          } else {
            snprintf(err, sizeof err, "read frame err=%u", (unsigned)pe);
          }
        } else if (r.data_len != (size_t)count * 2) {
          snprintf(err, sizeof err, "read len=%u want=%u", (unsigned)r.data_len, (unsigned)count * 2);
        } else {
          for (uint16_t i = 0; i < count; ++i)
            words[i] = (uint16_t)((r.data[i * 2] << 8) | r.data[i * 2 + 1]);
          ok = true;
        }
      }
    }
  } else {
    uint8_t req[modbus::kWriteSingleLen];
    modbus::build_write_single(addr, value, req);
    g_asm.reset();
    g_inv_ready = false;
    if (!g_inv.wr->writeValue(req, sizeof req, g_inv.wr->canWrite())) {
      snprintf(err, sizeof err, "ble send failed");
    } else {
      const uint32_t t0 = millis();
      const uint32_t timeout = timeout_ms ? timeout_ms : 800u;
      while (!g_inv_ready && millis() - t0 < timeout) vTaskDelay(pdMS_TO_TICKS(2));
      if (!g_inv_ready) {
        snprintf(err, sizeof err, "write timeout");
      } else {
        const modbus::ParseError pe = modbus::parse_write_echo(
            g_asm.buffer(), g_asm.size(), addr, value);
        if (pe != modbus::ParseError::Ok) {
          snprintf(err, sizeof err, "write echo err=%u", (unsigned)pe);
        } else {
          ok = true;
        }
      }
    }
  }

  xSemaphoreTake(g_cmd_mtx, portMAX_DELAY);
  g_cmd.ok = ok;
  snprintf(g_cmd.err, sizeof g_cmd.err, "%s", err);
  g_cmd.out_n = (kind == 1 && ok) ? count : 0;
  if (kind == 1 && ok) {
    for (uint16_t i = 0; i < count; ++i) g_cmd.out[i] = words[i];
  }
  g_cmd.state = 3;
  xSemaphoreGive(g_cmd_mtx);
  if (ok) ++g_st.inv_cmd_ok; else ++g_st.inv_cmd_fail;
  snprintf(g_st.inv_cmd_last, sizeof g_st.inv_cmd_last, "%s %04X %s",
           kind == 1 ? "read" : "write", (unsigned)addr, ok ? "ok" : err);
  Serial.printf("BLE: cmd %s\n", g_st.inv_cmd_last);
  xSemaphoreGive(g_cmd_done);
}

void run_probe() {
  g_probe_out[0] = 0;
  size_t k = 0;
  auto put = [&](const char* fmt, ...) {
    if (k >= sizeof(g_probe_out) - 1) return;
    va_list ap; va_start(ap, fmt);
    k += vsnprintf(g_probe_out + k, sizeof(g_probe_out) - k, fmt, ap);
    va_end(ap);
  };
  put("{\"addr\":\"%s\"", g_probe_addr);
  NimBLEClient* c = NimBLEDevice::createClient();
  c->setConnectTimeout(8);
  const bool ok = c->connect(NimBLEAddress(std::string(g_probe_addr)));
  put(",\"connected\":%s", ok ? "true" : "false");
  if (ok) {
    put(",\"mtu\":%u", (unsigned)c->getMTU());
    put(",\"services\":[");
    auto* list = c->getServices(true);
    int si = 0;
    if (list) {
      for (auto* s : *list) {
        if (si++) put(",");
        put("{\"uuid\":\"%s\",\"chars\":[", s->getUUID().toString().c_str());
        auto* cl = s->getCharacteristics(true);
        int ci = 0;
        if (cl) {
          for (auto* ch : *cl) {
            if (ci++ >= 8) break;
            if (ci > 1) put(",");
            put("{\"uuid\":\"%s\",\"w\":%d,\"wn\":%d,\"n\":%d,\"i\":%d}",
                ch->getUUID().toString().c_str(), (int)ch->canWrite(),
                (int)ch->canWriteNoResponse(), (int)ch->canNotify(), (int)ch->canIndicate());
          }
        }
        put("]}");
        if (si >= 8) break;
      }
    }
    put("]}");
    c->disconnect();
  } else {
    put(",\"error\":\"connect failed\"}");
  }
  NimBLEDevice::deleteClient(c);
}

void task(void*) {
  NimBLEDevice::init("SVE-S3");
  NimBLEDevice::setMTU(INVERTER_BLE_MTU);   // SVE app requests 256
  for (;;) {
    service_inv_cmd();
    service_selection();
    if (g_pick_scan_state == 1) {
      g_pick_scan_state = 2;
      const bool ok = run_picker_scan();
      g_pick_scan_state = ok ? 3 : 4;
      continue;
    }
    if (g_probe_state == 1) {
      g_probe_state = 2;
      run_probe();
      g_probe_state = 3;
      continue;
    }
    const uint32_t now = millis();

    if (!g_inv_enabled && g_inv.connected) { drop(g_inv); g_st.inv_connected = false; }
    if (g_inv_enabled && !g_inv.connected && now >= g_inv.next_try) {
      // try_inv() only accepts the cached address, so scanning/probing other
      // devices cannot fix a failed direct reconnect. Discover only when no
      // address is known (first boot or after clearing a manual pin).
      if (!try_cached(g_inv) && !g_inv.have_addr) discover();
    }

    // Burst window expired: release the inverter so its own Wi-Fi comes back.
    if (g_inv.connected && g_inv_burst && millis() > g_inv.burst_until) {
      Serial.println("BLE: burst done, releasing inverter");
      drop(g_inv);
      g_st.inv_connected = false;
      g_inv.next_try = millis() + INVERTER_BURST_PERIOD_MS;
    }
#if INVERTER_RELEASE_AFTER_MS > 0
    // Courtesy window: let the phone app have the inverter now and then.
    if (g_inv.connected && millis() - g_inv.connected_since > INVERTER_RELEASE_AFTER_MS) {
      Serial.println("BLE: releasing inverter so the phone app can reconnect");
      drop(g_inv);
      g_st.inv_connected = false;
      g_inv.next_try = millis() + INVERTER_RELEASE_FOR_MS;
    }
#endif
    if (g_inv.connected && millis() >= g_inv.next_poll) {
      if (!poll_inverter()) {
        if (++g_inv.fail_count >= 3) { drop(g_inv); g_st.inv_connected = false; }
      } else {
        g_inv.fail_count = 0;
      }
    }
    const bool active = g_inv.connected;
    vTaskDelay(pdMS_TO_TICKS(active ? BLE_LOOP_DELAY_MS : 100));
  }
}

}  // namespace

void ble_start() {
  g_mtx = xSemaphoreCreateMutex();
  g_sel_mtx = xSemaphoreCreateMutex();
  g_cmd_mtx = xSemaphoreCreateMutex();
  g_cmd_done = xSemaphoreCreateBinary();
  // Load a persisted manual target before the BLE task starts. Automatic mode
  // leaves have_addr false and uses the original discovery path.
  Preferences p;
  if (p.begin("sve", true)) {
    const bool manual = p.getBool("inv_manual", false);
    const String addr = p.getString("inv_addr", "");
    const uint8_t addr_type = p.getUChar("inv_type", 0);
    p.end();
    if (manual && addr_type <= 3 && sve_security::valid_mac_address(addr.c_str())) {
      g_inv.have_addr = true;
      snprintf(g_inv.addr_str, sizeof g_inv.addr_str, "%s", addr.c_str());
      g_inv.addr_type = addr_type;
      g_st.manual_selected = true;
      snprintf(g_st.selected_addr, sizeof g_st.selected_addr, "%s", addr.c_str());
      g_st.selected_addr_type = addr_type;
      Serial.printf("BLE: loaded manual selection %s\n", g_inv.addr_str);
    }
  }
  xTaskCreatePinnedToCore(task, "ble", 12288, nullptr, 1, nullptr, 0);
}

BleStatus ble_status() { return g_st; }

uint32_t ble_inverter_last_ms() { return g_inv_last_ms; }

void ble_set_inverter_enabled(bool on) {
  g_inv_enabled = on;
  g_inv.next_try = millis();
  if (!on && g_inv.connected) { drop(g_inv); g_st.inv_connected = false; }
  g_inv.next_try = millis();
}
bool ble_inverter_enabled() { return g_inv_enabled; }
void ble_set_inverter_burst(bool on) { g_inv_burst = on; }
bool ble_inverter_burst() { return g_inv_burst; }

bool ble_select_inverter(const char* addr, uint8_t addr_type) {
  if (!g_sel_mtx || !addr || addr_type > 3 ||
      !sve_security::valid_mac_address(addr)) return false;
  xSemaphoreTake(g_sel_mtx, portMAX_DELAY);
  g_sel.pending = true;
  g_sel.clear = false;
  snprintf(g_sel.addr, sizeof g_sel.addr, "%s", addr);
  g_sel.addr_type = addr_type;
  xSemaphoreGive(g_sel_mtx);
  return true;
}
bool ble_select_auto() {
  if (!g_sel_mtx) return false;
  xSemaphoreTake(g_sel_mtx, portMAX_DELAY);
  g_sel.pending = true;
  g_sel.clear = true;
  g_sel.addr[0] = 0;
  g_sel.addr_type = 0;
  xSemaphoreGive(g_sel_mtx);
  return true;
}
bool ble_picker_scan_start() {
  if (g_pick_scan_state == 1 || g_pick_scan_state == 2) return true;
  g_pick_scan_state = 1;
  return true;
}
int ble_picker_scan_state() { return g_pick_scan_state; }

void ble_probe_request(const char* addr) {
  snprintf(g_probe_addr, sizeof g_probe_addr, "%s", addr);
  g_probe_out[0] = 0;
  g_probe_state = 1;
}
int ble_probe_state() { return g_probe_state; }
const char* ble_probe_result() { return g_probe_out; }
void ble_probe_clear() { g_probe_state = 0; }

int ble_scan_snapshot(BleDeviceInfo* out, int max) {
  int n = g_scan_n < max ? g_scan_n : max;
  for (int i = 0; i < n; ++i) out[i] = g_scan[i];
  return n;
}
Telemetry ble_snapshot() { return copy_tel(); }

namespace {

bool cmd_begin(uint8_t kind, uint16_t addr, uint16_t count, uint16_t value, uint32_t timeout_ms) {
  if (!g_cmd_mtx) return false;
  xSemaphoreTake(g_cmd_mtx, portMAX_DELAY);
  // A previous caller that timed out may have left a completed result behind.
  if (g_cmd.state == 3) g_cmd.state = 0;
  const bool idle = (g_cmd.state == 0);
  if (idle) {
    while (xSemaphoreTake(g_cmd_done, 0) == pdTRUE) {}
    g_cmd.kind = kind;
    g_cmd.addr = addr;
    g_cmd.count = count;
    g_cmd.value = value;
    g_cmd.timeout_ms = timeout_ms;
    g_cmd.ok = false;
    g_cmd.out_n = 0;
    g_cmd.err[0] = 0;
    g_cmd.state = 1;
  }
  xSemaphoreGive(g_cmd_mtx);
  return idle;
}

bool cmd_wait(uint32_t wait_ms, bool* ok) {
  if (xSemaphoreTake(g_cmd_done, pdMS_TO_TICKS(wait_ms)) != pdTRUE) {
    xSemaphoreTake(g_cmd_mtx, portMAX_DELAY);
    if (g_cmd.state == 1) g_cmd.state = 0;  // cancelled before the BLE task took it
    xSemaphoreGive(g_cmd_mtx);
    return false;
  }
  xSemaphoreTake(g_cmd_mtx, portMAX_DELAY);
  *ok = g_cmd.ok;
  g_cmd.state = 0;
  xSemaphoreGive(g_cmd_mtx);
  return true;
}

}  // namespace

bool ble_inverter_read_registers(uint16_t addr, uint16_t count, uint16_t* out, uint32_t timeout_ms) {
  if (!out || count == 0 || count > 125) return false;
  const uint32_t t = timeout_ms ? timeout_ms : 1200u;
  if (!cmd_begin(1, addr, count, 0, t)) return false;
  bool ok = false;
  if (!cmd_wait(t + 2000u, &ok) || !ok) return false;
  xSemaphoreTake(g_cmd_mtx, portMAX_DELAY);
  for (uint16_t i = 0; i < count; ++i) out[i] = g_cmd.out[i];
  xSemaphoreGive(g_cmd_mtx);
  return true;
}

bool ble_inverter_write_register(uint16_t addr, uint16_t value, uint32_t timeout_ms) {
  const uint32_t t = timeout_ms ? timeout_ms : 800u;
  if (!cmd_begin(2, addr, 0, value, t)) return false;
  bool ok = false;
  return cmd_wait(t + 2000u, &ok) && ok;
}
