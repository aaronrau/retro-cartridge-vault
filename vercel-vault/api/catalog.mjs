import { isPasscodeConfigured, MIN_PASSCODE_LENGTH } from "../lib/auth.mjs";
import { getOrigin, sendJson } from "../lib/http.mjs";
import { getStorageMode, loadCatalog } from "../lib/store.mjs";

export default async function handler(req, res) {
  if (req.method !== "GET") return sendJson(res, 405, { error: "Method not allowed" });
  const cat = await loadCatalog();
  const origin = getOrigin(req);
  const storageMode = getStorageMode();
  const passcodeReady = isPasscodeConfigured();

  const games = cat.games.map((g) => {
    const { blob_url, download_url, pathname, ...pub } = g;
    return {
      ...pub,
      available: Boolean(blob_url),
      bin_url: `/api/games/${encodeURIComponent(g.id)}.bin`,
    };
  });

  const files = cat.files.map((f) => {
    const { blob_url, download_url, pathname, ...pub } = f;
    return {
      ...pub,
      available: Boolean(blob_url),
      download_url: `/api/download/${encodeURIComponent(f.id)}`,
    };
  });

  return sendJson(res, 200, {
    library_version: cat.library_version || "1.0.0",
    library_size: cat.library_size || 0,
    library_sha256: cat.library_sha256 || "",
    library_available: Boolean(cat.library_blob_url),
    library_bin_url: "/api/games/library.bin",
    server_url: origin,
    storage_mode: storageMode,
    upload_enabled: storageMode !== "readonly-seed" && passcodeReady,
    passcode_configured: passcodeReady,
    min_passcode_length: MIN_PASSCODE_LENGTH,
    games,
    files,
  });
}
