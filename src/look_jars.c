#include "look_jars.h"

#include <math.h>

#include "hash.h"
#include "look_blow_letters.h"
#include "physics_constants.h"
#include "village_faces.h"
#include "village_jars.h"

#define RAW_GLOW 1.0f /* VillageFace.glow of the inside of a shard */
#define HEAP_SIDES 14
#define HEAP_RINGS 4

#define DROPS_PER_L 13.0f /* letters of water for each litre that bursts out */
#define DROPS_MOST 1000
#define DROP_LEAST_M 0.012f
#define DROP_MOST_M 0.034f
#define SKIDS_S 0.22f /* a drop that has landed runs on so long, then it is part of the sheet */
#define BURSTS 0.75f  /* of the speed that its depth gives it */
#define JET_LETTERS_PER_S 210.0f
#define JET_HALF_M 0.017f
#define JET_SPLASH 26
#define SPLASH_S 0.30f
#define GRAINS 420
#define GRAIN_HALF_M 0.010f
#define DUST 70
#define DUST_S 0.55f

static const char WATER_SIGNS[] = "()~o", JET_SIGNS[] = "()|/", SPRAY_SIGNS[] = "'o.,",
                  GRAIN_SIGNS[] = "',.;", DUST_SIGNS[] = ".:',";

static FacePart *next_part(VillageLook *look) {
    if (look->part_count == VILLAGE_PARTS_MAX) {
        return NULL;
    }
    FacePart *part = &look->parts[look->part_count++];
    *part = (FacePart){ .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
    return part;
}

static void add_part(VillageLook *look, const Vec3 corner[4], FaceStuff stuff, float glow,
                     uint32_t seed) {
    FacePart *part = next_part(look);
    if (part) {
        part->face =
            (VillageFace){ .stuff = (uint8_t)stuff, .glow = (uint8_t)(255 * glow), .seed = seed };
        for (int32_t k = 0; k < 4; k++) {
            part->face.corner[k] = corner[k];
        }
        face_count_letters(&part->face);
    }
}

/* outside, inside, and the broken edges between them */
static void add_shard(VillageLook *look, const Shard *shard, Vec3 from, float alpha) {
    static const int32_t ROUND[5] = { 2, 3, 1, 0, 2 };
    const BodyAxes axes = body_axes_from(vec3_lerp(shard->was_axes.left, shard->axes.left, alpha),
                                         vec3_lerp(shard->was_axes.up, shard->axes.up, alpha));
    const Vec3 at = vec3_add(from, vec3_lerp(shard->was_at, shard->at, alpha));
    Vec3 c[8];
    for (int32_t k = 0; k < 8; k++) {
        c[k] = vec3_add(at, body_axes_vector(&axes, shard->corner[k]));
    }
    add_part(look, c, FACE_CLAY, shard->glaze, shard->seed);
    add_part(look, (Vec3[4]){ c[6], c[7], c[4], c[5] }, FACE_CLAY, RAW_GLOW, shard->seed + 1);
    for (int32_t i = 0; i < 4; i++) {
        const int32_t a = ROUND[i], b = ROUND[i + 1];
        add_part(look, (Vec3[4]){ c[a], c[b], c[a + 4], c[b + 4] }, FACE_CLAY, RAW_GLOW,
                 shard->seed + 2 + (uint32_t)i);
    }
}

/* a round heap with a blunt top */
static void add_heap(VillageLook *look, const GrainHeap *heap, uint32_t seed) {
    const Vec2 size = grain_heap_size_m(heap);
    const Vec3 at = vec3_sub(heap->at, look->at);
    for (int32_t i = 0; i < HEAP_RINGS * HEAP_SIDES; i++) {
        Vec3 corner[4];
        for (int32_t k = 0; k < 4; k++) {
            const int32_t ring = i / HEAP_SIDES + (k < 2 ? 0 : 1);
            const int32_t side = (i % HEAP_SIDES + (k & 1)) % HEAP_SIDES;
            const float out = (float)ring / HEAP_RINGS, turn = TAU_F * (float)side / HEAP_SIDES;
            const float uneven = ring == HEAP_RINGS ? 0.9f + 0.2f * hash_unit(side, 5, seed) : 1;
            const float r = size.x * out * uneven;
            corner[k] = (Vec3){ at.x + r * cosf(turn), at.y + r * sinf(turn),
                                at.z + size.y * (1 - sqrtf(out * out + 0.015f)) };
        }
        add_part(look, corner, FACE_GRAIN, 0, hash2_u32(i, 3, seed));
    }
}

void look_jars_collect(VillageLook *look, const Sim *sim, float alpha) {
    const Jars *jars = &sim->jars;
    if (jars->knocked == 0 || !village_look_make_parts(look)) {
        return;
    }
    village_look_hide_props(look, sim->wood.props_gone);
    const Vec3 from = vec3_sub(jars->shards.origin, look->at);
    for (int32_t i = 0; i < shards_count(&jars->shards); i++) {
        add_shard(look, &jars->shards.all[i], from, alpha);
    }
    for (int32_t i = 0; i < jars_heaps(jars); i++) {
        add_heap(look, &jars->heaps[i], (uint32_t)i + 11);
    }
}

typedef struct {
    Vec3 pos, mps; /* it lies along the way it goes */
    float half_m, kind, light;
    const char *signs;
    uint32_t seed;
} Drop;

static void add_drop(LookScene *look, const Drop *drop) {
    const Vec3 to_eye = vec3_sub(look->camera.eye, drop->pos);
    const Vec3 along = vec3_norm(vec3_add(drop->mps, vec3_scale(look->camera.right, 0.01f)));
    const Vec3 over = vec3_norm(vec3_cross(to_eye, along));
    add_letter(look, (BlowLetter){ .pos = drop->pos,
                                   .along = vec3_scale(over, 0.6f * drop->half_m),
                                   .over = vec3_scale(along, drop->half_m),
                                   .light = drop->light,
                                   .white = drop->kind,
                                   .glyph = sign_of(drop->signs, drop->seed) });
}

typedef struct { /* what comes out of a jar that broke */
    const JarKnock *knock;
    const PlacedProp *prop;
    Vec3 foot;
    float level_m, t;
    uint32_t seed;
} Burst;

/* One of them: it starts somewhere in the jar, the wall gone, and falls. Its depth throws it
 * outwards; near the blow it goes along with that. False: it is not in the air any more. */
static bool fall_out(const LookScene *look, const Burst *of, int32_t i, float throws, Drop *drop) {
    const float turn = TAU_F * hash_unit(i, 1, of->seed);
    const float r = of->prop->what->half_m.x * sqrtf(hash_unit(i, 2, of->seed));
    const float up = of->level_m * hash_unit(i, 3, of->seed);
    const Vec3 start = { of->foot.x + r * cosf(turn), of->foot.y + r * sinf(turn),
                         of->foot.z + up };
    const float off_m = vec3_len(vec3_sub(start, of->knock->at));
    const float mps = throws * sqrtf(2 * GRAVITY_MPS2 * (of->level_m - up)) *
                      lerpf(0.45f, 1, hash_unit(i, 4, of->seed));
    const float driven = 1.5f * throws * expf(-off_m / 0.2f);
    Vec3 vel = { mps * cosf(turn) + driven * of->knock->way.x,
                 mps * sinf(turn) + driven * of->knock->way.y,
                 throws * 1.1f * (hash_unit(i, 5, of->seed) - 0.25f) };
    const float falls_s =
        (vel.z + sqrtf(vel.z * vel.z + 2 * GRAVITY_MPS2 * up)) / GRAVITY_MPS2;
    const float air_s = fminf(of->t, falls_s), runs_s = of->t - air_s;
    if (runs_s > SKIDS_S) {
        return false;
    }
    const float goes_s = air_s + runs_s * (1 - 0.5f * runs_s / SKIDS_S);
    Vec3 pos = { start.x + vel.x * goes_s, start.y + vel.y * goes_s, 0 };
    pos.z = start.z + vel.z * air_s - 0.5f * GRAVITY_MPS2 * air_s * air_s;
    pos.z = fmaxf(pos.z, terrain_height(look->terrain, pos.x, pos.y) + 0.015f);
    vel.z = runs_s > 0 ? 0 : vel.z - GRAVITY_MPS2 * air_s;
    drop->pos = pos;
    drop->mps = vel;
    drop->light = 1;
    drop->seed = hash2_u32(i, 6, of->seed);
    return true;
}

static void add_burst(LookScene *look, const Burst *of) {
    const JarFill fill = of->knock->fill;
    const bool is_rice = fill == JAR_RICE;
    const float quality = lerpf(0.4f, 1, look->quality.of[QUALITY_SMALL]);
    const int32_t count = (int32_t)(
        quality * (is_rice ? GRAINS : fminf(DROPS_PER_L * of->knock->litres, DROPS_MOST)));
    for (int32_t i = 0; i < count && fill != JAR_DRY; i++) {
        Drop drop = { .kind = is_rice ? BLOW_SOIL + 0.9f : BLOW_DROP,
                      .signs = is_rice ? GRAIN_SIGNS : WATER_SIGNS };
        const float size = hash_unit(i, 7, of->seed);
        drop.half_m = is_rice ? GRAIN_HALF_M : lerpf(DROP_LEAST_M, DROP_MOST_M, size * size);
        if (fall_out(look, of, i, is_rice ? 0.25f : BURSTS, &drop)) {
            add_drop(look, &drop);
        }
    }
    /* dust of the clay round the place of the blow */
    const float left = 1 - of->t / DUST_S;
    for (int32_t i = 0; i < DUST && left > 0; i++) {
        const Vec3 any = { hash_unit(i, 8, of->seed) - 0.5f, hash_unit(i, 9, of->seed) - 0.5f,
                           hash_unit(i, 10, of->seed) - 0.4f };
        const float far_m = 0.55f * (1 - expf(-of->t / 0.09f));
        const Vec3 goes = vec3_add(vec3_scale(any, 1.6f), vec3_scale(of->knock->way, 0.6f));
        add_drop(look, &(Drop){ .pos = vec3_add(of->knock->at, vec3_scale(goes, far_m)),
                                .mps = look->camera.up,
                                .half_m = 0.016f,
                                .kind = BLOW_SOIL + 0.5f,
                                .light = left,
                                .signs = DUST_SIGNS,
                                .seed = hash2_u32(i, 11, of->seed) });
    }
}

/* Water leaves the hole level and falls: letters one after the other on that curve, each on its own
 * way down it; and where it lands it splashes. */
static void add_jet(LookScene *look, const JarHole *hole, float mps, float now_s, uint32_t seed) {
    const float ground_m = terrain_height(look->terrain, hole->at.x + 0.4f * hole->out.x,
                                          hole->at.y + 0.4f * hole->out.y);
    const float falls_s = sqrtf(2 * fmaxf(hole->at.z - ground_m, 0.01f) / GRAVITY_MPS2);
    const float quality = lerpf(0.5f, 1, look->quality.of[QUALITY_SMALL]);
    const float every_s = 1 / (JET_LETTERS_PER_S * quality);
    const int64_t newest = (int64_t)floorf(now_s / every_s);
    for (int64_t n = newest; (float)(newest - n) * every_s < falls_s; n--) {
        const float t = now_s - (float)n * every_s;
        if (t > falls_s) {
            break;
        }
        const int32_t own = (int32_t)(n & INT32_MAX);
        const float wide = 0.004f + 0.030f * t; /* it frays on its way */
        const float aside = wide * (2 * hash_unit(own, 1, seed) - 1);
        const float faster = 1 + 0.05f * (hash_unit(own, 2, seed) - 0.5f);
        const float far_m = mps * faster * t;
        add_drop(look, &(Drop){ .pos = { hole->at.x + hole->out.x * far_m - hole->out.y * aside,
                                         hole->at.y + hole->out.y * far_m + hole->out.x * aside,
                                         hole->at.z - 0.5f * GRAVITY_MPS2 * t * t +
                                             wide * (hash_unit(own, 3, seed) - 0.5f) },
                                .mps = { hole->out.x * mps, hole->out.y * mps, -GRAVITY_MPS2 * t },
                                .half_m = JET_HALF_M,
                                .kind = BLOW_DROP,
                                .light = 1,
                                .signs = JET_SIGNS,
                                .seed = hash2_u32(own, 4, seed) });
    }
    const Vec3 lands = { hole->at.x + hole->out.x * mps * falls_s,
                         hole->at.y + hole->out.y * mps * falls_s, ground_m };
    for (int32_t i = 0; i < (int32_t)(JET_SPLASH * quality); i++) {
        const float turn = now_s / SPLASH_S + hash_unit(i, 5, seed);
        const int32_t round = (int32_t)floorf(turn);
        const float t = (turn - (float)round) * SPLASH_S;
        const float to = TAU_F * hash_unit(i, round, seed + 1);
        const float out_mps = 0.25f + 0.7f * hash_unit(i, round, seed + 2);
        const float up_mps = 0.5f + 0.9f * hash_unit(i, round, seed + 3);
        const float z = up_mps * t - 0.5f * GRAVITY_MPS2 * t * t;
        if (z > 0) {
            add_drop(look, &(Drop){ .pos = { lands.x + out_mps * t * cosf(to),
                                             lands.y + out_mps * t * sinf(to), lands.z + z },
                                    .mps = { out_mps * cosf(to), out_mps * sinf(to),
                                             up_mps - GRAVITY_MPS2 * t },
                                    .half_m = 0.011f,
                                    .kind = BLOW_DROP,
                                    .light = 1,
                                    .signs = SPRAY_SIGNS,
                                    .seed = hash2_u32(i, round, seed + 4) });
        }
    }
}

void look_jars_add_letters(LookScene *look, const Sim *sim, float alpha) {
    const Jars *jars = &sim->jars;
    for (int32_t i = 0; i < JAR_KNOCKS && jars->knocked > 0; i++) {
        const JarKnock *knock = &jars->knocks[i];
        const float t = ((float)knock->steps + alpha) * SIM_DT_S;
        if (knock->kind != JAR_BREAKS || knock->hard <= 0 || t > 1.5f) {
            continue;
        }
        const PlacedProp *prop = &sim->village.props[knock->prop];
        const Vec2 at = prop->plot.at_m;
        const Jar full = { .fill = knock->fill, .litres = knock->litres };
        add_burst(look, &(Burst){ knock, prop,
                                  { at.x, at.y, terrain_height(look->terrain, at.x, at.y) +
                                                    prop->up_m },
                                  jar_level_m(prop->what, &full), t,
                                  hash_u32((uint32_t)knock->prop + 5) });
    }
    const float now_s = (float)fmod(sim_time_s(sim), 600) + (alpha - 1) * SIM_DT_S;
    for (int32_t i = 0; i < jars->count; i++) {
        const Jar *jar = &jars->all[i];
        for (int32_t k = 0; k < jar->hole_count && !jar->is_broken; k++) {
            const float mps =
                jar_jet_mps(sim->village.props[jar->prop].what, jar, &jar->holes[k]);
            if (mps > 0) {
                add_jet(look, &jar->holes[k], mps, now_s, hash2_u32(i, k, 0x6a74u));
            }
        }
    }
}
