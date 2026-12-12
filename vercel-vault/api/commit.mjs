import { verifyPasscode } from "../lib/auth.mjs";
import { commitFileUpload } from "../lib/catalog-ops.mjs";
import { sanitizeFilename, sanitizeSlug } from "../lib/esp.mjs";
import { readJsonBody, sendJson } from "../lib/http.mjs";
import { getStorageMode, statBlobUrl } from "../lib/store.mjs";

const SAFE_COMMIT_PATH = /^vault\/files\/[a-z0-9_-]{1,48}\/[a-zA-Z0-9][a-zA-Z0-9._-]{0,140}$/;

function expectedStorePrefix() {
  const tok = process.env.BLOB_READ_WRITE_TOKEN || "";
  const m = tok.match(/^vercel_blob_rw_([a-zA-Z0-9]+)_/);
  return m ? m[1].toLowerCase() : "";
}

export default async function handler(req, res) {
  if (req.method !== "POST") return sendJson(res, 405, { error: "Method not allowed" });
  const auth = await verifyPasscode(req);
  if (!auth.ok) return sendJson(res, auth.status, { error: auth.error });

  const mode = getStorageMode();
  if (mode === "readonly-seed") {
    return sendJson(res, 503, { error: "Storage not configured" });
  }

  let body;
  try {
    body = await readJsonBody(req);
  } catch {
    return sendJson(res, 400, { error: "Invalid JSON body" });
  }

  const blobUrl = String(body.blobUrl || "");
  if (!blobUrl) return sendJson(res, 400, { error: "Missing blobUrl" });
  if (mode === "vercel-blob") {
    try {
      const parsed = new URL(blobUrl);
      if (parsed.protocol !== "https:") {
        return sendJson(res, 400, { error: "Blob URL must use https:" });
      }
      if (!parsed.hostname.endsWith(".blob.vercel-storage.com")) {
        return sendJson(res, 400, { error: "Blob URL must originate from Vercel Blob storage" });
      }
      const storeId = expectedStorePrefix();
      if (storeId && !parsed.hostname.toLowerCase().startsWith(`${storeId}.`)) {
        return sendJson(res, 400, { error: "Blob URL does not belong to this project's Blob store" });
      }
    } catch {
      return sendJson(res, 400, { error: "Invalid blobUrl" });
    }
  } else if (mode === "local-disk") {
    if (!blobUrl.startsWith("local://vault/files/") || blobUrl.includes("..")) {
      return sendJson(res, 400, { error: "Invalid local blobUrl" });
    }
  }

  try {
    const info = await statBlobUrl(blobUrl);
    if (
      typeof info.pathname !== "string" ||
      info.pathname.includes("..") ||
      !SAFE_COMMIT_PATH.test(info.pathname)
    ) {
      return sendJson(res, 400, { error: "Uploaded blob pathname must reside under vault/files/" });
    }
    const filename = sanitizeFilename(body.filename || info.pathname.split("/").pop() || "download.bin");
    const slug = sanitizeSlug(body.id || body.title || filename.replace(/\.[^.]+$/, ""), "file");
    const sha256 = /^[0-9a-f]{64}$/i.test(String(body.sha256 || "")) ? String(body.sha256).toLowerCase() : "";

    const item = await commitFileUpload({
      id: slug,
      title: body.title || filename,
      category: body.category || "DOWNLOAD",
      version: body.version || "1.0.0",
      description: body.description || "",
      filename,
      contentType: body.contentType || info.contentType || "application/octet-stream",
      size: info.size,
      sha256,
      blobUrl: info.url,
      downloadUrl: info.downloadUrl || info.url,
      pathname: info.pathname,
    });

    const { blob_url, pathname: _p, ...pubItem } = item;
    return sendJson(res, 200, {
      ok: true,
      kind: "file",
      download_url: `/api/download/${encodeURIComponent(item.id)}`,
      item: { ...pubItem, download_url: `/api/download/${encodeURIComponent(item.id)}` },
    });
  } catch {
    return sendJson(res, 500, { error: "Failed to commit uploaded file" });
  }
}
