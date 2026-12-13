// Crypt Rush internal state, dungeon map, entities, bosses, loot, and BLE Co-Op structures.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"
#include "plat.h"

#define MAP_W       28
#define MAP_H       28
#define TILE_PX     12

#define MAX_SPAWNERS 10
#define MAX_ENEMIES  32
#define MAX_PROJS    48
#define MAX_FX       36
#define MAX_FLOORS   4

#define LOOT_TIERS   4  /* 0=Starter, 1=Rare, 2=Epic, 3=Mythic */

typedef enum {
    MODE_TITLE = 0,
    MODE_CLASS,
    MODE_FLOOR_INTRO,
    MODE_PLAY,
    MODE_MAP,
    MODE_GEAR,
    MODE_MENU,
    MODE_HELP,
    MODE_MP,
    MODE_FLOOR_CLEAR,
    MODE_GAMEOVER,
    MODE_VICTORY,
    MODE_DARK,
} game_mode_t;

typedef enum {
    T_FLOOR = 0,
    T_WALL,
    T_TORCH_WALL,
    T_CRACKED,
    T_DOOR,         /* locked iron door — requires brass key */
    T_CHEST,        /* wooden treasure chest — unlocks weapon/armor */
    T_GOLD_CHEST,   /* ornate vault chest — high-tier weapon/armor unlock */
    T_EXIT_LOCKED,  /* sealed dungeon stairs (opens when Boss dies!) */
    T_EXIT_OPEN,    /* open glowing stairs to next floor */
    T_SPIKES,       /* periodic floor spike trap */
    T_LAVA,         /* scorching hazard floor */
    T_KEY,          /* pickup: brass dungeon key */
    T_FOOD,         /* pickup: roast feast (+45 HP) */
    T_POTION,       /* pickup: ruby/mana potion (+60 HP + instant skill recharge) */
    T_GOLD,         /* pickup: treasure coins (+25 gold) */
    T_BARREL,       /* explosive powder keg — blast kills nearby foes & breaks cracked walls */
} tile_t;

typedef enum {
    EN_GOBLIN = 0,  /* fast rusher */
    EN_SKELETON,    /* steady melee + bone toss */
    EN_SLIME,       /* bouncy splitting/toxic */
    EN_WRAITH,      /* ghostly ranged bolts */
    EN_GOLEM,       /* armored bruiser */
    EN_DARK_KNIGHT, /* citadel elite */
} enemy_kind_t;

typedef enum {
    BOSS_WARDEN = 0, /* Floor 1: Bone Warden — orbiting bone shield + dash slam */
    BOSS_HYDRA,      /* Floor 2: Spore Hydra — 3-way venom volley + slime pods */
    BOSS_TITAN,      /* Floor 3: Forge Titan — radial magma rings + shockwave stomp */
    BOSS_LICH,       /* Floor 4: Arch-Lich — teleporting arcane beams + summon waves */
} boss_kind_t;

typedef enum {
    PROJ_KNIGHT = 0, /* sweeping steel / flame cleave arc */
    PROJ_ARROW,      /* fast piercing arrow / starbolt */
    PROJ_ARCANE,     /* homing mage orb / splash */
    PROJ_HOLY,       /* radiant cleric wave / smite */
    PROJ_ENEMY,      /* bone / venom / fireball */
    PROJ_BOSS,       /* heavy crimson/violet boss bolt */
} proj_kind_t;

typedef struct {
    const char *name;
    const char *role;
    const char *skill_name;
    uint8_t     col_main;
    uint8_t     col_accent;
    int         base_hp;
    float       base_spd;
    float       skill_cd;
} class_info_t;

typedef struct {
    const char *name;
    int         dmg;
    float       rate;       /* shots per second */
    float       range;      /* pixels */
    uint8_t     pierce;     /* 0 = stops on first hit, 1+ = pierces */
    uint8_t     spread;     /* 1 = single, 2 = twin, 3 = triple */
    uint8_t     col;
} weapon_def_t;

typedef struct {
    const char *name;
    int         hp_bonus;
    int         def_pct;    /* 0..45% damage reduction */
    float       spd_bonus;  /* px/s bonus */
    float       cd_mult;    /* skill cooldown multiplier (0.75..1.0) */
    uint8_t     col;
} armor_def_t;

typedef struct {
    bool        active;
    bool        alive;
    float       x, y;
    float       vx, vy;
    float       fx, fy;     /* facing unit vector */
    uint8_t     cls;        /* hero_cls_t */
    uint8_t     wep;        /* equipped weapon tier 0..3 */
    uint8_t     arm;        /* equipped armor tier 0..3 */
    int         hp, max_hp;
    float       atk_cd;
    float       skill_cd;
    float       skill_max_cd;
    float       shield_t;   /* active Aegis shield duration */
    float       dash_t;     /* active Ranger dash duration */
    float       hit_t;      /* flash timer */
    float       invuln_t;
    float       revive_t;   /* 0..1.5s when ally stands on tombstone */
    float       anim;
} player_t;

typedef struct {
    bool        active;
    uint8_t     tx, ty;
    float       x, y;
    uint8_t     kind;       /* enemy_kind_t spawned */
    int         hp, max_hp;
    float       spawn_t;
    float       hit_t;
} spawner_t;

typedef struct {
    bool        active;
    uint8_t     kind;
    float       x, y;
    float       vx, vy;
    int         hp, max_hp;
    int         dmg;
    float       spd;
    float       atk_cd;
    float       hit_t;
    float       stun_t;
    float       anim;
} enemy_t;

typedef struct {
    bool        active;
    bool        awake;
    bool        dead;
    uint8_t     kind;       /* boss_kind_t */
    float       x, y;
    float       home_x, home_y;
    float       vx, vy;
    int         hp, max_hp;
    float       phase_t;
    float       atk_t;
    float       orbit_a;
    float       hit_t;
    float       stun_t;
    int         state;      /* 0=chase, 1=charge/volley, 2=nova/teleport */
} boss_t;

typedef struct {
    bool        active;
    uint8_t     kind;
    uint8_t     owner;      /* 0=P0, 1=P1, 2=enemy/boss */
    uint8_t     tier;       /* weapon tier for visuals */
    uint8_t     pierce;
    bool        splash;
    float       x, y;
    float       vx, vy;
    float       life;
    int         dmg;
} proj_t;

typedef struct {
    bool        active;
    uint8_t     kind;       /* 0=spark, 1=ring, 2=text, 3=slash */
    uint8_t     col;
    float       x, y, vx, vy;
    float       r, max_r;
    float       t, dur;
    char        text[20];
} fx_t;

/* Persistent save record (CRC-protected in dedicated 64 KB "crypt" partition or NVS fallback) */
typedef struct {
    uint32_t    ver;            /* 1 */
    uint8_t     cls;            /* last selected class 0..3 */
    uint8_t     wep_mask[4];    /* unlocked weapon tiers bitmask per class (bit 0..3) */
    uint8_t     arm_mask[4];    /* unlocked armor tiers bitmask per class (bit 0..3) */
    uint8_t     eq_wep[4];      /* equipped weapon tier per class */
    uint8_t     eq_arm[4];      /* equipped armor tier per class */
    uint32_t    gold;
    uint32_t    kills;
    uint32_t    chests;
    uint8_t     best_floor;
    uint8_t     bosses_slain;
    uint8_t     sound_mode;
    uint8_t     pad;
} save_rec_t;

typedef struct {
    game_mode_t mode;
    game_mode_t prev_mode;
    float       t;
    float       mode_t;
    uint32_t    rng;

    /* Floor & dungeon map */
    int         floor;          /* 0..3 (and 4+ endless deep delve) */
    uint8_t     theme;          /* 0=crypt, 1=catacomb, 2=foundry, 3=citadel */
    uint8_t     tiles[MAP_H][MAP_W];
    uint8_t     explored[MAP_H][MAP_W]; /* 1 = revealed fog-of-war for Explored Map! */
    float       spike_t;
    bool        spikes_up;

    /* Run stats */
    int         keys;
    int         run_gold;
    int         run_kills;
    int         run_chests;
    float       run_time;
    float       hunger_t;       /* classic arcade gentle drain on deeper floors */
    int         boss_hp_shown;
    float       shake_t;

    /* Loot / status banners */
    char        banner_a[28];
    char        banner_b[28];
    uint8_t     banner_col;
    float       banner_t;

    /* Entities */
    player_t    p[2];           /* p[0] = local hero, p[1] = 2P BLE ally */
    spawner_t   spawners[MAX_SPAWNERS];
    enemy_t     enemies[MAX_ENEMIES];
    boss_t      boss;
    proj_t      projs[MAX_PROJS];
    fx_t        fx[MAX_FX];

    /* Camera */
    float       cam_x, cam_y;

    /* Input state (Gyro/Tilt movement ON by default; tap = attack!) */
    bool        touch;
    float       tx0, ty0, tx, ty;
    bool        stick_active;
    bool        atk_hold;       /* true while finger held on playfield (rapid attack) */
    bool        atk_tap;        /* queued tap-to-attack impulse */
    float       move_x, move_y;
    int         key_dx, key_dy;
    bool        boot_down;
    bool        gyro_ctrl;      /* true (default) = tilt/gyro move; false = touch drag move */
    bool        gyro_need_zero; /* capture comfortable wrist rest angle on entering floor */
    float       gx0, gy0;       /* neutral calibrated tilt */
    float       tilt_x, tilt_y; /* live normalized tilt vector (-1..1) */

    /* UI selection */
    int         ui_cls;         /* class being inspected on CLASS or GEAR screen */
    int         help_page;
    int         sound_mode;     /* 0=OFF, 1=MED, 2=LOUD */
    bool        in_run;

    /* Multiplayer */
    bool        mp_active;
    bool        mp_is_host;
    bool        mp_peer_ready;
    float       mp_tx_t;
    float       mp_rx_age;
    uint8_t     mp_peer_cls;
    uint8_t     mp_peer_wep;
    uint8_t     mp_peer_arm;

    /* Persistent progression */
    save_rec_t  sv;
    bool        dirty_save;
    float       save_cd;

    /* Current audio */
    bgm_t       cur_bgm;
} game_state_t;

extern game_state_t G;

uint32_t cr_rand(void);
float    cr_frand(void);
void     cr_banner(const char *a, const char *b, uint8_t col, float secs);
void     cr_set_bgm(bgm_t b);
void     cr_sfx(sfx_t s);

/* loot.c */
const class_info_t *loot_class_info(uint8_t cls);
const weapon_def_t *loot_weapon(uint8_t cls, uint8_t tier);
const armor_def_t  *loot_armor(uint8_t cls, uint8_t tier);
void                loot_init_save(save_rec_t *sv);
void                loot_apply_player_stats(player_t *p, bool full_heal);
void                loot_open_chest(bool gold_chest, uint8_t *out_cls, bool *out_is_arm, uint8_t *out_tier, int *out_gold);
int                 loot_count_unlocked(uint8_t cls);

/* dungeon.c */
const char *dungeon_floor_name(int floor);
const char *dungeon_boss_name(uint8_t kind);
bool        dungeon_is_solid(uint8_t tile);
void        dungeon_generate(int floor, uint32_t seed);

/* play.c */
void play_start_run(uint8_t cls, int start_floor);
void play_enter_floor(int floor);
void play_tick(float dt);
void play_trigger_attack(void);
void play_trigger_skill(int pidx);
void play_reveal_around(float wx, float wy);
void play_apply_remote_tile(int tx, int ty, uint8_t new_tile);
void play_apply_remote_hit(uint8_t target_type, uint8_t idx, int dmg, bool killed);
void play_apply_remote_skill(uint8_t cls, float x, float y);
void play_fx_ring(float x, float y, float max_r, uint8_t col, float dur);
void play_fx_text(float x, float y, const char *txt, uint8_t col);
void play_fx_sparks(float x, float y, uint8_t col, int count);

/* mp.c */
void mp_start(int role);
void mp_stop(void);
void mp_tick(float dt);
void mp_send_hello(void);
void mp_send_start(int floor, uint32_t seed);
void mp_send_tile(int tx, int ty, uint8_t new_tile);
void mp_send_hit(uint8_t target_type, uint8_t idx, int dmg, bool killed);
void mp_send_skill(uint8_t cls, float x, float y);
void mp_send_chest(bool gold_chest);
void mp_send_revive(void);

/* draw.c */
void draw_prepare(void);
void draw_band(const band_t *B);
