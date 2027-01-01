import test from "node:test";
import assert from "node:assert/strict";

import { WIFI_PART_PATH, addWifiPart } from "../manifest_utils.mjs";

const baseManifest = {
  name: "SVE Headless Bridge",
  version: "sve-s3 0.7",
  builds: [
    {
      chipFamily: "ESP32-S3",
      parts: [
        { path: "fw/bootloader.bin", offset: 0 },
        { path: "fw/partitions.bin", offset: 32768 },
        { path: "fw/boot_app0.bin", offset: 57344 },
        { path: "fw/firmware.bin", offset: 65536 },
      ],
    },
  ],
};

test("Wi-Fi part is appended at the wifi partition offset", () => {
  const before = structuredClone(baseManifest);
  const result = addWifiPart(baseManifest, { path: WIFI_PART_PATH, offset: 0xfd0000 });
  const parts = result.builds[0].parts;
  assert.deepEqual(parts.at(-1), { path: WIFI_PART_PATH, offset: 0xfd0000 });
  assert.equal(parts.length, 5);
  assert.deepEqual(baseManifest, before);
});

test("null part leaves the manifest unchanged", () => {
  const result = addWifiPart(baseManifest, null);
  assert.equal(result, baseManifest);
  assert.equal(result.builds[0].parts.length, 4);
});

test("an existing generated Wi-Fi part is replaced, not duplicated", () => {
  const first = addWifiPart(baseManifest, { path: WIFI_PART_PATH, offset: 0xfd0000 });
  const second = addWifiPart(first, { path: WIFI_PART_PATH, offset: 0xfd0000 });
  assert.equal(second.builds[0].parts.length, 5);
});

test("parts are sorted by offset", () => {
  const result = addWifiPart(baseManifest, { path: "early.bin", offset: 4096 });
  assert.deepEqual(
    result.builds[0].parts.map((p) => p.offset),
    [0, 4096, 32768, 57344, 65536],
  );
});

test("manifest without an ESP32-S3 build is rejected", () => {
  assert.throws(() =>
    addWifiPart({ builds: [{ chipFamily: "ESP32-C3", parts: [] }] }, { path: WIFI_PART_PATH, offset: 1 }),
  );
});
