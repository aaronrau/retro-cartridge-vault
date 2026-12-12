import { sanitizeFilename, sha256Hex } from "../lib/esp.mjs";
import { sendJson } from "../lib/http.mjs";
import { loadCatalog, readBinary } from "../lib/store.mjs";

const MAX_PROXY_BYTES = 3_800_000;
const BLOCKED_ACTIVE_MIMES = [
  "text/html",
  "application/xhtml+xml",
  "image/svg+xml",
  "text/javascript",
  "application/javascript",
  "application/x-javascript",
];

function safeDownloadMime(raw) {
  const ct = String(raw || "application/octet-stream").split(";")[0].trim().toLowerCase();
  if (!ct || BLOCKED_ACTIVE_MIMES.includes(ct) || !/^[a-z0-9.+-]+\/[a-z0-9.+-]+$/.test(ct)) {
    return "application/octet-stream";
  }
  return ct;
}

function getQueryParams(req) {
  const url = new URL(req.url, "http://localhost");
  return {
    kind: req.query?.kind || url.searchParams.get("kind") || "file",
    id: req.query?.id || url.searchParams.get("id") || "",
  };
}

export default async function handler(req, res) {
  if (req.method !== "GET" && req.method !== "HEAD") {
    return sendJson(res, 405, { error: "Method not allowed" });
  }
  const { kind, id } = getQueryParams(req);
  if (!id) return sendJson(res, 400, { error: "Missing download id" });

  const cat = await loadCatalog();

  if (kind === "game") {
    if (id === "library") {
      if (!cat.library_blob_url) return sendJson(res, 404, { error: "Library firmware not uploaded yet" });
      const buf = await readBinary({ blob_url: cat.library_blob_url, pathname: cat.library_pathname });
      if (!buf) return sendJson(res, 404, { error: "Library binary not found in storage" });
      const liveSha = sha256Hex(buf);
      const fname = sanitizeFilename(cat.library_filename, `library-${cat.library_version || "1.0.0"}.bin`);
      res.statusCode = 200;
      res.setHeader("Content-Type", "application/octet-stream");
      res.setHeader("X-Content-Type-Options", "nosniff");
      res.setHeader("Content-Length", String(buf.length));
      res.setHeader("Cache-Control", "no-store");
      res.setHeader("Content-Disposition", `attachment; filename="${fname}"`);
      res.setHeader("X-Cart-Id", "library");
      res.setHeader("X-Cart-Version", String(cat.library_version || "1.0.0"));
      res.setHeader("X-Cart-Sha256", liveSha);
      return res.end(req.method === "HEAD" ? undefined : buf);
    }

    const g = cat.games.find((x) => x.id === id);
    if (!g || !g.blob_url) {
      return sendJson(res, 404, { error: `Game binary not available for '${id}'` });
    }
    const buf = await readBinary(g);
    if (!buf) return sendJson(res, 404, { error: `Stored binary missing for '${id}'` });
    const liveSha = sha256Hex(buf);
    const fname = sanitizeFilename(g.filename, `${g.id}-${g.version || "latest"}.bin`);
    res.statusCode = 200;
    res.setHeader("Content-Type", "application/octet-stream");
    res.setHeader("X-Content-Type-Options", "nosniff");
    res.setHeader("Content-Length", String(buf.length));
    res.setHeader("Cache-Control", "no-store");
    res.setHeader("Content-Disposition", `attachment; filename="${fname}"`);
    res.setHeader("X-Cart-Id", g.id);
    res.setHeader("X-Cart-Version", String(g.version || ""));
    res.setHeader("X-Cart-Sha256", liveSha);
    return res.end(req.method === "HEAD" ? undefined : buf);
  }

  const f = cat.files.find((x) => x.id === id);
  if (!f || !f.blob_url) {
    return sendJson(res, 404, { error: `Download not found for '${id}'` });
  }

  // Redirect large Vercel Blob files directly to Blob CDN download URL (avoids 4.5 MB serverless response limit)
  if (/^https?:\/\//.test(f.blob_url) && Number(f.size || 0) > MAX_PROXY_BYTES) {
    res.statusCode = 302;
    res.setHeader("Location", f.download_url || f.blob_url);
    res.setHeader("Cache-Control", "no-store");
    return res.end();
  }

  const buf = await readBinary(f);
  if (!buf) return sendJson(res, 404, { error: `Stored file missing for '${id}'` });
  const liveSha = sha256Hex(buf);
  const fname = sanitizeFilename(f.filename, `${f.id}.bin`);
  res.statusCode = 200;
  res.setHeader("Content-Type", safeDownloadMime(f.content_type));
  res.setHeader("X-Content-Type-Options", "nosniff");
  res.setHeader("Content-Length", String(buf.length));
  res.setHeader("Cache-Control", "no-store");
  res.setHeader("Content-Disposition", `attachment; filename="${fname}"`);
  res.setHeader("X-File-Id", f.id);
  res.setHeader("X-File-Sha256", liveSha);
  return res.end(req.method === "HEAD" ? undefined : buf);
}
