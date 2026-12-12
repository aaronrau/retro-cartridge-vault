import crypto from "node:crypto";

const ESP_IMAGE_MAGIC = 0xe9;
const ESP_APP_DESC_MAGIC = 0xabcd5432;

export function sha256Hex(buf) {
  return crypto.createHash("sha256").update(buf).digest("hex");
}

export function parseEspAppDesc(buf) {
  if (!Buffer.isBuffer(buf) || buf.length < 0x120) return null;
  if (buf[0] !== ESP_IMAGE_MAGIC) return null;
  const magic = buf.readUInt32LE(0x20);
  if (magic !== ESP_APP_DESC_MAGIC) return null;
  const verRaw = buf.subarray(0x30, 0x50);
  const projRaw = buf.subarray(0x50, 0x70);
  const verEnd = verRaw.indexOf(0);
  const projEnd = projRaw.indexOf(0);
  const version = verRaw.subarray(0, verEnd === -1 ? verRaw.length : verEnd).toString("utf8").trim();
  const project = projRaw.subarray(0, projEnd === -1 ? projRaw.length : projEnd).toString("utf8").trim();
  return { project, version };
}

export function sanitizeSlug(raw, fallback = "item") {
  const cleaned = String(raw || "")
    .toLowerCase()
    .replace(/[^a-z0-9_-]+/g, "-")
    .replace(/^-+|-+$/g, "")
    .slice(0, 48);
  return cleaned || fallback;
}

export function sanitizeFilename(raw, fallback = "download.bin") {
  const base = String(raw || "")
    .split(/[\\/]/)
    .pop()
    .replace(/[^a-zA-Z0-9._-]+/g, "_")
    .replace(/^\.+/, "")
    .slice(0, 96);
  return base || fallback;
}

export function todayIso() {
  return new Date().toISOString().slice(0, 10);
}
