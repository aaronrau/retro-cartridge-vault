import { isPasscodeConfigured, MIN_PASSCODE_LENGTH } from "../lib/auth.mjs";
import { getOrigin, sendJson } from "../lib/http.mjs";
import { getStorageMode, loadCatalog } from "../lib/store.mjs";

export default async function handler(req, res) {
  if (req.method !== "GET") return sendJson(res, 405, { error: "Method not allowed" });
  const cat = await loadCatalog();
  const storageMode = getStorageMode();
  const passcodeReady = isPasscodeConfigured();
  return sendJson(res, 200, {
    ok: true,
    server_url: getOrigin(req),
    storage_mode: storageMode,
    upload_enabled: storageMode !== "readonly-seed" && passcodeReady,
    passcode_configured: passcodeReady,
    min_passcode_length: MIN_PASSCODE_LENGTH,
    library_version: cat.library_version || "1.0.0",
    games: cat.games.length,
    games_available: cat.games.filter((g) => Boolean(g.blob_url)).length,
    files: cat.files.length,
  });
}
