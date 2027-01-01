// Shared target metadata for the browser flasher and its Node tests.
// ESP Web Tools selects by chip family, not by flash size, so the user chooses
// the module layout explicitly on the page.

export const TARGETS = [
  {
    id: "16mb",
    label: "16 MB",
    board: "N16R8 or other 16 MB ESP32-S3",
    manifest: "manifest.json",
    buildInfo: "build-info.json",
    fwDir: "fw/",
    flashBytes: 16 * 1024 * 1024,
    wifiOffset: 0xfd0000,
  },
  {
    id: "8mb",
    label: "8 MB",
    board: "N8R2 or other 8 MB ESP32-S3",
    manifest: "manifest-8mb.json",
    buildInfo: "build-info-8mb.json",
    fwDir: "fw-8mb/",
    flashBytes: 8 * 1024 * 1024,
    wifiOffset: 0x790000,
  },
  {
    id: "4mb",
    label: "4 MB",
    board: "N4R2 or other 4 MB ESP32-S3",
    manifest: "manifest-4mb.json",
    buildInfo: "build-info-4mb.json",
    fwDir: "fw-4mb/",
    flashBytes: 4 * 1024 * 1024,
    wifiOffset: 0x390000,
  },
];

export const DEFAULT_TARGET_ID = "16mb";

export function findTarget(id) {
  return TARGETS.find((target) => target.id === id) ?? TARGETS[0];
}
