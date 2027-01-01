// NEON STRAY — Biomechanical 3D Articulated Cat Kinematics, Gaits, Jumping & Spring-Physics Tail.
// Directly models Stray's feline motion principles: flexible spine ripple & arch, head-first look-at IK,
// inertia & paw braking, 4-beat lateral walk / 2-beat diagonal trot / rotary gallop, contextual 3-phase
// 3D parabolic jumps, and a 5-joint damped spring counterweight tail!
#include "cat.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float wrap_angle(float a)
{
    while (a >  PI_F) a -= 2.0f * PI_F;
    while (a < -PI_F) a += 2.0f * PI_F;
    return a;
}

static void init_cat(cat_t *c, uint8_t id, const char *name, cat_coat_t coat,
                     bool is_player, uint8_t personality, float x, float y, float z, float yaw)
{
    memset(c, 0, sizeof(*c));
    c->id = id;
    snprintf(c->name, sizeof(c->name), "%.9s", name);
    c->coat = coat;
    c->is_player = is_player;
    c->personality = personality;
    c->x = x; c->y = y; c->z = z;
    c->yaw = yaw;
    c->head_yaw = yaw;
    c->mood = 0.72f;
    c->social_target = -1;
    c->spot_idx = -1;
    c->bottle_idx = -1;
    c->blink_t = 1.5f + (float)id * 0.9f;
    c->ai_think_t = 0.6f + (float)id * 0.55f;
    c->breath_t = (float)id * 1.1f;
}

void cat_init_all(cat_t cats[CAT_COUNT], const alley_world_t *w)
{
    /* 0: RUSTY (Player's iconic Stray ginger tabby right in the sunlit Kowloon alley center!) */
    init_cat(&cats[0], 0, "RUSTY",  CAT_COAT_GINGER,  true,  0, 6.6f, 6.6f, world_height_at(w, 6.6f, 6.6f), 0.72f);
    /* 1: MOCHI (Playful calico perched on wooden alley crate right beside the vending machine!) */
    init_cat(&cats[1], 1, "MOCHI",  CAT_COAT_CALICO,  false, 0, 3.5f, 5.5f, world_height_at(w, 3.5f, 5.5f), 0.65f);
    /* 2: SHADOW (Tuxedo lounging with Cream on the cozy Persian alley rug!) */
    init_cat(&cats[2], 2, "SHADOW", CAT_COAT_TUXEDO,  false, 1, 8.4f, 8.1f, world_height_at(w, 8.4f, 8.1f), 1.05f);
    /* 3: BLUE (Fluffy Russian Blue zen rooftop/crate lounger) */
    init_cat(&cats[3], 3, "BLUE",   CAT_COAT_BLUE,    false, 2, 7.5f, 4.5f, world_height_at(w, 7.5f, 4.5f), 0.90f);
    /* 4: CREAM (Siamese friendly chatterbox by the woven rug!) */
    init_cat(&cats[4], 4, "CREAM",  CAT_COAT_SIAMESE, false, 3, 7.3f, 8.6f, world_height_at(w, 7.3f, 8.6f), 0.55f);

    for (int i = 0; i < CAT_COUNT; i++) {
        cat_rig_update(&cats[i], w, 0.016f, NULL, NULL);
    }
}

void cat_start_jump(cat_t *c, float tx, float ty, float tz)
{
    c->act = CAT_ACT_JUMP;
    c->jphase = CAT_JUMP_CROUCH;
    c->jx0 = c->x; c->jy0 = c->y; c->jz0 = c->z;
    c->jx1 = tx;   c->jy1 = ty;   c->jz1 = tz;
    c->jt = 0.0f;
    float d = sqrtf((tx - c->x) * (tx - c->x) + (ty - c->y) * (ty - c->y));
    float dz = tz - c->z;
    c->jdur = clampf(0.32f + d * 0.11f + fabsf(dz) * 0.08f, 0.34f, 0.62f);
    float top_z = (tz > c->z ? tz : c->z);
    c->jpeak = top_z + 0.52f + clampf(d * 0.16f, 0.12f, 0.45f);
    c->yaw = atan2f(ty - c->y, tx - c->x);
    c->head_yaw = c->yaw;
    c->look_x = tx; c->look_y = ty; c->look_z = tz + 0.3f;
    c->has_look = true;
    c->vx = c->vy = c->vz = 0.0f;
    c->speed = 0.0f;
    c->act_t = 0.0f;
}

/* Compute realistic 2-segment leg IK bend (elbow bends BACK on front legs, knee/hock bends cleanly on back legs!) */
static void solve_leg_ik(v3_t top, v3_t paw, float fwd_x, float fwd_y, bool is_front, v3_t *mid_out)
{
    v3_t m = {
        (top.x + paw.x) * 0.5f,
        (top.y + paw.y) * 0.5f,
        (top.z + paw.z) * 0.5f,
    };
    float dx = paw.x - top.x, dy = paw.y - top.y, dz = paw.z - top.z;
    float d = sqrtf(dx * dx + dy * dy + dz * dz);
    float max_len = 0.42f;
    float bend = (d < max_len) ? sqrtf(clampf(max_len * max_len - d * d, 0.0f, 0.12f)) * 0.48f : 0.02f;
    /* Feline front elbow angles slightly rearward; rear hock/stifle angles slightly rearward for sleek silhouette */
    float dir = is_front ? -0.75f : -0.95f;
    m.x += fwd_x * bend * dir;
    m.y += fwd_y * bend * dir;
    m.z += bend * 0.20f;
    *mid_out = m;
}

/* Build full 3D articulated cat skeleton (spine, head, ears, 4 IK legs, 5-joint spring tail) */
static void build_skeleton(cat_t *c, float dt)
{
    cat_pose_t *p = &c->pose;
    memset(p, 0, sizeof(*p));

    float fx = cosf(c->yaw);
    float fy = sinf(c->yaw);
    float rx = -fy; /* Right vector */
    float ry =  fx;

    /* Cat proportions in world tile units — lithe Stray alley cat with sleek legs & long expressive tail! */
    const float half_len = 0.35f;
    const float leg_h    = 0.39f;
    const float lat_w    = 0.115f;
    p->body_r = 0.14f;
    p->head_r = 0.15f;

    /* Natural breathing & blinking */
    float breath = sinf(c->breath_t * (c->act == CAT_ACT_SLEEP ? 1.6f : 3.2f));
    p->eye_open = 1.0f;
    if (c->act == CAT_ACT_SLEEP) p->eye_open = 0.0f;
    else if (c->blink_t < 0.11f) p->eye_open = 0.0f;
    p->mouth_open = (c->meow_t > 0.15f) ? clampf(sinf(c->meow_t * 14.0f) * 0.5f + 0.5f, 0.2f, 1.0f) : 0.0f;

    /* Curled sleeping donut loaf posture */
    if (c->act == CAT_ACT_SLEEP) {
        p->curled = true;
        float bz = c->z + 0.12f + breath * 0.015f;
        p->pelvis    = (v3_t){c->x - fx * 0.15f - rx * 0.05f, c->y - fy * 0.15f - ry * 0.05f, bz};
        p->mid_spine = (v3_t){c->x - rx * 0.11f,              c->y - ry * 0.11f,              bz + 0.04f + breath * 0.018f};
        p->chest     = (v3_t){c->x + fx * 0.14f - rx * 0.04f, c->y + fy * 0.14f - ry * 0.04f, bz + 0.01f};
        p->neck      = (v3_t){c->x + fx * 0.19f + rx * 0.06f, c->y + fy * 0.19f + ry * 0.06f, bz + 0.03f};
        p->head      = (v3_t){c->x + fx * 0.16f + rx * 0.13f, c->y + fy * 0.16f + ry * 0.13f, bz + 0.04f};
        float hy = c->yaw + 1.15f;
        float hfx = cosf(hy), hfy = sinf(hy), hrx = -hfy, hry = hfx;
        p->nose  = (v3_t){p->head.x + hfx * 0.13f, p->head.y + hfy * 0.13f, p->head.z - 0.02f};
        p->ear_l = (v3_t){p->head.x - hfx * 0.03f - hrx * 0.10f, p->head.y - hfy * 0.03f - hry * 0.10f, p->head.z + 0.15f};
        p->ear_r = (v3_t){p->head.x - hfx * 0.03f + hrx * 0.10f, p->head.y - hfy * 0.03f + hry * 0.10f, p->head.z + 0.15f};
        /* Paws tucked snugly underneath chin */
        for (int i = 0; i < 4; i++) {
            p->leg_top[i] = (i < 2) ? p->chest : p->pelvis;
            p->leg_mid[i] = (v3_t){p->leg_top[i].x, p->leg_top[i].y, c->z + 0.05f};
            p->leg_paw[i] = (v3_t){c->x + fx * 0.12f, c->y + fy * 0.12f, c->z + 0.03f};
        }
        /* Tail wrapped cozy around nose! */
        for (int i = 0; i < 5; i++) {
            float a = c->yaw + PI_F + 0.55f + (float)i * 0.42f;
            float rad = 0.25f - (float)i * 0.012f;
            p->tail[i] = (v3_t){c->x + cosf(a) * rad, c->y + sinf(a) * rad, c->z + 0.06f};
        }
        return;
    }

    /* Compute dynamic spine arch, crouch drop, and pitch angle from action & gait */
    float drop = c->body_drop;
    float arch = c->spine_arch;
    float pitch = 0.0f;
    float stretch_len = 1.0f;
    float sway = 0.0f;

    if (c->act == CAT_ACT_JUMP) {
        if (c->jphase == CAT_JUMP_CROUCH) {
            float u = clampf(c->jt / 0.18f, 0.0f, 1.0f);
            drop += 0.14f * u;
            arch -= 0.05f * u;
            pitch = 0.25f * u * ((c->jz1 >= c->jz0) ? 1.0f : -0.8f);
        } else if (c->jphase == CAT_JUMP_AIR) {
            float u = clampf(c->jt / (c->jdur + 1e-4f), 0.0f, 1.0f);
            /* Body pitches gracefully along parabolic velocity tangent! */
            pitch = (1.0f - 2.0f * u) * 0.62f;
            stretch_len = 1.24f - fabsf(u - 0.5f) * 0.20f;
            arch = 0.06f * sinf(u * PI_F);
        } else if (c->jphase == CAT_JUMP_LAND) {
            float u = clampf(c->jt / 0.18f, 0.0f, 1.0f);
            float squash = sinf(u * PI_F);
            drop += 0.13f * squash;
            arch += 0.09f * squash;
        }
    } else if (c->act == CAT_ACT_STRETCH) {
        /* Iconic big cat anterior stretch: chest low, front paws extended forward, rump high! */
        float u = sinf(clampf(c->act_t / (c->act_dur + 1e-4f), 0.0f, 1.0f) * PI_F);
        pitch = -0.45f * u;
        arch = -0.10f * u;
        stretch_len = 1.0f + 0.28f * u;
        drop += 0.08f * u;
    } else if (c->act == CAT_ACT_POUNCE) {
        if (c->act_t < 0.55f) {
            /* Low crouch + adorable feline butt-wiggle! */
            drop += 0.15f;
            sway = sinf(c->act_t * 28.0f) * 0.075f;
            arch -= 0.05f;
        } else {
            float u = clampf((c->act_t - 0.55f) / 0.35f, 0.0f, 1.0f);
            pitch = (1.0f - 2.0f * u) * 0.38f;
            stretch_len = 1.20f;
        }
    } else if (c->act == CAT_ACT_SIT || c->act == CAT_ACT_GROOM) {
        pitch = 0.58f; /* Upright seated spine! */
        arch = 0.08f;
        stretch_len = 0.72f;
        drop += 0.07f;
    } else if (c->act == CAT_ACT_SCRATCH) {
        pitch = 0.15f;
        arch = 0.06f;
        sway = sinf(c->act_t * 20.0f) * 0.03f;
    } else if (c->act == CAT_ACT_NUZZLE) {
        arch = 0.09f;
        sway = sinf(c->act_t * 7.0f) * 0.04f;
    } else if (c->act == CAT_ACT_MOVE) {
        if (c->gait == CAT_GAIT_STALK) {
            drop += 0.12f;
            stretch_len = 1.08f;
        } else if (c->gait == CAT_GAIT_GALLOP) {
            /* Full feline spine flexion & extension during rotary gallop! */
            float gp = sinf(c->gait_phase * 2.0f * PI_F);
            stretch_len = 1.0f + 0.18f * gp;
            arch = -0.07f * gp;
            drop -= 0.06f * fabsf(gp);
            pitch = 0.16f * cosf(c->gait_phase * 2.0f * PI_F);
        } else if (c->gait == CAT_GAIT_TROT) {
            float bob = fabsf(sinf(c->gait_phase * 2.0f * PI_F));
            drop -= 0.04f * bob;
        } else {
            /* Subtle feline shoulder/hip undulation during 4-beat walk */
            sway = sinf(c->gait_phase * 2.0f * PI_F) * 0.028f;
            drop += 0.015f * cosf(c->gait_phase * 4.0f * PI_F);
        }
    }

    float base_z = c->z + clampf(leg_h - drop, 0.14f, 0.44f);
    float hl = half_len * stretch_len;
    float dp = sinf(pitch) * hl;
    float hc = cosf(pitch) * hl;
    float lean = clampf(c->lean_roll, -0.09f, 0.09f);

    /* Spine points: Pelvis -> Mid-Spine -> Chest */
    p->pelvis = (v3_t){
        c->x - fx * hc + rx * (sway + lean * 0.6f),
        c->y - fy * hc + ry * (sway + lean * 0.6f),
        base_z - dp * 0.85f
    };
    p->chest = (v3_t){
        c->x + fx * hc + rx * (-sway * 0.4f + lean),
        c->y + fy * hc + ry * (-sway * 0.4f + lean),
        base_z + dp * 0.95f + breath * 0.009f
    };
    p->mid_spine = (v3_t){
        (p->pelvis.x + p->chest.x) * 0.5f + rx * (sway * 0.5f + lean * 0.8f),
        (p->pelvis.y + p->chest.y) * 0.5f + ry * (sway * 0.5f + lean * 0.8f),
        (p->pelvis.z + p->chest.z) * 0.5f + arch + breath * 0.012f
    };
    if (c->act == CAT_ACT_SIT || c->act == CAT_ACT_GROOM) {
        p->pelvis.z = c->z + 0.13f;
        p->chest.z  = c->z + 0.41f;
        p->mid_spine.z = c->z + 0.28f;
    }

    /* Neck & Independent Head-Look IK (head turns BEFORE body, dips during groom, tilts up on meow!) */
    float head_dyaw = wrap_angle(c->head_yaw - c->yaw);
    head_dyaw = clampf(head_dyaw, -1.05f, 1.05f);
    float hyaw = c->yaw + head_dyaw;
    float hfx = cosf(hyaw), hfy = sinf(hyaw);
    float hrx = -hfy, hry = hfx;

    float hpitch = c->head_pitch;
    if (c->meow_t > 0.0f) hpitch += 0.30f;
    if (c->act == CAT_ACT_GROOM) hpitch -= 0.45f + 0.15f * sinf(c->act_t * 9.0f);
    if (c->act == CAT_ACT_NUZZLE) head_dyaw += sinf(c->act_t * 8.0f) * 0.35f;

    p->neck = (v3_t){
        p->chest.x + fx * 0.10f,
        p->chest.y + fy * 0.10f,
        p->chest.z + 0.10f
    };
    p->head = (v3_t){
        p->neck.x + hfx * 0.13f,
        p->neck.y + hfy * 0.13f,
        p->neck.z + 0.08f + hpitch * 0.14f
    };
    p->nose = (v3_t){
        p->head.x + hfx * 0.14f,
        p->head.y + hfy * 0.14f,
        p->head.z - 0.02f + hpitch * 0.06f
    };

    /* Articulated Swiveling Pointed Ears (perk on voice/meow, swivel independently!) */
    float ear_h = 0.22f + (c->meow_t > 0.0f ? 0.03f : 0.0f);
    float et = c->ear_twitch;
    p->ear_l = (v3_t){
        p->head.x - hfx * 0.03f - hrx * (0.10f + et * 0.02f),
        p->head.y - hfy * 0.03f - hry * (0.10f + et * 0.02f),
        p->head.z + ear_h
    };
    p->ear_r = (v3_t){
        p->head.x - hfx * 0.03f + hrx * (0.10f - et * 0.02f),
        p->head.y - hfy * 0.03f + hry * (0.10f - et * 0.02f),
        p->head.z + ear_h
    };

    /* 4 Quadruped Articulated Legs: [0]=FL, [1]=FR, [2]=BL, [3]=BR */
    static const float PHASE_WALK[4]   = {0.25f, 0.75f, 0.00f, 0.50f}; /* True 4-beat lateral walk! */
    static const float PHASE_TROT[4]   = {0.50f, 0.00f, 0.00f, 0.50f}; /* 2-beat diagonal trot! */
    static const float PHASE_GALLOP[4] = {0.52f, 0.66f, 0.00f, 0.14f}; /* Asymmetric rotary gallop! */
    const float *ph_tbl = (c->gait == CAT_GAIT_GALLOP) ? PHASE_GALLOP
                        : (c->gait == CAT_GAIT_TROT)   ? PHASE_TROT : PHASE_WALK;

    float stride_amp = 0.0f, lift_amp = 0.0f;
    if (c->act == CAT_ACT_MOVE && c->speed > 0.06f) {
        if (c->gait == CAT_GAIT_GALLOP) { stride_amp = 0.29f; lift_amp = 0.17f; }
        else if (c->gait == CAT_GAIT_TROT) { stride_amp = 0.22f; lift_amp = 0.12f; }
        else if (c->gait == CAT_GAIT_STALK) { stride_amp = 0.17f; lift_amp = 0.07f; }
        else { stride_amp = 0.18f * clampf(c->speed / 0.85f, 0.35f, 1.15f); lift_amp = 0.095f; }
    }

    for (int i = 0; i < 4; i++) {
        bool is_front = (i < 2);
        float side = (i == 0 || i == 2) ? -1.0f : 1.0f;
        v3_t anchor = is_front ? p->chest : p->pelvis;
        p->leg_top[i] = (v3_t){
            anchor.x + rx * side * lat_w,
            anchor.y + ry * side * lat_w,
            anchor.z - 0.03f
        };

        float paw_fwd = 0.0f;
        float paw_z   = c->z;

        if (c->act == CAT_ACT_JUMP && c->jphase == CAT_JUMP_AIR) {
            /* Graceful airborne feline silhouette: front legs reach for landing ledge, back legs trail! */
            float u = clampf(c->jt / (c->jdur + 1e-4f), 0.0f, 1.0f);
            if (is_front) {
                paw_fwd = 0.22f + 0.14f * u;
                paw_z   = p->chest.z - 0.24f + 0.08f * sinf(u * PI_F);
            } else {
                paw_fwd = -0.30f + 0.22f * u;
                paw_z   = p->pelvis.z - 0.22f + 0.05f * (1.0f - u);
            }
        } else if (c->act == CAT_ACT_STRETCH) {
            float u = sinf(clampf(c->act_t / (c->act_dur + 1e-4f), 0.0f, 1.0f) * PI_F);
            paw_fwd = is_front ? (0.34f * u) : (-0.06f * u);
        } else if (c->act == CAT_ACT_SIT || c->act == CAT_ACT_GROOM) {
            if (is_front) {
                paw_fwd = 0.09f;
                if (c->act == CAT_ACT_GROOM && i == 1) {
                    /* Right front paw raised to wash face & ear rhythmically! */
                    float w = sinf(c->act_t * 9.0f);
                    p->leg_paw[i] = (v3_t){
                        p->head.x + hfx * 0.06f + hrx * 0.07f,
                        p->head.y + hfy * 0.06f + hry * 0.07f,
                        p->head.z - 0.01f + w * 0.055f
                    };
                    solve_leg_ik(p->leg_top[i], p->leg_paw[i], fx, fy, true, &p->leg_mid[i]);
                    continue;
                }
            } else {
                /* Hind legs folded neatly forward on ground */
                paw_fwd = 0.18f;
            }
        } else if (c->act == CAT_ACT_SCRATCH && is_front) {
            /* Rapid alternating front-paw scratching! */
            float sw = sinf(c->act_t * 22.0f + (i == 0 ? 0.0f : PI_F));
            paw_fwd = 0.18f + 0.12f * sw;
            paw_z   = c->z + (sw > 0.0f ? 0.08f * sw : 0.0f);
        } else if (c->act == CAT_ACT_MOVE && stride_amp > 0.001f) {
            /* Asymmetric duty factor: 62% ground stance + 38% smooth swing lift arc! */
            float ph = fmodf(c->gait_phase + ph_tbl[i], 1.0f);
            if (ph < 0.62f) {
                float u = ph / 0.62f; /* Ground contact: paw sweeps backward relative to body */
                paw_fwd = stride_amp * (1.0f - 2.0f * u);
                paw_z   = c->z;
            } else {
                float u = (ph - 0.62f) / 0.38f; /* Swing phase: paw arcs forward & lifts cleanly! */
                paw_fwd = stride_amp * (-1.0f + 2.0f * u);
                paw_z   = c->z + sinf(u * PI_F) * lift_amp;
            }
        }

        p->leg_paw[i] = (v3_t){
            anchor.x + fx * paw_fwd + rx * side * (lat_w * 0.92f),
            anchor.y + fy * paw_fwd + ry * side * (lat_w * 0.92f),
            paw_z
        };
        solve_leg_ik(p->leg_top[i], p->leg_paw[i], fx, fy, is_front, &p->leg_mid[i]);
    }

    /* 5-Joint Damped Spring-Physics Tail (Dynamic Counterweight + Emotional Body Language!) */
    float tail_target_pitch[5];
    float tail_sway_amp = 0.24f;
    float tail_sway_freq = 2.6f;

    if (c->act == CAT_ACT_SIT || c->act == CAT_ACT_GROOM) {
        /* Curled neatly around side of body */
        for (int i = 0; i < 5; i++) tail_target_pitch[i] = -0.15f;
        tail_sway_amp = 0.08f;
    } else if (c->act == CAT_ACT_POUNCE || c->gait == CAT_GAIT_STALK) {
        /* Low tense hunting tail with rapid tip twitch! */
        tail_target_pitch[0] = -0.18f; tail_target_pitch[1] = -0.12f;
        tail_target_pitch[2] = -0.05f; tail_target_pitch[3] =  0.08f; tail_target_pitch[4] = 0.18f;
        tail_sway_amp = 0.42f;
        tail_sway_freq = 12.0f;
    } else if (c->act == CAT_ACT_NUZZLE || c->act == CAT_ACT_MEOW || c->mood > 0.78f) {
        /* Iconic happy feline '?' question-mark greeting tail held proudly high! */
        tail_target_pitch[0] = 0.85f; tail_target_pitch[1] = 1.25f;
        tail_target_pitch[2] = 1.38f; tail_target_pitch[3] = 1.05f; tail_target_pitch[4] = 0.45f;
        tail_sway_amp = 0.16f;
        tail_sway_freq = 3.6f;
    } else if (c->act == CAT_ACT_JUMP) {
        /* Counter-balance horizontal streaming tail during jump! */
        for (int i = 0; i < 5; i++) tail_target_pitch[i] = 0.20f - (float)i * 0.06f;
        tail_sway_amp = 0.10f;
    } else {
        /* Graceful relaxed S-curve tail */
        tail_target_pitch[0] = 0.45f; tail_target_pitch[1] = 0.72f;
        tail_target_pitch[2] = 0.80f; tail_target_pitch[3] = 0.62f; tail_target_pitch[4] = 0.35f;
    }

    float dt_s = clampf(dt, 0.005f, 0.04f);
    p->tail[0] = (v3_t){p->pelvis.x - fx * 0.09f, p->pelvis.y - fy * 0.09f, p->pelvis.z + 0.03f};
    const float seg_len = 0.175f;

    for (int i = 0; i < 5; i++) {
        float target_yaw = 0.0f;
        if (c->act == CAT_ACT_SIT || c->act == CAT_ACT_GROOM) {
            target_yaw = 0.45f + (float)i * 0.32f; /* Wrap cleanly around right side */
        } else {
            /* Counterweight against yaw_rate + traveling sinusoidal wave from base to tip! */
            float wave = sinf(c->breath_t * tail_sway_freq - (float)i * 0.75f) * tail_sway_amp * (0.35f + 0.22f * (float)i);
            float counter = clampf(-c->yaw_rate * 0.28f * (1.0f + 0.25f * (float)i), -0.95f, 0.95f);
            target_yaw = wave + counter;
        }
        /* Second-order spring-damper integration */
        float k = 42.0f - (float)i * 4.0f;
        float damp = 8.2f;
        float acc = (target_yaw - c->tail_yaw[i]) * k - c->tail_vyaw[i] * damp;
        c->tail_vyaw[i] += acc * dt_s;
        c->tail_yaw[i]  += c->tail_vyaw[i] * dt_s;
        c->tail_yaw[i]   = clampf(c->tail_yaw[i], -1.6f, 1.6f);
        c->tail_pitch[i] += (tail_target_pitch[i] - c->tail_pitch[i]) * clampf(dt_s * 9.0f, 0.0f, 1.0f);

        if (i > 0) {
            float ay = c->yaw + PI_F + c->tail_yaw[i];
            float ap = c->tail_pitch[i];
            float horiz = cosf(ap) * seg_len;
            p->tail[i] = (v3_t){
                p->tail[i - 1].x + cosf(ay) * horiz,
                p->tail[i - 1].y + sinf(ay) * horiz,
                p->tail[i - 1].z + sinf(ap) * seg_len
            };
        }
    }
}

void cat_rig_update(cat_t *c, const alley_world_t *w, float dt, bool *played_step, bool *played_land)
{
    if (played_step) *played_step = false;
    if (played_land) *played_land = false;

    c->act_t += dt;
    c->breath_t += dt;
    c->blink_t -= dt;
    if (c->blink_t <= 0.0f) c->blink_t = 2.6f + fmodf(c->breath_t * 1.7f + (float)c->id * 0.8f, 3.1f);
    if (c->meow_t > 0.0f)  c->meow_t  = fmaxf(0.0f, c->meow_t - dt);
    if (c->heart_t > 0.0f) c->heart_t = fmaxf(0.0f, c->heart_t - dt);
    c->ear_twitch = sinf(c->breath_t * 2.1f + (float)c->id * 1.9f) * 0.5f;

    /* Relax body_drop & spine_arch smoothly back toward zero */
    c->body_drop  *= fmaxf(0.0f, 1.0f - dt * 6.0f);
    c->spine_arch *= fmaxf(0.0f, 1.0f - dt * 5.0f);

    /* --- 1. Contextual 3-Phase 3D Parabolic Jump Update --- */
    if (c->act == CAT_ACT_JUMP) {
        c->jt += dt;
        if (c->jphase == CAT_JUMP_CROUCH) {
            if (c->jt >= 0.18f) {
                c->jphase = CAT_JUMP_AIR;
                c->jt = 0.0f;
            }
        } else if (c->jphase == CAT_JUMP_AIR) {
            float u = clampf(c->jt / (c->jdur + 1e-4f), 0.0f, 1.0f);
            c->x = c->jx0 + (c->jx1 - c->jx0) * u;
            c->y = c->jy0 + (c->jy1 - c->jy0) * u;
            /* Quadratic Bezier vertical arc peaking at c->jpeak! */
            float m = 1.0f - u;
            float ctrl_z = 2.0f * c->jpeak - 0.5f * (c->jz0 + c->jz1);
            c->z = m * m * c->jz0 + 2.0f * m * u * ctrl_z + u * u * c->jz1;
            if (u >= 1.0f) {
                c->x = c->jx1; c->y = c->jy1; c->z = c->jz1;
                c->jphase = CAT_JUMP_LAND;
                c->jt = 0.0f;
                if (played_land) *played_land = true;
            }
        } else if (c->jphase == CAT_JUMP_LAND) {
            if (c->jt >= 0.18f) {
                c->jphase = CAT_JUMP_NONE;
                c->act = CAT_ACT_IDLE;
                c->act_t = 0.0f;
                c->has_look = false;
            }
        }
        c->yaw_rate *= 0.85f;
        c->lean_roll *= 0.85f;
        build_skeleton(c, dt);
        return;
    }

    /* --- 2. Ground Locomotion with Real Feline Inertia, Braking & Automatic Gait Blendspace --- */
    float prev_yaw = c->yaw;
    if (c->act == CAT_ACT_MOVE) {
        float dir_x = 0.0f, dir_y = 0.0f;
        bool has_dir = false;
        float dist_to_goal = 99.0f;

        if (c->walk_dir_hold) {
            dir_x = c->hold_dx;
            dir_y = c->hold_dy;
            has_dir = true;
        } else if (c->has_goal) {
            float dx = c->goal_x - c->x;
            float dy = c->goal_y - c->y;
            dist_to_goal = sqrtf(dx * dx + dy * dy);
            if (dist_to_goal < 0.24f && fabsf(c->goal_z - c->z) <= 0.40f) {
                c->has_goal = false;
                c->act = CAT_ACT_IDLE;
                c->act_t = 0.0f;
            } else {
                dir_x = dx / (dist_to_goal + 1e-4f);
                dir_y = dy / (dist_to_goal + 1e-4f);
                has_dir = true;
                /* If goal is on a different 3D height and we're within jump distance, launch a contextual 3D leap! */
                if (fabsf(c->goal_z - c->z) > 0.40f && dist_to_goal <= 2.25f) {
                    float tz = world_height_at(w, c->goal_x, c->goal_y);
                    if (tz - c->z <= 1.45f) {
                        cat_start_jump(c, c->goal_x, c->goal_y, tz);
                        build_skeleton(c, dt);
                        return;
                    }
                }
            }
        }

        if (has_dir) {
            float target_yaw = atan2f(dir_y, dir_x);
            /* Head looks toward destination FIRST! */
            float hdiff = wrap_angle(target_yaw - c->head_yaw);
            c->head_yaw = wrap_angle(c->head_yaw + hdiff * clampf(dt * 12.0f, 0.0f, 1.0f));

            /* Body steers smoothly with feline turn rate & lean-in */
            float ydiff = wrap_angle(target_yaw - c->yaw);
            float turn_rate = (c->gait == CAT_GAIT_GALLOP) ? 7.5f : 5.8f;
            c->yaw = wrap_angle(c->yaw + clampf(ydiff, -turn_rate * dt, turn_rate * dt));

            /* Desired speed (slows smoothly when braking into goal) */
            float want = c->want_speed > 0.1f ? c->want_speed : 1.05f;
            if (!c->walk_dir_hold && dist_to_goal < 0.75f) {
                want *= clampf(dist_to_goal / 0.75f, 0.35f, 1.0f);
            }
            /* Sharp turns naturally reduce speed slightly before accelerating out */
            want *= clampf(1.0f - fabsf(ydiff) * 0.35f, 0.35f, 1.0f);

            float tx_v = cosf(c->yaw) * want;
            float ty_v = sinf(c->yaw) * want;
            float accel = (want > c->speed) ? 5.2f : 7.5f;
            c->vx += (tx_v - c->vx) * clampf(dt * accel, 0.0f, 1.0f);
            c->vy += (ty_v - c->vy) * clampf(dt * accel, 0.0f, 1.0f);
        } else {
            /* Natural feline paw braking inertia */
            c->vx *= fmaxf(0.0f, 1.0f - dt * 8.0f);
            c->vy *= fmaxf(0.0f, 1.0f - dt * 8.0f);
        }

        /* Step along walkable surface; handle edges gracefully (never fall off accidentally like Stray!) */
        float nx = c->x + c->vx * dt;
        float ny = c->y + c->vy * dt;
        if (world_can_step(w, c->z, nx, ny)) {
            c->x = nx;
            c->y = ny;
            float gz = world_height_at(w, c->x, c->y);
            c->z += (gz - c->z) * clampf(dt * 12.0f, 0.0f, 1.0f);
        } else if (world_can_step(w, c->z, nx, c->y)) {
            c->x = nx; c->vy *= 0.2f;
        } else if (world_can_step(w, c->z, c->x, ny)) {
            c->y = ny; c->vx *= 0.2f;
        } else {
            /* Hit a ledge or wall! If holding a voice direction and a reachable jump ledge is right ahead,
             * automatically do a graceful Stray contextual leap onto/down it! */
            float jx, jy, jz;
            if ((c->walk_dir_hold || c->has_goal) &&
                world_find_jump_target(w, c->x, c->y, c->z, cosf(c->yaw), sinf(c->yaw), 0, &jx, &jy, &jz)) {
                cat_start_jump(c, jx, jy, jz);
                build_skeleton(c, dt);
                return;
            }
            c->vx *= 0.1f;
            c->vy *= 0.1f;
            if (c->walk_dir_hold) {
                c->walk_dir_hold = false;
                c->act = CAT_ACT_IDLE;
                c->act_t = 0.0f;
            } else if (c->has_goal) {
                c->has_goal = false;
                c->act = CAT_ACT_IDLE;
                c->act_t = 0.0f;
            }
        }
    } else {
        /* Smooth deceleration when stopping */
        c->vx *= fmaxf(0.0f, 1.0f - dt * 9.0f);
        c->vy *= fmaxf(0.0f, 1.0f - dt * 9.0f);
        if (c->act == CAT_ACT_POUNCE && c->act_t >= 0.55f && c->act_t < 0.88f) {
            /* Snappy forward pounce hop! */
            float pnx = c->x + cosf(c->yaw) * 1.9f * dt;
            float pny = c->y + sinf(c->yaw) * 1.9f * dt;
            if (world_can_step(w, c->z, pnx, pny)) {
                c->x = pnx;
                c->y = pny;
            }
        }
    }

    c->speed = sqrtf(c->vx * c->vx + c->vy * c->vy);
    c->yaw_rate = wrap_angle(c->yaw - prev_yaw) / (dt > 1e-4f ? dt : 0.016f);
    float want_lean = clampf(c->yaw_rate * c->speed * 0.025f, -0.08f, 0.08f);
    c->lean_roll += (want_lean - c->lean_roll) * clampf(dt * 8.0f, 0.0f, 1.0f);

    /* Automatic Gait Selection based on real velocity (unless explicitly stalking) */
    if (c->act == CAT_ACT_MOVE && c->gait != CAT_GAIT_STALK) {
        if (c->speed > 2.05f)      c->gait = CAT_GAIT_GALLOP;
        else if (c->speed > 1.20f) c->gait = CAT_GAIT_TROT;
        else                       c->gait = CAT_GAIT_WALK;
    }

    /* Advance continuous gait cycle proportionally to real ground distance covered (zero foot sliding!) */
    if (c->speed > 0.05f) {
        float stride_len = (c->gait == CAT_GAIT_GALLOP) ? 1.15f
                         : (c->gait == CAT_GAIT_TROT)   ? 0.85f : 0.68f;
        float prev_ph = c->gait_phase;
        c->gait_phase = fmodf(c->gait_phase + (c->speed * dt) / stride_len, 1.0f);
        if (played_step && ((prev_ph < 0.25f && c->gait_phase >= 0.25f) ||
                            (prev_ph < 0.75f && c->gait_phase >= 0.75f))) {
            *played_step = true;
        }
    }

    /* Independent Head-Look IK toward active look point (or softly aligned with body) */
    float target_hy = c->yaw;
    float target_hp = 0.0f;
    if (c->has_look) {
        float ldx = c->look_x - c->x, ldy = c->look_y - c->y, ldz = c->look_z - (c->z + 0.35f);
        float ld = sqrtf(ldx * ldx + ldy * ldy);
        if (ld > 0.1f) {
            target_hy = atan2f(ldy, ldx);
            target_hp = clampf(atan2f(ldz, ld), -0.45f, 0.55f);
        }
    }
    c->head_yaw = wrap_angle(c->head_yaw + wrap_angle(target_hy - c->head_yaw) * clampf(dt * 9.0f, 0.0f, 1.0f));
    c->head_pitch += (target_hp - c->head_pitch) * clampf(dt * 8.0f, 0.0f, 1.0f);

    build_skeleton(c, dt);
}
