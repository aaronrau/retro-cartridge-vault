#!/usr/bin/env node
import assert from "node:assert/strict";
import crypto from "node:crypto";
import fs from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const VAULT_ROOT = path.resolve(__dirname, "..");
const REPO_ROOT = path.resolve(VAULT_ROOT, "..");
const LOCAL_STORAGE = path.join(VAULT_ROOT, ".local-storage");

const TEST_PASSCODE = "TEST-LOCAL-PASSCODE-ONLY-DO-NOT-USE-IN-PRODUCTION-00";
process.env.UPLOAD_PASSCODE = TEST_PASSCODE;
delete process.env.BLOB_READ_WRITE_TOKEN;
delete process.env.VERCEL;

await fs.rm(LOCAL_STORAGE, { recursive: true, force: true });

const { createServer } = await import("../dev-server.mjs");
const srv = createServer();
await new Promise((resolve) => srv.listen(0, "127.0.0.1", resolve));
const { port } = srv.address();
const BASE = `http://127.0.0.1:${port}`;

function encodeMeta(obj) {
  return Buffer.from(JSON.stringify(obj), "utf8").toString("base64");
}

function makeSyntheticEspImage(project, version) {
  const buf = Buffer.alloc(1024, 0);
  buf[0] = 0xe9; // ESP_IMAGE_MAGIC
  buf.writeUInt32LE(0xabcd5432, 0x20); // ESP_APP_DESC_MAGIC
  buf.write(version, 0x30, 0x20, "utf8");
  buf.write(project, 0x50, 0x20, "utf8");
  return buf;
}

async function loadTestGameBin() {
  const realBin = path.join(REPO_ROOT, "library", "dist", "monvale", "latest.bin");
  try {
    return await fs.readFile(realBin);
  } catch {
    return makeSyntheticEspImage("monvale", "2.0.0");
  }
}

try {
  // 1. Public frontend + status
  const html = await (await fetch(`${BASE}/`)).text();
  assert(html.includes("RETRO CARTRIDGE VAULT"), "index.html should render");
  assert(html.includes("waveshare-hand-hero.jpg"), "hero image should render");
  assert(
    html.includes("https://www.amazon.com/Waveshare-ESP32-S3-Development-Resolution-Microphones/dp/B0GGY19TF9"),
    "Amazon device buy link should render"
  );
  assert(html.includes('id="hero-buy-btn"'), "Amazon device buy button should render");
  assert(!html.includes("github.com"), "external GitHub repo link must not exist");

  const st = await (await fetch(`${BASE}/api/status`)).json();
  assert.equal(st.ok, true);
  assert.equal(st.storage_mode, "local-disk");
  assert.equal(st.passcode_configured, true);
  assert.equal(st.upload_enabled, true);

  // 2. Passcode gate negative tests
  assert.equal((await fetch(`${BASE}/api/auth`, { method: "POST" })).status, 401);
  assert.equal(
    (await fetch(`${BASE}/api/auth`, { method: "POST", headers: { "X-Upload-Passcode": "too-short" } })).status,
    401
  );
  assert.equal(
    (await fetch(`${BASE}/api/auth`, {
      method: "POST",
      headers: { "X-Upload-Passcode": "WRONG-PASSCODE-OF-EXACT-SAME-LENGTH-52-CHARS-ABCDEFG" },
    })).status,
    401
  );
  assert.equal(
    (await fetch(`${BASE}/api/upload`, {
      method: "POST",
      headers: { "X-Upload-Passcode": "wrong", "X-Upload-Meta": encodeMeta({ kind: "file", filename: "a.txt" }) },
      body: Buffer.from("nope"),
    })).status,
    401
  );

  // 3. Passcode gate positive test
  const authOk = await fetch(`${BASE}/api/auth`, {
    method: "POST",
    headers: { "X-Upload-Passcode": TEST_PASSCODE },
  });
  assert.equal(authOk.status, 200);
  assert.equal((await authOk.json()).ok, true);

  // 4. Reject invalid ESP32 binary & reserved "library" ID in game mode
  const badGame = await fetch(`${BASE}/api/upload`, {
    method: "POST",
    headers: {
      "Content-Type": "application/octet-stream",
      "X-Upload-Passcode": TEST_PASSCODE,
      "X-Upload-Meta": encodeMeta({ kind: "game", id: "monvale" }),
    },
    body: Buffer.from("not an esp32 image"),
  });
  assert.equal(badGame.status, 400);

  const reservedId = await fetch(`${BASE}/api/upload`, {
    method: "POST",
    headers: {
      "Content-Type": "application/octet-stream",
      "X-Upload-Passcode": TEST_PASSCODE,
      "X-Upload-Meta": encodeMeta({ kind: "game", id: "library" }),
    },
    body: makeSyntheticEspImage("library", "1.0.0"),
  });
  assert.equal(reservedId.status, 400);

  // 5. Reject path traversal / non-files commit URLs
  const badCommit = await fetch(`${BASE}/api/commit`, {
    method: "POST",
    headers: { "Content-Type": "application/json", "X-Upload-Passcode": TEST_PASSCODE },
    body: JSON.stringify({ blobUrl: "local://vault/catalog.json", title: "evil" }),
  });
  assert.equal(badCommit.status, 400);

  const travCommit = await fetch(`${BASE}/api/commit`, {
    method: "POST",
    headers: { "Content-Type": "application/json", "X-Upload-Passcode": TEST_PASSCODE },
    body: JSON.stringify({ blobUrl: "local://vault/files/../catalog.json", title: "evil" }),
  });
  assert.equal(travCommit.status, 400);

  // 6. Upload ESP32 .bin + verify auto-detect & public download without passcode
  const mvBin = await loadTestGameBin();
  const mvSha = crypto.createHash("sha256").update(mvBin).digest("hex");
  const mvUp = await fetch(`${BASE}/api/upload`, {
    method: "POST",
    headers: {
      "Content-Type": "application/octet-stream",
      "X-Upload-Passcode": TEST_PASSCODE,
      "X-Upload-Meta": encodeMeta({
        kind: "game",
        id: "monvale",
        deviceNote: "VERCEL SYNC TEST",
        webNote: "Uploaded via Vercel Vault test suite",
      }),
    },
    body: mvBin,
  });
  assert.equal(mvUp.status, 200);
  const mvRes = await mvUp.json();
  assert.equal(mvRes.ok, true);
  assert.equal(mvRes.esp_app_desc.project, "monvale");
  assert.match(mvRes.esp_app_desc.version, /^\d+\.\d+\.\d+/);
  assert.equal(mvRes.sha256, mvSha);
  assert.equal(mvRes.item.pathname, undefined, "internal pathname must not be returned");

  const mvDl = await fetch(`${BASE}/api/games/monvale.bin`);
  assert.equal(mvDl.status, 200);
  assert.equal(mvDl.headers.get("x-cart-sha256"), mvSha);
  assert.equal(mvDl.headers.get("x-cart-version"), mvRes.esp_app_desc.version);
  assert.equal(mvDl.headers.get("x-content-type-options"), "nosniff");
  const mvDlBuf = Buffer.from(await mvDl.arrayBuffer());
  assert.equal(crypto.createHash("sha256").update(mvDlBuf).digest("hex"), mvSha);

  const devCat = await (await fetch(`${BASE}/api/device/catalog.json`)).json();
  assert.equal(devCat.games.length, 1);
  assert.equal(devCat.games[0].id, "monvale");
  assert.equal(devCat.games[0].sha256, mvSha);

  // 6b. Upload Library OS .bin -> verify device catalog advertises lib_ver/lib_size/lib_sha256/lib_bin
  const libBin = makeSyntheticEspImage("library", "2.1.0");
  const libSha = crypto.createHash("sha256").update(libBin).digest("hex");
  const libUp = await fetch(`${BASE}/api/upload`, {
    method: "POST",
    headers: {
      "Content-Type": "application/octet-stream",
      "X-Upload-Passcode": TEST_PASSCODE,
      "X-Upload-Meta": encodeMeta({ kind: "library", version: "2.1.0" }),
    },
    body: libBin,
  });
  assert.equal(libUp.status, 200);
  const devCat2 = await (await fetch(`${BASE}/api/device/catalog.json`)).json();
  assert.equal(devCat2.lib_ver, "2.1.0");
  assert.equal(devCat2.lib_size, libBin.length);
  assert.equal(devCat2.lib_sha256, libSha);
  assert.equal(devCat2.lib_bin, "/api/games/library.bin");
  const libDl = await fetch(`${BASE}/api/games/library.bin`);
  assert.equal(libDl.status, 200);
  assert.equal(libDl.headers.get("x-cart-id"), "library");
  assert.equal(libDl.headers.get("x-cart-version"), "2.1.0");
  assert.equal(libDl.headers.get("x-cart-sha256"), libSha);

  // 7. Upload HTML file -> verify MIME downgrade to application/octet-stream + nosniff
  const samplePayload = Buffer.from("<html><script>alert(1)</script></html>");
  const sampleSha = crypto.createHash("sha256").update(samplePayload).digest("hex");
  const fileUp = await fetch(`${BASE}/api/upload`, {
    method: "POST",
    headers: {
      "Content-Type": "application/octet-stream",
      "X-Upload-Passcode": TEST_PASSCODE,
      "X-Upload-Meta": encodeMeta({
        kind: "file",
        title: "Watch Manual Pack",
        category: "DOCS",
        version: "1.2",
        description: "Quick start guide",
        filename: "manual.html",
        contentType: "text/html",
      }),
    },
    body: samplePayload,
  });
  assert.equal(fileUp.status, 200);
  const fileRes = await fileUp.json();
  assert.equal(fileRes.sha256, sampleSha);
  assert.equal(fileRes.download_url, "/api/download/watch-manual-pack");

  const fileDl = await fetch(`${BASE}${fileRes.download_url}`);
  assert.equal(fileDl.status, 200);
  assert.equal(fileDl.headers.get("content-type"), "application/octet-stream");
  assert.equal(fileDl.headers.get("x-content-type-options"), "nosniff");
  assert.equal(fileDl.headers.get("x-file-sha256"), sampleSha);
  assert.equal(await fileDl.text(), samplePayload.toString("utf8"));

  // 8. Delete requires passcode
  const badDel = await fetch(`${BASE}/api/items`, {
    method: "DELETE",
    headers: { "Content-Type": "application/json", "X-Upload-Passcode": "wrong-pass" },
    body: JSON.stringify({ kind: "file", id: "watch-manual-pack" }),
  });
  assert.equal(badDel.status, 401);

  const okDel = await fetch(`${BASE}/api/items`, {
    method: "DELETE",
    headers: { "Content-Type": "application/json", "X-Upload-Passcode": TEST_PASSCODE },
    body: JSON.stringify({ kind: "file", id: "watch-manual-pack" }),
  });
  assert.equal(okDel.status, 200);
  assert.equal((await fetch(`${BASE}${fileRes.download_url}`)).status, 404);

  console.log("ALL VERCEL VAULT SECURITY & FUNCTIONAL TESTS PASSED!");
} finally {
  srv.close();
  await fs.rm(LOCAL_STORAGE, { recursive: true, force: true });
}
