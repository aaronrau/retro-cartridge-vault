// GAME DEMO v2 — 4 Playable Native 464x464 Retina PBR Worlds:
//   0: AURELIA 3D   — 1,776-Tri Sculpted PBR Trefoil + Ring + Diamond (64-Ray Baked AO)
//   1: BLUE MARBLE  — Native 464p NASA Real-Geography Earth + Clouds + Night Cities + Moon
//   2: APEX GT      — 1,124-Tri Sculpted Exotic Supercar Showroom + Live Paint Finishes
//   3: STUDIO ORBS  — Native 464p Mirror Chrome, Snell Crystal Glass, 24K Gold & Plasma Orbs
#include "game_int.h"

#include <math.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define IRAM_ATTR
#endif

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline r3d_v3_t v3_sub(r3d_v3_t a, r3d_v3_t b) { return (r3d_v3_t){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline r3d_v3_t v3_cross(r3d_v3_t a, r3d_v3_t b)
{
    return (r3d_v3_t){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline float v3_dot(r3d_v3_t a, r3d_v3_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline r3d_v3_t v3_norm(r3d_v3_t a)
{
    float d = a.x * a.x + a.y * a.y + a.z * a.z;
    if (d < 1e-12f) return (r3d_v3_t){0.0f, 1.0f, 0.0f};
    float inv = 1.0f / sqrtf(d);
    return (r3d_v3_t){a.x * inv, a.y * inv, a.z * inv};
}

/* Studio LED accent colors for each of the 6 baked PBR MatCaps */
static const uint8_t MAT_ACCENT[6][3] = {
    {150, 215, 255}, /* 0: Chrome  -> ice silver-blue */
    {255, 198,  86}, /* 1: Gold    -> warm 24K amber */
    {255,  54,  68}, /* 2: Rosso   -> crimson racing LED */
    { 92, 196, 255}, /* 3: Crystal -> sapphire prism */
    { 64, 224, 255}, /* 4: Carbon  -> electric cyan */
    { 72, 240, 152}, /* 5: Jade    -> imperial emerald */
};

/* Deep-space starfield for World 1 (Blue Marble) */
#define N_STARS 168
typedef struct {
    int16_t x, y;
    uint8_t br, tint, phase;
} star_t;
static star_t s_stars[N_STARS];
static bool   s_stars_init;

static void init_stars(void)
{
    if (s_stars_init) return;
    uint32_t s = 0x5EED4640u;
    for (int i = 0; i < N_STARS; i++) {
        s = s * 1664525u + 1013904223u;
        int x = (int)((s >> 16) % LW);
        s = s * 1664525u + 1013904223u;
        int y = (int)((s >> 16) % LH);
        s = s * 1664525u + 1013904223u;
        s_stars[i].x     = (int16_t)x;
        s_stars[i].y     = (int16_t)y;
        s_stars[i].br    = (uint8_t)(95 + ((s >> 8) & 159));
        s_stars[i].tint  = (uint8_t)((s >> 16) % 3);
        s_stars[i].phase = (uint8_t)(s & 255);
    }
    s_stars_init = true;
}

/* =========================================================================
 * SCENE LIFECYCLE & INTERACTION
 * ========================================================================= */

void scenes_init(void)
{
    r3d_init();
    init_stars();

    /* World 0: Aurelia 3D */
    G.aur.yaw       = 0.35f;
    G.aur.pitch     = 0.16f;
    G.aur.vyaw      = 0.0f;
    G.aur.vpitch    = 0.0f;
    G.aur.ring_spin = 0.4f;
    G.aur.flash_t   = 0.0f;

    /* World 1: Blue Marble (Americas + Atlantic + Europe/Africa + twilight night cities!) */
    G.earth.lon        = 0.85f;
    G.earth.lat        = 0.30f;
    G.earth.vlon       = 0.0f;
    G.earth.vlat       = 0.0f;
    G.earth.sun_ang    = 0.62f;
    G.earth.sun_target = 0.62f;
    G.earth.cloud_off  = 0.0f;
    G.earth.moon_ang   = -0.62f;
    G.earth.flash_t    = 0.0f;

    /* World 2: Swiss Mechanical 3D Tourbillon Movement */
    G.tourb.yaw     = -0.26f;
    G.tourb.pitch   = 0.24f;
    G.tourb.vyaw    = 0.0f;
    G.tourb.vpitch  = 0.0f;
    G.tourb.gear_t  = 0.0f;
    G.tourb.flash_t = 0.0f;

    /* World 3: Studio Orbs */
    G.orbs.cam_yaw   = 0.24f;
    G.orbs.cam_pitch = 0.26f;
    G.orbs.vyaw      = 0.0f;
    G.orbs.vpitch    = 0.0f;
    G.orbs.ripple_t  = 0.0f;
    G.orbs.pulse_t   = 0.0f;
    G.orbs.pulse_col = (r3d_v3_t){0.35f, 0.88f, 1.0f};
}

int scenes_active_material(void)
{
    if (G.scene == SCENE_AURELIA) return G.save.mat_aurelia % R3D_MATCAP_COUNT;
    if (G.scene == SCENE_TOURB)   return G.save.mat_car % R3D_MATCAP_COUNT;
    return -1;
}

void scenes_cycle_material(void)
{
    if (G.scene == SCENE_AURELIA) {
        G.save.mat_aurelia = (uint8_t)((G.save.mat_aurelia + 1) % R3D_MATCAP_COUNT);
        G.aur.flash_t = 1.0f;
        G.aur.vyaw += 1.6f;
        plat_sfx(SFX_CHIME);
    } else if (G.scene == SCENE_TOURB) {
        G.save.mat_car = (uint8_t)((G.save.mat_car + 1) % R3D_MATCAP_COUNT);
        G.tourb.flash_t = 1.0f;
        plat_sfx(SFX_CHIME);
    } else if (G.scene == SCENE_EARTH) {
        G.earth.sun_target += 1.05f;
        G.earth.flash_t = 0.8f;
        plat_sfx(SFX_LASER);
    } else {
        G.orbs.ripple_t = 1.0f;
        G.orbs.ripple_x = 0.0f;
        G.orbs.ripple_z = 0.0f;
        G.orbs.pulse_t  = 1.0f;
        plat_sfx(SFX_BURST);
    }
}

void scenes_on_tap(float x, float y)
{
    if (G.scene == SCENE_AURELIA || G.scene == SCENE_TOURB) {
        scenes_cycle_material();
        return;
    }
    if (G.scene == SCENE_EARTH) {
        G.earth.sun_target += 1.05f;
        G.earth.flash_t = 0.9f;
        plat_sfx(SFX_LASER);
        return;
    }
    /* World 3: Studio Orbs — unleash shockwave light & marble floor ripple! */
    float nx = (x - (float)VIEW_CX) / (float)VIEW_R;
    float ny = (y - (float)VIEW_CY) / (float)VIEW_R;
    G.orbs.ripple_t = 1.0f;
    G.orbs.ripple_x = clampf(nx * 2.2f, -2.5f, 2.5f);
    G.orbs.ripple_z = clampf(ny * 2.2f, -2.5f, 2.5f);
    G.orbs.pulse_t  = 1.0f;
    G.orbs.pulse_col = ((int)(G.t * 3.0f) & 1)
        ? (r3d_v3_t){1.0f, 0.78f, 0.28f}
        : (r3d_v3_t){0.28f, 0.92f, 1.0f};
    plat_sfx(SFX_CHIME);
}

void scenes_on_drag(float dx, float dy)
{
    switch (G.scene) {
    case SCENE_AURELIA:
        G.aur.yaw   += dx * 0.010f;
        G.aur.pitch  = clampf(G.aur.pitch + dy * 0.008f, -0.75f, 0.75f);
        G.aur.vyaw   = clampf(dx * 0.14f, -4.5f, 4.5f);
        G.aur.vpitch = clampf(dy * 0.10f, -3.0f, 3.0f);
        break;
    case SCENE_EARTH:
        G.earth.lon  -= dx * 0.0085f;
        G.earth.lat   = clampf(G.earth.lat + dy * 0.0075f, -1.15f, 1.15f);
        G.earth.vlon  = clampf(-dx * 0.11f, -3.5f, 3.5f);
        G.earth.vlat  = clampf(dy * 0.09f, -2.5f, 2.5f);
        break;
    case SCENE_TOURB:
        G.tourb.yaw    = clampf(G.tourb.yaw + dx * 0.008f, -0.92f, 0.92f);
        G.tourb.pitch  = clampf(G.tourb.pitch + dy * 0.008f, -0.78f, 0.78f);
        G.tourb.vyaw   = clampf(dx * 0.08f, -2.5f, 2.5f);
        G.tourb.vpitch = clampf(dy * 0.08f, -2.5f, 2.5f);
        break;
    case SCENE_ORBS:
        G.orbs.cam_yaw   += dx * 0.009f;
        G.orbs.cam_pitch  = clampf(G.orbs.cam_pitch + dy * 0.005f, 0.12f, 0.62f);
        G.orbs.vyaw       = clampf(dx * 0.12f, -3.5f, 3.5f);
        break;
    default:
        break;
    }
}

void scenes_tick(float dt)
{
    /* World 0: Aurelia 3D */
    if (!G.touch_down) {
        G.aur.yaw   += (0.52f + G.aur.vyaw) * dt;
        G.aur.pitch  = clampf(G.aur.pitch + G.aur.vpitch * dt, -0.75f, 0.75f);
        G.aur.vyaw  *= expf(-dt * 2.8f);
        G.aur.vpitch *= expf(-dt * 3.5f);
        G.aur.pitch += (0.16f - G.aur.pitch) * fminf(1.0f, dt * 0.65f);
    }
    G.aur.ring_spin += dt * 0.68f;
    if (G.aur.flash_t > 0.0f) G.aur.flash_t = fmaxf(0.0f, G.aur.flash_t - dt * 2.6f);

    /* World 1: Blue Marble */
    if (!G.touch_down) {
        G.earth.lon  += (0.14f + G.earth.vlon) * dt;
        G.earth.lat   = clampf(G.earth.lat + G.earth.vlat * dt, -1.15f, 1.15f);
        G.earth.vlon *= expf(-dt * 2.6f);
        G.earth.vlat *= expf(-dt * 3.2f);
    }
    G.earth.sun_ang   += (G.earth.sun_target - G.earth.sun_ang) * fminf(1.0f, dt * 3.8f);
    G.earth.cloud_off += dt * 4.2f;
    G.earth.moon_ang  += dt * 0.36f;
    if (G.earth.flash_t > 0.0f) G.earth.flash_t = fmaxf(0.0f, G.earth.flash_t - dt * 2.4f);

    /* World 2: Swiss Mechanical 3D Tourbillon */
    G.tourb.gear_t += dt;
    if (!G.touch_down) {
        G.tourb.yaw   += G.tourb.vyaw * dt;
        G.tourb.pitch += G.tourb.vpitch * dt;
        G.tourb.vyaw  *= expf(-dt * 3.5f);
        G.tourb.vpitch *= expf(-dt * 3.5f);
        float want_yaw   = 0.34f * sinf(G.t * 0.62f);
        float want_pitch = 0.24f + 0.14f * cosf(G.t * 0.48f);
        G.tourb.yaw   += (want_yaw   - G.tourb.yaw)   * fminf(1.0f, dt * 1.4f);
        G.tourb.pitch += (want_pitch - G.tourb.pitch) * fminf(1.0f, dt * 1.4f);
    }
    if (G.tourb.flash_t > 0.0f) G.tourb.flash_t = fmaxf(0.0f, G.tourb.flash_t - dt * 2.6f);

    /* World 3: Studio Orbs */
    if (!G.touch_down) {
        G.orbs.cam_yaw += (0.28f + G.orbs.vyaw) * dt;
        G.orbs.vyaw    *= expf(-dt * 2.8f);
    }
    if (G.orbs.ripple_t > 0.0f) G.orbs.ripple_t = fmaxf(0.0f, G.orbs.ripple_t - dt * 0.85f);
    if (G.orbs.pulse_t  > 0.0f) G.orbs.pulse_t  = fmaxf(0.0f, G.orbs.pulse_t  - dt * 1.45f);

    /* Animate 4 Studio Orbs smoothly above marble floor */
    float tt = G.t;
    G.orbs.orb_rad[0] = 0.72f; /* Liquid Mirror Chrome */
    G.orbs.orb_pos[0] = (r3d_v3_t){-0.78f, 0.80f + 0.08f * sinf(tt * 1.7f), -0.15f};

    G.orbs.orb_rad[1] = 0.62f; /* Snell Optical Crystal Glass */
    G.orbs.orb_pos[1] = (r3d_v3_t){ 0.82f, 0.72f + 0.09f * cosf(tt * 1.5f + 0.8f), 0.25f};

    G.orbs.orb_rad[2] = 0.56f; /* 24K Molten Gold */
    G.orbs.orb_pos[2] = (r3d_v3_t){ 0.08f, 0.66f + 0.07f * sinf(tt * 1.9f + 2.1f), -0.96f};

    G.orbs.orb_rad[3] = 0.32f; /* Orbiting Cyan Plasma Core */
    float pa = tt * 0.88f + 1.48f;
    G.orbs.orb_pos[3] = (r3d_v3_t){cosf(pa) * 1.32f, 0.48f + 0.12f * sinf(tt * 2.3f), sinf(pa) * 0.86f + 0.48f};
}

/* =========================================================================
 * PER-FRAME SETUP (Runs ONCE before Core 0 + Core 1 band rendering!)
 * ========================================================================= */

static void prep_aurelia(void)
{
    int m_main = G.save.mat_aurelia % R3D_MATCAP_COUNT;
    int m_ring = (m_main == MC_CHROME || m_main == MC_CRYSTAL) ? MC_GOLD : MC_CHROME;
    int m_core = (m_main == MC_CRYSTAL) ? MC_GOLD : MC_CRYSTAL;
    r3d_cache_matcaps(m_main, m_ring);

    float gx = G.mot.valid ? clampf(G.mot.gx, -0.6f, 0.6f) : 0.0f;
    float gy = G.mot.valid ? clampf(G.mot.gy, -0.6f, 0.6f) : 0.0f;

    r3d_stage_t st = {
        .top = { 9, 13, 24},
        .mid = {18, 26, 42},
        .hor = { 9, 13, 22},
        .ped_a = {36, 44, 58},
        .ped_b = {10, 12, 18},
        .accent = {MAT_ACCENT[m_main][0], MAT_ACCENT[m_main][1], MAT_ACCENT[m_main][2]},
        .ped_y = -1.26f,
        .ped_r = 2.18f,
        .sh_rx = 1.22f,
        .sh_rz = 1.22f,
        .sh_yaw = 0.0f,
        .sh_strength = 0.80f,
        .ped_ring_glow = true,
        .light_roll = gx * 0.45f + G.aur.flash_t * 0.55f,
        .flash_boost = G.aur.flash_t * G.aur.flash_t * 0.85f,
    };

    r3d_v3_t cam = {gx * 0.55f, 0.66f - gy * 0.35f, 3.68f};
    r3d_v3_t tgt = {0.0f, -0.06f, 0.0f};
    r3d_begin_scene(cam, tgt, 452.0f, &st);

    uint8_t map[3] = {(uint8_t)m_main, (uint8_t)m_ring, (uint8_t)m_core};
    float bob = 0.055f * sinf(G.t * 1.8f);
    r3d_submit_aurelia(G.aur.yaw, G.aur.pitch + gy * 0.22f, G.aur.ring_spin, bob, map);
    r3d_finish_scene();
}

static void prep_earth(void)
{
    earth_state_t *E = &G.earth;
    float gx = G.mot.valid ? clampf(G.mot.gx, -0.5f, 0.5f) : 0.0f;
    float gy = G.mot.valid ? clampf(G.mot.gy, -0.5f, 0.5f) : 0.0f;

    float lon = E->lon + gx * 0.35f;
    float lat = clampf(E->lat + gy * 0.25f, -1.2f, 1.2f);
    float cl = cosf(lon), sl = sinf(lon);
    float ca = cosf(lat), sa = sinf(lat);

    /* View-space normal -> Earth-local normal: Ry(lon) * Rx(lat) */
    E->m00 = (int32_t)(cl * 16384.0f);
    E->m01 = (int32_t)(sl * sa * 16384.0f);
    E->m02 = (int32_t)(sl * ca * 16384.0f);
    E->m10 = 0;
    E->m11 = (int32_t)(ca * 16384.0f);
    E->m12 = (int32_t)(-sa * 16384.0f);
    E->m20 = (int32_t)(-sl * 16384.0f);
    E->m21 = (int32_t)(cl * sa * 16384.0f);
    E->m22 = (int32_t)(cl * ca * 16384.0f);

    /* Sun direction in view space (slightly elevated so both poles catch twilight drama) */
    r3d_v3_t sd = v3_norm((r3d_v3_t){cosf(E->sun_ang) * 0.94f, 0.34f, sinf(E->sun_ang) * 0.94f});
    E->lx = (int32_t)(sd.x * 16384.0f);
    E->ly = (int32_t)(sd.y * 16384.0f);
    E->lz = (int32_t)(sd.z * 16384.0f);

    /* Blinn-Phong half-vector for crisp ocean sun glint (V = (0, 0, +1)) */
    r3d_v3_t hv = v3_norm((r3d_v3_t){sd.x, sd.y, sd.z + 1.0f});
    E->hx = (int32_t)(hv.x * 16384.0f);
    E->hy = (int32_t)(hv.y * 16384.0f);
    E->hz = (int32_t)(hv.z * 16384.0f);

    E->cld_shift = ((int)E->cloud_off) & 511;

    /* Orbiting 3D Moon framed gracefully in deep space near Earth's limb */
    float ma = E->moon_ang;
    float mx = cosf(ma) * 196.0f;
    float my = sinf(ma) * 92.0f - 56.0f;
    float mz = sinf(ma);
    E->moon_sx    = (float)VIEW_CX + mx;
    E->moon_sy    = (float)VIEW_CY + my;
    E->moon_r     = 20.0f + mz * 3.5f;
    E->moon_z     = mz;
    E->moon_front = (mz >= 0.0f);
}

static void prep_tourb(void)
{
    int m_main = G.save.mat_car % R3D_MATCAP_COUNT;
    int m_sub  = (m_main == MC_CHROME || m_main == MC_CRYSTAL) ? MC_GOLD : MC_CHROME;
    r3d_cache_matcaps(m_main, m_sub);

    float gx = G.mot.valid ? clampf(G.mot.gx, -0.6f, 0.6f) : 0.0f;
    float gy = G.mot.valid ? clampf(G.mot.gy, -0.6f, 0.6f) : 0.0f;

    r3d_stage_t st = {
        .top = { 7, 10, 17},
        .mid = {15, 20, 32},
        .hor = { 8, 11, 18},
        .ped_a = {32, 38, 48},
        .ped_b = { 9, 11, 16},
        .accent = {MAT_ACCENT[m_main][0], MAT_ACCENT[m_main][1], MAT_ACCENT[m_main][2]},
        .ped_y = -1.52f,
        .ped_r = 2.22f,
        .sh_rx = 1.28f,
        .sh_rz = 1.05f,
        .sh_yaw = 0.0f,
        .sh_strength = 0.82f,
        .ped_ring_glow = true,
        .light_roll = gx * 0.45f + G.tourb.flash_t * 0.55f,
        .flash_boost = G.tourb.flash_t * G.tourb.flash_t * 0.80f,
    };

    r3d_v3_t cam = {gx * 0.48f, -0.18f - gy * 0.35f, 4.18f};
    r3d_v3_t tgt = {0.0f, 0.0f, 0.0f};
    r3d_begin_scene(cam, tgt, 456.0f, &st);

    uint8_t map[4] = {(uint8_t)m_main, (uint8_t)m_sub, MC_ROSSO, MC_CARBON};
    r3d_submit_tourbillon(G.tourb.yaw + gx * 0.38f, G.tourb.pitch + gy * 0.32f, G.tourb.gear_t, map);
    r3d_finish_scene();
}

static void prep_orbs(void)
{
    r3d_cache_matcaps(MC_CHROME, MC_GOLD);
    orbs_state_t *O = &G.orbs;
    float gx = G.mot.valid ? clampf(G.mot.gx, -0.5f, 0.5f) : 0.0f;
    float gy = G.mot.valid ? clampf(G.mot.gy, -0.5f, 0.5f) : 0.0f;

    float yaw   = O->cam_yaw + gx * 0.45f;
    float pitch = clampf(O->cam_pitch - gy * 0.22f, 0.12f, 0.65f);
    float dist  = 4.18f;
    O->cam_pos  = (r3d_v3_t){
        sinf(yaw) * cosf(pitch) * dist,
        0.52f + sinf(pitch) * dist,
        cosf(yaw) * cosf(pitch) * dist
    };
    r3d_v3_t tgt = {0.0f, 0.54f, 0.0f};
    O->cam_f = v3_norm(v3_sub(tgt, O->cam_pos));
    O->cam_r = v3_norm(v3_cross(O->cam_f, (r3d_v3_t){0.0f, 1.0f, 0.0f}));
    O->cam_u = v3_cross(O->cam_r, O->cam_f);
    O->focal = 438.0f;

    /* Project all 4 spheres + floor shadow footprints, sort back-to-front */
    for (int i = 0; i < 4; i++) {
        O->order[i] = i;
        r3d_v3_t d = v3_sub(O->orb_pos[i], O->cam_pos);
        float cz = v3_dot(d, O->cam_f);
        O->sz[i] = cz;
        if (cz > 0.35f) {
            float invz = 1.0f / cz;
            O->sx[i] = (float)VIEW_CX + v3_dot(d, O->cam_r) * O->focal * invz;
            O->sy[i] = (float)VIEW_CY - v3_dot(d, O->cam_u) * O->focal * invz;
            /* Exact perspective sphere apparent radius: R * f / sqrt(d^2 - R^2) */
            float d2 = v3_dot(d, d);
            float r2 = O->orb_rad[i] * O->orb_rad[i];
            float denom = sqrtf(fmaxf(0.15f, d2 - r2));
            O->sr[i] = O->orb_rad[i] * O->focal / denom;
        } else {
            O->sr[i] = 0.0f;
        }
        /* Directional studio key light shadow offset onto y=0 floor */
        O->sh_x[i] = O->orb_pos[i].x - O->orb_pos[i].y * 0.26f;
        O->sh_z[i] = O->orb_pos[i].z - O->orb_pos[i].y * 0.18f;
        O->sh_r[i] = O->orb_rad[i] * (1.16f + O->orb_pos[i].y * 0.16f);
    }
    /* Sort back-to-front (largest sz first) */
    for (int i = 0; i < 4; i++) {
        for (int j = i + 1; j < 4; j++) {
            if (O->sz[O->order[j]] > O->sz[O->order[i]]) {
                int tmp = O->order[i]; O->order[i] = O->order[j]; O->order[j] = tmp;
            }
        }
    }
}

void scenes_frame_begin(void)
{
    switch (G.scene) {
    case SCENE_AURELIA: prep_aurelia(); break;
    case SCENE_EARTH:   prep_earth();   break;
    case SCENE_TOURB:   prep_tourb();   break;
    case SCENE_ORBS:    prep_orbs();    break;
    default: break;
    }
}

/* =========================================================================
 * WORLD 1 RENDERER: NATIVE 464p NASA BLUE MARBLE EARTH (ZERO FLOAT PER PIXEL!)
 * ========================================================================= */

static void IRAM_ATTR draw_moon_band(const band_t *B)
{
    const earth_state_t *E = &G.earth;
    float cx = E->moon_sx, cy = E->moon_sy, rad = E->moon_r;
    int y0 = clampi((int)floorf(cy - rad - 1.0f), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + rad + 1.0f),  B->y0, B->y1);
    if (y0 >= y1) return;

    float inv_r = 1.0f / rad;
    float lx = (float)E->lx * (1.0f / 16384.0f);
    float ly = (float)E->ly * (1.0f / 16384.0f);
    float lz = (float)E->lz * (1.0f / 16384.0f);

    /* Organic asymmetric lunar maria basalt seas (natural photographic Moon surface) */
    static const float CRAT[6][4] = {
        {-0.26f,  0.32f, 0.46f, -38.0f}, /* Mare Imbrium */
        { 0.30f,  0.22f, 0.34f, -32.0f}, /* Mare Serenitatis */
        { 0.46f, -0.04f, 0.28f, -26.0f}, /* Mare Tranquillitatis */
        {-0.46f, -0.10f, 0.38f, -34.0f}, /* Oceanus Procellarum */
        {-0.08f, -0.34f, 0.24f, -22.0f}, /* Mare Nubium */
        { 0.12f, -0.52f, 0.15f,  20.0f}, /* Bright Tycho highland */
    };

    for (int y = y0; y < y1; y++) {
        float dy = ((float)y + 0.5f - cy) * inv_r;
        float rem = 1.0f - dy * dy;
        if (rem <= -0.08f) continue;
        float dx_m = sqrtf(fmaxf(0.0f, (rad + 1.0f) * (rad + 1.0f) - ((float)y + 0.5f - cy) * ((float)y + 0.5f - cy)));
        int x0 = clampi((int)floorf(cx - dx_m), gd_xa[y], gd_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_m),  gd_xa[y], gd_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = x0; x < x1; x++) {
            float nx = ((float)x + 0.5f - cx) * inv_r;
            float ny = -dy;
            float r2 = nx * nx + ny * ny;
            if (r2 >= 1.06f) continue;
            float nz = sqrtf(fmaxf(0.0f, 1.0f - r2));

            int n1 = r3d_sin256[(int)((nx * 96.0f + ny * 72.0f + 512.0f)) & 255];
            int n2 = r3d_sin256[(int)((nx * 195.0f - nz * 140.0f + 512.0f)) & 255];
            int n3 = r3d_sin256[(int)((ny * 260.0f + nx * 165.0f + 512.0f)) & 255];
            float alb = 188.0f + (float)((n1 * 24 + n2 * 18 + n3 * 12) >> 8);
            float n_bump = 0.0f;
            float wx = nx + (float)n1 * 0.0009f;
            float wy = ny + (float)n2 * 0.0009f;
            for (int c = 0; c < 6; c++) {
                float dx = wx - CRAT[c][0], dcy = wy - CRAT[c][1];
                float d2 = dx * dx + dcy * dcy;
                float rr2 = CRAT[c][2] * CRAT[c][2];
                if (d2 < rr2) {
                    float f = 1.0f - d2 / rr2;
                    alb += CRAT[c][3] * f * f;
                    n_bump += (dx * lx + dcy * ly) * (1.0f - f) * 0.35f;
                }
            }
            float ndl = nx * lx + ny * ly + nz * lz + n_bump;
            float lit = ndl > 0.0f ? (0.06f + powf(ndl, 0.78f) * 1.18f) : (0.035f + fmaxf(0.0f, ndl + 0.22f) * 0.12f);
            int r = (int)(alb * lit * 1.01f);
            int g = (int)(alb * lit * 0.99f);
            int b = (int)(alb * lit * 0.96f);
            uint16_t col = r3d_rgb565(r, g, b);
            if (r2 > 0.90f) {
                float cov = clampf((1.06f - r2) * (1.0f / 0.16f), 0.0f, 1.0f);
                row[x] = r3d_blend565(row[x], col, (uint8_t)(cov * 255.0f));
            } else {
                row[x] = col;
            }
        }
    }
}

static inline uint16_t earth_dither565(int r, int g, int b, int x, int y)
{
    static const int8_t B2[2][2] = {{0, 3}, {2, 1}};
    int d = B2[y & 1][x & 1];
    r += d; g += (d >> 1); b += d;
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* Helper: evaluate exact Earth (u_q4, v_q4, ndl_q4, ndh_q4, rim_q4) at pixel (dx, dy) on 162px globe */
static inline void earth_eval_pt(int dx, int dy2, int32_t ny,
                                 int32_t m00, int32_t m01y, int32_t m02,
                                 int32_t m11y, int32_t m12,
                                 int32_t m20, int32_t m21y, int32_t m22,
                                 int32_t lx, int32_t ly_ny, int32_t lz,
                                 int32_t hx, int32_t hy_ny, int32_t hz,
                                 const int16_t *sq_lut, const uint16_t *ac_q4,
                                 const uint16_t *at_q4, const uint16_t *inv256,
                                 int *out_uq, int *out_vq, int *out_ndl, int *out_ndh, int *out_rim)
{
    int d2 = dx * dx + dy2;
    /* ER = 162 -> ER2 = 26244 -> (4096 * 65536) / 26244 = 10229 */
    int r2_idx = (int)(((uint32_t)d2 * 10229u) >> 16);
    if (r2_idx > 4095) r2_idx = 4095;
    int32_t nx = (dx * 6473) >> 6; /* 16384 * 64 / 162 = 6472.7 */
    int32_t nz = sq_lut[r2_idx];

    int32_t px = (m00 * nx + m01y + m02 * nz) >> 14;
    int32_t py = (m11y + m12 * nz) >> 14;
    int32_t pz = (m20 * nx + m21y + m22 * nz) >> 14;

    int vi = (py >> 3) + 2048;
    if ((unsigned)vi > 4095u) vi = vi < 0 ? 0 : 4095;
    *out_vq = ac_q4[vi];

    int32_t ax = px < 0 ? -px : px;
    int32_t az = pz < 0 ? -pz : pz;
    int uq;
    if (ax <= az) {
        int hi = az >> 6;
        if (hi < 1) hi = 1; else if (hi > 256) hi = 256;
        int rat = ((ax >> 6) * inv256[hi]) >> 8;
        if (rat > 256) rat = 256;
        int ang = at_q4[rat];
        if (pz >= 0) uq = (px >= 0) ? (4096 + ang) : (4096 - ang);
        else         uq = (px >= 0) ? (8192 - ang) : ang;
    } else {
        int hi = ax >> 6;
        if (hi < 1) hi = 1; else if (hi > 256) hi = 256;
        int rat = ((az >> 6) * inv256[hi]) >> 8;
        if (rat > 256) rat = 256;
        int ang = at_q4[rat];
        if (px >= 0) uq = (pz >= 0) ? (6144 - ang) : (6144 + ang);
        else         uq = (pz >= 0) ? (2048 + ang) : (2048 - ang);
    }
    *out_uq  = uq & 8191;
    /* Q4 lighting precision (>> 16 instead of >> 20) -> 100% silky ocean glint, ZERO 8-px stripes! */
    *out_ndl = (nx * lx + ly_ny + nz * lz) >> 16;
    *out_ndh = (nx * hx + hy_ny + nz * hz) >> 16;
    *out_rim = 4096 - (nz >> 2);
}

static void IRAM_ATTR render_earth_band(const band_t *B)
{
    const earth_state_t *E = &G.earth;
    const uint16_t *e_rgb   = r3d_earth_rgb_psram();
    const uint8_t  *e_meta  = r3d_earth_meta_psram();
    const uint8_t  *cld_sr  = r3d_earth_cld_sram();
    const int16_t  *sq_lut  = r3d_sqrt_q14;
    const uint16_t *ac_q4   = r3d_acos_q4;
    const uint16_t *at_q4   = r3d_atan_oct_q4;
    const uint16_t *inv256  = r3d_inv256;
    if (!e_rgb || !e_meta || !cld_sr) return;

    const int ER = 162;
    const int ER2 = ER * ER;             /* 26244 */
    const int ATMO_R = 184;
    const int ATMO_R2 = ATMO_R * ATMO_R; /* 33856 */
    const int32_t INV_ATMO_Q16 = 2203;   /* (256 * 65536) / (33856 - 26244) */

    int32_t m00 = E->m00, m01 = E->m01, m02 = E->m02;
    int32_t m11 = E->m11, m12 = E->m12;
    int32_t m20 = E->m20, m21 = E->m21, m22 = E->m22;
    int32_t lx  = E->lx,  ly  = E->ly,  lz  = E->lz;
    int32_t hx  = E->hx,  hy  = E->hy,  hz  = E->hz;
    int cld_sh_q4 = ((int)(E->cloud_off * 16.0f)) & 8191;
    int twk     = (int)(G.t * 48.0f);

    /* 1. Deep-space OLED black + velvety smooth outer Rayleigh Atmospheric Corona */
    for (int y = B->y0; y < B->y1; y++) {
        int xa = gd_xa[y], xb = gd_xb[y];
        if (xa >= xb) continue;
        uint16_t *row = B->px + (y - B->y0) * LW;
        int dy = y - VIEW_CY;
        int dy2 = dy * dy;

        memset(row + xa, 0, (size_t)(xb - xa) * sizeof(uint16_t));

        if (dy2 < ATMO_R2) {
            int dx_out = (int)sqrtf((float)(ATMO_R2 - dy2));
            int ax0 = clampi(VIEW_CX - dx_out, xa, xb);
            int ax1 = clampi(VIEW_CX + dx_out + 1, xa, xb);
            int in0 = 0, in1 = -1;
            if (dy2 < ER2) {
                int dx_in = (int)sqrtf((float)(ER2 - dy2));
                in0 = VIEW_CX - dx_in + 1;
                in1 = VIEW_CX + dx_in - 1;
            }
            int32_t ny_ly = ((-dy * 16384) / ER) * ly;
            for (int x = ax0; x < ax1; x++) {
                if (x >= in0 && x <= in1) { x = in1; continue; }
                int dx = x - VIEW_CX;
                int d2 = dx * dx + dy2;
                if (d2 < ER2 || d2 >= ATMO_R2) continue;
                int fall = ((ATMO_R2 - d2) * INV_ATMO_Q16) >> 16;
                int f2 = (fall * fall) >> 8;
                int sun_side = ((dx * 101) * lx + ny_ly) >> 20;
                sun_side = clampi(sun_side + 120, 18, 256);
                int k = (f2 * sun_side) >> 8;
                row[x] = earth_dither565((k * 42) >> 8, (k * 138) >> 8, (k * 255) >> 8, x, y);
            }
        }
    }

    /* 2. Twinkling deep-space stars */
    for (int i = 0; i < N_STARS; i++) {
        int sy = s_stars[i].y;
        if (sy < B->y0 || sy >= B->y1) continue;
        int sx = s_stars[i].x;
        if (sx < gd_xa[sy] || sx >= gd_xb[sy]) continue;
        int dx = sx - VIEW_CX, dy = sy - VIEW_CY;
        if (dx * dx + dy * dy < ER2 + 1200) continue;
        int br = (int)s_stars[i].br + (r3d_sin256[(twk + s_stars[i].phase) & 255] >> 2);
        if (br < 40) br = 40; else if (br > 255) br = 255;
        int sr = br, sg = br, sb = br;
        if (s_stars[i].tint == 1)      { sr = (br * 220) >> 8; sg = (br * 238) >> 8; }
        else if (s_stars[i].tint == 2) { sg = (br * 236) >> 8; sb = (br * 198) >> 8; }
        uint16_t *row = B->px + (sy - B->y0) * LW;
        row[sx] = r3d_add565(row[sx], sr, sg, sb);
    }

    if (!E->moon_front) draw_moon_band(B);

    /* 3. Native 464p 8-Pixel Q4 Affine-Span Sphere Mapper + 2B/texel Octal-PSRAM Earth + Bilinear SRAM Clouds! */
    int py0 = clampi(VIEW_CY - ER, B->y0, B->y1);
    int py1 = clampi(VIEW_CY + ER + 1, B->y0, B->y1);
    for (int y = py0; y < py1; y++) {
        int dy = y - VIEW_CY;
        int dy2 = dy * dy;
        int rem = ER2 - dy2;
        if (rem <= 0) continue;
        int dx_m = (int)sqrtf((float)rem);
        int x0 = clampi(VIEW_CX - dx_m, gd_xa[y], gd_xb[y]);
        int x1 = clampi(VIEW_CX + dx_m + 1, gd_xa[y], gd_xb[y]);
        if (x0 >= x1) continue;
        uint16_t *row = B->px + (y - B->y0) * LW;

        int32_t ny = (-dy * 16384) / ER;
        int32_t m01y = m01 * ny, m11y = m11 * ny, m21y = m21 * ny;
        int32_t ly_ny = ly * ny, hy_ny = hy * ny;

        int uq0, vq0, ndl0, ndh0, rim0;
        earth_eval_pt(x0 - VIEW_CX, dy2, ny, m00, m01y, m02, m11y, m12, m20, m21y, m22,
                      lx, ly_ny, lz, hx, hy_ny, hz, sq_lut, ac_q4, at_q4, inv256,
                      &uq0, &vq0, &ndl0, &ndh0, &rim0);

        for (int xs = x0; xs < x1; xs += 8) {
            int xe = xs + 8;
            if (xe > x1) xe = x1;
            int n = xe - xs;
            int uq1, vq1, ndl1, ndh1, rim1;
            earth_eval_pt((xe - 1) - VIEW_CX, dy2, ny, m00, m01y, m02, m11y, m12, m20, m21y, m22,
                          lx, ly_ny, lz, hx, hy_ny, hz, sq_lut, ac_q4, at_q4, inv256,
                          &uq1, &vq1, &ndl1, &ndh1, &rim1);

            int duq = uq1 - uq0;
            if (duq > 4096) duq -= 8192;
            else if (duq < -4096) duq += 8192;
            int dvq = vq1 - vq0;
            int dndl = ndl1 - ndl0, dndh = ndh1 - ndh0, drim = rim1 - rim0;

            int sdiv = (n > 1) ? (n - 1) : 1;
            int su   = (sdiv == 7) ? ((duq  * 37) >> 8) : (duq  / sdiv);
            int sv   = (sdiv == 7) ? ((dvq  * 37) >> 8) : (dvq  / sdiv);
            int sl   = (sdiv == 7) ? ((dndl * 37) >> 8) : (dndl / sdiv);
            int sh   = (sdiv == 7) ? ((dndh * 37) >> 8) : (dndh / sdiv);
            int sr_d = (sdiv == 7) ? ((drim * 37) >> 8) : (drim / sdiv);

            int uq = uq0, vq = vq0, ndl_q = ndl0, ndh_q = ndh0, rim_q = rim0;
            for (int x = xs; x < xe; x++, uq += su, vq += sv, ndl_q += sl, ndh_q += sh, rim_q += sr_d) {
                int dx = x - VIEW_CX;
                int d2 = dx * dx + dy2;
                if (d2 >= ER2) continue;

                int ndl = ndl_q >> 4;
                int ndh = ndh_q >> 4;
                int rim = rim_q >> 4;

                int u0 = (uq >> 4) & 511;
                int fu = uq & 15;
                int v0 = vq >> 4;
                if ((unsigned)v0 > 255u) v0 = v0 < 0 ? 0 : 255;

                int idx = (v0 << 9) | u0;
                uint16_t surf = e_rgb[idx];
                if (ndl > -14) {
                    uint16_t s1 = e_rgb[(v0 << 9) | ((u0 + 1) & 511)];
                    if (s1 != surf) surf = r3d_blend565(surf, s1, (uint8_t)(fu << 4));
                }

                int sr = ((surf >> 11) & 31) << 3;
                int sg = ((surf >> 5)  & 63) << 2;
                int sb = (surf & 31) << 3;

                /* 4-Tap BILINEAR Volumetric Clouds in ZERO-WAIT-STATE 8 KB Internal SRAM */
                int cu_q6 = (uq + cld_sh_q4) & 8191;
                int cu0 = cu_q6 >> 6;
                int cfu = (cu_q6 >> 2) & 15;
                int cu1 = (cu0 + 1) & 127;
                int cv0 = v0 >> 2;
                int cfv = ((v0 & 3) << 2) | ((vq >> 2) & 3);
                int cv1 = cv0 < 63 ? cv0 + 1 : 63;
                int cr0 = cv0 << 7, cr1 = cv1 << 7;
                int c00 = cld_sr[cr0 | cu0], c10 = cld_sr[cr0 | cu1];
                int c01 = cld_sr[cr1 | cu0], c11 = cld_sr[cr1 | cu1];
                int ch0 = c00 + (((c10 - c00) * cfu) >> 4);
                int ch1 = c01 + (((c11 - c01) * cfu) >> 4);
                int cld = ch0 + (((ch1 - ch0) * cfv) >> 4);

                int r, g, b;
                if (ndl > -14) {
                    if (cld < 175) {
                        int csh = cld_sr[cr0 | ((cu0 + 1) & 127)];
                        if (csh > 48) {
                            int dim = 256 - ((csh - 48) >> 1);
                            sr = (sr * dim) >> 8;
                            sg = (sg * dim) >> 8;
                            sb = (sb * dim) >> 8;
                        }
                    }

                    int diff = ndl > 0 ? (24 + ((ndl * 238) >> 8)) : (24 + ndl);
                    if (diff < 6) diff = 6;
                    r = (sr * diff) >> 8;
                    g = (sg * diff) >> 8;
                    b = (sb * diff) >> 8;

                    if (ndh > 224 && ndl > 20 && cld < 155 && (e_meta[idx] & 1)) {
                        int sp = ndh - 224;
                        int gl = (((sp * sp) >> 3) * ((256 - cld) >> 1)) >> 7;
                        r += gl + (gl >> 3);
                        g += gl;
                        b += (gl * 212) >> 8;
                    }

                    if (cld > 16) {
                        int ca = (cld * 226) >> 8;
                        int cd = ndl > 0 ? (30 + ((ndl * 232) >> 8)) : (30 + ndl);
                        if (cd < 8) cd = 8; else if (cd > 255) cd = 255;
                        int cr = cd, cg = cd, cb = (cd * 252) >> 8;
                        if (ndl > -12 && ndl < 36) {
                            int tw = 36 - (ndl < 0 ? -ndl : ndl);
                            cr += tw; cg += tw >> 2;
                        }
                        int ica = 256 - ca;
                        r = (r * ica + cr * ca) >> 8;
                        g = (g * ica + cg * ca) >> 8;
                        b = (b * ica + cb * ca) >> 8;
                    }

                    if (ndl > -12 && ndl < 28) {
                        int tw = 22 - ((ndl - 6) < 0 ? -(ndl - 6) : (ndl - 6));
                        if (tw > 0) { r += tw; g += tw >> 2; }
                    }
                } else {
                    r = (sr * 9)  >> 8;
                    g = (sg * 13) >> 8;
                    b = (sb * 26) >> 8;
                    if (cld > 40) {
                        int cd = cld >> 4;
                        r += cd >> 2; g += cd >> 1; b += cd;
                    }
                    int city = e_meta[idx] >> 1;
                    if (city > 6 && cld < 175) {
                        int night_k = clampi((-ndl - 10) * 6, 0, 256);
                        int c_vis = (city * (256 - (cld >> 1)) * night_k) >> 14;
                        r += (c_vis * 255) >> 6;
                        g += (c_vis * 195) >> 6;
                        b += (c_vis * 92)  >> 6;
                    }
                }

                if (rim > 124) {
                    int rf = rim - 124;
                    int rk = (((rf * rf) >> 7) * clampi(ndl + 84, 18, 256)) >> 8;
                    r += (rk * 58)  >> 8;
                    g += (rk * 162) >> 8;
                    b += (rk * 255) >> 8;
                }

                uint16_t col = earth_dither565(r, g, b, x, y);
                if (d2 > ER2 - 330) {
                    int cov = ((ER2 - d2) * 198) >> 8;
                    row[x] = r3d_blend565(row[x], col, (uint8_t)clampi(cov, 0, 255));
                } else {
                    row[x] = col;
                }
            }
            uq0 = uq1; vq0 = vq1; ndl0 = ndl1; ndh0 = ndh1; rim0 = rim1;
        }
    }

    if (E->moon_front) draw_moon_band(B);
}

/* =========================================================================
 * WORLD 3 RENDERER: NATIVE 464p STUDIO ORBS (CHROME, SNELL GLASS, 24K GOLD)
 * ========================================================================= */

/* Fast marble floor color evaluator for both floor scanlines & Crystal Glass Snell refraction! */
static inline void eval_marble_floor(int32_t wx_q8, int32_t wz_q8, int *out_r, int *out_g, int *out_b)
{
    int ix = (wx_q8 + 16384) >> 8;
    int iz = (wz_q8 + 16384) >> 8;
    int dark = (ix ^ iz) & 1;
    int v1 = r3d_sin256[((wx_q8 * 2 + wz_q8 * 3) >> 4) & 255];
    int vein = r3d_sin256[((wx_q8 * 3 - wz_q8 * 2 + v1) >> 3) & 255] + 128; /* 0..255 */
    if (!dark) {
        /* Carrara Pearl Marble with delicate slate veining */
        int k = 216 - ((vein * 44) >> 8);
        *out_r = k + 6;
        *out_g = k + 2;
        *out_b = k - 2;
    } else {
        /* Nero Marquina Obsidian Marble with subtle champagne gold veining */
        int k = 22 + ((vein * 24) >> 8);
        *out_r = k + 4;
        *out_g = k + 3;
        *out_b = k + 6;
    }
}

static void IRAM_ATTR render_orbs_band(const band_t *B)
{
    const orbs_state_t *O = &G.orbs;
    float inv_f = 1.0f / O->focal;

    /* Precompute shadow & reflection params in Q8 for zero-float floor inner loop */
    int32_t shx[4], shz[4], shr2[4], shinv[4];
    int32_t rfx[4], rfz[4], rfr2[4];
    for (int i = 0; i < 4; i++) {
        shx[i]  = (int32_t)(O->sh_x[i] * 256.0f);
        shz[i]  = (int32_t)(O->sh_z[i] * 256.0f);
        int32_t r8 = (int32_t)(O->sh_r[i] * 256.0f);
        shr2[i] = r8 * r8;
        shinv[i] = shr2[i] > 256 ? (65536 / (shr2[i] >> 8)) : 256;

        rfx[i]  = (int32_t)(O->orb_pos[i].x * 256.0f);
        rfz[i]  = (int32_t)(O->orb_pos[i].z * 256.0f);
        int32_t rr8 = (int32_t)(O->orb_rad[i] * 1.15f * 256.0f);
        rfr2[i] = rr8 * rr8;
    }
    bool has_rip = O->ripple_t > 0.01f;
    int32_t rip_x = (int32_t)(O->ripple_x * 256.0f);
    int32_t rip_z = (int32_t)(O->ripple_z * 256.0f);
    int32_t rip_rad = (int32_t)((1.0f - O->ripple_t) * 3.4f * 256.0f);
    int rip_amp = (int)(O->ripple_t * 170.0f);

    /* Precompute ZERO-DIVISION reflection reciprocals */
    int32_t rfr2_p3 = rfr2[3] * 3;
    int32_t rfinv3  = rfr2_p3 > 256 ? (65536 / (rfr2_p3 >> 8)) : 256;
    int32_t rfinv2  = rfr2[2] > 256 ? (65536 / (rfr2[2] >> 8)) : 256;

    /* 1. Golden-hour Studio Cyclorama Sky + Veined Carrara/Nero Perspective Marble Floor */
    for (int y = B->y0; y < B->y1; y++) {
        int xa = gd_xa[y], xb = gd_xb[y];
        if (xa >= xb) continue;
        uint16_t *row = B->px + (y - B->y0) * LW;

        float cy_n = ((float)VIEW_CY - (float)y) * inv_f;
        float ry0  = O->cam_f.y + O->cam_u.y * cy_n;

        int hr, hg, hb;
        if (y < 236) {
            int t = (y * 278) >> 8;
            int t2 = (t * t) >> 8;
            hr = 10 + ((118 * t2) >> 8);
            hg = 16 + ((76  * t2) >> 8);
            hb = 36 + ((58  * t)  >> 8);
        } else {
            hr = 98; hg = 74; hb = 68;
        }

        if (ry0 >= -0.018f) {
            uint16_t c0 = earth_dither565(hr, hg, hb, 0, y);
            uint16_t c1 = earth_dither565(hr, hg, hb, 1, y);
            for (int x = xa; x < xb; x++) row[x] = (x & 1) ? c1 : c0;
            continue;
        }

        float t_pl = -O->cam_pos.y / ry0;
        if (t_pl > 22.0f) {
            uint16_t c0 = earth_dither565(hr, hg, hb, 0, y);
            uint16_t c1 = earth_dither565(hr, hg, hb, 1, y);
            for (int x = xa; x < xb; x++) row[x] = (x & 1) ? c1 : c0;
            continue;
        }

        float rx0 = O->cam_f.x + O->cam_u.x * cy_n;
        float rz0 = O->cam_f.z + O->cam_u.z * cy_n;
        float cx0 = ((float)xa - (float)VIEW_CX) * inv_f;
        int32_t wx_q16  = (int32_t)((O->cam_pos.x + (rx0 + O->cam_r.x * cx0) * t_pl) * 65536.0f);
        int32_t wz_q16  = (int32_t)((O->cam_pos.z + (rz0 + O->cam_r.z * cx0) * t_pl) * 65536.0f);
        int32_t dwx_q16 = (int32_t)(O->cam_r.x * inv_f * t_pl * 65536.0f);
        int32_t dwz_q16 = (int32_t)(O->cam_r.z * inv_f * t_pl * 65536.0f);

        int fog = clampi((int)((t_pl - 3.6f) * 20.0f), 0, 248);
        int ifog = 256 - fog;
        /* Only run orb shadows & reflections on the floor zone actually near the orbs (y > 220 & t_pl < 6.4)! */
        bool near_orbs = (y > 220 && t_pl < 6.4f);

        /* Precompute opaque interior X-skip spans for Chrome (0), Gold (2), Plasma (3) -> skips ~35% of hidden floor! */
        int sk_a[3], sk_b[3], n_sk = 0;
        static const int OPAQ_IDS[3] = {0, 2, 3};
        for (int s = 0; s < 3; s++) {
            int oi = OPAQ_IDS[s];
            float r_in = O->sr[oi] - 2.0f;
            if (r_in > 4.0f) {
                float dy_s = (float)y + 0.5f - O->sy[oi];
                float rem = r_in * r_in - dy_s * dy_s;
                if (rem > 4.0f) {
                    float dx_s = sqrtf(rem);
                    sk_a[n_sk] = (int)ceilf(O->sx[oi] - dx_s);
                    sk_b[n_sk] = (int)floorf(O->sx[oi] + dx_s);
                    n_sk++;
                }
            }
        }

        for (int x = xa; x < xb; x++) {
            int32_t wx8 = wx_q16 >> 8;
            int32_t wz8 = wz_q16 >> 8;
            wx_q16 += dwx_q16;
            wz_q16 += dwz_q16;

            /* Fast-skip floor shading strictly covered by opaque foreground spheres! */
            bool hidden = false;
            for (int s = 0; s < n_sk; s++) {
                if (x >= sk_a[s] && x <= sk_b[s]) { hidden = true; break; }
            }
            if (hidden) continue;

            int mr, mg, mb;
            if (near_orbs) {
                eval_marble_floor(wx8, wz8, &mr, &mg, &mb);
                int fx = wx8 & 255, fz = wz8 & 255;
                if (fx < 4 || fx > 251 || fz < 4 || fz > 251) {
                    mr = (mr * 212) >> 8;
                    mg = (mg * 212) >> 8;
                    mb = (mb * 212) >> 8;
                }

                int shad = 256;
                for (int k = 0; k < 4; k++) {
                    int32_t dx = wx8 - shx[k], dz = wz8 - shz[k];
                    if (dx > 340 || dx < -340 || dz > 340 || dz < -340) continue;
                    int32_t d2 = dx * dx + dz * dz;
                    if (d2 < shr2[k]) {
                        int s = 256 - (((d2 >> 8) * shinv[k]) >> 8);
                        if (s > 0) {
                            int s2 = (s * s) >> 8;
                            int dark = (k == 1) ? 105 : 172;
                            shad = (shad * (256 - ((dark * s2) >> 8))) >> 8;
                        }
                    }
                }
                mr = (mr * shad) >> 8;
                mg = (mg * shad) >> 8;
                mb = (mb * shad) >> 8;

                int32_t pdx = wx8 - rfx[3], pdz = wz8 - rfz[3];
                if (pdx < 280 && pdx > -280 && pdz < 280 && pdz > -280) {
                    int32_t pd2 = pdx * pdx + pdz * pdz;
                    if (pd2 < rfr2_p3) {
                        int pf = 256 - (((pd2 >> 8) * rfinv3) >> 8);
                        if (pf > 0) {
                            int pf2 = (pf * pf) >> 9;
                            mr += pf2 >> 2;
                            mg += (pf2 * 3) >> 2;
                            mb += pf2;
                        }
                    }
                }
                int32_t gdx = wx8 - rfx[2], gdz = wz8 - rfz[2];
                if (gdx < 260 && gdx > -260 && gdz < 260 && gdz > -260) {
                    int32_t gd2 = gdx * gdx + gdz * gdz;
                    if (gd2 < rfr2[2]) {
                        int gf = (256 - (((gd2 >> 8) * rfinv2) >> 8)) >> 2;
                        if (gf > 0) { mr += gf; mg += (gf * 3) >> 2; mb += gf >> 3; }
                    }
                }
            } else {
                /* Distant horizon marble tiles: ultra-fast 1-op checker without heavy veining! */
                int dark = (((wx8 + 16384) >> 8) ^ ((wz8 + 16384) >> 8)) & 1;
                if (!dark) { mr = 198; mg = 194; mb = 190; }
                else       { mr = 34;  mg = 34;  mb = 38;  }
            }

            if (has_rip) {
                int32_t rdx = wx8 - rip_x, rdz = wz8 - rip_z;
                int32_t approx_r = (rdx < 0 ? -rdx : rdx) + (rdz < 0 ? -rdz : rdz);
                if (approx_r < rip_rad + 220 && approx_r > rip_rad - 220) {
                    int32_t d = (int32_t)sqrtf((float)(rdx * rdx + rdz * rdz));
                    int diff = d - rip_rad;
                    if (diff < 0) diff = -diff;
                    if (diff < 44) {
                        int rf = ((44 - diff) * rip_amp * 5958) >> 18;
                        mr += rf >> 1; mg += rf; mb += rf + (rf >> 2);
                    }
                }
            }

            if (fog > 0) {
                mr = (mr * ifog + hr * fog) >> 8;
                mg = (mg * ifog + hg * fog) >> 8;
                mb = (mb * ifog + hb * fog) >> 8;
            }
            row[x] = r3d_rgb565(mr, mg, mb);
        }
    }

    /* 2. Render 4 Analytic Sub-Pixel Anti-Aliased Native 464p PBR Orbs (Pure Integer Inner Loops!) */
    const int16_t  *sq_lut     = r3d_sqrt_q14;
    const uint16_t *mc_chrome  = r3d_get_matcap(MC_CHROME);
    const uint16_t *mc_gold    = r3d_get_matcap(MC_GOLD);
    const uint16_t *mc_crystal = r3d_get_matcap(MC_CRYSTAL);
    const uint16_t *mc_carbon  = r3d_get_matcap(MC_CARBON);
    int plasma_ph = (int)(G.t * 160.0f);
    int pulse_k   = (int)(O->pulse_t * 110.0f);
    int pr_add = (int)(O->pulse_col.x * (float)pulse_k);
    int pg_add = (int)(O->pulse_col.y * (float)pulse_k);
    int pb_add = (int)(O->pulse_col.z * (float)pulse_k);

    for (int oi = 0; oi < 4; oi++) {
        int id = O->order[oi];
        float cx = O->sx[id], cy = O->sy[id], rad = O->sr[id];
        if (rad < 3.0f) continue;

        if (id == 3) {
            r3d_add_glow_aa(B, cx, cy, rad * 1.85f, 36, 210, 255, 118);
        }

        int y0 = clampi((int)floorf(cy - rad - 1.0f), B->y0, B->y1);
        int y1 = clampi((int)ceilf(cy + rad + 1.0f),  B->y0, B->y1);
        if (y0 >= y1) continue;

        float r_out = rad + 0.8f;
        float r_out2 = r_out * r_out;
        float r2 = rad * rad;
        float inv_r = 1.0f / rad;
        int32_t dmu_q16 = (int32_t)((0.488f * 127.0f * inv_r) * 65536.0f);
        int32_t aa_inner = (int32_t)((r2 - rad * 2.2f) * 16.0f);
        int32_t aa_outer = (int32_t)(r_out2 * 16.0f);
        int32_t aa_inv   = aa_outer > aa_inner ? (255 * 4096) / (aa_outer - aa_inner) : 4096;
        int32_t inv_r2_q20 = (int32_t)((4096.0f * 1048576.0f) / (r2 * 16.0f));
        int32_t icx_q4 = (int32_t)(cx * 16.0f);

        for (int y = y0; y < y1; y++) {
            float fy = (float)y + 0.5f - cy;
            float rem = r_out2 - fy * fy;
            if (rem <= 0.0f) continue;
            float dx_m = sqrtf(rem);
            int x0 = clampi((int)floorf(cx - dx_m), gd_xa[y], gd_xb[y]);
            int x1 = clampi((int)ceilf(cx + dx_m),  gd_xa[y], gd_xb[y]);
            uint16_t *row = B->px + (y - B->y0) * LW;
            float ny = -fy * inv_r;
            int mv = clampi((int)((0.5f - ny * 0.488f) * 127.0f), 0, 127);
            int mv_row = mv << 7;
            int32_t fy_q4 = (int32_t)(fy * 16.0f);
            int32_t fy2_q4 = (fy_q4 * fy_q4) >> 4;
            int32_t fx_q4 = ((x0 << 4) + 8) - icx_q4;
            int32_t mu_q16 = (int32_t)((((float)x0 + 0.5f - cx) * inv_r * 0.488f + 0.5f) * 127.0f * 65536.0f);

            if (id == 0 || id == 2) {
                /* ULTRA-FAST PURE-INTEGER CHROME & 24K GOLD INNER LOOP (0 floats per pixel!) */
                const uint16_t *mc = (id == 0) ? mc_chrome : mc_gold;
                for (int x = x0; x < x1; x++, fx_q4 += 16, mu_q16 += dmu_q16) {
                    int32_t d2_q4 = ((fx_q4 * fx_q4) >> 4) + fy2_q4;
                    if (d2_q4 >= aa_outer) continue;
                    int mu = mu_q16 >> 16;
                    if ((unsigned)mu > 127u) mu = mu < 0 ? 0 : 127;
                    uint16_t col = mc[mv_row | mu];
                    if (pulse_k > 4) {
                        int r2_i = (int)(((int64_t)d2_q4 * inv_r2_q20) >> 20);
                        if (r2_i > 4095) r2_i = 4095;
                        int rim_k = (256 - (sq_lut[r2_i] >> 6)) >> 1;
                        col = r3d_add565(col, (pr_add * rim_k) >> 8, (pg_add * rim_k) >> 8, (pb_add * rim_k) >> 8);
                    }
                    if (d2_q4 > aa_inner) {
                        int cov = ((aa_outer - d2_q4) * aa_inv) >> 12;
                        row[x] = r3d_blend565(row[x], col, (uint8_t)clampi(cov, 0, 255));
                    } else {
                        row[x] = col;
                    }
                }
            } else if (id == 3) {
                /* FAST PURE-INTEGER PLASMA CORE INNER LOOP */
                int ny_i = (int)(ny * 256.0f);
                for (int x = x0; x < x1; x++, fx_q4 += 16, mu_q16 += dmu_q16) {
                    int32_t d2_q4 = ((fx_q4 * fx_q4) >> 4) + fy2_q4;
                    if (d2_q4 >= aa_outer) continue;
                    int mu = mu_q16 >> 16;
                    if ((unsigned)mu > 127u) mu = mu < 0 ? 0 : 127;
                    uint16_t col = mc_carbon[mv_row | mu];
                    int wv = r3d_sin256[(mu * 2 + plasma_ph) & 255] >> 2;
                    int band = ny_i - wv;
                    if (band < 0) band = -band;
                    if (band < 62) {
                        int bf = (62 - band) * 4;
                        int b2 = (bf * bf) >> 8;
                        col = r3d_add565(col, b2 >> 2, (b2 * 230) >> 8, b2);
                    }
                    if (d2_q4 > aa_inner) {
                        int cov = ((aa_outer - d2_q4) * aa_inv) >> 12;
                        row[x] = r3d_blend565(row[x], col, (uint8_t)clampi(cov, 0, 255));
                    } else {
                        row[x] = col;
                    }
                }
            } else {
                /* Orb 1: Genuine Snell Optical Crystal Glass with distance-fogged marble refraction! */
                float base_rdx = O->cam_f.x - O->cam_u.x * (ny * 0.62f);
                float base_rdy = O->cam_f.y - O->cam_u.y * (ny * 0.62f);
                float base_rdz = O->cam_f.z - O->cam_u.z * (ny * 0.62f);
                float crx_s = O->cam_r.x * (0.62f * inv_r);
                float cry_s = O->cam_r.y * (0.62f * inv_r);
                float crz_s = O->cam_r.z * (0.62f * inv_r);
                float fx_f = (float)x0 + 0.5f - cx;
                for (int x = x0; x < x1; x++, fx_q4 += 16, mu_q16 += dmu_q16, fx_f += 1.0f) {
                    int32_t d2_q4 = ((fx_q4 * fx_q4) >> 4) + fy2_q4;
                    if (d2_q4 >= aa_outer) continue;
                    int r2_i = (int)(((int64_t)d2_q4 * inv_r2_q20) >> 20);
                    if (r2_i > 4095) r2_i = 4095;
                    int mu = mu_q16 >> 16;
                    if ((unsigned)mu > 127u) mu = mu < 0 ? 0 : 127;
                    uint16_t mc_c = mc_crystal[mv_row | mu];

                    float rdx = base_rdx - crx_s * fx_f;
                    float rdy = base_rdy - cry_s * fx_f;
                    float rdz = base_rdz - crz_s * fx_f;
                    int rr, rg, rb;
                    if (rdy < -0.05f) {
                        float tp = -O->orb_pos[1].y / rdy;
                        int rfog = clampi((int)((tp - 2.4f) * 44.0f), 0, 256);
                        if (tp > 7.5f) tp = 7.5f;
                        int32_t wx8 = (int32_t)((O->orb_pos[1].x + rdx * tp) * 256.0f);
                        int32_t wz8 = (int32_t)((O->orb_pos[1].z + rdz * tp) * 256.0f);
                        eval_marble_floor(wx8, wz8, &rr, &rg, &rb);
                        if (rfog > 0) {
                            int irf = 256 - rfog;
                            rr = (rr * irf + 128 * rfog) >> 8;
                            rg = (rg * irf + 155 * rfog) >> 8;
                            rb = (rb * irf + 195 * rfog) >> 8;
                        }
                        rr = (rr * 172) >> 8; rg = (rg * 222) >> 8; rb = (rb * 255) >> 8;
                    } else {
                        int h = clampi((int)((1.0f - rdy) * 145.0f), 0, 255);
                        rr = 28 + ((h * 110) >> 8);
                        rg = 72 + ((h * 112) >> 8);
                        rb = 148 + ((h * 82) >> 8);
                    }
                    uint16_t refr_c = r3d_rgb565(rr, rg, rb);
                    int inv_nz = 256 - (sq_lut[r2_i] >> 6);
                    int fres_a = 52 + (((inv_nz * inv_nz) >> 8) * 200 >> 8);
                    uint16_t col = r3d_blend565(refr_c, mc_c, (uint8_t)clampi(fres_a, 0, 255));
                    if (d2_q4 > aa_inner) {
                        int cov = ((aa_outer - d2_q4) * aa_inv) >> 12;
                        row[x] = r3d_blend565(row[x], col, (uint8_t)clampi(cov, 0, 255));
                    } else {
                        row[x] = col;
                    }
                }
            }
        }
    }
}

/* =========================================================================
 * UNIFIED BAND DISPATCH (Called in parallel on Core 0 + Core 1!)
 * ========================================================================= */

void IRAM_ATTR scenes_draw_band(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    switch (G.scene) {
    case SCENE_AURELIA:
        r3d_render_mesh_band(B, zbuf);
        break;
    case SCENE_EARTH:
        render_earth_band(B);
        break;
    case SCENE_TOURB:
        r3d_render_mesh_band(B, zbuf);
        break;
    case SCENE_ORBS:
        render_orbs_band(B);
        break;
    default:
        break;
    }

    /* Sleek cross-scene iris transition flash */
    if (G.trans_t > 0.02f) {
        int a = (int)(G.trans_t * G.trans_t * 145.0f);
        uint16_t w = r3d_rgb565(220, 238, 255);
        for (int y = B->y0; y < B->y1; y++) {
            uint16_t *row = B->px + (y - B->y0) * LW;
            for (int x = gd_xa[y]; x < gd_xb[y]; x++) {
                row[x] = r3d_blend565(row[x], w, (uint8_t)a);
            }
        }
    }
}
