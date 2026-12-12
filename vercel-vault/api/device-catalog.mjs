import { sendJson } from "../lib/http.mjs";
import { loadCatalog } from "../lib/store.mjs";

export default async function handler(req, res) {
  if (req.method !== "GET") return sendJson(res, 405, { error: "Method not allowed" });
  const cat = await loadCatalog();
  const outGames = cat.games
    .filter((g) => Boolean(g.blob_url))
    .map((g) => ({
      id: g.id,
      name: String(g.name || g.id).toUpperCase().slice(0, 22),
      genre: String(g.genre || "RETRO GAME").toUpperCase().slice(0, 18),
      ver: String(g.version || "1.0.0"),
      size: Number(g.size || 0),
      sha256: String(g.sha256 || ""),
      shell: Number(g.shell || 0),
      icon: Number(g.icon || 0),
      bin: `/api/games/${encodeURIComponent(g.id)}.bin`,
      notes: (g.device_notes || []).slice(0, 5).map((n) => String(n).toUpperCase().slice(0, 22)),
    }));

  return sendJson(res, 200, {
    lib_ver: cat.library_version || "1.0.0",
    server_ts: Math.floor(Date.now() / 1000),
    games: outGames,
  });
}
