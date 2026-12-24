// Retro Cartridge Vault — Web UI Client
let CATALOG = null;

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

// Crisp 16x16 pixel-art SVGs matching the watch's exact retro cartridge icons!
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
  // 1: Mini GP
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
  // 2: Ring Road
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="2" y="5" width="12" height="7" fill="#3a86f2"/>
    <rect x="4" y="3" width="8" height="4" fill="#40e0ec"/>
    <rect x="3" y="12" width="3" height="3" fill="#0c0e18"/>
    <rect x="10" y="12" width="3" height="3" fill="#0c0e18"/>
    <rect x="1" y="7" width="2" height="2" fill="#ffd63e"/>
    <rect x="13" y="7" width="2" height="2" fill="#e83e44"/>
    <rect x="1" y="15" width="14" height="1" fill="#444a60"/>
  </svg>`,
  // 3: Lamplight
  `<svg viewBox="0 0 16 16" shape-rendering="crispEdges">
    <rect x="6" y="1" width="4" height="2" fill="#b88412"/>
    <rect x="4" y="3" width="8" height="2" fill="#0c0e18"/>
    <rect x="4" y="5" width="8" height="7" fill="#ffd63e"/>
    <rect x="6" y="6" width="4" height="5" fill="#ffffff"/>
    <rect x="3" y="12" width="10" height="2" fill="#0c0e18"/>
    <rect x="5" y="14" width="6" height="1" fill="#b88412"/>
  </svg>`,
  // 4: Chomp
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
  // 5: GigaWatt (Neon Lightning GPU Chip)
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
  // 6: Crypt Rush (Dungeon Shield + Crossed Swords)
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
  // 18: Pocket Watch (24K Gold Grand Complication Mechanical Pocket Watch)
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

function fmtKB(bytes) {
  if (!bytes) return "NOT BUILT";
  return `${Math.ceil(bytes / 1024)} KB`;
}

function renderShelf(cat) {
  const grid = document.getElementById("cart-grid");
  const games = cat.games || [];
  document.getElementById("tab-count-games").textContent = games.length;
  document.getElementById("lib-ver").textContent = `v${cat.library_version || "1.0.0"}`;
  document.getElementById("server-url").textContent = cat.server_url || location.origin;
  document.getElementById("setup-url-inline").textContent = cat.server_url || location.origin;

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
          <span class="pill ${g.available ? "ok" : "warn"}">${g.available ? fmtKB(g.size) : "BUILD NEEDED"}</span>
          <span class="pill">${esc(g.updated_at || "")}</span>
        </div>
      </div>
    </article>
  `).join("");

  grid.querySelectorAll(".cart-card").forEach((el) => {
    el.addEventListener("click", () => openGameModal(el.dataset.id));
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
          <span class="pill ok">${fmtKB(g.size)}</span>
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
      <div class="sha-box">${esc(g.sha256 || "Run library/build_library.py to package firmware")}</div>
    </div>

    <div class="modal-section">
      <h4>VERSION HISTORY</h4>
      <div class="updates-list">${hist}</div>
    </div>

    <div class="modal-actions">
      ${g.available ? `<a class="btn-retro" style="text-decoration:none" href="${esc(g.bin_url)}">DOWNLOAD .BIN (${fmtKB(g.size)})</a>` : ""}
      <button class="btn-retro" onclick="document.getElementById('modal').classList.remove('open')">CLOSE</button>
    </div>
  `;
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

async function loadDevices() {
  try {
    const res = await fetch("/api/devices");
    const data = await res.json();
    const devs = data.devices || [];
    document.getElementById("tab-count-devices").textContent = devs.length;
    const el = document.getElementById("devices-list");
    if (!devs.length) {
      el.innerHTML = `<div class="dev-card"><p class="muted">No watches have checked in yet. Tap <strong>SYNC CATALOG</strong> on your watch once connected to Wi-Fi and it will appear live right here!</p></div>`;
      return;
    }
    el.innerHTML = devs.map((d) => `
      <div class="dev-card">
        <div class="dev-top">
          <span class="dev-mac">${esc(d.mac)}</span>
          <span class="dev-stat ${d.update_available ? "upd" : "ok"}">${d.update_available ? "UPDATE AVAILABLE" : "UP TO DATE"}</span>
        </div>
        <div class="dev-row">Installed Cart: <strong>${esc(d.slot_name)}</strong> ${d.slot_ver ? `v${esc(d.slot_ver)}` : ""}</div>
        ${d.slot_total_kb ? `<div class="dev-row">Game Slot: <strong>${(d.slot_free_kb / 1024).toFixed(1)} MB free</strong> / ${(d.slot_total_kb / 1024).toFixed(1)} MB max ${d.ota_slots === 1 ? "(MAX-SLOT)" : "(DUAL-OTA)"}</div>` : ""}
        ${d.update_available ? `<div class="dev-row" style="color:var(--gold)">New Version Ready: <strong>v${esc(d.latest_ver)}</strong></div>` : ""}
        <div class="dev-row">Watch IP: <strong>${esc(d.ip)}</strong> &middot; Library OS v${esc(d.lib_ver || "1.0.0")}</div>
        <div class="dev-row">Last sync: ${d.seen_ago_s}s ago</div>
      </div>
    `).join("");
  } catch (e) {
    console.warn("devices poll failed", e);
  }
}

async function refreshAll() {
  const res = await fetch("/api/catalog.json");
  CATALOG = await res.json();
  renderShelf(CATALOG);
  await Promise.all([loadUpdates(), loadDevices()]);
}

document.querySelectorAll(".tab").forEach((btn) => {
  btn.addEventListener("click", () => {
    document.querySelectorAll(".tab").forEach((t) => t.classList.remove("active"));
    document.querySelectorAll(".panel").forEach((p) => p.classList.remove("active"));
    btn.classList.add("active");
    document.getElementById(`panel-${btn.dataset.tab}`).classList.add("active");
  });
});

document.getElementById("modal-close").addEventListener("click", () => {
  document.getElementById("modal").classList.remove("open");
});
document.getElementById("modal").addEventListener("click", (e) => {
  if (e.target.id === "modal") e.target.classList.remove("open");
});
document.getElementById("refresh-btn").addEventListener("click", refreshAll);
document.getElementById("copy-url-btn").addEventListener("click", () => {
  const txt = document.getElementById("server-url").textContent;
  navigator.clipboard?.writeText(txt);
  const b = document.getElementById("copy-url-btn");
  b.textContent = "COPIED!";
  setTimeout(() => (b.textContent = "COPY"), 1200);
});

refreshAll();
setInterval(loadDevices, 5000);
