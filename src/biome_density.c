#include "biome.h"

/* Chosen by eye within usual stand densities for a warm-temperate Japanese island. */
const BiomeDensity BIOME_DENSITY[BIOME_COUNT] = {
    [BIOME_MEADOW] = {
        .grass_growth = 1.0f,
        .trees_per_m2 = 0.0008f,
        .rocks_per_m2 = 0.005f,
        .flowers_per_m2 = 2.0f,
    },
    [BIOME_SEA] = { 0 },
    [BIOME_BEACH] = {
        .rocks_per_m2 = 0.02f,
    },
    [BIOME_ROCK] = {
        .rocks_per_m2 = 0.35f,
    },
    [BIOME_RIVER] = {
        .rocks_per_m2 = 0.25f,
    },
    [BIOME_POND] = { 0 },
    [BIOME_WETLAND] = {
        .grass_growth = 0.9f,
        .grass_taller = 0.22f, /* reeds and sedges */
        .trees_per_m2 = 0.001f,
        .flowers_per_m2 = 0.6f,
    },
    [BIOME_FOREST] = {
        .grass_growth = 0.5f,
        .trees_per_m2 = 0.06f, /* ~600 grown trunks per hectare */
        .rocks_per_m2 = 0.03f,
        .flowers_per_m2 = 0.25f,
    },
    [BIOME_BAMBOO] = {
        .grass_growth = 0.12f, /* deep shade and thick litter under moso */
        .grass_taller = -0.1f,
        .trees_per_m2 = 0.002f,
        .bamboo_per_m2 = 0.65f, /* untended moso stand */
        .rocks_per_m2 = 0.01f,
        .flowers_per_m2 = 0.05f,
    },
    [BIOME_PATH] = { 0 },
    [BIOME_VILLAGE] = {
        .grass_growth = 0.8f,
        .grass_taller = -0.2f, /* kept short */
        .trees_per_m2 = 0.0015f,
        .flowers_per_m2 = 0.5f,
    },
    [BIOME_BROOK] = {
        .grass_growth = 1.0f, /* the grass thins out by itself where more water runs */
        .rocks_per_m2 = 0.25f,
        .flowers_per_m2 = 0.5f,
    },
};

const char *const BIOME_NAMES[BIOME_COUNT] = {
    [BIOME_MEADOW] = "meadow",   [BIOME_SEA] = "sea",         [BIOME_BEACH] = "beach",
    [BIOME_ROCK] = "rock",       [BIOME_RIVER] = "river bed", [BIOME_POND] = "pond bed",
    [BIOME_WETLAND] = "wetland", [BIOME_FOREST] = "forest",   [BIOME_BAMBOO] = "bamboo grove",
    [BIOME_PATH] = "path",       [BIOME_VILLAGE] = "village", [BIOME_BROOK] = "brook",
};
