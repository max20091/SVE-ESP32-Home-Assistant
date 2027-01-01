import test from "node:test";
import assert from "node:assert/strict";

import { DEFAULT_OTA_HOST, otaPageUrl } from "../ota_url.mjs";

test("empty input falls back to the default board hostname", () => {
  assert.equal(DEFAULT_OTA_HOST, "sve-s3.local");
  assert.equal(otaPageUrl(""), "http://sve-s3.local/ota");
  assert.equal(otaPageUrl("   "), "http://sve-s3.local/ota");
  assert.equal(otaPageUrl(null), "http://sve-s3.local/ota");
});

test("hostnames, IP addresses and ports build the local OTA URL", () => {
  assert.equal(otaPageUrl("sve-s3.local"), "http://sve-s3.local/ota");
  assert.equal(otaPageUrl(" 192.168.1.172 "), "http://192.168.1.172/ota");
  assert.equal(otaPageUrl("sve-s3.local:8080"), "http://sve-s3.local:8080/ota");
  assert.equal(otaPageUrl("SVE-S3.LOCAL"), "http://sve-s3.local/ota");
});

test("scheme, path, query and hash are stripped", () => {
  assert.equal(otaPageUrl("http://sve-s3.local/"), "http://sve-s3.local/ota");
  assert.equal(otaPageUrl("https://sve-s3.local/ota?x=1#top"), "http://sve-s3.local/ota");
  assert.equal(otaPageUrl("sve-s3.local/old/path"), "http://sve-s3.local/ota");
  assert.equal(otaPageUrl("http://192.168.1.172:8080/ota"), "http://192.168.1.172:8080/ota");
});

test("unsafe or malformed input is rejected", () => {
  for (const input of [
    "sve s3.local",
    "sve-s3.local/path with space",
    "ftp://sve-s3.local",
    "http://",
    "http://user:pass@sve-s3.local",
  ]) {
    assert.equal(otaPageUrl(input), null, input);
  }
});
