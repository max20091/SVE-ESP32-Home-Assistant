import test from "node:test";
import assert from "node:assert/strict";
import { existsSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

import { DEFAULT_TARGET_ID, TARGETS, findTarget } from "../targets.mjs";

const webflashRoot = join(dirname(fileURLToPath(import.meta.url)), "..");

test("targets cover 16, 8 and 4 MB with unique ids", () => {
  assert.equal(DEFAULT_TARGET_ID, "16mb");
  assert.deepEqual(
    TARGETS.map((target) => target.id),
    ["16mb", "8mb", "4mb"],
  );
  assert.deepEqual(
    TARGETS.map((target) => target.label),
    ["16 MB", "8 MB", "4 MB"],
  );
  assert.deepEqual(
    TARGETS.map((target) => target.flashBytes),
    [16 * 1024 * 1024, 8 * 1024 * 1024, 4 * 1024 * 1024],
  );
  assert.equal(findTarget("8mb").id, "8mb");
  assert.equal(findTarget("missing").id, "16mb");
});

test("each packaged target has a matching manifest, build-info and parts", () => {
  for (const target of TARGETS) {
    const manifest = JSON.parse(
      readFileSync(join(webflashRoot, target.manifest), "utf8"),
    );
    const info = JSON.parse(
      readFileSync(join(webflashRoot, target.buildInfo), "utf8"),
    );
    assert.equal(info.target, target.id);
    assert.equal(info.flash_size_bytes, target.flashBytes);
    assert.equal(info.wifi_partition_offset, target.wifiOffset);
    assert.equal(info.chip_family, "ESP32-S3");
    assert.equal(info.wifi_partition_size, 16384);

    const builds = manifest.builds.filter(
      (build) => build.chipFamily === "ESP32-S3",
    );
    assert.equal(builds.length, 1);
    const build = builds[0];
    assert.strictEqual(build.parts.length, 4);
    assert.deepEqual(
      build.parts.map((part) => part.offset),
      [0, 32768, 57344, 65536],
    );
    for (const part of build.parts) {
      assert.ok(part.path.startsWith(target.fwDir));
      assert.ok(existsSync(join(webflashRoot, part.path)));
    }
    for (const part of info.parts) {
      assert.ok(part.path.startsWith(target.fwDir));
      assert.ok(existsSync(join(webflashRoot, part.path)));
    }
    assert.ok(info.firmware_size < target.flashBytes);
  }
});

test("page exposes the target selector and flash-layout field", () => {
  const html = readFileSync(join(webflashRoot, "index.html"), "utf8");
  assert.match(html, /id="target"/);
  assert.match(html, /id="flash-layout"/);
  assert.match(html, /id="chip-family"/);
  assert.match(html, /not auto-detected/);
  assert.match(html, /app\.mjs/);
});
