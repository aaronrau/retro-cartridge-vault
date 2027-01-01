import { sanitizeFilename, sanitizeSlug, todayIso } from "./esp.mjs";
import { loadCatalog, removeBinary, saveCatalog } from "./store.mjs";

const SHELL_PALETTE = [
  { hex: "#e83e44", dark: "#921a24", shell: 0 },
  { hex: "#f2bf26", dark: "#a6750c", shell: 1 },
  { hex: "#3a86f2", dark: "#1a4498", shell: 2 },
  { hex: "#36b868", dark: "#1a6e3c", shell: 3 },
  { hex: "#f6862a", dark: "#a64810", shell: 4 },
  { hex: "#9a4ee8", dark: "#582296", shell: 5 },
  { hex: "#22c2a6", dark: "#126c5e", shell: 6 },
  { hex: "#38d8f0", dark: "#147696", shell: 7 },
];

export async function commitGameUpload({
  id,
  name,
  genre,
  players,
  tagline,
  version,
  deviceNote,
  webNote,
  deviceNotes,
  whatsNew,
  shell,
  icon,
  icon16,
  size,
  sha256,
  blobUrl,
  downloadUrl,
  pathname,
  filename,
}) {
  const cat = await loadCatalog();
  const cleanId = sanitizeSlug(id || name, "cartridge");
  const today = todayIso();
  const ver = String(version || "1.0.0").trim().slice(0, 16) || "1.0.0";
  const dNote = String(deviceNote || `UPDATED TO V${ver}`).trim().toUpperCase().slice(0, 22);
  const wNote = String(webNote || deviceNote || `Published v${ver} firmware`).trim().slice(0, 240);

  let target = cat.games.find((g) => g.id === cleanId);
  if (!target) {
    const shIdx = Number.isInteger(shell)
      ? ((shell % SHELL_PALETTE.length) + SHELL_PALETTE.length) % SHELL_PALETTE.length
      : cat.games.length % SHELL_PALETTE.length;
    const pal = SHELL_PALETTE[shIdx];
    const icIdx = Number.isInteger(icon) && icon >= 0 && icon <= 255 ? icon : null;
    target = {
      id: cleanId,
      name: String(name || cleanId).trim().slice(0, 28) || cleanId,
      genre: String(genre || "RETRO GAME").trim().slice(0, 22) || "RETRO GAME",
      players: String(players || "1P").trim().slice(0, 16) || "1P",
      shell: pal.shell,
      shell_hex: pal.hex,
      shell_dark: pal.dark,
      icon: icIdx,
      version: ver,
      is_new_update: true,
      updated_at: today,
      tagline: String(tagline || "Custom ESP32-S3 Retro Cartridge").trim().slice(0, 120),
      device_notes: [],
      whats_new: [],
      history: [],
      custom: true,
    };
    cat.games.push(target);
  } else {
    if (name && String(name).trim()) target.name = String(name).trim().slice(0, 28);
    if (genre && String(genre).trim()) target.genre = String(genre).trim().slice(0, 22);
    if (players && String(players).trim()) target.players = String(players).trim().slice(0, 16);
    if (tagline && String(tagline).trim()) target.tagline = String(tagline).trim().slice(0, 120);
    if (Number.isInteger(shell)) {
      const shIdx = ((shell % SHELL_PALETTE.length) + SHELL_PALETTE.length) % SHELL_PALETTE.length;
      const pal = SHELL_PALETTE[shIdx];
      target.shell = pal.shell;
      target.shell_hex = pal.hex;
      target.shell_dark = pal.dark;
    }
    if (Number.isInteger(icon) && icon >= 0 && icon <= 255) {
      target.icon = icon;
    }
  }
  if (Array.isArray(icon16) && icon16.length === 16 && icon16.every((r) => String(r).length === 16)) {
    target.icon16 = icon16.map((r) => String(r));
  } else if (typeof icon16 === "string" && icon16.length === 256) {
    target.icon16 = icon16;
  }

  target.version = ver;
  target.is_new_update = true;
  target.updated_at = today;
  target.size = Number(size) || 0;
  target.sha256 = String(sha256 || "");
  target.blob_url = blobUrl;
  target.download_url = downloadUrl || blobUrl;
  target.pathname = pathname;
  target.filename = sanitizeFilename(filename, `${cleanId}-${ver}.bin`);

  if (Array.isArray(deviceNotes) && deviceNotes.length > 0) {
    target.device_notes = deviceNotes.map((n) => String(n).trim().toUpperCase().slice(0, 22)).filter(Boolean).slice(0, 5);
  } else if (dNote) {
    target.device_notes = [dNote, ...(target.device_notes || []).filter((n) => n !== dNote)].slice(0, 5);
  }
  if (Array.isArray(whatsNew) && whatsNew.length > 0) {
    target.whats_new = whatsNew.map((n) => String(n).trim().slice(0, 240)).filter(Boolean).slice(0, 4);
  } else if (wNote) {
    target.whats_new = [wNote, ...(target.whats_new || []).filter((n) => n !== wNote)].slice(0, 4);
  }
  const hist = Array.isArray(target.history) ? target.history : [];
  if (hist.length > 0 && hist[0].version === ver) {
    hist[0].date = today;
    if (!hist[0].changes.includes(wNote)) hist[0].changes.unshift(wNote);
  } else {
    hist.unshift({
      version: ver,
      date: today,
      title: `Release v${ver}`,
      changes: [wNote],
    });
  }
  target.history = hist.slice(0, 12);

  await saveCatalog(cat);
  return target;
}

export async function commitLibraryUpload({ version, size, sha256, blobUrl, downloadUrl, pathname, filename }) {
  const cat = await loadCatalog();
  cat.library_version = String(version || cat.library_version || "1.0.0").trim().slice(0, 16);
  cat.library_size = Number(size) || 0;
  cat.library_sha256 = String(sha256 || "");
  cat.library_blob_url = blobUrl;
  cat.library_download_url = downloadUrl || blobUrl;
  cat.library_pathname = pathname;
  cat.library_filename = sanitizeFilename(filename, `library-${cat.library_version}.bin`);
  cat.library_updated_at = todayIso();
  await saveCatalog(cat);
  return {
    id: "library",
    version: cat.library_version,
    size: cat.library_size,
    sha256: cat.library_sha256,
    updated_at: cat.library_updated_at,
  };
}

export async function commitFileUpload({
  id,
  title,
  category,
  version,
  description,
  filename,
  contentType,
  size,
  sha256,
  blobUrl,
  downloadUrl,
  pathname,
}) {
  const cat = await loadCatalog();
  const safeName = sanitizeFilename(filename, "content.bin");
  const cleanId = sanitizeSlug(id || title || safeName.replace(/\.[^.]+$/, ""), "file");
  const nowIso = new Date().toISOString();

  const entry = {
    id: cleanId,
    title: String(title || safeName).trim().slice(0, 80),
    category: String(category || "DOWNLOAD").trim().toUpperCase().slice(0, 24) || "DOWNLOAD",
    version: String(version || "1.0.0").trim().slice(0, 24) || "1.0.0",
    description: String(description || "").trim().slice(0, 320),
    filename: safeName,
    content_type: String(contentType || "application/octet-stream").slice(0, 96),
    size: Number(size) || 0,
    sha256: String(sha256 || ""),
    blob_url: blobUrl,
    download_url: downloadUrl || blobUrl,
    pathname,
    uploaded_at: nowIso,
    date: nowIso.slice(0, 10),
  };

  const idx = cat.files.findIndex((f) => f.id === cleanId);
  if (idx >= 0) {
    const old = cat.files[idx];
    if (old.blob_url && old.blob_url !== blobUrl) {
      await removeBinary(old.blob_url);
    }
    cat.files[idx] = entry;
  } else {
    cat.files.unshift(entry);
  }

  await saveCatalog(cat);
  return entry;
}

export async function deleteVaultItem({ kind, id }) {
  const cat = await loadCatalog();
  if (kind === "file") {
    const idx = cat.files.findIndex((f) => f.id === id);
    if (idx < 0) return { found: false };
    const [removed] = cat.files.splice(idx, 1);
    await removeBinary(removed.blob_url);
    await saveCatalog(cat);
    return { found: true, removed };
  }

  if (kind === "game") {
    const idx = cat.games.findIndex((g) => g.id === id);
    if (idx < 0) return { found: false };
    const g = cat.games[idx];
    if (g.blob_url) await removeBinary(g.blob_url);
    if (g.custom) {
      cat.games.splice(idx, 1);
    } else {
      delete g.blob_url;
      delete g.download_url;
      delete g.pathname;
      g.size = 0;
    }
    await saveCatalog(cat);
    return { found: true, removed: g };
  }

  return { found: false };
}
