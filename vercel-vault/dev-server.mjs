#!/usr/bin/env node
// Local dev/test server mirroring vercel.json rewrites & Serverless Functions
import fs from "node:fs/promises";
import http from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";

import authHandler from "./api/auth.mjs";
import blobUploadHandler from "./api/blob-upload.mjs";
import catalogHandler from "./api/catalog.mjs";
import checkinHandler from "./api/checkin.mjs";
import commitHandler from "./api/commit.mjs";
import deviceCatalogHandler from "./api/device-catalog.mjs";
import downloadHandler from "./api/download.mjs";
import itemsHandler from "./api/items.mjs";
import partyHandler from "./api/party.mjs";
import statusHandler from "./api/status.mjs";
import updatesHandler from "./api/updates.mjs";
import uploadHandler from "./api/upload.mjs";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PUBLIC_DIR = path.join(__dirname, "public");
const PORT = Number(process.env.PORT || 3088);

const MIME = {
  ".html": "text/html; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".js": "application/javascript; charset=utf-8",
  ".mjs": "application/javascript; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".svg": "image/svg+xml",
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".jpeg": "image/jpeg",
  ".webp": "image/webp",
  ".bin": "application/octet-stream",
};

export function createServer() {
  return http.createServer(async (req, res) => {
    try {
      const url = new URL(req.url, `http://127.0.0.1:${PORT}`);
      const p = url.pathname;
      req.query = Object.fromEntries(url.searchParams.entries());

      if (p === "/api/status") return await statusHandler(req, res);
      if (p === "/api/catalog" || p === "/api/catalog.json") return await catalogHandler(req, res);
      if (p === "/api/device-catalog" || p === "/api/device/catalog.json") return await deviceCatalogHandler(req, res);
      if (p === "/api/updates") return await updatesHandler(req, res);
      if (p === "/api/checkin") return await checkinHandler(req, res);
      if (p === "/api/auth") return await authHandler(req, res);
      if (p === "/api/upload") return await uploadHandler(req, res);
      if (p === "/api/blob-upload") return await blobUploadHandler(req, res);
      if (p === "/api/commit") return await commitHandler(req, res);
      if (p === "/api/items") return await itemsHandler(req, res);
      if (p === "/api/party") return await partyHandler(req, res);

      const gameMatch = p.match(/^\/api\/games\/([^/]+)\.bin$/);
      if (gameMatch) {
        req.query = { kind: "game", id: decodeURIComponent(gameMatch[1]) };
        return await downloadHandler(req, res);
      }
      const dlMatch = p.match(/^\/api\/download\/([^/]+)$/);
      if (dlMatch) {
        req.query = { kind: "file", id: decodeURIComponent(dlMatch[1]) };
        return await downloadHandler(req, res);
      }
      if (p === "/api/download") return await downloadHandler(req, res);

      const rel = p === "/" ? "index.html" : p.replace(/^\/+/, "");
      const filePath = path.resolve(PUBLIC_DIR, rel);
      if (!filePath.startsWith(PUBLIC_DIR + path.sep) && filePath !== PUBLIC_DIR) {
        res.statusCode = 403;
        return res.end("Forbidden");
      }
      const raw = await fs.readFile(filePath);
      const ext = path.extname(filePath).toLowerCase();
      res.statusCode = 200;
      res.setHeader("Content-Type", MIME[ext] || "application/octet-stream");
      res.end(raw);
    } catch (err) {
      if (err.code === "ENOENT") {
        res.statusCode = 404;
        return res.end("Not found");
      }
      console.error(err);
      res.statusCode = 500;
      res.end(err.message || "Internal error");
    }
  });
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const srv = createServer();
  srv.listen(PORT, "127.0.0.1", () => {
    console.log(`Retro Cartridge Vault local dev server: http://127.0.0.1:${PORT}/`);
  });
}
