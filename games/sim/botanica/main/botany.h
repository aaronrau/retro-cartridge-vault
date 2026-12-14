// BOTANICA 3D — Procedural High-Detail 3D Botanical Plant & Designer Planter Generator.
// Generates watertight lathe ceramics, sculpted organic soil, and 4 real 3D botanical species
// (Monstera Deliciosa, Sakura Bonsai, Golden Sunflower, Moon Orchid) with continuous organic growth,
// hydration-driven leaf turgor, spring-damped gyro sway, and morning dew anchor points.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "engine3d.h"

typedef enum {
    SPECIES_MONSTERA = 0,
    SPECIES_SAKURA,
    SPECIES_SUNFLOWER,
    SPECIES_ORCHID,
    SPECIES_COUNT
} plant_species_t;

typedef enum {
    POT_TERRA = 0,
    POT_CELADON,
    POT_OBSIDIAN,
    POT_PORCELAIN,
    POT_COUNT
} plant_pot_t;

typedef struct {
    plant_species_t species;
    plant_pot_t     pot;
    float growth;        /* 0.00 (seed) .. 1.00 (full radiant bloom) */
    float hydration;     /* 0.00 (dry/droopy) .. 1.00 (crisp hydrated turgor) */
    float vitality;      /* 0.00 .. 1.00 overall lushness & bloom radiance */
    float dew;           /* 0.00 .. 1.00 shimmering morning dew drops on leaves */
    float sway_x;        /* Spring-damped lateral sway from gyro & breeze */
    float sway_z;        /* Spring-damped fore-aft sway from gyro & breeze */
    float bounce;        /* Subtle vertical spring pop when watered/misted */
    float time;          /* Continuous organic wind phase */
    int   wither_idx;    /* -1 = healthy, >= 0 = one leaf slightly yellowed ready to prune */
} botany_state_t;

/* Human-readable names for sleek modern HUD */
const char *botany_species_name(plant_species_t s);
const char *botany_pot_name(plant_pot_t p);
const char *botany_stage_name(float growth);
int         botany_stage_index(float growth);

/* Build & submit all 3D pot, soil, pebble, stem, leaf, blossom & dew geometry into engine3d. */
void botany_emit_scene(const botany_state_t *st, float *out_pot_radius, vec3_t *out_crown_pos);
