import { verifyPasscode } from "../lib/auth.mjs";
import { sendJson } from "../lib/http.mjs";
import { getStorageMode } from "../lib/store.mjs";

export default async function handler(req, res) {
  if (req.method !== "POST") return sendJson(res, 405, { error: "Method not allowed" });
  const check = await verifyPasscode(req);
  if (!check.ok) return sendJson(res, check.status, { ok: false, error: check.error });
  const storageMode = getStorageMode();
  return sendJson(res, 200, {
    ok: true,
    storage_mode: storageMode,
    can_write: storageMode !== "readonly-seed",
  });
}
