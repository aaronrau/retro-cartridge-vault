// ParkLink 10-Player Internet Rendezvous & NAT-Safe Relay (/api/party).
// Supports automatic Public IP echo ("whoami" STUN-like discovery for IP-based Park Codes)
// and 10-player cross-network room synchronization keyed by 8-char Park Code ("XXXX-XXXX").
import { readJsonBody, sendJson } from "../lib/http.mjs";
import { getStorageMode, readBinary, storeBinary } from "../lib/store.mjs";

const MAX_PLAYERS = 10;
const TTL_MS = 25_000;
const MEM_ROOMS = new Map(); // warm-instance fast cache: code -> Map(nodeId -> player)

function extractIpv4(req) {
  const xff = (req.headers["x-forwarded-for"] || req.headers["x-real-ip"] || "").toString();
  const cand = (xff.split(",")[0] || req.socket?.remoteAddress || "").trim().replace(/^::ffff:/, "");
  return /^\d{1,3}(\.\d{1,3}){3}$/.test(cand) ? cand : "";
}

function sanitizeCode(raw) {
  const cleaned = String(raw || "").toUpperCase().replace(/[^0-9A-Z-]/g, "").slice(0, 12);
  return cleaned;
}

async function loadRoom(code) {
  const now = Date.now();
  let room = MEM_ROOMS.get(code);
  if (!room) {
    room = new Map();
    if (getStorageMode() !== "readonly-seed") {
      try {
        const buf = await readBinary({ pathname: `party/${code}.json` });
        if (buf) {
          const parsed = JSON.parse(buf.toString("utf8"));
          for (const p of parsed.players || []) {
            if (now - (p.seen_at || 0) <= TTL_MS) room.set(p.id, p);
          }
        }
      } catch {
        // Fresh room
      }
    }
    MEM_ROOMS.set(code, room);
  }
  for (const [k, v] of room.entries()) {
    if (now - (v.seen_at || 0) > TTL_MS) room.delete(k);
  }
  return room;
}

async function persistRoom(code, room) {
  if (getStorageMode() !== "local-disk") return;
  try {
    const payload = Buffer.from(JSON.stringify({ players: Array.from(room.values()) }), "utf8");
    await storeBinary(`party/${code}.json`, payload, "application/json; charset=utf-8");
  } catch {
    // Non-fatal; in-memory warm cache remains active
  }
}

export default async function handler(req, res) {
  const pubIp = extractIpv4(req);

  if (req.method === "GET") {
    const code = sanitizeCode(req.query?.code);
    if (!code) return sendJson(res, 200, { ok: true, public_ip: pubIp, players: [] });
    const room = await loadRoom(code);
    const players = Array.from(room.values()).map(({ seen_at, ...rest }) => rest);
    return sendJson(res, 200, { ok: true, public_ip: pubIp, code, max_players: MAX_PLAYERS, players });
  }

  if (req.method !== "POST") {
    return sendJson(res, 405, { error: "Method not allowed" });
  }

  let body = {};
  try {
    body = await readJsonBody(req, 16_384);
  } catch {
    return sendJson(res, 400, { error: "Invalid JSON" });
  }

  const action = String(body.action || "sync").toLowerCase();
  const code = sanitizeCode(body.code);
  if (action === "whoami" || !code) {
    return sendJson(res, 200, { ok: true, public_ip: pubIp, players: [] });
  }

  const room = await loadRoom(code);
  const nid = Number(body.id || 0) & 0xffff;
  const now = Date.now();

  if (action === "leave") {
    room.delete(nid);
  } else if (nid > 0 && (room.has(nid) || room.size < MAX_PLAYERS)) {
    room.set(nid, {
      id: nid,
      room: Number(body.room || 0) & 0xffff,
      host: Boolean(body.host),
      name: String(body.name || "GUEST").toUpperCase().slice(0, 9),
      dna: (Number(body.dna || 0) >>> 0),
      x: Math.round(Number(body.x || 384)),
      y: Math.round(Number(body.y || 368)),
      dir: Number(body.dir || 0) & 3,
      emote: Number(body.emote || 0) & 3,
      ride: Number(body.ride ?? 31) & 31,
      sride: Number(body.sride ?? 31) & 31,
      sseq: Number(body.sseq || 0) & 255,
      lan_ip: String(body.lan_ip || "").slice(0, 15),
      seen_at: now,
    });
  }

  await persistRoom(code, room);
  const players = Array.from(room.values()).map(({ seen_at, ...rest }) => rest);
  return sendJson(res, 200, {
    ok: true,
    public_ip: pubIp,
    code,
    max_players: MAX_PLAYERS,
    players,
  });
}
