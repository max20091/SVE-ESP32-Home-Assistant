// Build the local OTA page URL from the board hostname or IP typed on the
// GitHub Pages launcher. The launcher cannot upload to the board itself, so
// the link only opens the bridge's own same-origin OTA page.

export const DEFAULT_OTA_HOST = "sve-s3.local";

export function otaPageUrl(input) {
  const text = String(input ?? "").trim();
  const raw = text || DEFAULT_OTA_HOST;
  if (/\s/.test(raw)) return null;

  let url;
  try {
    url = new URL(raw.includes("://") ? raw : `http://${raw}`);
  } catch {
    return null;
  }
  if (url.protocol !== "http:" && url.protocol !== "https:") return null;
  if (!url.hostname || url.username || url.password) return null;
  // The bridge serves the OTA page over plain local HTTP. Normalize https
  // input to the URL that actually exists on the board.
  return `http://${url.host}/ota`;
}
