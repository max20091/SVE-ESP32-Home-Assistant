import test from "node:test";
import assert from "node:assert/strict";

import {
  WIFI_BLOB_SIZE,
  WIFI_PARTITION_SIZE,
  buildWifiBlob,
  crc32,
  validateWifi,
} from "../wifi_blob.mjs";

const fixtureHex =
  "535657310100070d486f6d654c61620000000000000000000000000000000000000000000000000000636f727265637420686f727365000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000a4116e87";

test("CRC32 matches the standard vector", () => {
  assert.equal(crc32(new TextEncoder().encode("123456789")), 0xcbf43926);
});

test("valid credentials pass validation", () => {
  assert.equal(validateWifi("HomeLab", "correct horse"), null);
  assert.equal(validateWifi("Café", "pässwörd"), null);
});

test("invalid credentials are rejected by reason", () => {
  assert.equal(validateWifi("", "correct horse"), "ssid_missing");
  assert.equal(validateWifi("HomeLab", ""), "pass_missing");
  assert.equal(validateWifi("x".repeat(33), "correct horse"), "ssid_long");
  assert.equal(validateWifi("HomeLab", "short"), "pass_length");
  assert.equal(validateWifi("HomeLab", "x".repeat(64)), "pass_length");
  assert.equal(validateWifi("Home\0Lab", "correct horse"), "nul");
  assert.equal(validateWifi("HomeLab", "correct\0horse"), "nul");
  assert.equal(validateWifi(null, "correct horse"), "fields");
});

test("validation counts UTF-8 bytes, not code points", () => {
  assert.equal(validateWifi("é".repeat(16), "correct horse"), null);
  assert.equal(validateWifi("é".repeat(17), "correct horse"), "ssid_long");
  assert.equal(validateWifi("HomeLab", "é".repeat(4)), null);
  assert.equal(validateWifi("HomeLab", "é".repeat(32)), "pass_length");
});

test("config blob matches the shared fixture byte for byte", () => {
  const blob = buildWifiBlob("HomeLab", "correct horse", WIFI_BLOB_SIZE);
  assert.equal(blob.length, WIFI_BLOB_SIZE);
  assert.equal(Buffer.from(blob).toString("hex"), fixtureHex);
  assert.equal(new TextDecoder().decode(blob.subarray(8, 15)), "HomeLab");
  assert.equal(new TextDecoder().decode(blob.subarray(41, 54)), "correct horse");
});

test("flashed partition is padded with 0xFF after the blob", () => {
  const blob = buildWifiBlob("HomeLab", "correct horse");
  assert.equal(blob.length, WIFI_PARTITION_SIZE);
  assert.equal(Buffer.from(blob.subarray(0, WIFI_BLOB_SIZE)).toString("hex"), fixtureHex);
  assert.ok(blob.subarray(WIFI_BLOB_SIZE).every((byte) => byte === 0xff));
  assert.equal(blob[105], 0);
  assert.equal(blob[106], 0);
  assert.equal(blob[107], 0);
});

test("maximum and minimum lengths are accepted", () => {
  assert.doesNotThrow(() => buildWifiBlob("s".repeat(32), "p".repeat(63), 112));
  assert.doesNotThrow(() => buildWifiBlob("s", "p".repeat(8), 112));
  assert.throws(() => buildWifiBlob("s".repeat(33), "p".repeat(8), 112));
  assert.throws(() => buildWifiBlob("s", "p".repeat(64), 112));
});

test("partition size must hold the header", () => {
  assert.throws(() => buildWifiBlob("HomeLab", "correct horse", WIFI_BLOB_SIZE - 1));
  assert.throws(() => buildWifiBlob("HomeLab", "correct horse", 112.5));
});
