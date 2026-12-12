import crypto from "node:crypto";
import fs from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { del, head, list, put } from "@vercel/blob";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const SEED_PATH = path.join(__dirname, "seed-catalog.json");
const LOCAL_ROOT = path.resolve(__dirname, "..", ".local-storage");
const CATALOG_PREFIX = "vault/catalog/";
const LOCAL_CATALOG_PATH = "vault/catalog.json";

export function getStorageMode() {
  if (process.env.BLOB_READ_WRITE_TOKEN) return "vercel-blob";
  if (process.env.VERCEL) return "readonly-seed";
  return "local-disk";
}

function normalizeCatalog(raw) {
  const cat = raw && typeof raw === "object" ? { ...raw } : {};
  if (!Array.isArray(cat.games)) cat.games = [];
  if (!Array.isArray(cat.files)) cat.files = [];
  if (!cat.library_version) cat.library_version = "1.0.0";
  return cat;
}

async function readSeedCatalog() {
  const txt = await fs.readFile(SEED_PATH, "utf8");
  const cat = normalizeCatalog(JSON.parse(txt));
  // Mark seeded entries without an uploaded blob_url as not yet uploaded unless present in storage
  cat.games = cat.games.map((g) => ({ ...g }));
  return cat;
}

async function ensureLocalDir(filePath) {
  await fs.mkdir(path.dirname(filePath), { recursive: true });
}

function localPathFor(pathname) {
  const clean = pathname.replace(/^\/+/, "");
  const resolved = path.resolve(LOCAL_ROOT, clean);
  if (!resolved.startsWith(LOCAL_ROOT + path.sep) && resolved !== LOCAL_ROOT) {
    throw new Error("Invalid storage path");
  }
  return resolved;
}

export async function loadCatalog() {
  const mode = getStorageMode();
  if (mode === "vercel-blob") {
    try {
      const { blobs } = await list({ prefix: CATALOG_PREFIX, limit: 50 });
      const snaps = blobs
        .filter((b) => b.pathname.startsWith(CATALOG_PREFIX) && b.pathname.endsWith(".json"))
        .sort((a, b) => b.pathname.localeCompare(a.pathname));
      if (snaps.length > 0) {
        const res = await fetch(snaps[0].url, { cache: "no-store" });
        if (res.ok) {
          return normalizeCatalog(await res.json());
        }
      }
    } catch (err) {
      console.warn("[store] failed reading catalog from Vercel Blob, falling back to seed:", err?.message || err);
    }
    return readSeedCatalog();
  }

  if (mode === "local-disk") {
    const p = localPathFor(LOCAL_CATALOG_PATH);
    try {
      const txt = await fs.readFile(p, "utf8");
      return normalizeCatalog(JSON.parse(txt));
    } catch {
      return readSeedCatalog();
    }
  }

  return readSeedCatalog();
}

export async function saveCatalog(cat) {
  const mode = getStorageMode();
  const normalized = normalizeCatalog(cat);
  const body = JSON.stringify(normalized, null, 2) + "\n";

  if (mode === "vercel-blob") {
    // Write a brand-new immutable snapshot pathname so Vercel Blob CDN NEVER serves stale reads!
    const ts = String(Date.now()).padStart(15, "0");
    const nonce = crypto.randomBytes(4).toString("hex");
    const snapPath = `${CATALOG_PREFIX}${ts}-${nonce}.json`;
    await put(snapPath, body, {
      access: "public",
      addRandomSuffix: false,
      allowOverwrite: false,
      contentType: "application/json; charset=utf-8",
      cacheControlMaxAge: 31536000,
    });
    // Prune older catalog snapshots cleanly in the background
    try {
      const { blobs } = await list({ prefix: CATALOG_PREFIX, limit: 50 });
      const old = blobs
        .filter((b) => b.pathname.startsWith(CATALOG_PREFIX) && b.pathname.endsWith(".json"))
        .sort((a, b) => b.pathname.localeCompare(a.pathname))
        .slice(2);
      if (old.length > 0) {
        await del(old.map((b) => b.url));
      }
    } catch (err) {
      console.warn("[store] failed pruning old catalog snapshots:", err?.message || err);
    }
    return normalized;
  }

  if (mode === "local-disk") {
    const p = localPathFor(LOCAL_CATALOG_PATH);
    await ensureLocalDir(p);
    const tmp = `${p}.tmp`;
    await fs.writeFile(tmp, body, "utf8");
    await fs.rename(tmp, p);
    return normalized;
  }

  throw new Error("Persistent storage is not configured. Connect a Vercel Blob Store (BLOB_READ_WRITE_TOKEN) to enable uploads.");
}

export async function storeBinary(pathname, buffer, contentType = "application/octet-stream") {
  const mode = getStorageMode();
  if (mode === "vercel-blob") {
    const blob = await put(pathname, buffer, {
      access: "public",
      addRandomSuffix: false,
      allowOverwrite: true,
      contentType,
      cacheControlMaxAge: 3600,
    });
    return {
      url: blob.url,
      downloadUrl: blob.downloadUrl || blob.url,
      pathname: blob.pathname,
      size: buffer.length,
    };
  }

  if (mode === "local-disk") {
    const p = localPathFor(pathname);
    await ensureLocalDir(p);
    const tmp = `${p}.tmp`;
    await fs.writeFile(tmp, buffer);
    await fs.rename(tmp, p);
    return {
      url: `local://${pathname}`,
      downloadUrl: `local://${pathname}`,
      pathname,
      size: buffer.length,
    };
  }

  throw new Error("Persistent storage is not configured. Connect a Vercel Blob Store (BLOB_READ_WRITE_TOKEN) to enable uploads.");
}

export async function readBinary(record) {
  const mode = getStorageMode();
  if (!record) return null;

  if (record.blob_url && record.blob_url.startsWith("local://")) {
    const rel = record.blob_url.slice("local://".length);
    try {
      return await fs.readFile(localPathFor(rel));
    } catch {
      return null;
    }
  }

  if (record.blob_url && /^https?:\/\//.test(record.blob_url)) {
    const res = await fetch(record.blob_url, { cache: "no-store" });
    if (!res.ok) return null;
    return Buffer.from(await res.arrayBuffer());
  }

  if (mode === "local-disk" && record.pathname) {
    try {
      return await fs.readFile(localPathFor(record.pathname));
    } catch {
      return null;
    }
  }

  return null;
}

export async function statBlobUrl(blobUrl) {
  const mode = getStorageMode();
  if (mode === "vercel-blob") {
    return await head(blobUrl);
  }
  if (mode === "local-disk" && blobUrl.startsWith("local://")) {
    const rel = blobUrl.slice("local://".length);
    const st = await fs.stat(localPathFor(rel));
    return {
      url: blobUrl,
      downloadUrl: blobUrl,
      pathname: rel,
      size: st.size,
      contentType: "application/octet-stream",
    };
  }
  throw new Error("Cannot verify blob URL in readonly mode");
}

export async function removeBinary(blobUrl) {
  if (!blobUrl) return;
  const mode = getStorageMode();
  if (mode === "vercel-blob" && /^https?:\/\//.test(blobUrl)) {
    try {
      await del(blobUrl);
    } catch (err) {
      console.warn("[store] blob delete failed:", err?.message || err);
    }
    return;
  }
  if (mode === "local-disk" && blobUrl.startsWith("local://")) {
    const rel = blobUrl.slice("local://".length);
    try {
      await fs.unlink(localPathFor(rel));
    } catch {
      // ignore missing file
    }
  }
}
