export function sendJson(res, status, obj) {
  const body = JSON.stringify(obj);
  res.statusCode = status;
  res.setHeader("Content-Type", "application/json; charset=utf-8");
  res.setHeader("Cache-Control", "no-store");
  res.end(body);
}

export function getOrigin(req) {
  const proto = (req.headers["x-forwarded-proto"] || "http").toString().split(",")[0].trim();
  const host = (req.headers["x-forwarded-host"] || req.headers.host || "localhost:3000").toString().split(",")[0].trim();
  return `${proto}://${host}`;
}

export async function readRawBody(req, maxBytes = 4_400_000) {
  if (Buffer.isBuffer(req.body)) {
    if (req.body.length > maxBytes) throw new Error(`Payload exceeds ${Math.round(maxBytes / 1024 / 1024 * 10) / 10} MB direct limit`);
    return req.body;
  }
  const chunks = [];
  let total = 0;
  for await (const chunk of req) {
    const buf = Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk);
    total += buf.length;
    if (total > maxBytes) {
      throw new Error(`Payload exceeds ${Math.round(maxBytes / 1024 / 1024 * 10) / 10} MB direct limit`);
    }
    chunks.push(buf);
  }
  return Buffer.concat(chunks, total);
}

export async function readJsonBody(req, maxBytes = 256_000) {
  if (req.body && typeof req.body === "object" && !Buffer.isBuffer(req.body)) {
    return req.body;
  }
  const raw = await readRawBody(req, maxBytes);
  if (!raw.length) return {};
  return JSON.parse(raw.toString("utf8"));
}
