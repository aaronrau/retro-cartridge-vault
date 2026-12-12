import { verifyPasscode } from "../lib/auth.mjs";
import { deleteVaultItem } from "../lib/catalog-ops.mjs";
import { readJsonBody, sendJson } from "../lib/http.mjs";

export default async function handler(req, res) {
  if (req.method !== "DELETE") return sendJson(res, 405, { error: "Method not allowed" });
  const auth = await verifyPasscode(req);
  if (!auth.ok) return sendJson(res, auth.status, { error: auth.error });

  let body;
  try {
    body = await readJsonBody(req);
  } catch {
    return sendJson(res, 400, { error: "Invalid JSON body" });
  }

  const kind = String(body.kind || "file");
  const id = String(body.id || "");
  if (!id) return sendJson(res, 400, { error: "Missing item id" });

  try {
    const out = await deleteVaultItem({ kind, id });
    if (!out.found) return sendJson(res, 404, { error: `Item '${id}' not found` });
    return sendJson(res, 200, { ok: true, id, kind });
  } catch {
    return sendJson(res, 500, { error: "Delete failed" });
  }
}
