import { sendJson } from "../lib/http.mjs";
import { loadCatalog } from "../lib/store.mjs";

export default async function handler(req, res) {
  if (req.method !== "GET") return sendJson(res, 405, { error: "Method not allowed" });
  const cat = await loadCatalog();
  const outGames = cat.games
    .filter((g) => Boolean(g.blob_url))
    .map((g) => {
      const item = {
        id: g.id,
        name: String(g.name || g.id).toUpperCase().slice(0, 22),
        genre: String(g.genre || "RETRO GAME").toUpperCase().slice(0, 18),
        ver: String(g.version || "1.0.0"),
        size: Number(g.size || 0),
        sha256: String(g.sha256 || ""),
        bin: `/api/games/${encodeURIComponent(g.id)}.bin`,
        notes: (g.device_notes || []).slice(0, 5).map((n) => String(n).toUpperCase().slice(0, 22)),
      };
      if (g.shell !== undefined && g.shell !== null) item.shell = Number(g.shell);
      if (g.icon !== undefined && g.icon !== null) item.icon = Number(g.icon);
      if (Array.isArray(g.icon16) && g.icon16.length === 16) {
        const flat = g.icon16.map((r) => String(r)).join("");
        if (flat.length === 256) item.icon16 = flat;
      } else if (typeof g.icon16 === "string" && g.icon16.length === 256) {
        item.icon16 = g.icon16;
      }
      return item;
    });

  return sendJson(res, 200, {
    lib_ver: cat.library_version || "1.0.0",
    lib_size: Number(cat.library_size || 0),
    lib_sha256: String(cat.library_sha256 || ""),
    lib_bin: cat.library_blob_url ? "/api/games/library.bin" : "",
    server_ts: Math.floor(Date.now() / 1000),
    games: outGames,
  });
}
