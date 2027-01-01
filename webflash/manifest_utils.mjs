// Pure manifest helpers shared by the flasher page and its Node tests.

export const WIFI_PART_PATH = "fw/generated-wifi.bin";

// Returns a copy of the manifest with one ESP32-S3 Wi-Fi config part added.
// A null part means the credentials are intentionally omitted, so the board
// keeps whatever is already in its wifi partition.
export function addWifiPart(manifest, part) {
  if (!part) return manifest;
  if (!part.path || !Number.isInteger(part.offset) || part.offset < 0) {
    throw new TypeError("invalid Wi-Fi manifest part");
  }
  const copy = structuredClone(manifest);
  if (!Array.isArray(copy.builds)) throw new Error("manifest has no builds");
  const build = copy.builds.find((b) => b.chipFamily === "ESP32-S3");
  if (!build || !Array.isArray(build.parts)) {
    throw new Error("manifest has no ESP32-S3 build");
  }
  build.parts = build.parts
    .filter((p) => p.path !== part.path)
    .concat([{ path: part.path, offset: part.offset }])
    .sort((a, b) => a.offset - b.offset);
  return copy;
}
