import { sendJson } from "../lib/http.mjs";
import { loadCatalog } from "../lib/store.mjs";

export default async function handler(req, res) {
  if (req.method !== "GET") return sendJson(res, 405, { error: "Method not allowed" });
  const cat = await loadCatalog();
  const feed = [];

  for (const g of cat.games) {
    for (const h of g.history || []) {
      feed.push({
        kind: "game",
        game_id: g.id,
        game_name: g.name,
        shell_hex: g.shell_hex || "#e83e44",
        version: h.version,
        is_latest: h.version === g.version,
        date: h.date || g.updated_at || "",
        title: h.title || `Update v${h.version}`,
        changes: h.changes || [],
      });
    }
  }

  for (const f of cat.files) {
    feed.push({
      kind: "file",
      game_id: f.id,
      game_name: f.title,
      shell_hex: "#40e0ec",
      version: f.version || "1.0.0",
      is_latest: true,
      date: f.date || (f.uploaded_at || "").slice(0, 10),
      title: `${f.category || "FILE"} · ${f.filename}`,
      changes: [f.description || `Uploaded ${f.filename}`],
    });
  }

  feed.sort((a, b) => {
    const dc = String(b.date || "").localeCompare(String(a.date || ""));
    if (dc !== 0) return dc;
    return Number(b.is_latest) - Number(a.is_latest);
  });

  return sendJson(res, 200, { updates: feed });
}
