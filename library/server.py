#!/usr/bin/env python3
"""
Retro Cartridge Vault — Wi-Fi Game Library Server & Retro Web Shelf.

Serves:
  - Retro Cartridge Web Shelf UI (http://<LAN_IP>:8088/)
  - Watch-optimized compact catalog JSON (/api/device/catalog.json)
  - Full Web catalog JSON (/api/catalog.json) & Updates feed (/api/updates)
  - Verified ESP-IDF firmware .bin downloads (/api/games/<id>.bin, /api/games/<id>/<ver>.bin)
  - Live connected ESP32-S3 watches check-in & status (/api/checkin, /api/devices)
  - UDP LAN Auto-Discovery responder on port 8089 ("RETROCART?" -> "RETROCART http://<LAN_IP>:8088")

Usage:
  python3 library/server.py [--host 0.0.0.0] [--port 8088]
"""
import argparse
import datetime
import hashlib
import json
import mimetypes
import os
import socket
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parent.parent
LIB_DIR = ROOT / "library"
WEB_DIR = LIB_DIR / "web"
DIST_DIR = LIB_DIR / "dist"
CATALOG_PATH = LIB_DIR / "catalog.json"

UDP_PORT = 8089
START_TIME = time.time()

DEVICES_LOCK = threading.Lock()
DEVICES = {}  # mac -> dict
PARTY_LOCK = threading.Lock()
PARTY_ROOMS = {}  # code -> { node_id(int): {..., seen_at} }
PARTY_MAX_PLAYERS = 10
PARTY_TTL_S = 25.0
SHA_CACHE_LOCK = threading.Lock()
SHA_CACHE = {}  # str(path) -> (mtime_ns, size, sha256)


def live_file_info(bp: Path) -> tuple[int, str]:
    """Return (size, sha256) directly from disk, cached by (mtime_ns, size)."""
    st = bp.stat()
    key = str(bp)
    with SHA_CACHE_LOCK:
        cached = SHA_CACHE.get(key)
        if cached and cached[0] == st.st_mtime_ns and cached[1] == st.st_size:
            return st.st_size, cached[2]
    sha = hashlib.sha256(bp.read_bytes()).hexdigest()
    with SHA_CACHE_LOCK:
        SHA_CACHE[key] = (st.st_mtime_ns, st.st_size, sha)
    return st.st_size, sha


def detect_lan_ip() -> str:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.168.1.1", 80))
        ip = s.getsockname()[0]
    except OSError:
        try:
            s.connect(("8.8.8.8", 80))
            ip = s.getsockname()[0]
        except OSError:
            ip = "127.0.0.1"
    finally:
        s.close()
    return ip


def parse_semver(v: str):
    v = (v or "").lstrip("vV ").strip()
    parts = []
    for p in v.split(".")[:3]:
        num = ""
        for ch in p:
            if ch.isdigit():
                num += ch
            else:
                break
        parts.append(int(num) if num else 0)
    while len(parts) < 3:
        parts.append(0)
    return tuple(parts)


def load_catalog() -> dict:
    return json.loads(CATALOG_PATH.read_text())


def resolve_library_bin() -> Path | None:
    p_build = ROOT / "games" / "library" / "build" / "library.bin"
    if p_build.is_file():
        return p_build
    p_dist = DIST_DIR / "library" / "latest.bin"
    if p_dist.is_file():
        return p_dist
    return None


def resolve_game_bin(cat: dict, game_id: str, ver: str = None) -> Path | None:
    if ver:
        p = DIST_DIR / game_id / ver / f"{game_id}.bin"
        if p.is_file():
            return p
    p_latest = DIST_DIR / game_id / "latest.bin"
    if p_latest.is_file():
        return p_latest
    g = next((x for x in cat.get("games", []) if x["id"] == game_id), None)
    if g:
        p_build = ROOT / g["project_dir"] / "build" / f"{game_id}.bin"
        if p_build.is_file():
            return p_build
    return None


def ip_for_peer(peer_ip: str, fallback: str) -> str:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect((peer_ip, 80))
        return s.getsockname()[0]
    except OSError:
        return fallback
    finally:
        s.close()


def start_udp_discovery(default_ip: str, port: int):
    def worker():
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        try:
            sock.bind(("0.0.0.0", UDP_PORT))
        except OSError as exc:
            print(f"[udp] discovery disabled (port {UDP_PORT} busy: {exc})")
            return
        print(f"[udp] LAN auto-discovery listening on UDP :{UDP_PORT} (default http://{default_ip}:{port})")
        while True:
            try:
                data, addr = sock.recvfrom(256)
                if data.strip() == b"RETROCART?":
                    local_ip = ip_for_peer(addr[0], default_ip)
                    reply_url = f"http://{local_ip}:{port}"
                    sock.sendto(f"RETROCART {reply_url}\n".encode(), addr)
                    print(f"[udp] answered watch discovery from {addr[0]} -> {reply_url}")
            except OSError:
                time.sleep(0.2)

    t = threading.Thread(target=worker, daemon=True)
    t.start()


class RetroHandler(BaseHTTPRequestHandler):
    server_url = "http://127.0.0.1:8088"
    lan_ip = "127.0.0.1"
    listen_port = 8088

    def log_message(self, fmt, *args):
        print(f"[http] {self.address_string()} - {fmt % args}")

    def send_json(self, obj, status=200):
        raw = json.dumps(obj, separators=(",", ":")).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(raw)

    def send_file_stream(self, path: Path, content_type: str, extra_headers=None):
        size = path.stat().st_size
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(size))
        self.send_header("Cache-Control", "no-store")
        if extra_headers:
            for k, v in extra_headers.items():
                self.send_header(k, v)
        self.end_headers()
        with path.open("rb") as f:
            while True:
                chunk = f.read(16384)
                if not chunk:
                    break
                self.wfile.write(chunk)

    def do_OPTIONS(self):
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.end_headers()

    def do_GET(self):
        parsed = urlparse(self.path)
        path = parsed.path

        if path == "/api/status":
            cat = load_catalog()
            with DEVICES_LOCK:
                ndev = len(DEVICES)
            return self.send_json({
                "ok": True,
                "server_url": self.server_url,
                "lan_ip": self.lan_ip,
                "port": self.listen_port,
                "udp_port": UDP_PORT,
                "uptime_s": int(time.time() - START_TIME),
                "games": len(cat.get("games", [])),
                "devices": ndev,
                "library_version": cat.get("library_version", "1.0.0"),
            })

        if path == "/api/catalog.json":
            cat = load_catalog()
            for g in cat.get("games", []):
                bp = resolve_game_bin(cat, g["id"])
                g["available"] = bp is not None
                g["bin_url"] = f"/api/games/{g['id']}.bin"
                if bp is not None:
                    live_sz, live_sha = live_file_info(bp)
                    g["size"] = live_sz
                    g["sha256"] = live_sha
            cat["server_url"] = self.server_url
            cat["lan_ip"] = self.lan_ip
            cat["port"] = self.listen_port
            return self.send_json(cat)

        if path == "/api/device/catalog.json":
            cat = load_catalog()
            out_games = []
            for g in cat.get("games", []):
                bp = resolve_game_bin(cat, g["id"])
                if not bp:
                    continue
                live_sz, live_sha = live_file_info(bp)
                item = {
                    "id": g["id"],
                    "name": g["name"].upper()[:22],
                    "genre": g.get("genre", "RETRO GAME").upper()[:18],
                    "ver": g["version"],
                    "size": live_sz,
                    "sha256": live_sha,
                    "bin": f"/api/games/{g['id']}.bin",
                    "notes": [n.upper()[:22] for n in g.get("device_notes", [])[:5]],
                }
                if g.get("shell") is not None:
                    item["shell"] = int(g["shell"])
                if g.get("icon") is not None:
                    item["icon"] = int(g["icon"])
                art = g.get("icon16")
                if isinstance(art, list) and len(art) == 16 and all(isinstance(r, str) and len(r) == 16 for r in art):
                    item["icon16"] = "".join(art)
                elif isinstance(art, str) and len(art) == 256:
                    item["icon16"] = art
                out_games.append(item)
            lib_bp = resolve_library_bin()
            lib_sz, lib_sha = live_file_info(lib_bp) if lib_bp else (0, "")
            return self.send_json({
                "lib_ver": cat.get("library_version", "1.0.0"),
                "lib_size": lib_sz,
                "lib_sha256": lib_sha,
                "lib_bin": "/api/games/library.bin" if lib_bp else "",
                "server_ts": int(time.time()),
                "games": out_games,
            })

        if path == "/api/updates":
            cat = load_catalog()
            feed = []
            for g in cat.get("games", []):
                for h in g.get("history", []):
                    feed.append({
                        "game_id": g["id"],
                        "game_name": g["name"],
                        "shell_hex": g.get("shell_hex", "#e83e44"),
                        "version": h["version"],
                        "is_latest": h["version"] == g["version"],
                        "date": h.get("date", ""),
                        "title": h.get("title", ""),
                        "changes": h.get("changes", []),
                    })
            feed.sort(key=lambda x: (x["date"], x["is_latest"]), reverse=True)
            return self.send_json({"updates": feed})

        if path == "/api/devices":
            cat = load_catalog()
            ver_map = {g["id"]: g["version"] for g in cat.get("games", [])}
            name_map = {g["id"]: g["name"] for g in cat.get("games", [])}
            now = time.time()
            out = []
            with DEVICES_LOCK:
                for mac, info in DEVICES.items():
                    sid = info.get("slot_id", "")
                    sver = info.get("slot_ver", "")
                    latest = ver_map.get(sid, "")
                    upd = bool(sid and latest and parse_semver(latest) > parse_semver(sver))
                    out.append({
                        "mac": mac,
                        "ip": info.get("ip", ""),
                        "lib_ver": info.get("lib_ver", ""),
                        "slot_id": sid,
                        "slot_name": name_map.get(sid, sid or "Empty Slot"),
                        "slot_ver": sver,
                        "latest_ver": latest,
                        "update_available": upd,
                        "slot_total_kb": info.get("slot_total_kb", 0),
                        "slot_free_kb": info.get("slot_free_kb", 0),
                        "ota_slots": info.get("ota_slots", 0),
                        "seen_ago_s": max(0, int(now - info.get("seen_at", now))),
                    })
            out.sort(key=lambda x: x["seen_ago_s"])
            return self.send_json({"devices": out})

        if path.startswith("/api/games/") and path.endswith(".bin"):
            cat = load_catalog()
            rel = path[len("/api/games/"):]
            parts = rel.split("/")
            ver = None
            if len(parts) == 1:
                gid = parts[0][:-4]
            elif len(parts) == 2:
                gid = parts[0]
                ver = parts[1][:-4]
            else:
                return self.send_json({"error": "invalid game path"}, 400)
            if gid == "library" and ver is None:
                lbp = resolve_library_bin()
                if not lbp:
                    return self.send_json({"error": "library binary not built"}, 404)
                raw_bin = lbp.read_bytes()
                live_sha = hashlib.sha256(raw_bin).hexdigest()
                lver = cat.get("library_version", "1.0.0")
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(len(raw_bin)))
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Disposition", f'attachment; filename="library-{lver}.bin"')
                self.send_header("X-Cart-Id", "library")
                self.send_header("X-Cart-Version", lver)
                self.send_header("X-Cart-Sha256", live_sha)
                self.end_headers()
                self.wfile.write(raw_bin)
                return
            valid_ids = {x["id"] for x in cat.get("games", [])}
            if gid not in valid_ids or (ver is not None and (not ver or ".." in ver or "/" in ver or "\\" in ver)):
                return self.send_json({"error": "unknown game id or version"}, 404)
            bp = resolve_game_bin(cat, gid, ver)
            if not bp:
                return self.send_json({"error": f"binary not built for {gid}"}, 404)
            g = next((x for x in cat.get("games", []) if x["id"] == gid), {})
            # Compute live SHA-256 directly from the exact file being streamed so
            # X-Cart-Sha256 can NEVER be stale relative to the bytes on disk!
            raw_bin = bp.read_bytes()
            live_sha = hashlib.sha256(raw_bin).hexdigest()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(raw_bin)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Disposition", f'attachment; filename="{gid}-{g.get("version", "latest")}.bin"')
            self.send_header("X-Cart-Id", gid)
            self.send_header("X-Cart-Version", g.get("version", ""))
            self.send_header("X-Cart-Sha256", live_sha)
            self.end_headers()
            self.wfile.write(raw_bin)
            return

        # Static Web Library UI
        if path == "/" or path == "":
            path = "/index.html"
        safe = (WEB_DIR / path.lstrip("/")).resolve()
        if not safe.is_relative_to(WEB_DIR.resolve()) or not safe.is_file():
            return self.send_json({"error": "not found"}, 404)
        ctype = mimetypes.guess_type(str(safe))[0] or "application/octet-stream"
        return self.send_file_stream(safe, ctype)

    def do_POST(self):
        parsed = urlparse(self.path)
        clen = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(min(clen, 65536)) if clen > 0 else b"{}"
        try:
            body = json.loads(raw.decode("utf-8"))
        except Exception:
            return self.send_json({"error": "bad json"}, 400)

        if parsed.path == "/api/checkin":
            mac = str(body.get("mac", "")).strip() or self.client_address[0]
            with DEVICES_LOCK:
                DEVICES[mac] = {
                    "mac": mac,
                    "ip": str(body.get("ip", self.client_address[0])),
                    "lib_ver": str(body.get("lib_ver", "")),
                    "slot_id": str(body.get("slot_id", "")),
                    "slot_ver": str(body.get("slot_ver", "")),
                    "slot_total_kb": int(body.get("slot_total_kb", 0) or 0),
                    "slot_free_kb": int(body.get("slot_free_kb", 0) or 0),
                    "ota_slots": int(body.get("ota_slots", 0) or 0),
                    "seen_at": time.time(),
                }
            print(f"[watch] check-in {mac} slot={body.get('slot_id') or 'empty'}@{body.get('slot_ver') or '-'}")
            return self.send_json({"ok": True})

        if parsed.path == "/api/party":
            now = time.time()
            xff = self.headers.get("X-Forwarded-For", "").split(",")[0].strip()
            pub_ip = xff or self.client_address[0]
            if pub_ip.startswith("::ffff:"):
                pub_ip = pub_ip[7:]
            action = str(body.get("action", "sync")).strip().lower()
            code = str(body.get("code", "")).strip().upper()[:12]
            if action == "whoami" or not code:
                return self.send_json({"ok": True, "public_ip": pub_ip, "players": []})
            nid = int(body.get("id", 0) or 0) & 0xFFFF
            with PARTY_LOCK:
                room = PARTY_ROOMS.setdefault(code, {})
                for k in list(room.keys()):
                    if now - room[k].get("seen_at", 0) > PARTY_TTL_S:
                        del room[k]
                if action == "leave":
                    room.pop(nid, None)
                elif nid > 0:
                    if nid in room or len(room) < PARTY_MAX_PLAYERS:
                        room[nid] = {
                            "id": nid,
                            "room": int(body.get("room", 0) or 0) & 0xFFFF,
                            "host": bool(body.get("host", False)),
                            "name": str(body.get("name", "GUEST"))[:9].upper(),
                            "dna": int(body.get("dna", 0) or 0) & 0xFFFFFFFF,
                            "x": int(body.get("x", 384) or 384),
                            "y": int(body.get("y", 368) or 368),
                            "dir": int(body.get("dir", 0) or 0) & 3,
                            "emote": int(body.get("emote", 0) or 0) & 3,
                            "ride": int(body.get("ride", 31) or 31) & 31,
                            "sride": int(body.get("sride", 31) or 31) & 31,
                            "sseq": int(body.get("sseq", 0) or 0) & 255,
                            "lan_ip": str(body.get("lan_ip", ""))[:15],
                            "seen_at": now,
                        }
                if not room:
                    PARTY_ROOMS.pop(code, None)
                    players = []
                else:
                    players = [
                        {k: v for k, v in p.items() if k != "seen_at"}
                        for p in room.values()
                    ]
            return self.send_json({
                "ok": True,
                "public_ip": pub_ip,
                "code": code,
                "max_players": PARTY_MAX_PLAYERS,
                "players": players,
            })

        if parsed.path == "/api/publish_note":
            gid = str(body.get("id", "")).strip()
            note = str(body.get("note", "")).strip()
            web_note = str(body.get("web_note", "")).strip() or note
            if not gid or not note:
                return self.send_json({"error": "id and note required"}, 400)
            cat = load_catalog()
            g = next((x for x in cat.get("games", []) if x["id"] == gid), None)
            if not g:
                return self.send_json({"error": "unknown game"}, 404)
            dnote = note.upper()[:22]
            g["device_notes"] = [dnote] + [n for n in g.get("device_notes", []) if n != dnote][:4]
            g["whats_new"] = [web_note] + [n for n in g.get("whats_new", []) if n != web_note][:4]
            g["is_new_update"] = True
            g["updated_at"] = datetime.date.today().isoformat()
            CATALOG_PATH.write_text(json.dumps(cat, indent=2) + "\n")
            return self.send_json({"ok": True, "game": g})

        return self.send_json({"error": "unknown endpoint"}, 404)


def main():
    ap = argparse.ArgumentParser(description="Retro Cartridge Vault Wi-Fi Server")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=8088)
    ap.add_argument("--advertise-ip", default="", help="Override LAN IP advertised to watches")
    args = ap.parse_args()

    lan_ip = args.advertise_ip or detect_lan_ip()
    url = f"http://{lan_ip}:{args.port}"
    RetroHandler.server_url = url
    RetroHandler.lan_ip = lan_ip
    RetroHandler.listen_port = args.port

    start_udp_discovery(lan_ip, args.port)
    srv = ThreadingHTTPServer((args.host, args.port), RetroHandler)
    print(f"=======================================================")
    print(f"  RETRO CARTRIDGE VAULT — Wi-Fi Game Library Server")
    print(f"  Web UI:      http://localhost:{args.port}/")
    print(f"  Wi-Fi URL:   {url}/")
    print(f"  Device API:  {url}/api/device/catalog.json")
    print(f"=======================================================")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        print("\nShutting down Retro Cartridge Vault server.")
        srv.shutdown()


if __name__ == "__main__":
    main()
