import crypto from "node:crypto";

export const MIN_PASSCODE_LENGTH = 24;

function sha256Buf(str) {
  return crypto.createHash("sha256").update(String(str), "utf8").digest();
}

export function isPasscodeConfigured() {
  const secret = (process.env.UPLOAD_PASSCODE || "").trim();
  return secret.length >= MIN_PASSCODE_LENGTH;
}

export function extractPasscode(req) {
  const hdr = req.headers?.["x-upload-passcode"];
  if (Array.isArray(hdr)) return (hdr[0] || "").trim();
  return typeof hdr === "string" ? hdr.trim() : "";
}

export async function verifyPasscode(req) {
  const expected = (process.env.UPLOAD_PASSCODE || "").trim();
  if (expected.length < MIN_PASSCODE_LENGTH) {
    return {
      ok: false,
      status: 503,
      error: `Server UPLOAD_PASSCODE is not configured (minimum ${MIN_PASSCODE_LENGTH} characters required in Vercel Environment Variables).`,
    };
  }
  const provided = extractPasscode(req);
  if (!provided || provided.length < MIN_PASSCODE_LENGTH) {
    await new Promise((r) => setTimeout(r, 350));
    return {
      ok: false,
      status: 401,
      error: `Invalid upload passcode (must match the configured ${MIN_PASSCODE_LENGTH}+ character passcode).`,
    };
  }
  const a = sha256Buf(provided);
  const b = sha256Buf(expected);
  const match = crypto.timingSafeEqual(a, b) && provided.length === expected.length;
  if (!match) {
    await new Promise((r) => setTimeout(r, 350));
    return { ok: false, status: 401, error: "Invalid upload passcode." };
  }
  return { ok: true };
}
