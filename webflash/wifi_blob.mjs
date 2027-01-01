// Browser-side builder for the Wi-Fi config blob stored in the dedicated
// "wifi" partition. Pure ES module with no DOM dependencies.

export const WIFI_BLOB_SIZE = 112;
export const WIFI_PARTITION_SIZE = 0x4000;
export const WIFI_MAX_SSID_BYTES = 32;
export const WIFI_MAX_PASS_BYTES = 63;

const MAGIC = [0x53, 0x56, 0x57, 0x31]; // "SVW1"
const VERSION = 1;

function writeU16(out, offset, value) {
  out[offset] = value & 0xff;
  out[offset + 1] = (value >>> 8) & 0xff;
}

function writeU32(out, offset, value) {
  out[offset] = value & 0xff;
  out[offset + 1] = (value >>> 8) & 0xff;
  out[offset + 2] = (value >>> 16) & 0xff;
  out[offset + 3] = (value >>> 24) & 0xff;
}

export function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) {
      crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
    }
  }
  return (crc ^ 0xffffffff) >>> 0;
}

// Returns null for a valid WPA2/WPA3 SSID/password pair, otherwise an error code.
export function validateWifi(ssid, pass) {
  if (typeof ssid !== "string" || typeof pass !== "string") return "fields";
  if (ssid.includes("\0") || pass.includes("\0")) return "nul";
  const ssidBytes = new TextEncoder().encode(ssid);
  const passBytes = new TextEncoder().encode(pass);
  if (ssidBytes.length === 0) return "ssid_missing";
  if (ssidBytes.length > WIFI_MAX_SSID_BYTES) return "ssid_long";
  if (passBytes.length === 0) return "pass_missing";
  if (passBytes.length < 8 || passBytes.length > WIFI_MAX_PASS_BYTES) {
    return "pass_length";
  }
  return null;
}

export function buildWifiBlob(ssid, pass, partitionSize = WIFI_PARTITION_SIZE) {
  const error = validateWifi(ssid, pass);
  if (error) throw new RangeError(error);
  if (!Number.isInteger(partitionSize) || partitionSize < WIFI_BLOB_SIZE) {
    throw new RangeError("invalid partition size");
  }
  const ssidBytes = new TextEncoder().encode(ssid);
  const passBytes = new TextEncoder().encode(pass);
  const out = new Uint8Array(partitionSize).fill(0xff);
  out.fill(0, 0, WIFI_BLOB_SIZE);
  out.set(MAGIC, 0);
  writeU16(out, 4, VERSION);
  out[6] = ssidBytes.length;
  out[7] = passBytes.length;
  out.set(ssidBytes, 8);
  out.set(passBytes, 41);
  writeU32(out, 108, crc32(out.subarray(0, 108)));
  return out;
}
