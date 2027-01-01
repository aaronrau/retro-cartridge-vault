#!/usr/bin/env node
/**
 * Upload all 5 built ESP32-S3 Retro Cartridges + Library OS into a deployed
 * (or local) Retro Cartridge Vault using the configured long upload passcode.
 *
 * Usage:
 *   VAULT_URL=https://your-project.vercel.app UPLOAD_PASSCODE=... node scripts/seed-vault.mjs
 */
import crypto from "node:crypto";
import fs from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.resolve(__dirname, "..", "..");
const VAULT_URL = (process.env.VAULT_URL || "http://127.0.0.1:3088").replace(/\/+$/, "");
const PASSCODE = (process.env.UPLOAD_PASSCODE || "").trim();

if (PASSCODE.length < 24) {
  console.error("Error: set UPLOAD_PASSCODE (24+ chars) in environment.");
  process.exit(1);
}

function encodeMeta(obj) {
  return Buffer.from(JSON.stringify(obj), "utf8").toString("base64");
}

async function uploadBin(binPath, meta) {
  const raw = await fs.readFile(binPath);
  const expectedSha = crypto.createHash("sha256").update(raw).digest("hex");
  const res = await fetch(`${VAULT_URL}/api/upload`, {
    method: "POST",
    headers: {
      "Content-Type": "application/octet-stream",
      "X-Upload-Passcode": PASSCODE,
      "X-Upload-Meta": encodeMeta(meta),
    },
    body: raw,
  });
  const data = await res.json();
  if (!res.ok || !data.ok) {
    throw new Error(`Upload failed for ${binPath}: HTTP ${res.status} ${JSON.stringify(data)}`);
  }
  if (data.sha256 !== expectedSha) {
    throw new Error(`SHA-256 mismatch for ${binPath}: expected ${expectedSha}, got ${data.sha256}`);
  }
  console.log(`OK  ${(meta.id || meta.kind).padEnd(10)}  ${String(raw.length).padStart(7)} B  sha256=${expectedSha.slice(0, 16)}...  -> ${VAULT_URL}${data.download_url}`);
}

const cat = JSON.parse(await fs.readFile(path.join(REPO_ROOT, "library", "catalog.json"), "utf8"));
const argv = process.argv.slice(2);
const selected = new Set();
let skipLib = false;
let libraryOnly = false;
for (let i = 0; i < argv.length; i++) {
  if (argv[i] === "--game" && argv[i + 1]) selected.add(argv[++i]);
  else if (argv[i] === "--no-library") skipLib = true;
  else if (argv[i] === "--library-only") libraryOnly = true;
}

if (!libraryOnly) {
  for (const g of cat.games) {
    if (selected.size > 0 && !selected.has(g.id)) continue;
    const binPath = path.join(REPO_ROOT, "library", "dist", g.id, "latest.bin");
    await uploadBin(binPath, {
      kind: "game",
      id: g.id,
      name: g.name,
      genre: g.genre,
      players: g.players,
      tagline: g.tagline,
      shell: g.shell,
      icon: g.icon,
      icon16: g.icon16,
      version: g.version,
      deviceNote: (g.device_notes && g.device_notes[0]) || "",
      webNote: (g.whats_new && g.whats_new[0]) || "",
      deviceNotes: g.device_notes,
      whatsNew: g.whats_new,
    });
  }
}

if (!skipLib) {
  const libBin = path.join(REPO_ROOT, "games", "library", "build", "library.bin");
  await uploadBin(libBin, {
    kind: "library",
    version: cat.library_version || "1.0.0",
  });
}

const gCount = libraryOnly ? 0 : (selected.size ? selected.size : cat.games.length);
console.log(`\nUploaded ${gCount} cartridge(s)${skipLib ? "" : " + Library OS"} to ${VAULT_URL} via Upload Studio API!`);
