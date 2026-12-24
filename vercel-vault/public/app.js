// Retro Cartridge Vault — Vercel Public Download Hub & Passcode Upload Studio
let CATALOG = null;
let PASSCODE = sessionStorage.getItem("rcv_passcode") || "";
let UPLOAD_MODE = "file";
let SELECTED_FILE = null;
const DIRECT_MAX_BYTES = 4_000_000;

const PX_PAL = {
  K: "#0c0e18", W: "#fafaff", C: "#f2ecd6", S: "#98a0b6", D: "#444a60",
  Y: "#ffd63e", y: "#b88412", G: "#44e076", g: "#1a7e40", c: "#40e0ec",
  d: "#16748a", R: "#e83e44", r: "#921a24", B: "#3a86f2", b: "#1a4498",
  O: "#f6862a", o: "#a64810",
};

function pxIconSvg(rows, bg = null) {
  let out = `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">`;
  if (bg && PX_PAL[bg]) out += `<rect x="0" y="0" width="16" height="16" fill="${PX_PAL[bg]}"/>`;
  for (let y = 0; y < rows.length; y++) {
    const r = rows[y];
    for (let x = 0; x < r.length; ) {
      const ch = r[x];
      if (ch === "." || ch === bg || !PX_PAL[ch]) { x++; continue; }
      let x1 = x + 1;
      while (x1 < r.length && r[x1] === ch) x1++;
      out += `<rect x="${x}" y="${y}" width="${x1 - x}" height="1" fill="${PX_PAL[ch]}"/>`;
      x = x1;
    }
  }
  return out + `</svg>`;
}

const ICONS_SVG = [
  // 0: Monster Vale (2D-HD JRPG Pyrokit Fire Fox on Emerald Meadow)
  pxIconSvg([
    "..KK.....KK.....",
    ".KRYK...KYRK....",
    ".KOYOKKKOYOK..K.",
    ".KOOOYOYOOOK.KYK",
    ".KOOOOOOOOOKKWYK",
    ".KOWKOOOWKOKKOYK",
    ".KCKKOCOKKCKKOYK",
    ".KoCCCKCCCoKROYK",
    "..KKCWWWCKKROOYK",
    "..KoCWWWCoKROOK.",
    "..KOoCCCoOOROK..",
    "..KOOoCoOOOKK...",
    ".GKooKGKooKGG...",
    "GGGKKGGGKKGGGg..",
    ".gGGGgGGGGgGGg..",
    "..gggggggggggg..",
  ]),
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="2" y="3" width="3" height="4" fill="#0c0e18"/>
    <rect x="11" y="3" width="3" height="4" fill="#0c0e18"/>
    <rect x="2" y="10" width="3" height="4" fill="#0c0e18"/>
    <rect x="11" y="10" width="3" height="4" fill="#0c0e18"/>
    <rect x="5" y="2" width="6" height="12" fill="#e83e44"/>
    <rect x="6" y="1" width="4" height="2" fill="#ffd63e"/>
    <rect x="6" y="6" width="4" height="4" fill="#ffffff"/>
    <rect x="7" y="7" width="2" height="2" fill="#40e0ec"/>
    <rect x="4" y="13" width="8" height="2" fill="#ffd63e"/>
  </svg>`,
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="2" y="5" width="12" height="7" fill="#3a86f2"/>
    <rect x="4" y="3" width="8" height="4" fill="#40e0ec"/>
    <rect x="3" y="12" width="3" height="3" fill="#0c0e18"/>
    <rect x="10" y="12" width="3" height="3" fill="#0c0e18"/>
    <rect x="1" y="7" width="2" height="2" fill="#ffd63e"/>
    <rect x="13" y="7" width="2" height="2" fill="#e83e44"/>
    <rect x="1" y="15" width="14" height="1" fill="#444a60"/>
  </svg>`,
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="6" y="1" width="4" height="2" fill="#b88412"/>
    <rect x="4" y="3" width="8" height="2" fill="#0c0e18"/>
    <rect x="4" y="5" width="8" height="7" fill="#ffd63e"/>
    <rect x="6" y="6" width="4" height="5" fill="#ffffff"/>
    <rect x="3" y="12" width="10" height="2" fill="#0c0e18"/>
    <rect x="5" y="14" width="6" height="1" fill="#b88412"/>
  </svg>`,
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="3" y="4" width="10" height="9" fill="#f6862a"/>
    <rect x="5" y="2" width="6" height="3" fill="#f6862a"/>
    <rect x="5" y="6" width="2" height="2" fill="#0c0e18"/>
    <rect x="9" y="6" width="2" height="2" fill="#0c0e18"/>
    <rect x="6" y="9" width="4" height="2" fill="#921a24"/>
    <rect x="7" y="9" width="2" height="1" fill="#ffffff"/>
    <rect x="4" y="13" width="3" height="2" fill="#a64810"/>
    <rect x="9" y="13" width="3" height="2" fill="#a64810"/>
  </svg>`,
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="4" y="1" width="2" height="2" fill="#ffd63e"/>
    <rect x="7" y="1" width="2" height="2" fill="#ffd63e"/>
    <rect x="10" y="1" width="2" height="2" fill="#ffd63e"/>
    <rect x="4" y="13" width="2" height="2" fill="#ffd63e"/>
    <rect x="7" y="13" width="2" height="2" fill="#ffd63e"/>
    <rect x="10" y="13" width="2" height="2" fill="#ffd63e"/>
    <rect x="1" y="4" width="2" height="2" fill="#ffd63e"/>
    <rect x="1" y="7" width="2" height="2" fill="#ffd63e"/>
    <rect x="1" y="10" width="2" height="2" fill="#ffd63e"/>
    <rect x="13" y="4" width="2" height="2" fill="#ffd63e"/>
    <rect x="13" y="7" width="2" height="2" fill="#ffd63e"/>
    <rect x="13" y="10" width="2" height="2" fill="#ffd63e"/>
    <rect x="3" y="3" width="10" height="10" fill="#1a843c"/>
    <rect x="4" y="4" width="8" height="8" fill="#0c0e18"/>
    <rect x="8" y="4" width="3" height="2" fill="#ffd63e"/>
    <rect x="6" y="6" width="4" height="2" fill="#ffd63e"/>
    <rect x="7" y="7" width="4" height="2" fill="#ffffff"/>
    <rect x="6" y="9" width="3" height="2" fill="#ffd63e"/>
    <rect x="5" y="11" width="2" height="1" fill="#40e0ec"/>
  </svg>`,
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="1" y="1" width="3" height="3" fill="#ffd63e"/>
    <rect x="3" y="3" width="2" height="2" fill="#ffffff"/>
    <rect x="12" y="1" width="3" height="3" fill="#ffd63e"/>
    <rect x="11" y="3" width="2" height="2" fill="#ffffff"/>
    <rect x="2" y="12" width="2" height="3" fill="#ffffff"/>
    <rect x="12" y="12" width="2" height="3" fill="#ffffff"/>
    <rect x="3" y="3" width="10" height="7" fill="#22c2a6"/>
    <rect x="4" y="10" width="8" height="3" fill="#22c2a6"/>
    <rect x="6" y="13" width="4" height="2" fill="#126c5e"/>
    <rect x="4" y="4" width="8" height="6" fill="#0c0e18"/>
    <rect x="7" y="4" width="2" height="7" fill="#ffd63e"/>
    <rect x="5" y="6" width="6" height="2" fill="#ffd63e"/>
    <rect x="7" y="6" width="2" height="2" fill="#40e0ec"/>
  </svg>`,
  // 7: Warp Drift (Retro Vanguard Star Cruiser + Ringed Planet in Deep Space)
  pxIconSvg([
    "KKKKKKKKKKKKKKKK",
    "KWKKKKKKKKKKcBYK",
    "KKKKKKWKKKKBBYBK",
    "KKKKKSWSKKKYBBbK",
    "KKKcKSWSKcKYbbKK",
    "KKKSKWcWKSKKKKKK",
    "KKKDKScSKDKKKKWK",
    "KKDRSWBWSRDKKKKK",
    "KSRSWWSWWSRSKKYK",
    "KYDDSWDWSDDYKKKK",
    "KDKKDSKSDKKDKKKK",
    "KKKKOWKWOKKKcKKK",
    "KKKKRYKYRKKKKKKK",
    "KKWKKOKOKKKKKKWK",
    "KKKKKRKRKKKKKKKK",
    "KKKKKKKKKKKKKKKK",
  ], "K"),
  // 8: Night Heist (Masked Midnight Burglar + Sparkling Crown Diamond)
  pxIconSvg([
    "bbbbbbbbbbbbbbbb",
    "bbKKKKKKbbbbWbbb",
    "bKDDDDDDKbbWcWbb",
    "bKDDDDDDKbcWWWcb",
    "bKCCCCCCKbcWcWcb",
    "bKWKKKKWKbbcccbb",
    "bKCCCCCCKbbbcbbb",
    "bbKCCCCKbbbbbbbb",
    "bKKKKKKKKbbYYbbb",
    "KDSWWWWSDKbYYbbb",
    "KDDDDDDDDKbyybbb",
    "KDSWWWWSDKbbbbbb",
    "KDDDDDDDDKbbbbbb",
    "bKKKKKKKKbbbbbbb",
    "bbbbbbbbbbbbbbbb",
    "bbbbbbbbbbbbbbbb",
  ], "b"),
  // 9: Hero Story (Pixel-Art Anime Hero + Crimson Dragon)
  pxIconSvg([
    "ccccccccYccYcccc",
    "cccccccKRYKYKccc",
    "ccccccKRRRRRRKcc",
    "cccccKRRRYWRRRKc",
    "cccccKRRRRRRRRRK",
    "cKbKccKKOORRRrRK",
    "KbbbKccKWWKRRrRK",
    "KCCCbKccKKKRRrrK",
    "KCCKCKcYccKRYYRK",
    "KCCCCKYYccKRYyRK",
    "cKKKKKYWccKRRRRK",
    "KRKBBKYKcccKRRKc",
    "KRKBBKKccccKRRKc",
    "cKKbbKccccccKKcc",
    "GGKKKKGGGGGGGGGG",
    "gGGGGgGGGGGGGGGg",
  ], "c"),
  // 10: Nova Wing (High-Def 3D Swept-Delta Starfighter over Valkyrie Ocean)
  pxIconSvg([
    "bbbbbbbKKbbbbYYb",
    "bbbbbbKWWKbbYYYb",
    "bbGbbbKWWKbbbYYb",
    "bbGbbKWWWWKbbGbb",
    "bbGbbKWccWKbbGbb",
    "bbbbbKWccWKbbbbb",
    "bbbbKKWSSWKKbbbb",
    "bbbKBBWWWWBBKbbb",
    "bbKBBBWWWWBBBKbb",
    "bKWWBBWWWWBBWWKb",
    "KWWWBBWSSWBBWWWK",
    "KSSKKBWKKWBKKSSK",
    "KKKKKKYOOYKKKKKK",
    "BBBBbKKOYKKbBBBB",
    "BBcBBBKYYKBBcBBB",
    "bbbbBBBBBBBBbbbb",
  ], "b"),
  // 11: Botanica 3D (Lush Sunlit Potted Plant in Terracotta Planter + Water Drop)
  pxIconSvg([
    "cccccccccccYYccc",
    "ccKKKcccccYYYYcc",
    "cKGGGKccKKcYYccc",
    "cKGgGGKKGGKccccc",
    "ccKGGgKGGgKccKcc",
    "cccKggKGgKccKcKc",
    "ccKKKggKKccKWcKc",
    ".KGGgKggKKccKKcc",
    ".KGGgKgKGGKccccc",
    "..KKKgKgGGKccccc",
    "..KOOOOOOOOOK...",
    "..KOOOoOOOOOK...",
    "...KOOoOOOOK....",
    "...KOOoOOOOK....",
    "....KOOOOOK.....",
    "...KKKKKKKKK....",
  ], "c"),
  // 12: Disco Drop (Sparkling 3D Chrome Disco Ball + Neon Circular Tetris Arcs)
  pxIconSvg([
    "KKKKKccccccKKKKK",
    "KKKccKKKKKKYYKKK",
    "KKcKKWKKKKKKYYKK",
    "KcKKKWWKSSKKKYYK",
    "KcKKKSWSWWSKKKYK",
    "KKKKKWSWSWSKKKKK",
    "KRKKKSWSSWSKKGKK",
    "KRKKKWSWWWSKKGKK",
    "KRKKKSSWSWSKKGKK",
    "KRKKKKSSDSKKKGKK",
    "KKKKKKKSSKKKKGKK",
    "KOKKKKKKKKKKKGKK",
    "KOOKKKWKKKWKKOKK",
    "KKOOKKKKKKKOOKKK",
    "KKKOOOKKKOOOKKKK",
    "KKKKKRRRRRKKKKKK",
  ], "K"),
  // 13: Ping Pong (Retro Arcade Table Tennis Paddle, Dashed Net & Glowing Ball)
  pxIconSvg([
    "KKKKKKKKKKKKKKKK",
    "KggggggKgggggggK",
    "KggggKKKKKgggggK",
    "KgggKRRRRRKggWWK",
    "KggKRRRRRRRKWWWK",
    "KggKRRRRRRRKWWKK",
    "KggKRRRRRRRKgggK",
    "KWWKRRRRRRKWWWWK",
    "KgggKRRRRKgggggK",
    "KggggKKKKggggggK",
    "KgggggKOOKgggggK",
    "KggggggKOOKggggK",
    "KgggggggKOOKgggK",
    "KggBBBBBBKKggggK",
    "KggggggKgggggggK",
    "KKKKKKKKKKKKKKKK",
  ], "K"),
  // 14: Hamster Skies (Cute Hamster-Ball Pilot & Bluejay Bird in Starry Sky)
  pxIconSvg([
    "bbbbbbbbbbbbbbbb",
    "bWbbbccccbbbbbWb",
    "bbbbccKKccbbbbbb",
    "bbbKcObbOcKbbBbb",
    "bbKcOOOOOOcKBBBb",
    "bbKcORWOROcKBYBb",
    "bbKcOCCCCCcKBBbb",
    "bbKcOCCCCOcKbBbb",
    "bbbKcOOOOcKbbbbb",
    "bROObbccbbbbbWbb",
    "RYObbbbbbbbbbbbb",
    "bbbWbbbbYYYYbbbb",
    "bbbbbbbYYYYYYbbb",
    "bbbbbbYYKYYOYYbb",
    "bbbbbbbYYYYYYbbb",
    "bbbbbbbbbbbbbbbb",
  ], "b"),
  // 15: Vent Buddy (Smiling Pac-Man Emotional Support Buddy + Voice Waves + Heart)
  pxIconSvg([
    "bbbbbbRbbRbbbbbb",
    "bbbbbRRRRRRbbbbb",
    "bbbbbbRRRRbbbbbb",
    "bbbbbbbRRbbbbbbb",
    "bbbbbKKKKKKbbbbb",
    "bcbdKYYYYYYKdbcb",
    "cbKKYYYYYYYYKKbc",
    "cbKYKWKYYKWKYKbc",
    "cbKYKKKYYKKKYKbc",
    "cbKRYKYYYYKYRKbc",
    "cbKYYYKYYKYYYKbc",
    "bcbdKYYKKYYKdbcb",
    "bbbbKYYYYYYyKbbb",
    "bbbbbKYYYYyKbbbb",
    "bbbbbbKKKKKbbbbb",
    "bbbbbbbbbbbbbbbb",
  ], "b"),
  // 16: Paw Pounce (Top-Down Cat-Play Mouse with Pink Ears & Curling Tail)
  pxIconSvg([
    "CCCCCCCCCCCCCCCC",
    "CCCCCCKKKKCCCCCC",
    "CCCCCCKRRKCCCCCC",
    "CCCCKSKSSKSKCCCC",
    "CCKKKSSSSSSKKKCC",
    "CKRRKSSWWSSKRRKC",
    "CKRRKSSWWSSKRRKC",
    "CCKKKSSSSSSKKKCC",
    "CCCCKSSWWSSKCCCC",
    "CCCCKSSSSDSKCCCC",
    "CCCCCKSDDDKCCCCC",
    "CCCCCCKKKKCCCCCC",
    "CCCCCCCKRRKCCCCC",
    "CCCCCCCCKRRKCCCC",
    "CCCCCCCKRRKCCCCC",
    "CCCCCCKRRKCCCCCC",
  ], "C"),
  // 17: Game Demo (Photorealistic 3D Chrome Orb & 24K Gold Ring over Marble Checker)
  pxIconSvg([
    "bbbbbbbbbbbbbbbb",
    "bbbbBBccBBBBbbbb",
    "bbBBcKKKKcBBYbbb",
    "bbBcKWWWWKcBYybb",
    "bbBKWWccWWKBybbb",
    "bbBKWccccWKbbbbb",
    "bbBKcBBBBcKbbbbb",
    "bYYKBBddBBKbbbbb",
    "YyyKBBBBbBKYYbbb",
    "bbYKKddddKKyyYbb",
    "bbbYYKKKKYYYbbbb",
    "bDDbbYYYYbbDDbbb",
    "WWDWWDDWWDDWWDWW",
    "DDWDDWWDDWWDDWDD",
    "WWDWWccWWDDWWDWW",
    "DDWDDccDDWWDDWDD",
  ], "b"),
  // 18: Pocket Watch (24K Gold Grand Complication Mechanical Pocket Watch w/ Crown, Bow & Blued Hands)
  pxIconSvg([
    "KKKKKYYYYYYKKKKK",
    "KKKKYKKKKKKYKKKK",
    "KKKKYKYYYYKYKKKK",
    "KKKKKYYYYYYKKKKK",
    "KKKYYYYYYYYYYKKK",
    "KKYYKKbYYbKKYYKK",
    "KYYKOYKbbKYSKYYK",
    "KYKOOYKKKKYSWKYK",
    "KYKKBKKRRKKBKKYK",
    "KYKSWKBKKBKYOKYK",
    "KYYKSKYYYYKOYKYY",
    "KKYYKKYKKYKKYYKK",
    "KKKYYYYYYYYYYKKK",
    "KKKKyyyyyyyyKKKK",
    "KKKKKKKKKKKKKKKK",
    "KKKKKKKKKKKKKKKK",
  ], "K"),
  // 19: Bomb Blitz (Retro Chibi Bomber, Sizzling Cartoon Bomb & Blazing Cross Flame)
  pxIconSvg([
    "ggggggggggYggYgg",
    "gGGGGGGGGGgWYggG",
    "gGggKKggggYOWYgG",
    "gGgKWWKgggYOKggG",
    "gGKWWWWKggKKKggG",
    "gGKCKCKKgKDDDKgG",
    "gGgKKKKgKDWWDDKg",
    "gGgcWWcgKDWDDDKg",
    "gGgKKKKgKDDDDDKg",
    "gGgROORgKDDDDDKg",
    "gGROYYORKDDDDDKg",
    "gGRYWYORKKDDDKgG",
    "gGROYYORggKKKggG",
    "gGgROORggggggggG",
    "gGGGGGGGGGGGGGGG",
    "gggggggggggggggg",
  ], "g"),
  // 20: Ace Court (2D-HD Emerald Tennis Court, Classic Strung Racket & Glowing Tennis Ball)
  pxIconSvg([
    "gggggggggggggggg",
    "gGWWGGGGGGKKKGGg",
    "gGWGGKKKGGKYWYKg",
    "gGWGKRCRKGYWWYYK",
    "gGWKRWCWRKYYYYYK",
    "gGWKRCWCRKKYYYKg",
    "gGWKRWCWRKGKKKgg",
    "gWWWKRRRKWWSWSWg",
    "gGWGGKRKGGSWSWSg",
    "gGWGGGKoKGGGGGGg",
    "gGWGGGGKoOKGGGGg",
    "gGWGGGGGKoOKGGGg",
    "gGWGGGGGGKoOKGGg",
    "gGWGGGGGGGKKGGGg",
    "gGWWWWWWWWWWWWGg",
    "gggggggggggggggg",
  ], "g"),
];

function esc(s) {
  return String(s ?? "").replace(/[&<>"']/g, (c) => (
    { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]
  ));
}

function fmtSize(bytes) {
  const n = Number(bytes || 0);
  if (!n) return "NOT UPLOADED";
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${Math.ceil(n / 1024)} KB`;
  return `${(n / (1024 * 1024)).toFixed(2)} MB`;
}

function encodeBase64Utf8(obj) {
  const bytes = new TextEncoder().encode(JSON.stringify(obj));
  let bin = "";
  for (const b of bytes) bin += String.fromCharCode(b);
  return btoa(bin);
}

async function computeFileSha256(file) {
  if (!crypto?.subtle) return "";
  const buf = await file.arrayBuffer();
  const hash = await crypto.subtle.digest("SHA-256", buf);
  return Array.from(new Uint8Array(hash)).map((b) => b.toString(16).padStart(2, "0")).join("");
}

function showAlert(elId, type, msg) {
  const el = document.getElementById(elId);
  el.className = `alert show ${type}`;
  el.innerHTML = msg;
}

function hideAlert(elId) {
  const el = document.getElementById(elId);
  el.className = "alert";
  el.textContent = "";
}

function renderShelf(cat) {
  const grid = document.getElementById("cart-grid");
  const games = cat.games || [];
  document.getElementById("tab-count-games").textContent = games.length;
  document.getElementById("lib-ver").textContent = `v${cat.library_version || "1.0.0"}`;
  document.getElementById("server-url").textContent = cat.server_url || location.origin;
  document.getElementById("storage-mode").textContent = cat.storage_mode || "vercel-blob";
  document.getElementById("min-pass-len").textContent = String(cat.min_passcode_length || 24);

  const pinsHtml = "<i></i>".repeat(12);
  grid.innerHTML = games.map((g) => `
    <article class="cart-card" data-id="${esc(g.id)}" style="--shell:${esc(g.shell_hex)};--shell-dk:${esc(g.shell_dark)}">
      ${g.is_new_update ? `<span class="cart-new-badge">NEW UPDATE!</span>` : ""}
      <div class="cart-shell">
        <div class="cart-ribs"><span></span><span></span><span></span></div>
        <div class="cart-sticker">
          <div class="sticker-bar">
            <span>${esc(g.players || "1P")}</span>
            <span class="sticker-ver">v${esc(g.version)}</span>
          </div>
          <div class="sticker-art">${ICONS_SVG[(g.icon || 0) % ICONS_SVG.length]}</div>
          <div class="sticker-title">
            ${esc(g.name.toUpperCase())}
            <span class="sticker-sub">${esc(g.genre)}</span>
          </div>
        </div>
        <div class="cart-arrow"></div>
      </div>
      <div class="cart-pins">${pinsHtml}</div>
      <div class="cart-meta">
        <p class="cart-tagline">${esc(g.tagline)}</p>
        <div class="cart-pills">
          <span class="pill ${g.available ? "ok" : "warn"}">${g.available ? fmtSize(g.size) : "UPLOAD NEEDED"}</span>
          <span class="pill">${esc(g.updated_at || "")}</span>
        </div>
        ${g.available ? `
          <div class="cart-dl-row">
            <a class="btn-dl" href="${esc(g.bin_url)}" onclick="event.stopPropagation()">DOWNLOAD .BIN</a>
          </div>
        ` : ""}
      </div>
    </article>
  `).join("");

  grid.querySelectorAll(".cart-card").forEach((el) => {
    el.addEventListener("click", () => openGameModal(el.dataset.id));
  });

  const libBanner = document.getElementById("lib-banner");
  if (cat.library_available) {
    libBanner.style.display = "flex";
    libBanner.innerHTML = `
      <div>
        <strong style="color:var(--gold)">RETRO CARTRIDGE LIBRARY OS v${esc(cat.library_version)}</strong>
        <p class="muted" style="margin-top:4px">Permanent watch launcher firmware (${fmtSize(cat.library_size)}) &middot; SHA-256: <code>${esc((cat.library_sha256 || "").slice(0, 16))}...</code></p>
      </div>
      <a class="btn-dl" href="${esc(cat.library_bin_url)}">DOWNLOAD LIBRARY.BIN</a>
    `;
  } else {
    libBanner.style.display = "none";
  }
}

function renderFiles(cat) {
  const files = cat.files || [];
  document.getElementById("tab-count-files").textContent = files.length;
  const q = (document.getElementById("file-search").value || "").trim().toLowerCase();
  const filtered = q
    ? files.filter((f) =>
        `${f.title} ${f.filename} ${f.category} ${f.description} ${f.version}`.toLowerCase().includes(q)
      )
    : files;

  const grid = document.getElementById("files-grid");
  if (!filtered.length) {
    grid.innerHTML = `<div class="file-card"><p class="muted">${
      files.length ? "No downloads match your search." : "No shared files uploaded yet. Authorized admins can publish files from the Upload Studio tab."
    }</p></div>`;
    return;
  }

  grid.innerHTML = filtered.map((f) => `
    <article class="file-card">
      <div class="file-card-head">
        <h3 class="file-title">${esc(f.title)}</h3>
        <span class="file-cat">${esc(f.category || "DOWNLOAD")}</span>
      </div>
      ${f.description ? `<p class="file-desc">${esc(f.description)}</p>` : ""}
      <div class="file-meta-row">
        <span class="pill ok">${fmtSize(f.size)}</span>
        <span class="pill">v${esc(f.version || "1.0.0")}</span>
        <span class="pill">${esc(f.filename)}</span>
        <span class="pill">${esc(f.date || "")}</span>
      </div>
      ${f.sha256 ? `<div class="file-sha">SHA-256: ${esc(f.sha256)}</div>` : ""}
      <div class="file-actions">
        <a class="btn-dl" href="${esc(f.download_url)}">DOWNLOAD FILE</a>
      </div>
    </article>
  `).join("");
}

function renderManageList(cat) {
  const el = document.getElementById("manage-list");
  const rows = [];
  for (const f of cat.files || []) {
    rows.push(`
      <div class="manage-row">
        <div>
          <strong>${esc(f.title)}</strong>
          <div class="meta">FILE &middot; ${esc(f.filename)} &middot; ${fmtSize(f.size)}</div>
        </div>
        <div style="display:flex;gap:6px">
          <a class="btn-mini" style="text-decoration:none" href="${esc(f.download_url)}">DL</a>
          <button class="btn-danger" data-del-kind="file" data-del-id="${esc(f.id)}">DELETE</button>
        </div>
      </div>
    `);
  }
  for (const g of cat.games || []) {
    if (!g.available) continue;
    rows.push(`
      <div class="manage-row">
        <div>
          <strong>${esc(g.name)} v${esc(g.version)}</strong>
          <div class="meta">CARTRIDGE &middot; ${esc(g.id)}.bin &middot; ${fmtSize(g.size)}</div>
        </div>
        <div style="display:flex;gap:6px">
          <a class="btn-mini" style="text-decoration:none" href="${esc(g.bin_url)}">DL</a>
          <button class="btn-danger" data-del-kind="game" data-del-id="${esc(g.id)}">REMOVE</button>
        </div>
      </div>
    `);
  }
  el.innerHTML = rows.length ? rows.join("") : `<p class="muted">No uploaded items in storage yet.</p>`;

  el.querySelectorAll("[data-del-id]").forEach((btn) => {
    btn.addEventListener("click", async () => {
      const kind = btn.dataset.delKind;
      const id = btn.dataset.delId;
      if (!confirm(`Delete ${kind} "${id}" from public downloads?`)) return;
      btn.disabled = true;
      const res = await fetch("/api/items", {
        method: "DELETE",
        headers: { "Content-Type": "application/json", "X-Upload-Passcode": PASSCODE },
        body: JSON.stringify({ kind, id }),
      });
      const data = await res.json();
      if (!res.ok) {
        showAlert("upload-alert", "err", esc(data.error || "Delete failed"));
        btn.disabled = false;
        return;
      }
      showAlert("upload-alert", "ok", `Deleted ${esc(kind)} <strong>${esc(id)}</strong>.`);
      await refreshAll();
    });
  });
}

function openGameModal(id) {
  if (!CATALOG) return;
  const g = CATALOG.games.find((x) => x.id === id);
  if (!g) return;
  const body = document.getElementById("modal-body");
  const devNotes = (g.device_notes || []).map((n) => `<div>* ${esc(n)}</div>`).join("");
  const whatsNew = (g.whats_new || []).map((n) => `<li>${esc(n)}</li>`).join("");
  const hist = (g.history || []).map((h) => `
    <div class="update-item" style="--shell:${esc(g.shell_hex)}">
      <div class="update-head">
        <span class="update-ver">v${esc(h.version)}</span>
        <span class="update-title">${esc(h.title || "")}</span>
        <span class="update-date">${esc(h.date || "")}</span>
      </div>
      <ul>${(h.changes || []).map((c) => `<li>${esc(c)}</li>`).join("")}</ul>
    </div>
  `).join("");

  body.innerHTML = `
    <div class="modal-header" style="--shell:${esc(g.shell_hex)}">
      <div class="modal-icon-box">${ICONS_SVG[(g.icon || 0) % ICONS_SVG.length]}</div>
      <div>
        <h2 style="margin:0;color:var(--gold)">${esc(g.name.toUpperCase())} <span class="update-ver">v${esc(g.version)}</span></h2>
        <p class="muted" style="margin:4px 0 8px">${esc(g.tagline)}</p>
        <div class="cart-pills" style="justify-content:flex-start">
          <span class="pill">${esc(g.genre)}</span>
          <span class="pill ${g.available ? "ok" : "warn"}">${g.available ? fmtSize(g.size) : "NOT UPLOADED"}</span>
          <span class="pill">ID: ${esc(g.id)}</span>
        </div>
      </div>
    </div>
    <div class="modal-section">
      <h4>WHAT'S NEW IN v${esc(g.version)}</h4>
      <ul style="margin:0;padding-left:18px;font-size:0.84rem;color:var(--cream)">${whatsNew}</ul>
    </div>
    <div class="modal-section">
      <h4>ON-WATCH CARTRIDGE DISPLAY PREVIEW</h4>
      <div class="watch-preview">
        <div style="color:var(--gold);margin-bottom:4px">WHAT'S NEW:</div>
        ${devNotes}
      </div>
    </div>
    <div class="modal-section">
      <h4>FIRMWARE SHA-256 CHECKSUM</h4>
      <div class="sha-box">${esc(g.sha256 || "Not uploaded yet")}</div>
    </div>
    <div class="modal-section">
      <h4>VERSION HISTORY</h4>
      <div class="updates-list">${hist}</div>
    </div>
    <div class="modal-actions">
      ${g.available ? `<a class="btn-dl" href="${esc(g.bin_url)}">DOWNLOAD .BIN (${fmtSize(g.size)})</a>` : ""}
      <button class="btn-retro" id="modal-close-btn">CLOSE</button>
    </div>
  `;
  body.querySelector("#modal-close-btn").addEventListener("click", () => {
    document.getElementById("modal").classList.remove("open");
  });
  document.getElementById("modal").classList.add("open");
}

async function loadUpdates() {
  const res = await fetch("/api/updates");
  const data = await res.json();
  const list = data.updates || [];
  document.getElementById("tab-count-updates").textContent = list.filter((u) => u.is_latest).length;
  document.getElementById("updates-list").innerHTML = list.map((u) => `
    <div class="update-item" style="--shell:${esc(u.shell_hex)}">
      <div class="update-head">
        <span class="update-game">${esc(u.game_name.toUpperCase())}</span>
        <span class="update-ver">v${esc(u.version)}</span>
        ${u.is_latest ? `<span class="update-latest">LATEST</span>` : ""}
        <span class="update-date">${esc(u.date)}</span>
      </div>
      <div class="update-title">${esc(u.title)}</div>
      <ul>${(u.changes || []).map((c) => `<li>${esc(c)}</li>`).join("")}</ul>
    </div>
  `).join("");
}

async function refreshAll() {
  const res = await fetch("/api/catalog.json");
  CATALOG = await res.json();
  renderShelf(CATALOG);
  renderFiles(CATALOG);
  renderManageList(CATALOG);
  await loadUpdates();
}

function setUnlocked(unlocked) {
  document.getElementById("upload-locked").style.display = unlocked ? "none" : "block";
  document.getElementById("upload-unlocked").style.display = unlocked ? "block" : "none";
  const badge = document.getElementById("tab-lock-badge");
  badge.textContent = unlocked ? "OPEN" : "LOCKED";
  badge.style.color = unlocked ? "var(--green)" : "var(--cyan)";
}

async function verifyAndUnlock(code, silent = false) {
  if (!silent) hideAlert("auth-alert");
  const res = await fetch("/api/auth", {
    method: "POST",
    headers: { "X-Upload-Passcode": code },
  });
  const data = await res.json();
  if (!res.ok || !data.ok) {
    PASSCODE = "";
    sessionStorage.removeItem("rcv_passcode");
    setUnlocked(false);
    if (!silent) showAlert("auth-alert", "err", esc(data.error || "Passcode rejected."));
    return false;
  }
  PASSCODE = code;
  sessionStorage.setItem("rcv_passcode", code);
  setUnlocked(true);
  if (!data.can_write) {
    showAlert("upload-alert", "info", "Passcode verified! Connect a Vercel Blob Store (<code>BLOB_READ_WRITE_TOKEN</code>) in Vercel Storage settings to persist uploads.");
  }
  return true;
}

function setSelectedFile(file) {
  SELECTED_FILE = file || null;
  const label = document.getElementById("dropzone-label");
  if (!SELECTED_FILE) {
    label.innerHTML = `<strong>Click or drop a file here</strong><br><span class="muted">SHA-256 checksum is automatically computed and verified on upload.</span>`;
    return;
  }
  label.innerHTML = `<strong>${esc(SELECTED_FILE.name)}</strong><br><span class="muted">${fmtSize(SELECTED_FILE.size)} &middot; ${esc(SELECTED_FILE.type || "application/octet-stream")}</span>`;
  if (UPLOAD_MODE === "file" && !document.getElementById("f-title").value.trim()) {
    document.getElementById("f-title").value = SELECTED_FILE.name.replace(/\.[^.]+$/, "");
  }
}

function uploadWithProgress(url, headers, body, onPct) {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open("POST", url);
    for (const [k, v] of Object.entries(headers)) xhr.setRequestHeader(k, v);
    xhr.upload.onprogress = (ev) => {
      if (ev.lengthComputable) onPct(Math.round((ev.loaded / ev.total) * 100));
    };
    xhr.onload = () => {
      let json = {};
      try { json = JSON.parse(xhr.responseText || "{}"); } catch {}
      resolve({ ok: xhr.status >= 200 && xhr.status < 300, status: xhr.status, data: json });
    };
    xhr.onerror = () => reject(new Error("Network error during upload"));
    xhr.send(body);
  });
}

async function handlePublish() {
  hideAlert("upload-alert");
  if (!PASSCODE) return setUnlocked(false);
  if (!SELECTED_FILE) return showAlert("upload-alert", "err", "Choose a file first.");

  const btn = document.getElementById("publish-btn");
  const pWrap = document.getElementById("progress-wrap");
  const pBar = document.getElementById("progress-bar");
  btn.disabled = true;
  pWrap.classList.add("show");
  pBar.style.width = "5%";

  try {
    // Large files (> 4 MB) in Shared File mode on Vercel Blob use direct client Blob upload
    if (UPLOAD_MODE === "file" && SELECTED_FILE.size > DIRECT_MAX_BYTES) {
      if (CATALOG?.storage_mode !== "vercel-blob") {
        throw new Error("Files over 4 MB require Vercel Blob storage (BLOB_READ_WRITE_TOKEN).");
      }
      showAlert("upload-alert", "info", "Computing SHA-256 & uploading large file directly to Vercel Blob...");
      const sha = await computeFileSha256(SELECTED_FILE);
      const { upload } = await import("/vendor/blob-client.mjs");
      const title = document.getElementById("f-title").value.trim() || SELECTED_FILE.name;
      const slug = (document.getElementById("f-id").value.trim() || title)
        .toLowerCase().replace(/[^a-z0-9_-]+/g, "-").replace(/^-+|-+$/g, "").slice(0, 48) || "file";
      const safeName = SELECTED_FILE.name.replace(/[^a-zA-Z0-9._-]+/g, "_").replace(/^[^a-zA-Z0-9]+/, "").slice(0, 96) || "upload.bin";
      const blob = await upload(`vault/files/${slug}/${safeName}`, SELECTED_FILE, {
        access: "public",
        handleUploadUrl: "/api/blob-upload",
        headers: { "X-Upload-Passcode": PASSCODE },
        multipart: SELECTED_FILE.size > 16 * 1024 * 1024,
        onUploadProgress: (ev) => {
          pBar.style.width = `${Math.max(10, Math.round(ev.percentage || 0))}%`;
        },
      });
      const res = await fetch("/api/commit", {
        method: "POST",
        headers: { "Content-Type": "application/json", "X-Upload-Passcode": PASSCODE },
        body: JSON.stringify({
          id: slug,
          title,
          category: document.getElementById("f-category").value,
          version: document.getElementById("f-version").value.trim() || "1.0.0",
          description: document.getElementById("f-desc").value.trim(),
          filename: safeName,
          contentType: SELECTED_FILE.type || "application/octet-stream",
          sha256: sha,
          blobUrl: blob.url,
        }),
      });
      const data = await res.json();
      if (!res.ok) throw new Error(data.error || "Failed to publish file metadata");
      pBar.style.width = "100%";
      showAlert("upload-alert", "ok", `Published! Public download link: <a style="color:#fff" href="${esc(data.download_url)}">${esc(location.origin + data.download_url)}</a>`);
      setSelectedFile(null);
      await refreshAll();
      return;
    }

    let meta;
    if (UPLOAD_MODE === "game") {
      const targetVal = document.getElementById("g-target").value;
      const isNew = targetVal === "__new__";
      meta = {
        kind: "game",
        id: isNew ? document.getElementById("g-new-id").value.trim() : targetVal,
        name: isNew ? document.getElementById("g-new-name").value.trim() : "",
        genre: isNew ? document.getElementById("g-new-genre").value.trim() : "",
        players: isNew ? document.getElementById("g-new-players").value.trim() : "",
        version: document.getElementById("g-version").value.trim(),
        deviceNote: document.getElementById("g-dev-note").value.trim(),
        webNote: document.getElementById("g-web-note").value.trim(),
      };
    } else if (UPLOAD_MODE === "library") {
      meta = {
        kind: "library",
        version: document.getElementById("l-version").value.trim(),
      };
    } else {
      meta = {
        kind: "file",
        id: document.getElementById("f-id").value.trim(),
        title: document.getElementById("f-title").value.trim() || SELECTED_FILE.name,
        category: document.getElementById("f-category").value,
        version: document.getElementById("f-version").value.trim() || "1.0.0",
        description: document.getElementById("f-desc").value.trim(),
        filename: SELECTED_FILE.name,
        contentType: SELECTED_FILE.type || "application/octet-stream",
      };
    }

    const res = await uploadWithProgress(
      "/api/upload",
      {
        "Content-Type": "application/octet-stream",
        "X-Upload-Passcode": PASSCODE,
        "X-Upload-Meta": encodeBase64Utf8(meta),
      },
      SELECTED_FILE,
      (pct) => { pBar.style.width = `${Math.max(8, pct)}%`; }
    );

    if (!res.ok) {
      if (res.status === 401) setUnlocked(false);
      throw new Error(res.data?.error || `Upload failed (HTTP ${res.status})`);
    }

    pBar.style.width = "100%";
    const dlUrl = `${location.origin}${res.data.download_url}`;
    showAlert(
      "upload-alert",
      "ok",
      `Uploaded &amp; SHA-256 verified (<code>${esc((res.data.sha256 || "").slice(0, 16))}...</code>)!<br>Public link: <a style="color:#fff" href="${esc(res.data.download_url)}">${esc(dlUrl)}</a>`
    );
    setSelectedFile(null);
    await refreshAll();
  } catch (err) {
    showAlert("upload-alert", "err", esc(err.message || "Upload failed"));
  } finally {
    btn.disabled = false;
    setTimeout(() => pWrap.classList.remove("show"), 900);
  }
}

// Navigation tabs
document.querySelectorAll(".tab").forEach((btn) => {
  btn.addEventListener("click", () => {
    document.querySelectorAll(".tab").forEach((t) => t.classList.remove("active"));
    document.querySelectorAll(".panel").forEach((p) => p.classList.remove("active"));
    btn.classList.add("active");
    document.getElementById(`panel-${btn.dataset.tab}`).classList.add("active");
  });
});

// Upload mode selector
document.querySelectorAll(".mode-pill").forEach((btn) => {
  btn.addEventListener("click", () => {
    document.querySelectorAll(".mode-pill").forEach((p) => p.classList.remove("active"));
    btn.classList.add("active");
    UPLOAD_MODE = btn.dataset.mode;
    document.getElementById("fields-file").style.display = UPLOAD_MODE === "file" ? "block" : "none";
    document.getElementById("fields-game").style.display = UPLOAD_MODE === "game" ? "block" : "none";
    document.getElementById("fields-library").style.display = UPLOAD_MODE === "library" ? "block" : "none";
  });
});

document.getElementById("g-target").addEventListener("change", (e) => {
  document.getElementById("new-game-fields").style.display = e.target.value === "__new__" ? "block" : "none";
});

// Dropzone
const dz = document.getElementById("dropzone");
const fi = document.getElementById("file-input");
dz.addEventListener("click", () => fi.click());
fi.addEventListener("change", () => setSelectedFile(fi.files?.[0]));
dz.addEventListener("dragover", (e) => { e.preventDefault(); dz.classList.add("dragover"); });
dz.addEventListener("dragleave", () => dz.classList.remove("dragover"));
dz.addEventListener("drop", (e) => {
  e.preventDefault();
  dz.classList.remove("dragover");
  if (e.dataTransfer?.files?.[0]) setSelectedFile(e.dataTransfer.files[0]);
});

// Passcode controls
const passInput = document.getElementById("passcode-input");
passInput.addEventListener("input", () => {
  document.getElementById("pass-char-count").textContent = `${passInput.value.length} chars`;
});
passInput.addEventListener("keydown", (e) => {
  if (e.key === "Enter") verifyAndUnlock(passInput.value.trim());
});
document.getElementById("toggle-pass-btn").addEventListener("click", (e) => {
  const show = passInput.type === "password";
  passInput.type = show ? "text" : "password";
  e.target.textContent = show ? "HIDE" : "SHOW";
});
document.getElementById("unlock-btn").addEventListener("click", () => {
  verifyAndUnlock(passInput.value.trim());
});
document.getElementById("lock-btn").addEventListener("click", () => {
  PASSCODE = "";
  passInput.value = "";
  sessionStorage.removeItem("rcv_passcode");
  setUnlocked(false);
});
document.getElementById("publish-btn").addEventListener("click", handlePublish);

// Misc controls
document.getElementById("file-search").addEventListener("input", () => CATALOG && renderFiles(CATALOG));
document.getElementById("refresh-btn").addEventListener("click", refreshAll);
document.getElementById("modal-close").addEventListener("click", () => {
  document.getElementById("modal").classList.remove("open");
});
document.getElementById("modal").addEventListener("click", (e) => {
  if (e.target.id === "modal") document.getElementById("modal").classList.remove("open");
});
document.getElementById("copy-url-btn").addEventListener("click", () => {
  const txt = document.getElementById("server-url").textContent;
  navigator.clipboard?.writeText(txt);
  const b = document.getElementById("copy-url-btn");
  b.textContent = "COPIED!";
  setTimeout(() => (b.textContent = "COPY"), 1200);
});

await refreshAll();
if (PASSCODE) {
  await verifyAndUnlock(PASSCODE, true);
}
// Silently auto-refresh the Web Vault shelf every 30s when idle
setInterval(() => {
  if (!document.hidden && !document.getElementById("modal").classList.contains("open")) {
    refreshAll().catch(() => {});
  }
}, 30000);

// === TOP HOMEPAGE INTERACTIVE WATCH SCREENSHOT SHOWCASE ===
const HERO_SCREENS = [
  {
    id: "library",
    title: "RETRO CARTRIDGE LIBRARY",
    sub: "Scrollable Wi-Fi Shelf & Keep/Delete Save Prompts",
    img: "/previews/library.png",
    dl: "/api/games/library.bin",
    dlLabel: "DOWNLOAD LIBRARY OS .BIN",
  },
  {
    id: "monvale",
    title: "MONSTER VALE v2.4.0",
    sub: "16-Bit Pixel-Art Anime JRPG: 64 Elemental Anime Monsters, 5 Illustrated Biome Arenas, Y-Sorted Woodland Overworld, Hero Tamer & 2P Wager PvP!",
    img: "/previews/monvale.png",
    dl: "/api/games/monvale.bin",
    dlLabel: "DOWNLOAD MONSTER VALE .BIN",
  },
  {
    id: "minigp",
    title: "MINI GP v1.2.0",
    sub: "256-Color Pixel-Art Anime Arcade Karts — 5 Karts, 4 Courses, 2P BLE",
    img: "/previews/minigp.png",
    dl: "/api/games/minigp.bin",
    dlLabel: "DOWNLOAD MINI GP .BIN",
  },
  {
    id: "ringroad",
    title: "RING ROAD v1.4.0",
    sub: "Open-City Heists, Police Chases & 2P Roam/Races",
    img: "/previews/ringroad.png",
    dl: "/api/games/ringroad.bin",
    dlLabel: "DOWNLOAD RING ROAD .BIN",
  },
  {
    id: "lamplight",
    title: "LAMPLIGHT v1.2.0",
    sub: "Classic Pixel JRPG Adventure & 2P Co-Op Battles",
    img: "/previews/lamplight.png",
    dl: "/api/games/lamplight.bin",
    dlLabel: "DOWNLOAD LAMPLIGHT .BIN",
  },
  {
    id: "chomp",
    title: "CHOMP PET v1.3.0",
    sub: "Voice-Interactive Virtual Pet with 20+ Hilarious Antics",
    img: "/previews/chomp.png",
    dl: "/api/games/chomp.bin",
    dlLabel: "DOWNLOAD CHOMP .BIN",
  },
  {
    id: "gigawatt",
    title: "GIGAWATT v1.2.1",
    sub: "Cyberpunk City & Underground AI: Trump, JD Vance, Elon & Jensen, Terminators, Robo-Taxis, GPUs & Princess Alice!",
    img: "/previews/gigawatt.png",
    dl: "/api/games/gigawatt.bin",
    dlLabel: "DOWNLOAD GIGAWATT .BIN",
  },
  {
    id: "cryptrush",
    title: "CRYPT RUSH v1.1.0",
    sub: "Fast-Paced 1-2P BLE Dungeon Crawler: Gyro Flight, Tap Attack, Fog-of-War Map, 4 Hero Roles & 32 Unlockable Gear!",
    img: "/previews/cryptrush.png",
    dl: "/api/games/cryptrush.bin",
    dlLabel: "DOWNLOAD CRYPT RUSH .BIN",
  },
  {
    id: "warpdrift",
    title: "WARP DRIFT v1.1.0",
    sub: "1-2P BLE Space Combat Roguelike: Detailed 19x19 Retro Pixel Starships, Gravity Whip, Splitting Rocks, 5-Sector Map & 1v1 Duel!",
    img: "/previews/warpdrift.png",
    dl: "/api/games/warpdrift.bin",
    dlLabel: "DOWNLOAD WARP DRIFT .BIN",
  },
  {
    id: "nightheist",
    title: "NIGHT HEIST v1.0.0",
    sub: "Isometric 3D Retro Stealth Burglary Puzzle: Search 7 Escalating Homes, Mansions, Museums & Vaults, Crack Safes, Cut Lasers & Escape!",
    img: "/previews/nightheist.png",
    dl: "/api/games/nightheist.bin",
    dlLabel: "DOWNLOAD NIGHT HEIST .BIN",
  },
  {
    id: "isekai",
    title: "HERO STORY v1.1.0",
    sub: "16-Bit Pixel-Art Anime Comedy Reflex Story: 12 Illustrated Episodes from Ramen Crosswalk & Useless Goddess to Crimson Mecha-Dragon Boss + 12 Slapstick Fail Gags!",
    img: "/previews/isekai.png",
    dl: "/api/games/isekai.bin",
    dlLabel: "DOWNLOAD HERO STORY .BIN",
  },
  {
    id: "novawing",
    title: "NOVA WING v1.1.0",
    sub: "Dual-Core High-Def 232x232 3D Rail-Shooter: Classic 90s COLORMAP[34][256] Lighting, 14 Full-Color 64x64 Sci-Fi Textures, 16px Perspective-Correct UV Engine, Painted SKY Panoramas, 4 Sectors & Dreadnought Bosses!",
    img: "/previews/novawing.png",
    dl: "/api/games/novawing.bin",
    dlLabel: "DOWNLOAD NOVA WING .BIN",
  },
  {
    id: "botanica",
    title: "BOTANICA 3D v1.0.1",
    sub: "Native 464x464 16-Bit True-Color 3D Living Potted Plant Studio: Tap to Water, 6-Axis Gyro Tilt-Orbit Camera, 4 Realistic 3D Species (Monstera, Sakura, Sunflower, Orchid) & 4 Designer Planters!",
    img: "/previews/botanica.png",
    dl: "/api/games/botanica.bin",
    dlLabel: "DOWNLOAD BOTANICA 3D .BIN",
  },
  {
    id: "ventbuddy",
    title: "VENT BUDDY v1.1.0",
    sub: "Silent Visual Emotional Support Buddy: Passively Listens to Your Voice Tone & Volume via On-Device YIN + TEO Affective DSP, 2nd-Button Live Algorithm Tuner & 32 Funny Visual Cheer-Up Antics!",
    img: "/previews/ventbuddy.png",
    dl: "/api/games/ventbuddy.bin",
    dlLabel: "DOWNLOAD VENT BUDDY .BIN",
  },
  {
    id: "pawpounce",
    title: "PAW POUNCE v1.1.0",
    sub: "Top-Down Cat-Play Mouse Chase: Realistic Mouse with 10-Segment Whipping Tail Scurries, Freezes & Peeks from 6 Rim Burrows; Swat It to Squeak & Hide for a Few Seconds Before Returning!",
    img: "/previews/pawpounce.png",
    dl: "/api/games/pawpounce.bin",
    dlLabel: "DOWNLOAD PAW POUNCE .BIN",
  },
  {
    id: "gamedemo",
    title: "GAME DEMO v1.0.0",
    sub: "Native 464×464 Retina PBR 3D Showcase: Path-Traced Studio MatCaps + 64-Ray Baked AO (2,160-Tri Aurelia Sculpture, NASA Blue Marble Earth, Living 3D Swiss Tourbillon & Snell Crystal Orbs)!",
    img: "/previews/gamedemo.png",
    dl: "/api/games/gamedemo.bin",
    dlLabel: "DOWNLOAD GAME DEMO .BIN",
  },
  {
    id: "pocketwatch",
    title: "POCKET WATCH v1.0.0",
    sub: "Native 464×464 Mechanical 3D Grand Complication Pocket Watch: 6-Axis Gyro 3D Tilt View, Multi-Layer Meshing Involute Gears, Exhibition Caseback, Accurate Time, Date, Astronomical Moonphase & Ocean Tide!",
    img: "/previews/pocketwatch.png",
    dl: "/api/games/pocketwatch.bin",
    dlLabel: "DOWNLOAD POCKET WATCH .BIN",
  },
  {
    id: "bombblitz",
    title: "BOMB BLITZ v1.0.0",
    sub: "16-Bit Retro Multiplayer Bomberman Arena: 1-2P Wireless BLE Watch-to-Watch VS & Co-Op, 4-Bomber Battle Royale, Chain Explosions, Bomb Kick, 6 Power-Ups, Sudden Death Spiral Walls & 4 Retro Themes!",
    img: "/previews/bombblitz.png",
    dl: "/api/games/bombblitz.bin",
    dlLabel: "DOWNLOAD BOMB BLITZ .BIN",
  },
  {
    id: "acecourt",
    title: "ACE COURT v1.6.1",
    sub: "Native 464x464 Retro 16-Bit Tennis: 1P 3-Stage Grand Slam Cup, 2P Wireless BLE Watch-to-Watch & 2P Tabletop across London Grass, Paris Clay & Tokyo Neon Night with 100 Hz gyro & auto-return!",
    img: "/previews/acecourt.png",
    dl: "/api/games/acecourt.bin",
    dlLabel: "DOWNLOAD ACE COURT .BIN",
  },
];

let heroIdx = 0;
let heroPlaying = true;
let heroTimer = null;

function setHeroScreen(idx) {
  heroIdx = ((idx % HERO_SCREENS.length) + HERO_SCREENS.length) % HERO_SCREENS.length;
  const s = HERO_SCREENS[heroIdx];
  const img = document.getElementById("hero-screen-img");
  if (img) img.src = s.img;
  const t = document.getElementById("hero-screen-title");
  if (t) t.textContent = s.title;
  const sub = document.getElementById("hero-screen-sub");
  if (sub) sub.textContent = s.sub;
  const dl = document.getElementById("hero-dl-btn");
  if (dl) {
    dl.href = s.dl;
    dl.textContent = s.dlLabel;
  }
  document.querySelectorAll("#hero-screen-pills .wpill").forEach((b) => {
    b.classList.toggle("active", Number(b.dataset.idx) === heroIdx);
  });
}

function resetHeroTimer() {
  if (heroTimer) clearInterval(heroTimer);
  if (heroPlaying) {
    heroTimer = setInterval(() => setHeroScreen(heroIdx + 1), 3600);
  }
}

document.querySelectorAll("#hero-screen-pills .wpill").forEach((b) => {
  b.addEventListener("click", () => {
    setHeroScreen(Number(b.dataset.idx));
    resetHeroTimer();
  });
});

document.getElementById("watch-screen-frame")?.addEventListener("click", () => {
  setHeroScreen(heroIdx + 1);
  resetHeroTimer();
});

document.getElementById("watch-btn-next")?.addEventListener("click", () => {
  setHeroScreen(heroIdx + 1);
  resetHeroTimer();
});

document.getElementById("watch-btn-play")?.addEventListener("click", () => {
  heroPlaying = !heroPlaying;
  resetHeroTimer();
});

setHeroScreen(0);
resetHeroTimer();
