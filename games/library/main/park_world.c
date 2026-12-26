// Procedural Auto-Expanding HD-2D 90s Retro Arcade Room — supports 1..64 games with zero OS reflash!
#include "park_world.h"

#include <math.h>
#include <string.h>

uint32_t park_hash_str(const char *s)
{
    uint32_t h = 2166136261u;
    if (!s) return h;
    for (; *s; s++) {
        h ^= (uint8_t)*s;
        h *= 16777619u;
    }
    return h;
}

void park_world_init_default(park_world_t *w)
{
    if (!w) return;
    w->cols    = 2;
    w->rows    = 1;
    w->tw      = 14;
    w->th      = 11;
    w->world_w = w->tw * PARK_TILE;
    w->world_h = w->th * PARK_TILE;
    w->mid_tx  = 6;
    w->mid_ty  = 8;
    w->spawn_x = (float)(w->mid_tx * PARK_TILE + 14);
    w->spawn_y = 186.0f;
}

/* Purely genre-driven + deterministic hash wing classifier — zero hardcoded ID whitelist needed
 * so ANY newly created game automatically lands in a matching arcade wing without OS reflash! */
static park_zone_t preferred_zone(const lib_game_t *g)
{
    if (!g) return ZONE_FANTASY;
    const char *gn = g->genre;
    if (strstr(gn, "RPG") || strstr(gn, "DUNGEON") || strstr(gn, "STORY") ||
        strstr(gn, "QUEST") || strstr(gn, "FANTASY") || strstr(gn, "ADVENT") ||
        strstr(gn, "ROGUE"))
        return ZONE_FANTASY;
    if (strstr(gn, "RACE") || strstr(gn, "KART") || strstr(gn, "DRIVE") ||
        strstr(gn, "CITY") || strstr(gn, "SPORT") || strstr(gn, "TENNIS") ||
        strstr(gn, "PONG") || strstr(gn, "SPEED") || strstr(gn, "DRIFT"))
        return ZONE_SPEEDWAY;
    if (strstr(gn, "ARCADE") || strstr(gn, "ACTION") || strstr(gn, "PUZZLE") ||
        strstr(gn, "PLAT") || strstr(gn, "STEALTH") || strstr(gn, "BOMB") ||
        strstr(gn, "FIGHT") || strstr(gn, "RHYTHM") || strstr(gn, "DISCO") ||
        strstr(gn, "JUMP") || strstr(gn, "SKY"))
        return ZONE_ARCADE;
    if (strstr(gn, "SPACE") || strstr(gn, "SCI") || strstr(gn, "PET") ||
        strstr(gn, "VOICE") || strstr(gn, "3D") || strstr(gn, "SIM") ||
        strstr(gn, "WATCH") || strstr(gn, "DEMO") || strstr(gn, "SHOOT") ||
        strstr(gn, "CYBER") || strstr(gn, "GARDEN") || strstr(gn, "PLANT"))
        return ZONE_STARLIGHT;

    static const park_zone_t RING[4] = {
        ZONE_FANTASY, ZONE_SPEEDWAY, ZONE_ARCADE, ZONE_STARLIGHT
    };
    return RING[park_hash_str(g->id) & 3u];
}

typedef struct {
    park_zone_t zone;
    int         tx, ty;
    float       dist2;
} bay_cand_t;

void park_world_layout_rides(const lib_game_t *games, int ngames,
                             park_ride_pad_t *pads, park_world_t *w)
{
    if (pads) memset(pads, 0, sizeof(park_ride_pad_t) * LIB_MAX_GAMES);
    if (!w) return;
    if (ngames < 0) ngames = 0;
    if (ngames > LIB_MAX_GAMES) ngames = LIB_MAX_GAMES;

    if (ngames == 0 || !games) {
        park_world_init_default(w);
        return;
    }

    /* Choose balanced even column count (2, 4, 6, or 8) so Left & Right cabinet banks
     * frame the glossy central neon promenade cleanly at any catalog size (1..64 games!). */
    int cols;
    if (ngames <= 4)       cols = 2;
    else if (ngames <= 16) cols = 4;
    else if (ngames <= 36) cols = 6;
    else                   cols = 8;

    int rows = (ngames + cols - 1) / cols;
    if (rows < 1) rows = 1;
    if (rows > 8) rows = 8;

    int half_c = cols / 2;
    int half_r = rows / 2;

    int mid_tx = 2 + half_c * 4;
    int tw     = cols * 4 + 6;
    int mid_ty = (rows == 1) ? 8 : (3 + half_r * 6 - 1);

    int last_ty = (rows == 1) ? 3 : (mid_ty + 2 + (rows - 1 - half_r) * 6);
    int th      = (rows == 1) ? 11 : (last_ty + 7);

    w->cols    = cols;
    w->rows    = rows;
    w->tw      = tw;
    w->th      = th;
    w->world_w = tw * PARK_TILE;
    w->world_h = th * PARK_TILE;
    w->mid_tx  = mid_tx;
    w->mid_ty  = mid_ty;
    w->spawn_x = (float)(mid_tx * PARK_TILE + 14);
    w->spawn_y = (rows == 1) ? 186.0f : (float)(mid_ty * PARK_TILE + 16);

    if (!pads) return;

    /* Generate all cols * rows symmetric cabinet bays and sort center-outward around spawn
     * so even with 1..64 games the player ALWAYS spawns surrounded by real glowing cabinets! */
    bay_cand_t bays[LIB_MAX_GAMES];
    int nbays = 0;
    for (int r = 0; r < rows && nbays < LIB_MAX_GAMES; r++) {
        int ty = (rows == 1) ? 3
               : ((r < half_r) ? (3 + r * 6) : (mid_ty + 2 + (r - half_r) * 6));
        for (int c = 0; c < cols && nbays < LIB_MAX_GAMES; c++) {
            int tx = (c < half_c) ? (2 + c * 4) : (mid_tx + 2 + (c - half_c) * 4);
            park_zone_t z;
            if (rows == 1) {
                z = (c < half_c) ? ZONE_FANTASY : ZONE_SPEEDWAY;
            } else if (c < half_c) {
                z = (r < half_r) ? ZONE_FANTASY : ZONE_ARCADE;
            } else {
                z = (r < half_r) ? ZONE_SPEEDWAY : ZONE_STARLIGHT;
            }
            float cx = (float)(tx * PARK_TILE + CAB_W / 2);
            float cy = (float)(ty * PARK_TILE + CAB_H / 2);
            float dx = cx - w->spawn_x;
            float dy = cy - w->spawn_y;
            bays[nbays].zone  = z;
            bays[nbays].tx    = tx;
            bays[nbays].ty    = ty;
            bays[nbays].dist2 = dx * dx + dy * dy;
            nbays++;
        }
    }

    /* Deterministic insertion sort ascending by distance from spawn (tie-break: ty, tx) */
    for (int i = 1; i < nbays; i++) {
        bay_cand_t key = bays[i];
        int j = i - 1;
        while (j >= 0 &&
               (bays[j].dist2 > key.dist2 + 0.5f ||
                (fabsf(bays[j].dist2 - key.dist2) <= 0.5f &&
                 (bays[j].ty > key.ty || (bays[j].ty == key.ty && bays[j].tx > key.tx))))) {
            bays[j + 1] = bays[j];
            j--;
        }
        bays[j + 1] = key;
    }

    bool taken[LIB_MAX_GAMES] = {0};
    for (int i = 0; i < ngames && i < nbays; i++) {
        park_zone_t want = preferred_zone(&games[i]);
        int slot = -1;
        for (int b = 0; b < nbays; b++) {
            if (!taken[b] && bays[b].zone == want) { slot = b; break; }
        }
        if (slot < 0) {
            for (int b = 0; b < nbays; b++) {
                if (!taken[b]) { slot = b; break; }
            }
        }
        if (slot < 0) break;
        taken[slot] = true;
        pads[i].used     = true;
        pads[i].game_idx = i;
        pads[i].zone     = bays[slot].zone;
        pads[i].tx       = bays[slot].tx;
        pads[i].ty       = bays[slot].ty;
        pads[i].ent_x    = (float)(pads[i].tx * PARK_TILE + CAB_W / 2);
        pads[i].ent_y    = (float)(pads[i].ty * PARK_TILE + CAB_H + 42);
    }
}

park_zone_t park_world_zone_at(const park_world_t *w, float wx, float wy)
{
    if (!w) return ZONE_PLAZA;
    float mx = w->spawn_x;
    float my = w->spawn_y;
    if (fabsf(wx - mx) <= 56.0f && fabsf(wy - my) <= 52.0f) return ZONE_PLAZA;
    if (wx < mx && wy < my)  return ZONE_FANTASY;
    if (wx >= mx && wy < my) return ZONE_SPEEDWAY;
    if (wx < mx && wy >= my) return ZONE_ARCADE;
    return ZONE_STARLIGHT;
}

const char *park_zone_name(park_zone_t z)
{
    switch (z) {
    case ZONE_PLAZA:     return "ARCADE ROOM";
    case ZONE_FANTASY:   return "QUEST ALLEY";
    case ZONE_SPEEDWAY:  return "TURBO BAY";
    case ZONE_ARCADE:    return "NEON ALLEY";
    case ZONE_STARLIGHT: return "CYBER LOUNGE";
    default:             return "ARCADE ROOM";
    }
}

static bool rect_hit(float x, float y, float rx, float ry, float rw, float rh)
{
    return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

bool park_world_walkable(const park_world_t *w, float wx, float wy,
                         const park_ride_pad_t *pads, int ngames)
{
    if (!w) return false;
    /* Indoor perimeter wall boundary (generous clearance for big 48x60 avatar feet!) */
    if (wx < 36.0f || wx > (float)w->world_w - 36.0f ||
        wy < 54.0f || wy > (float)w->world_h - 34.0f) {
        return false;
    }

    /* ONLY active playable Game Cabinets exist in the Arcade Room — ZERO non-game obstacles! */
    if (pads) {
        for (int i = 0; i < ngames && i < LIB_MAX_GAMES; i++) {
            if (!pads[i].used) continue;
            float bx = (float)(pads[i].tx * PARK_TILE);
            float by = (float)(pads[i].ty * PARK_TILE);
            if (rect_hit(wx, wy, bx - 4.0f, by - 2.0f, (float)CAB_W + 8.0f, (float)CAB_H + 2.0f))
                return false;
        }
    }

    return true;
}

void park_world_clamp_walkable(float *x, float *y, const park_world_t *w,
                               const park_ride_pad_t *pads, int ngames)
{
    if (!x || !y || !w) return;
    if (park_world_walkable(w, *x, *y, pads, ngames)) return;

    static const float OFFS[][2] = {
        {0, 24}, {0, -24}, {24, 0}, {-24, 0},
        {0, 48}, {0, -48}, {48, 0}, {-48, 0},
        {32, 32}, {-32, 32}, {32, -32}, {-32, -32},
    };
    for (int i = 0; i < (int)(sizeof(OFFS) / sizeof(OFFS[0])); i++) {
        float nx = *x + OFFS[i][0];
        float ny = *y + OFFS[i][1];
        if (park_world_walkable(w, nx, ny, pads, ngames)) {
            *x = nx;
            *y = ny;
            return;
        }
    }
    *x = w->spawn_x;
    *y = w->spawn_y;
}

void park_world_move(const park_world_t *w, float *x, float *y, float dx, float dy,
                     const park_ride_pad_t *pads, int ngames)
{
    if (!w || !x || !y) return;
    float nx = *x + dx;
    float ny = *y + dy;
    if (park_world_walkable(w, nx, ny, pads, ngames)) {
        *x = nx;
        *y = ny;
        return;
    }
    if (park_world_walkable(w, nx, *y, pads, ngames)) {
        *x = nx;
        return;
    }
    if (park_world_walkable(w, *x, ny, pads, ngames)) {
        *y = ny;
    }
}

park_poi_t park_world_near_poi(float wx, float wy, const park_ride_pad_t *pads,
                               const lib_game_t *games, int ngames)
{
    park_poi_t best = {.type = POI_NONE, .id = -1, .label = ""};
    if (!pads || !games) return best;
    float best_d2 = 52.0f * 52.0f;

    for (int i = 0; i < ngames && i < LIB_MAX_GAMES; i++) {
        if (!pads[i].used) continue;
        float dx = wx - pads[i].ent_x;
        float dy = wy - pads[i].ent_y;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best.type = POI_RIDE;
            best.id = i;
            best.x = pads[i].ent_x;
            best.y = pads[i].ent_y;
            best.label = games[i].name;
        }
    }
    return best;
}

park_poi_t park_world_hit_poi(float wx, float wy, const park_ride_pad_t *pads,
                              const lib_game_t *games, int ngames)
{
    park_poi_t none = {.type = POI_NONE, .id = -1, .label = ""};
    if (!pads || !games) return none;
    for (int i = 0; i < ngames && i < LIB_MAX_GAMES; i++) {
        if (!pads[i].used) continue;
        float bx = (float)(pads[i].tx * PARK_TILE);
        float by = (float)(pads[i].ty * PARK_TILE);
        if (rect_hit(wx, wy, bx - 6.0f, by - 14.0f, (float)CAB_W + 12.0f, (float)CAB_H + 46.0f)) {
            park_poi_t p = {POI_RIDE, i, pads[i].ent_x, pads[i].ent_y, games[i].name};
            return p;
        }
    }
    return none;
}

bool park_world_ride_entrance(int game_idx, const park_ride_pad_t *pads, int ngames,
                              float *out_x, float *out_y)
{
    if (!pads || game_idx < 0 || game_idx >= ngames || game_idx >= LIB_MAX_GAMES || !pads[game_idx].used)
        return false;
    if (out_x) *out_x = pads[game_idx].ent_x;
    if (out_y) *out_y = pads[game_idx].ent_y;
    return true;
}
