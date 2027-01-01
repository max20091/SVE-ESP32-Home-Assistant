// Page controller for the SVE Headless Bridge USB flasher.
//
// The page prepares the Wi-Fi blob locally and intercepts the selected target's
// manifest resource: manifest.json gains one part at the target-specific wifi
// partition when credentials are supplied, and that part is served from memory.
// No credentials leave the browser.

import { WIFI_BLOB_SIZE, buildWifiBlob, validateWifi } from "./wifi_blob.mjs";
import { WIFI_PART_PATH, addWifiPart } from "./manifest_utils.mjs";
import { otaPageUrl } from "./ota_url.mjs";
import { DEFAULT_TARGET_ID, TARGETS, findTarget } from "./targets.mjs";

const ESP_WEB_TOOLS_VERSION = "10.5.2";
const ESP_WEB_TOOLS_URL =
  `https://cdn.jsdelivr.net/npm/esp-web-tools@${ESP_WEB_TOOLS_VERSION}/dist/web/install-button.js`;

const pageBase = new URL("./", document.baseURI);
const wifiUrl = new URL(WIFI_PART_PATH, pageBase);
const nativeFetch = window.fetch.bind(window);
const initialTarget = findTarget(DEFAULT_TARGET_ID);

const $ = (id) => document.getElementById(id);
const el = {
  fields: $("wifi-fields"),
  keepNote: $("keep-note"),
  ssid: $("ssid"),
  pass: $("pass"),
  showPass: $("show-pass"),
  error: $("wifi-error"),
  notice: $("notice"),
  installButton: $("install-btn"),
  installer: $("installer"),
  target: $("target"),
  fwVersion: $("fw-version"),
  fwBuild: $("fw-build"),
  chipFamily: $("chip-family"),
  fwSize: $("fw-size"),
  wifiOffset: $("wifi-offset"),
  flashLayout: $("flash-layout"),
  otaHost: $("ota-host"),
  otaLink: $("ota-link"),
  otaError: $("ota-error"),
};

const state = {
  target: initialTarget,
  manifestUrl: new URL(initialTarget.manifest, pageBase),
  requestId: 0,
  infoReady: false,
  cdnReady: false,
  buildInfo: null,
  manifest: null,
  currentBlob: null,
  installBlob: null,
  targetNotice: "",
};

const ERROR_TEXT = {
  fields: "Enter a network name and password, or choose Keep existing Wi-Fi.",
  nul: "The network name or password contains an unsupported control character.",
  ssid_missing: "Enter the Wi-Fi network name.",
  ssid_long: "The network name is too long (32 bytes maximum).",
  pass_missing: "Enter the Wi-Fi password.",
  pass_length: "WPA2/WPA3 passwords must be 8 to 63 bytes long.",
};

function sameFile(url, expected) {
  return url.origin === expected.origin && url.pathname === expected.pathname;
}

function requestUrl(input) {
  if (typeof input === "string" || input instanceof URL) {
    return new URL(input, document.baseURI);
  }
  if (input instanceof Request) return new URL(input.url, document.baseURI);
  return new URL(String(input), document.baseURI);
}

// ESP Web Tools uses global fetch for the selected manifest and every part.
// Serving the Wi-Fi part from memory keeps credentials out of network requests.
window.fetch = async (input, init) => {
  const url = requestUrl(input);
  if (sameFile(url, state.manifestUrl)) {
    const response = await nativeFetch(input, init);
    if (!response.ok) return response;
    let manifest;
    try {
      manifest = await response.json();
    } catch {
      return new Response("invalid manifest", { status: 502 });
    }
    if (state.installBlob && state.buildInfo) {
      manifest = addWifiPart(manifest, {
        path: WIFI_PART_PATH,
        offset: state.buildInfo.wifi_partition_offset,
      });
    }
    return new Response(JSON.stringify(manifest), {
      status: 200,
      headers: { "Content-Type": "application/json" },
    });
  }
  if (sameFile(url, wifiUrl)) {
    if (!state.installBlob) {
      return new Response("Wi-Fi configuration was not requested", { status: 404 });
    }
    return new Response(state.installBlob, {
      status: 200,
      headers: { "Content-Type": "application/octet-stream" },
    });
  }
  return nativeFetch(input, init);
};

function currentMode() {
  const selected = document.querySelector('input[name="wifi-mode"]:checked');
  return selected ? selected.value : "wifi";
}

function formatBytes(value) {
  if (!Number.isFinite(value)) return "unknown";
  return `${value.toLocaleString("en-US")} bytes`;
}

function setNotice(message, kind = "") {
  el.notice.hidden = !message;
  el.notice.textContent = message || "";
  el.notice.className = kind ? `notice ${kind}` : "notice";
}

function setError(message) {
  el.error.textContent = message || "";
}

function syncForm() {
  const mode = currentMode();
  const isWifi = mode === "wifi";
  el.fields.hidden = !isWifi;
  el.keepNote.hidden = isWifi;
  state.installBlob = null;
  state.currentBlob = null;

  let error = null;
  if (isWifi) {
    error = validateWifi(el.ssid.value, el.pass.value);
    if (!error && state.infoReady) {
      try {
        state.currentBlob = buildWifiBlob(
          el.ssid.value,
          el.pass.value,
          state.buildInfo.wifi_partition_size,
        );
      } catch {
        error = "fields";
      }
    }
  }

  setError(error ? ERROR_TEXT[error] || "Check the Wi-Fi details." : "");
  const canInstall =
    state.infoReady &&
    state.cdnReady &&
    (mode === "keep" || state.currentBlob !== null);
  el.installButton.disabled = !canInstall;
  el.installButton.textContent = state.cdnReady ? "Install firmware" : "Loading installer…";
}

function syncOtaLink() {
  if (!el.otaHost || !el.otaLink) return;
  const url = otaPageUrl(el.otaHost.value);
  if (url) {
    el.otaLink.setAttribute("href", url);
    el.otaLink.removeAttribute("aria-disabled");
    el.otaLink.removeAttribute("tabindex");
    el.otaHost.removeAttribute("aria-invalid");
    if (el.otaError) el.otaError.textContent = "";
    return;
  }
  el.otaLink.removeAttribute("href");
  el.otaLink.setAttribute("aria-disabled", "true");
  el.otaLink.setAttribute("tabindex", "-1");
  el.otaHost.setAttribute("aria-invalid", "true");
  if (el.otaError) {
    el.otaError.textContent =
      "Use a local hostname or IP address (for example sve-s3.local), without spaces.";
  }
}

function validateBuild(manifest, info, target) {
  if (info.target !== target.id) {
    throw new Error("build-info target mismatch");
  }
  if (info.flash_size_bytes !== target.flashBytes) {
    throw new Error("build-info flash size mismatch");
  }
  if (info.wifi_partition_offset !== target.wifiOffset) {
    throw new Error("Wi-Fi partition offset mismatch");
  }
  if (info.wifi_blob_version !== 1) {
    throw new Error("unsupported Wi-Fi configuration format");
  }
  if (
    !Number.isInteger(info.wifi_partition_size) ||
    info.wifi_partition_size < WIFI_BLOB_SIZE
  ) {
    throw new Error("invalid Wi-Fi partition metadata");
  }
  const build = Array.isArray(manifest.builds)
    ? manifest.builds.find((item) => item.chipFamily === "ESP32-S3")
    : null;
  if (!build || !Array.isArray(build.parts) || build.parts.length === 0) {
    throw new Error("no ESP32-S3 build in manifest");
  }
  for (const part of build.parts) {
    if (typeof part.path !== "string" || !part.path.startsWith(target.fwDir)) {
      throw new Error("manifest part is outside the selected target");
    }
  }
}

function populateTargets() {
  for (const target of TARGETS) {
    const option = document.createElement("option");
    option.value = target.id;
    option.textContent = `${target.label} — ${target.board}`;
    el.target.append(option);
  }
  el.target.value = DEFAULT_TARGET_ID;
}

function targetJson(name) {
  return nativeFetch(new URL(name, pageBase), { cache: "no-store" }).then((response) => {
    if (!response.ok) throw new Error(`${name} returned ${response.status}`);
    return response.json();
  });
}

async function loadTarget(target) {
  const requestId = ++state.requestId;
  if (state.targetNotice && el.notice.textContent === state.targetNotice) {
    setNotice("");
  }
  state.targetNotice = "";
  state.target = target;
  state.manifestUrl = new URL(target.manifest, pageBase);
  state.infoReady = false;
  state.buildInfo = null;
  state.manifest = null;
  state.currentBlob = null;
  state.installBlob = null;
  el.installer.manifest = target.manifest;
  el.installer.setAttribute("manifest", target.manifest);
  el.fwVersion.textContent = "Loading…";
  el.fwBuild.textContent = "Loading…";
  el.chipFamily.textContent = "Loading…";
  el.fwSize.textContent = "Loading…";
  el.wifiOffset.textContent = "Loading…";
  el.flashLayout.textContent = target.label;
  syncForm();

  try {
    const [manifest, info] = await Promise.all([
      targetJson(target.manifest),
      targetJson(target.buildInfo),
    ]);
    if (requestId !== state.requestId) return;
    validateBuild(manifest, info, target);
    state.manifest = manifest;
    state.buildInfo = info;
    state.infoReady = true;
    el.fwVersion.textContent = info.firmware_version;
    el.fwBuild.textContent = info.build_stamp;
    el.chipFamily.textContent = info.chip_family;
    el.fwSize.textContent = formatBytes(info.firmware_size);
    el.wifiOffset.textContent = `0x${info.wifi_partition_offset.toString(16).toUpperCase()}`;
    el.flashLayout.textContent = target.label;
  } catch {
    if (requestId !== state.requestId) return;
    state.infoReady = false;
    state.buildInfo = null;
    state.targetNotice =
      `Could not load the ${target.label} firmware package. Check the connection and reload.`;
    setNotice(state.targetNotice, "error");
    el.fwVersion.textContent = "Unavailable";
    el.fwBuild.textContent = "Unavailable";
    el.chipFamily.textContent = "Unavailable";
    el.fwSize.textContent = "Unavailable";
    el.wifiOffset.textContent = "Unavailable";
  }
  syncForm();
}

if (el.otaHost) el.otaHost.addEventListener("input", syncOtaLink);
syncOtaLink();

el.ssid.addEventListener("input", syncForm);
el.pass.addEventListener("input", syncForm);
for (const radio of document.querySelectorAll('input[name="wifi-mode"]')) {
  radio.addEventListener("change", syncForm);
}
el.target.addEventListener("change", () => {
  void loadTarget(findTarget(el.target.value));
});
el.showPass.addEventListener("click", () => {
  const visible = el.pass.type === "text";
  el.pass.type = visible ? "password" : "text";
  el.showPass.textContent = visible ? "Show" : "Hide";
  el.showPass.setAttribute("aria-pressed", String(!visible));
});

// Capture the credentials that were on screen when the install button was
// pressed. The dialog cannot be edited, so the Wi-Fi part stays consistent.
el.installButton.addEventListener("click", () => {
  state.installBlob = state.currentBlob;
}, true);

async function main() {
  populateTargets();
  await loadTarget(findTarget(el.target.value));

  if (!window.isSecureContext) {
    setNotice(
      "USB flashing needs HTTPS or localhost. Open this page through a secure server.",
      "error",
    );
  }

  try {
    await import(ESP_WEB_TOOLS_URL);
    state.cdnReady = true;
  } catch {
    setNotice(
      "The flashing engine could not load. Check the connection to the CDN and reload.",
      "error",
    );
  }
  syncForm();
}

main();
