#include "clippings.h"

#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"
#include "grass.h"
#include "hash.h"
#include "physics_constants.h"

/* The drag of the air on a leaf, per metre of its way through it: 1/2 rho Cd over its mass per
 * area. Flat to the air Cd is 1.2; it rolls as it falls, so on average it shows 2 / pi of its
 * breadth. It then falls with 2.3 m/s. Along itself it has little more than the friction of its
 * skin. */
#define LEAF_CD (1.2f * 2 / PI_F)
#define LEAF_KG_M2 (GRASS_KG_M3 * 0.0003f)
#define DRAG_ACROSS_PER_M (0.5f * AIR_DENSITY_KGM3 * LEAF_CD / LEAF_KG_M2)
#define DRAG_ALONG_PER_M (0.1f * DRAG_ACROSS_PER_M)
/* the same drag along a rod that turns about its middle: the moment k m w^2 L^3 / 32 against the
 * inertia m L^2 / 12 */
#define SPIN_DRAG (12.0f / 32)
#define LIES_FROM_M 0.01f /* over the ground, up to three times that: they lie on each other */
#define LEAST_WAY 1e-3f

static void fly(Clipping *piece, const WindField *wind, const Terrain *terrain, float dt_s);
static Vec3 turned(Vec3 way, Vec3 spin_rad_s, float dt_s);
static void touch_ground(Clipping *piece, float ground_m, float lies_m);

bool clippings_init(Clippings *clippings) {
    *clippings = (Clippings){ .pieces = calloc(CLIPPINGS_MAX, sizeof(Clipping)) };
    if (!clippings->pieces) {
        fprintf(stderr, "clippings: cannot allocate %d of them\n", CLIPPINGS_MAX);
    }
    return clippings->pieces != NULL;
}

void clippings_shutdown(Clippings *clippings) {
    free(clippings->pieces);
    *clippings = (Clippings){ 0 };
}

void clippings_add(Clippings *clippings, const Clipping *piece) {
    clippings->pieces[clippings->made++ % CLIPPINGS_MAX] = *piece;
    if (clippings->made - clippings->first_awake > CLIPPINGS_MAX) {
        clippings->first_awake++;
    }
}

void clipping_strike(Clipping *piece, Vec3 blade_mps) {
    piece->vel_mps = vec3_add(piece->vel_mps, vec3_scale(blade_mps, CLIPPING_KICK));
    piece->spin_rad_s =
        vec3_scale(vec3_cross(blade_mps, piece->way), 6 * CLIPPING_KICK / piece->length_m);
}

void clippings_step(Clippings *clippings, const WindField *wind, const Terrain *terrain,
                    float dt_s) {
    for (uint32_t n = clippings->first_awake; n != clippings->made; n++) {
        Clipping *piece = &clippings->pieces[n % CLIPPINGS_MAX];
        if (piece->down_s > 0) {
            piece->down_s = fminf(piece->down_s + dt_s, CLIPPING_SETTLES_S);
        } else {
            fly(piece, wind, terrain, dt_s);
        }
        if (piece->down_s >= CLIPPING_SETTLES_S && n == clippings->first_awake) {
            clippings->first_awake++;
        }
    }
}

uint32_t clippings_hash(const Clippings *clippings) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &clippings->made, sizeof clippings->made);
    for (uint32_t i = 0; i < clippings_count(clippings); i++) {
        const Clipping *p = &clippings->pieces[i];
        const Vec3 ways[] = { p->at, p->vel_mps, p->way, p->spin_rad_s };
        const float rest[] = { p->length_m, p->cut_day, p->down_s };
        hash = fnv1a_bytes(hash, ways, sizeof ways);
        hash = fnv1a_bytes(hash, rest, sizeof rest);
    }
    return hash;
}

/* Drag taken at the end of the step, so that no speed of a blade makes it swing. */
static void fly(Clipping *piece, const WindField *wind, const Terrain *terrain, float dt_s) {
    const TerrainSample land = terrain_sample(terrain, piece->at.x, piece->at.y);
    const float ground_m = fmaxf((float)land.height_m, terrain->sea_level_m);
    const Vec2 at_10_m = wind_at_ref(wind, piece->at.x, piece->at.y);
    const float share =
        wind_height_factor(fmaxf(piece->at.z - ground_m, 0), WIND_ROUGHNESS_SHORT_GRASS_M);
    const Vec3 air = { at_10_m.x * share, at_10_m.y * share, 0 };
    const Vec3 through = vec3_sub(piece->vel_mps, air);
    const Vec3 along = vec3_scale(piece->way, vec3_dot(through, piece->way));
    const Vec3 across = vec3_sub(through, along);
    const float path_m = vec3_len(through) * dt_s;
    Vec3 vel = vec3_add(air, vec3_scale(along, 1 / (1 + DRAG_ALONG_PER_M * path_m)));
    vel = vec3_add(vel, vec3_scale(across, 1 / (1 + DRAG_ACROSS_PER_M * path_m)));
    vel.z -= GRAVITY_MPS2 * dt_s;
    piece->vel_mps = vel;
    piece->at = vec3_add(piece->at, vec3_scale(vel, dt_s));
    const float turns = vec3_len(piece->spin_rad_s);
    piece->spin_rad_s = vec3_scale(piece->spin_rad_s, 1 / (1 + SPIN_DRAG * DRAG_ACROSS_PER_M *
                                                                   piece->length_m * turns * dt_s));
    piece->way = turned(piece->way, piece->spin_rad_s, dt_s);
    /* which one lies on which is chance, but the same in every run */
    const float rank = unit_from_u32(hash_u32((uint32_t)floor_to_i32(piece->length_m * 1e5f)));
    touch_ground(piece, ground_m, LIES_FROM_M * (1 + 2 * rank));
}

/* the spin is at right angles to the way, and stays so */
static Vec3 turned(Vec3 way, Vec3 spin_rad_s, float dt_s) {
    const float rate = vec3_len(spin_rad_s), angle = rate * dt_s;
    if (rate < LEAST_WAY) {
        return way;
    }
    const Vec3 to = vec3_scale(vec3_cross(spin_rad_s, way), sinf(angle) / rate);
    return vec3_norm(vec3_add(vec3_scale(way, cosf(angle)), to));
}

/* No end goes under level ground: what comes down on one is laid flat by the rest of its fall.
 * ponytail: on a slope it lies level too, one end a little in the soil; ask for the normal there */
static void touch_ground(Clipping *piece, float ground_m, float lies_m) {
    const float up_m = piece->at.z - ground_m;
    if (up_m <= lies_m) {
        piece->at.z = ground_m + lies_m;
        piece->down_s = SIM_DT_S;
        piece->vel_mps = piece->spin_rad_s = (Vec3){ 0, 0, 0 };
    }
    const float steepest = fminf(2 * fmaxf(up_m, lies_m) / piece->length_m, 1);
    if (fabsf(piece->way.z) > steepest) {
        const Vec2 level = vec2_norm((Vec2){ piece->way.x, piece->way.y });
        const float out = sqrtf(1 - steepest * steepest);
        const bool upright = level.x == 0 && level.y == 0;
        piece->way = (Vec3){ upright ? out : level.x * out, level.y * out,
                             copysignf(steepest, piece->way.z) };
    }
}
