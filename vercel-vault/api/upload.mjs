import { verifyPasscode } from "../lib/auth.mjs";
import { commitFileUpload, commitGameUpload, commitLibraryUpload } from "../lib/catalog-ops.mjs";
import { parseEspAppDesc, sanitizeFilename, sanitizeSlug, sha256Hex } from "../lib/esp.mjs";
import { readRawBody, sendJson } from "../lib/http.mjs";
import { getStorageMode, storeBinary } from "../lib/store.mjs";

const MAX_ESP_APP_BYTES = 0x180000; /* 1.5 MB unified ota_0/ota_1/factory partition limit */

export const config = {
  api: { bodyParser: false },
};

function decodeMetaHeader(req) {
  const raw = req.headers["x-upload-meta"];
  if (!raw) return {};
  const str = Array.isArray(raw) ? raw[0] : String(raw);
  try {
    return JSON.parse(Buffer.from(str, "base64").toString("utf8"));
  } catch {
    throw new Error("Invalid X-Upload-Meta header");
  }
}

export default async function handler(req, res) {
  if (req.method !== "POST") return sendJson(res, 405, { error: "Method not allowed" });

  const auth = await verifyPasscode(req);
  if (!auth.ok) return sendJson(res, auth.status, { error: auth.error });

  if (getStorageMode() === "readonly-seed") {
    return sendJson(res, 503, {
      error: "Vercel Blob storage is not connected yet. Attach a Blob Store (BLOB_READ_WRITE_TOKEN) in Vercel Project Settings -> Storage.",
    });
  }

  let meta;
  let buf;
  try {
    meta = decodeMetaHeader(req);
    buf = await readRawBody(req, 4_200_000);
  } catch (err) {
    return sendJson(res, 400, { error: err.message || "Invalid upload body" });
  }

  if (!buf || buf.length === 0) {
    return sendJson(res, 400, { error: "Uploaded file is empty" });
  }

  const kind = String(meta.kind || "file").toLowerCase();
  const sha = sha256Hex(buf);

  try {
    if (kind === "game") {
      if (buf.length > MAX_ESP_APP_BYTES) {
        return sendJson(res, 400, { error: "Firmware image exceeds 1.5 MB ESP32-S3 OTA partition limit." });
      }
      const desc = parseEspAppDesc(buf);
      if (!desc) {
        return sendJson(res, 400, {
          error: "Not a valid ESP32-S3 app .bin image (missing 0xE9 / esp_app_desc header). Use 'Shared File' mode for non-firmware uploads.",
        });
      }
      const gameId = sanitizeSlug(meta.id || desc.project || meta.name, "cartridge");
      if (gameId === "library") {
        return sendJson(res, 400, { error: "Use 'Library OS' upload mode to publish library.bin." });
      }
      const version = String(meta.version || desc.version || "1.0.0").trim();
      const pathname = `vault/games/${gameId}/${sanitizeSlug(version, "latest")}/${sha.slice(0, 8)}-${gameId}.bin`;
      const stored = await storeBinary(pathname, buf, "application/octet-stream");
      const item = await commitGameUpload({
        id: gameId,
        name: meta.name || "",
        genre: meta.genre || "",
        players: meta.players || "",
        tagline: meta.tagline || "",
        version,
        deviceNote: meta.deviceNote || "",
        webNote: meta.webNote || "",
        deviceNotes: Array.isArray(meta.deviceNotes) ? meta.deviceNotes : undefined,
        whatsNew: Array.isArray(meta.whatsNew) ? meta.whatsNew : undefined,
        shell: meta.shell !== undefined ? Number(meta.shell) : undefined,
        icon: meta.icon !== undefined ? Number(meta.icon) : undefined,
        icon16: meta.icon16,
        size: buf.length,
        sha256: sha,
        blobUrl: stored.url,
        downloadUrl: stored.downloadUrl,
        pathname: stored.pathname,
        filename: `${gameId}-${version}.bin`,
      });
      const { blob_url, pathname: _p, ...pubItem } = item;
      return sendJson(res, 200, {
        ok: true,
        kind: "game",
        esp_app_desc: desc,
        sha256: sha,
        size: buf.length,
        download_url: `/api/games/${encodeURIComponent(item.id)}.bin`,
        item: { ...pubItem, download_url: `/api/games/${encodeURIComponent(item.id)}.bin` },
      });
    }

    if (kind === "library") {
      if (buf.length > MAX_ESP_APP_BYTES) {
        return sendJson(res, 400, { error: "Library OS image exceeds 1.5 MB factory partition limit." });
      }
      const desc = parseEspAppDesc(buf);
      if (!desc) {
        return sendJson(res, 400, { error: "Not a valid ESP32-S3 Library OS .bin image." });
      }
      const version = String(meta.version || desc.version || "1.0.0").trim();
      const pathname = `vault/library/${sanitizeSlug(version, "latest")}/${sha.slice(0, 8)}-library.bin`;
      const stored = await storeBinary(pathname, buf, "application/octet-stream");
      const item = await commitLibraryUpload({
        version,
        size: buf.length,
        sha256: sha,
        blobUrl: stored.url,
        downloadUrl: stored.downloadUrl,
        pathname: stored.pathname,
        filename: `library-${version}.bin`,
      });
      return sendJson(res, 200, {
        ok: true,
        kind: "library",
        sha256: sha,
        size: buf.length,
        download_url: "/api/games/library.bin",
        item,
      });
    }

    // General downloadable content (any file type)
    const filename = sanitizeFilename(meta.filename || "download.bin");
    const slug = sanitizeSlug(meta.id || meta.title || filename.replace(/\.[^.]+$/, ""), "file");
    const contentType = String(meta.contentType || "application/octet-stream").slice(0, 96);
    const pathname = `vault/files/${slug}/${sha.slice(0, 8)}-${filename}`;
    const stored = await storeBinary(pathname, buf, contentType);
    const item = await commitFileUpload({
      id: slug,
      title: meta.title || filename,
      category: meta.category || "DOWNLOAD",
      version: meta.version || "1.0.0",
      description: meta.description || "",
      filename,
      contentType,
      size: buf.length,
      sha256: sha,
      blobUrl: stored.url,
      downloadUrl: stored.downloadUrl,
      pathname: stored.pathname,
    });
    const { blob_url, pathname: _p, ...pubItem } = item;
    return sendJson(res, 200, {
      ok: true,
      kind: "file",
      sha256: sha,
      size: buf.length,
      download_url: `/api/download/${encodeURIComponent(item.id)}`,
      item: { ...pubItem, download_url: `/api/download/${encodeURIComponent(item.id)}` },
    });
  } catch {
    return sendJson(res, 500, { error: "Upload failed" });
  }
}
