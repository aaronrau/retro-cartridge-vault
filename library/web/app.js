// Retro Cartridge Vault — Web UI Client
let CATALOG = null;

const PX_PAL = {
  K: "#0c0e18", W: "#fafaff", C: "#f2ecd6", S: "#98a0b6", D: "#444a60",
  Y: "#ffd63e", y: "#b88412", G: "#44e076", g: "#1a7e40", c: "#40e0ec",
  d: "#16748a", R: "#e83e44", r: "#921a24", B: "#3a86f2", b: "#1a4498",
  O: "#f6862a", o: "#a64810", P: "#f876b8", p: "#9e2a6e", M: "#a856f2",
  m: "#582296", T: "#22c2a6", t: "#126c5e",
};

const KNOWN_ICON_BY_ID = {
  monvale: 0, minigp: 1, ringroad: 2, lamplight: 3, chomp: 4, gigawatt: 5, cryptrush: 6,
  warpdrift: 7, nightheist: 8, isekai: 9, novawing: 10, botanica: 11, discodrop: 12,
  pingpong: 13, hamstersky: 14, ventbuddy: 15, pawpounce: 16, gamedemo: 17,
  pocketwatch: 18, bombblitz: 19, acecourt: 20,
};

function gameIconSvg(g) {
  if (g && Array.isArray(g.icon16) && g.icon16.length === 16) return pxIconSvg(g.icon16);
  if (g && typeof g.icon16 === "string" && g.icon16.length === 256) {
    const rows = [];
    for (let r = 0; r < 16; r++) rows.push(g.icon16.slice(r * 16, r * 16 + 16));
    return pxIconSvg(rows);
  }
  const idx = (g && g.id in KNOWN_ICON_BY_ID) ? KNOWN_ICON_BY_ID[g.id] : ((g?.icon || 0) % ICONS_SVG.length);
  return ICONS_SVG[idx % ICONS_SVG.length];
}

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
  // 1: Mini GP (Top-Down Red/White Formula Kart on Curbed Asphalt Circuit)
  pxIconSvg([
    "RRDDDDKKKKDDDDRR", "WWDDDKYYYYKDDDWW", "RRDDKKRRRRKKDDRR", "WWKSSKRRRRKSSKWW",
    "RRKDDKRWWRKDDKRR", "WWKDDKRRRRKDDKWW", "RRDDDKRWWRKDDDRR", "WWDDKRWccWRKDDWW",
    "RRDDKRWccWRKDDRR", "WWDDKRRRRRRKDDWW", "RRKSSKRRRRKSSKRR", "WWKDDKRRRRKDDKWW",
    "RRKDDKrrrrKDDKRR", "WWDDKYYYYYYKDDWW", "RRDDDKyyyyKDDDRR", "WWDDDDKKKKDDDDWW",
  ], "D"),
  // 2: Ring Road (Top-Down Teal Sports Car on Lit City Avenue)
  pxIconSvg([
    "ooYSDDDYYDDDSYoo", "oooSDDDDDDDDSooo", "ooYSDDDYYDDDSYoo", "oooSDDKYYKDDSooo",
    "ooYSDKTTTTKDSYoo", "oooSDKcTTcKDSooo", "ooYSDKccccKDSYoo", "oooSDKcWWcKDSooo",
    "ooYSDKTTTTKDSYoo", "oooSDKTTTTKDSooo", "ooYSDKtTTtKDSYoo", "oooSDKRttRKDSooo",
    "ooYSDDKKKKDDSYoo", "oooSDDDYYDDDSooo", "ooYSDDDYYDDDSYoo", "oooSDDDDDDDDSooo",
  ], "D"),
  // 3: Lamplight (Glowing Brass Dungeon Lantern over Emerald Meadow)
  pxIconSvg([
    "bbbbbbKKKKbbbbbb", "bbbbbKyYYyKbbbbb", "bbbbbbKyyKbbbbbb", "bbbbKKyyyyKKbbbb",
    "bbbKyyyyyyyyKbbb", "bbKKKYYYYYYKKKbb", "bbyKYWYYYYWYKybb", "bbYKYWWWWWYYKYbb",
    "bbYKYWWWWWYYKYbb", "bbyKYWYYYYWYKybb", "bbbKYYOYYOYYKbbb", "bbbKKyyyyyyKKbbb",
    "bbKyyyyyyyyyyKbb", "ggKKKKKKKKKKKKgg", "GGGGgGGGGGGgGGGG", "ggggGGGGGGGGgggg",
  ], "b"),
  // 4: Chomp (Glossy Round Golden-Orange Virtual Pet w/ Anime Eyes & Blush)
  pxIconSvg([
    "bbbbbbbbbbbbbbbb", "bbbbbKKKKKKbbbbb", "bbbKKYYYYYYKKbbb", "bbKYYWYYYYYYYKbb",
    "bKYYWYYYYYYYOYKb", "bKYYYYYYYYYYOYKb", "bKYYWKYYYWKYOYKb", "bKYYKKYYYKKYOYKb",
    "bKYPYYYYYYPYOYKb", "bKYYYYKKKKYYOYKb", "bKYYYYKWWKYYOYKb", "bbKYYYOOOOYYOKbb",
    "bbbKOOYYYYOOKbbb", "bbbbKKOOOOOKbbbb", "bbbbbKKKKKKbbbbb", "bbbbbbbbbbbbbbbb",
  ], "b"),
  // 5: GigaWatt (Neon Cyberpunk GPU Chip w/ Blazing Lightning Core)
  pxIconSvg([
    "bbbYbbYbbYbbYbbb", "bbbYbbYbbYbbYbbb", "bbKKKKKKKKKKKKbb", "YYKTTTTTTTTTTKYY",
    "bbKTKKKKKKKKTKbb", "YYKTKKKYYWKKTKYY", "bbKTKKYYWWKKTKbb", "YYKTKYYWWccKTKYY",
    "bbKTKcccWWYKTKbb", "YYKTKKKWWYYKTKYY", "bbKTKKcYYKKKTKbb", "YYKTKKKKKKKKTKYY",
    "bbKttttttttttKbb", "bbKKKKKKKKKKKKbb", "bbbYbbYbbYbbYbbb", "bbbYbbYbbYbbYbbb",
  ], "b"),
  // 6: Crypt Rush (Crossed Steel Blades & Gold-Rimmed Arcane Dungeon Shield)
  pxIconSvg([
    "ttKttttttttttKtt", "tKWWKttttttKWWKt", "ttKWWKttttKWWKtt", "tttKKKKKKKKKKttt",
    "ttKYYYYYYYYYYKtt", "ttKYMMMMMMMMYKtt", "ttKYMMcWWcMMYKtt", "ttKYMcWWWWcMYKtt",
    "ttKYMMcWWcMMYKtt", "ttKYMMMccMMMYKtt", "tttKYMMMMMMYKttt", "tttKYYMMMMYYKttt",
    "tKYYKYYMMYYKYYKt", "tKyyKtKYYKtKyyKt", "ttKKtttKKtttKKtt", "tttttttttttttttt",
  ], "t"),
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
  // 12: Disco Drop (Centered Faceted Chrome Mirrorball + Neon Dance-Floor Arcs)
  pxIconSvg([
    "KKKKKKKSSKKKKKKK", "KKPPPKKSSKKcccKK", "KPPKKKSSSSKKKccK", "KPKKKSWWSSWSKKcK",
    "KKKKSWWScWSSWKKK", "KKKWSWSWWSWSWSKK", "KYKScWWSWWSWcKGK", "KYKWSWSWWSWSWKGK",
    "KYKSWSWScWWSWKGK", "KYKKDSWSWSSDKKGK", "KKKKKDDDDDDKKKKK", "KMKKKKWKKWKKKKOK",
    "KMMKKKKKKKKKKOOK", "KKMMMKKKKKKOOOKK", "KKKKKYYYYYYKKKKK", "KKKKKKKKKKKKKKKK",
  ], "K"),
  // 13: Ping Pong (Glossy Red Table Tennis Paddle, White Net & Glowing Ball)
  pxIconSvg([
    "KKKKKKKKKKKKKKKK", "KggggggWgggggggK", "KggggKKKKKgggggK", "KgggKPRRRRKggWWK",
    "KggKPRRRRRRKWWYK", "KggKRRRRRRRKWWKK", "KggKRRRRRRRKgggK", "KWWKRRRRRRKWWWWK",
    "KgggKRRRRrKggggK", "KggggKKKKggggggK", "KgggggKOoKgggggK", "KggggggKOoKggggK",
    "KgggggggKOoKgggK", "KggBBBBBBKKggggK", "KggggggWgggggggK", "KKKKKKKKKKKKKKKK",
  ], "K"),
  // 14: Hamster Skies (Cute Hamster-Bubble Pilot & Sky Bird)
  pxIconSvg([
    "BBBBBBBBBBBBBBBB", "BWWBBcccccBBBWWB", "BBBBccKKKccBBBBB", "BBBcKOOOOOKcBBBB",
    "BBcKOOOWOOOKcBBB", "BBcKOKOOKOKKcBYB", "BBcKOPCCCPoKcBYY", "BBcKOCCCCCoKcBYB",
    "BBBcKOOOOOKcBBBB", "BROBBcccccBBBWWB", "RYOBBBBBBBBBWWWB", "BBBBBBBBBYYYYBBB",
    "BWWBBBBBYYYYYYBB", "BBBBBBBYYKYYOYBB", "BBBBBBBBYYYYYYBB", "BBBBBBBBBBBBBBBB",
  ], "B"),
  // 15: Vent Buddy (Warm Smiling Golden Voice Buddy w/ Rosy Cheeks & Sound Waves)
  pxIconSvg([
    "bbbbbbPbbPbbbbbb", "bbbbbPRRRRPbbbbb", "bbbbbbRRRRbbbbbb", "bbbbbbbRRbbbbbbb",
    "bbbbbKKKKKKbbbbb", "bYbbKYYWWYYKbbYb", "YbKKYYYYYYYYKKbY", "YbKYKKKYYKKKYKbY",
    "YbKYKYYKKYYKYKbY", "YbKPPYYYYYYPPKbY", "YbKYYYKYYKYYYKbY", "bYbbKYYKKYYKbbYb",
    "bbbbKYYYYYYyKbbb", "bbbbbKYYYYyKbbbb", "bbbbbbKKKKKbbbbb", "bbbbbbbbbbbbbbbb",
  ], "b"),
  // 16: Paw Pounce (Top-Down Cat-Toy Grey Mouse w/ Cute Pink Ears, Nose & Tail)
  pxIconSvg([
    "CCCCCCCCCCCCCCCC", "CCCCCCKKKKCCCCCC", "CCCCCCKPPKCCCCCC", "CCCCKSKSSKSKCCCC",
    "CCKKKSSSSSSKKKCC", "CKPPKSSWWSSKPPKC", "CKPpKSSWWSSKpPKC", "CCKKKSSSSSSKKKCC",
    "CCCCKSSWWSSKCCCC", "CCCCKSSSSDSKCCCC", "CCCCCKSDDDKCCCCC", "CCCCCCKKKKCCCCCC",
    "CCCCCCCKPPKCCCCC", "CCCCCCCCKPPKCCCC", "CCCCCCCKPpKCCCCC", "CCCCCCKPPKCCCCCC",
  ], "C"),
  // 17: Game Demo (Aurelia 3D: 24K Gold Torus Knot, Cyan Crystal & Silver Orbital Ring)
  pxIconSvg([
    "bbbbbbbbbbbbbbbb", "bbbbbbKKKKbbbbbb", "bbbbKKYWWYKKbbbb", "bbbKYYWWWWYYKbbb",
    "bbKYYKbbbbKYYKbb", "bKYYKbbccbbKYYKb", "bKYKbKccccKbKYKb", "bKYKbKcWWcKbKYKb",
    "bKYKbKBBBBKbKYKb", "bKyyKbbBBbbKYYKb", "bbKyyKbbbbKyyKbb", "bbbKyyYYYYyyKbbb",
    "bbScKKyyyyKKcSbb", "bSccccKKKKccccSb", "bbbSSSSSSSSSSbbb", "bbbbbbbbbbbbbbbb",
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
          <div class="sticker-art">${gameIconSvg(g)}</div>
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
      <div class="modal-icon-box">${gameIconSvg(g)}</div>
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
