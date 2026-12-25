#include "look_scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bandit_mesh.h"
#include "grass_trail.h"
#include "hash.h"
#include "hero_hat.h"
#include "hero_head.h"
#include "hero_katana.h"
#include "hero_mesh.h"
#include "sim.h"
#include "world.h"

#define EYES_LIT 2.5f /* so much more light in them, by the story of her fight */
#define CRACK_REACHES_M 1.9f
#define CRACK_RUNS_S 0.10f
#define HERO_VERTICES 46000
#define HERO_INDICES 1 /* the card has them from hero_form */
#define HERO_LETTERS 1 /* hers are drawn by the card, in her.glsl */
#define THING_VERTICES 60000
#define THING_INDICES 300000
#define THING_LETTERS 60000
#define THING_REACH_M 120.0f /* solid things farther from her than this are not drawn */
#define NEAR_CELLS (GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS)
#define GRASS_REACH_M 70.0f /* from under the camera: past the upper edge of the widest picture */
#define TILE_TALL_M 3.0f    /* a tile counts as in sight when this is: for hills and blades */
#define TILE_DROP_M 60.0f   /* so far below the camera or over it is the land it sees */
#define TIME_AGAIN_S 36000  /* of play: then the waves jump once; a float knows it to 4 ms */
#define GUST_CALM_MPS 0.5f
#define GUST_LEAST_WEIGHT 2.0f
#define WAVE_RAD 0.45f /* so far it bends the grass more in a wind of WAVE_MPS */
#define WAVE_MPS 4.0f
#define GUST_ACROSS_M 45.0f /* how far to the sides the lines of the gusts are averaged */
#define THING_LETTER_M 0.075f
#define BLINK_EVERY_S 5.5f
#define BLINK_S 0.55f
#define BLINK_SALT 0xb11cu
#define STONE_LETTER_M 0.022f
#define BALL_COLS 18
#define BALL_RINGS 10
#define FALL_MORE_SHOWN 0.6f /* what is there already hides a part of what comes in addition */
#define FULL_LOAD_N 500.0f
#define CELLS_PER_M 4  /* 1 / GROUND_CELL_M */
#define GRASS_HIDES 20 /* units of water for each step of cover: thin grass hides a puddle too */
#define CUT_SHOWS (UINT8_MAX / 8) /* share cut off: mown to the eye, as in low_grass */
#define POND_UNDER_LAND_M 0.05f   /* WATER_M in common.glsl */

typedef struct { /* the sides of the picture, to ask what is in it */
    Vec3 fwd, right, up;
    float across, over; /* tangents of half the angles of view */
    float slack_m;      /* a tile is not a point */
} Sight;

static void collect_her(LookScene *look, const LookFrom *from);
static void collect_folk(LookScene *look, const LookFrom *from);
static float her_eyes_open(const Sim *sim, float time_s);
static float eyes_open_at(float time_s);
static void collect_set(LookScene *look, const LookFrom *from);
static void collect_village(LookScene *look, const Village *village);
static void collect_bamboo(LookScene *look, const LookFrom *from);
static void collect_lamps(LookScene *look, const Sim *sim);
static void collect_things(LookScene *look, const LookFrom *from);
static void collect_stones(LookScene *look, const LookFrom *from);
static void add_shape(LookScene *look, const Shape *shape);
static void add_wall(LookScene *look, const Shape *shape);
static void add_ball(LookScene *look, Vec3 centre, float radius_m, uint8_t stuff);
static void add_sphere(LookScene *look, Vec3 at, float radius_m);
static void collect_grass(LookGrass *out, const Grass *grass, float alpha);
static void collect_map(LookGrass *out, const Grass *grass);
static void collect_water(LookScene *look, const Puddles *puddles, const Grass *grass);
static LookWet wet_cell(uint32_t water, uint32_t cover);
static uint32_t cover_over(const Grass *grass, int32_t ix, int32_t iy);
static uint32_t cover_of(const Grass *grass, int32_t ix, int32_t iy);
static void round_off(LookWet *wet, int32_t stride);
static LookTuft tuft_at(const LookGrass *look, const Grass *grass, int32_t cell);
static uint8_t share_cut(const Grass *grass, int32_t cell);
static int16_t lean_code(float rad);
static double picture_time_s(const LookFrom *from);
static void collect_tiles(LookScene *look);
static Sight sight_of(const LookScene *look);
static void collect_wind(LookScene *look, const WindField *wind);
static void collect_gusts(LookScene *look, Vec2 centre_m);
static Vec2 air_at(const WindField *wind, float back_s);
static void move_wave(LookWave *wave, const LookScene *look, const WindField *wind);

bool look_scene_init(LookScene *look) {
    memset(look, 0, sizeof *look);
    look->tiles = malloc(LOOK_TILES_MAX * sizeof *look->tiles);
    look->grass.near = malloc(NEAR_CELLS * sizeof *look->grass.near);
    look->grass.lean = malloc(NEAR_CELLS * sizeof *look->grass.lean);
    look->wet = malloc(NEAR_CELLS * sizeof *look->wet);
    if (!look->tiles || !look->grass.near || !look->grass.lean || !look->wet ||
        !look_clippings_init(&look->clippings) || !look_bamboo_init(&look->bamboo) ||
        !mesh_init(&look->hero, HERO_VERTICES, HERO_INDICES, HERO_LETTERS) ||
        !hero_shown_init(&look->shown, HERO_VERTICES) ||
        !mesh_init(&look->folk, BANDIT_VERTICES, BANDIT_INDICES, 1) ||
        !mesh_init(&look->things, THING_VERTICES, THING_INDICES, THING_LETTERS) ||
        !mesh_init(&look->set.mesh, THING_VERTICES, THING_INDICES, THING_LETTERS)) {
        fprintf(stderr, "look: out of memory\n");
        look_scene_shutdown(look);
        return false;
    }
    for (int32_t level = 0; level < 256; level++) {
        look->grass.lying_share[level] = (uint8_t)(255 * grass_lying_share((uint8_t)level));
    }
    return true;
}

void look_scene_shutdown(LookScene *look) {
    look_land_free(&look->land);
    village_look_free(&look->village);
    look_fall_free(&look->fall);
    free(look->tiles);
    free(look->grass.map);
    free(look->grass.near);
    free(look->grass.lean);
    free(look->wet);
    look_clippings_shutdown(&look->clippings);
    look_bamboo_shutdown(&look->bamboo);
    mesh_shutdown(&look->hero);
    mesh_shutdown(&look->folk);
    hero_shown_shutdown(&look->shown);
    mesh_shutdown(&look->things);
    mesh_shutdown(&look->set.mesh);
    *look = (LookScene){ 0 };
}

void look_scene_collect(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    look->terrain = &sim->terrain;
    const uint32_t lands = look->land.made;
    look_land_collect(&look->land, sim_land(sim));
    look->waterfall = &sim->waterfall;
    look->fall_flow = &sim->fall_flow;
    look->fall_much = 1 + FALL_MORE_SHOWN * (sim->waterfall.fullness - 1);
    look_fall_collect(&look->fall, &sim->waterfall, &sim->fall_rock);
    if (look->land.made != lands) {
        look_fall_wet_land(&look->land, &sim->waterfall, &sim->terrain);
    }
    look->camera = orbit_view(from->orbit, &sim->terrain, from->alpha);
    const Vec3 about = from->orbit->follow;
    look->origin = (Vec3){ floorf(about.x), floorf(about.y), floorf(about.z) };
    look->aspect = from->aspect;
    look->to_screen = orbit_matrix(&look->camera, look->origin, from->aspect);
    look->light = look_light(sim_sky(sim), from->eye, from->night);
    look->time_s = (float)fmod(picture_time_s(from), TIME_AGAIN_S);
    look->sphere_count = 0;
    mesh_clear(&look->folk);
    mesh_clear(&look->things);
    collect_set(look, from);
    collect_her(look, from);
    collect_folk(look, from);
    collect_village(look, &sim->village);
    collect_lamps(look, sim);
    collect_things(look, from);
    collect_stones(look, from);
    collect_bamboo(look, from);
    collect_grass(&look->grass, &sim->grass, from->alpha);
    collect_water(look, &sim->puddles, &sim->grass);
    const LookMoment moment = { look->origin, (1 - from->alpha) * SIM_DT_S,
                                sim->ground.calendar_day };
    look_clippings_collect(&look->clippings, &sim->clippings, &moment);
    collect_tiles(look);
    collect_wind(look, &sim->wind);
    const float shock_s = fmaxf(sim->shock.age_s - (1 - from->alpha) * SIM_DT_S, 0);
    look->shock = (Vec4){ sim->shock.at.x - look->origin.x, sim->shock.at.y - look->origin.y,
                          SHOCK_MPS * shock_s, shock_left(&sim->shock) };
    for (int32_t i = 0; i < CRACKS_MAX; i++) { /* they run outward within a tenth of a second */
        const WorldCrack *crack = &sim->fight_world.crack[i];
        const float runs = fminf(crack->age_s / CRACK_RUNS_S, 1);
        look->cracks[i] = (Vec4){ crack->at.x - look->origin.x, crack->at.y - look->origin.y,
                                  CRACK_REACHES_M * crack->hard * sqrtf(runs), (float)(i + 1) };
    }
    look->rain = &sim->rain;
    look->puddles = &sim->puddles;
    look->back_s = (1 - from->alpha) * SIM_DT_S;
    look_life_collect(&look->life, sim, look->origin, from->alpha);
    look->air_m = air_at(&sim->wind, look->back_s);
    look->clouds =
        look_clouds_at(&sim->wind, sim_sky(sim)->cloud_cover, sim_seed(sim), look->back_s);
}

static double picture_time_s(const LookFrom *from) {
    return sim_time_s(from->sim) - from->sim->duel.lost_s +
           ((double)from->alpha - 1) * (double)SIM_DT_S;
}

static void collect_her(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    look->has_her = sim->hero_entity != SIM_NO_HERO;
    look->her = look->has_her ? entity_at(&sim->world.ents[sim->hero_entity], from->alpha)
                              : from->orbit->follow;
    const FallWater water = sim_fall_water(sim);
    look->fall_on_her =
        look->has_her
            ? fminf(fall_weight_n(&water, look->her, HERO_RADIUS_M, HERO_HEIGHT_M) / FULL_LOAD_N, 1)
            : 0;
    look->has_fresh = look_land_level_near(&look->land, look->her, &look->fresh_m);
    if (!look->has_her) {
        mesh_clear(&look->hero);
        return;
    }
    const float sea_m = look->terrain->sea_level_m;
    const float level_m = look->has_fresh ? fmaxf(look->fresh_m, sea_m) : sea_m;
    const float carried_m = look_carried_m(look->her.z, level_m);
    look->her.z += carried_m;
    const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword,
                             &sim->sit,  &sim->thrown, sim->hero_has_hat };
    const Vec3 origin = { look->origin.x, look->origin.y, look->origin.z - carried_m };
    look->sleeves.now_s = picture_time_s(from);
    hero_mesh_add(&look->hero, &her, origin, from->alpha, &look->bones, &look->sleeves);
    BodyPose pose = body_pose_at(&sim->gait.body, from->alpha);
    for (int32_t joint = 0; joint < JOINT_COUNT; joint++) {
        pose.joint[joint].z += carried_m;
    }
    const FormFrame hips = { vec3_sub(pose.joint[JOINT_PELVIS], look->origin),
                             pose.axes[TURNS_WITH_PELVIS],
                             { 0, 0, 0 } };
    const VertexRange moving = { look->bones.moving_first, look->bones.moving_end };
    hero_shown_glide(&look->shown, &look->hero, moving, &hips, picture_time_s(from));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        add_sphere(look, pose.joint[joint_of(JOINT_ANKLE, (Side)side)], 0.13f);
        add_sphere(look, pose.joint[joint_of(JOINT_KNEE, (Side)side)], 0.16f);
    }
    add_sphere(look, pose.joint[JOINT_PELVIS], 0.24f);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 eye = { HEAD_EYE_M.x, HEAD_EYE_M.y * side_sign(side), HEAD_EYE_M.z };
        look->eyes[side] =
            vec3_add(pose.joint[JOINT_HEAD], body_axes_vector(&pose.axes[TURNS_WITH_HEAD], eye));
    }
    look->hat = (Vec4){ 0 };
    if (sim->hero_has_hat) {
        const FormFrame skull = { pose.joint[JOINT_HEAD], pose.axes[TURNS_WITH_HEAD], { 0, 0, 0 } };
        const FormFrame hat = hero_hat_frame(&skull, &sim->sit, (1 - from->alpha) * SIM_DT_S);
        const Vec3 at = vec3_sub(form_frame_point(&hat, (Vec3){ 0, 0, HAT_APEX_M }), look->origin);
        look->hat = (Vec4){ at.x, at.y, at.z, HAT_RADIUS_M };
        look->hat_up = hat.axes.up;
    }
    look->eyes_open = her_eyes_open(sim, look->time_s);
}

static void collect_folk(LookScene *look, const LookFrom *from) {
    const Bandits *bandits = &from->sim->bandits;
    for (int32_t i = 0; i < bandits->count; i++) {
        const Bandit *bandit = &bandits->all[i];
        bandit_mesh_add(&look->folk, bandit, look->origin, from->alpha);
        add_sphere(look, skeleton_joint_at(&bandit->body, JOINT_PELVIS, from->alpha), 0.24f);
    }
}

/* above 1: wide open and lit, while she uses her power */
static float her_eyes_open(const Sim *sim, float time_s) {
    const float open = sim->sit.sits ? sim->sit.eyes_open : eyes_open_at(time_s);
    const float lit = sim->duel.runs ? sim->duel.tale.eyes : 0;
    return fmaxf(open, lit) + EYES_LIT * lit;
}

/* One blink in every BLINK_EVERY_S, at a moment of its own: they close fast and open slowly. */
static float eyes_open_at(float time_s) {
    const float nth = floorf(time_s / BLINK_EVERY_S);
    const float at_s = (BLINK_EVERY_S - BLINK_S) * hash_unit((int32_t)nth, 0, BLINK_SALT);
    const float since_s = time_s - nth * BLINK_EVERY_S - at_s;
    const float shut = clampf(since_s / (0.3f * BLINK_S), 0, 1);
    const float open = clampf((since_s - 0.45f * BLINK_S) / (0.55f * BLINK_S), 0, 1);
    return 1 - shut * (1 - open * open * (3 - 2 * open));
}

static void collect_set(LookScene *look, const LookFrom *from) {
    if (look->dressed_by == from->dress) {
        return;
    }
    LookSet *set = &look->set;
    mesh_clear(&set->mesh);
    set->lamp_count = 0;
    set->is_in_the_wild = false;
    memset(set->lamp, 0, sizeof set->lamp);
    set->pond = (Vec4){ 0, 0, 0, 0 };
    look->dressed_by = from->dress;
    if (from->dress) {
        from->dress(set);
        set->at.z = terrain_height(look->terrain, set->at.x, set->at.y);
    }
}

/* its lamps take the place of those of a set: a scene has one or the other */
static void collect_village(LookScene *look, const Village *village) {
    village_look_collect(&look->village, village, look->terrain);
    if (village->is_there) {
        look->set.at = (Vec3){ 0, 0, 0 };
        look->set.lamp_count = look->village.lamp_count;
        for (int32_t i = 0; i < look->village.lamp_count; i++) {
            const Vec4 lamp = look->village.lamps[i];
            look->set.lamps[i] = (Vec4){ look->village.at.x + lamp.x, look->village.at.y + lamp.y,
                                         look->village.at.z + lamp.z, lamp.w };
        }
    }
}

static void collect_lamps(LookScene *look, const Sim *sim) {
    const LampMoment moment = { .sky = sim_sky(sim),
                                .wind = &sim->wind,
                                .calendar_day = clock_calendar_day(sim_clock(sim)),
                                .time_s = look->time_s,
                                .seed = rng_stream_seed(sim_seed(sim), RNG_STREAM_LAMPS),
                                .dusk = look->light.lamps,
                                .origin = look->origin,
                                .her = look->her };
    look_lamps_collect(&look->lamps, &look->set, &moment);
    look->lamps.haze = look_lamp_haze(atmosphere_relative_humidity(sim_atmosphere(sim)));
}

static void collect_things(LookScene *look, const LookFrom *from) {
    if (from->dress) { /* its colliders are the things of the set */
        return;
    }
    const Colliders *colliders = &from->sim->colliders;
    /* the columns of the waterfall are the first ones, and have a picture of their own */
    for (int32_t id = from->sim->fall_rock.collider_count; id < colliders->id_end; id++) {
        const Collider *thing = colliders_get(colliders, id);
        if (thing->alive && thing->is_prop && !village_owns(&from->sim->village, id) &&
            vec2_len(vec2_sub(thing->shape.at, (Vec2){ look->her.x, look->her.y })) <
                THING_REACH_M) {
            add_shape(look, &thing->shape);
        }
    }
}

static void collect_stones(LookScene *look, const LookFrom *from) {
    const Stones *stones = &from->sim->stones;
    const int32_t count = stones->thrown < STONES_MAX ? stones->thrown : STONES_MAX;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 at = bodies_pos_at(&from->sim->bodies, stones->ids[i], from->alpha);
        if (koi_covers(&from->sim->koi.pond, at)) {
            continue;
        }
        add_ball(look, at, STONE_RADIUS_M, THING_STONE);
        add_sphere(look, at, STONE_RADIUS_M);
    }
}

static void collect_bamboo(LookScene *look, const LookFrom *from) {
    const BambooSight sight = { .camera = look->camera,
                                .across = ORBIT_HALF_VIEW * look->aspect,
                                .over = ORBIT_HALF_VIEW,
                                .origin = look->origin,
                                .her = look->her,
                                .to_light = look->light.to_light,
                                .shadow_near_m = LOOK_SHADOW_NEAR_M,
                                .back_s = (1 - from->alpha) * SIM_DT_S };
    look_bamboo_collect(&look->bamboo, &from->sim->bamboo, &sight);
}

static void add_shape(LookScene *look, const Shape *shape) {
    if (shape->round_ends) {
        add_ball(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 }, shape->radius_m, THING_STONE);
        add_sphere(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 }, shape->radius_m);
        return;
    }
    if (shape->half_m.x > 0 || shape->half_m.y > 0) {
        add_wall(look, shape);
        return;
    }
    const Vec3 middle = vec3_sub((Vec3){ shape->at.x, shape->at.y, 0 }, look->origin);
    const float r = shape->radius_m, heights[4] = { shape->z1, shape->z1, shape->z0, shape->z0 };
    MeshRing rings[4];
    for (int32_t i = 0; i < 4; i++) {
        const float wide_m = i == 0 || i == 3 ? 0.001f : r;
        rings[i] = (MeshRing){ { middle.x, middle.y, middle.z + heights[i] },
                               { wide_m, 0, 0 },
                               { 0, wide_m, 0 } };
    }
    Vec3 points[4 * BALL_COLS];
    mesh_net_round(rings, 4, BALL_COLS, points);
    /* the lids apart from the wall: a normal has no middle way between them */
    for (int32_t part = 0; part < 3; part++) {
        const MeshNet net = { points + part * BALL_COLS, BALL_COLS, 2, true, THING_PROP,
                              MESH_KEPT + (uint32_t)part };
        mesh_add_net(&look->things, &net);
        mesh_add_letters(&look->things, &net, (Vec2){ THING_LETTER_M * 0.6f, THING_LETTER_M });
    }
    add_sphere(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 + r }, r);
}

/* four sides and a top */
static void add_wall(LookScene *look, const Shape *shape) {
    static const Vec2 CORNERS[5] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
    const Vec2 middle = { shape->at.x - look->origin.x, shape->at.y - look->origin.y };
    const Vec2 half = { shape->half_m.x + shape->radius_m, shape->half_m.y + shape->radius_m };
    const float top = shape->z1 - look->origin.z, foot = shape->z0 - look->origin.z;
    const Vec2 letter = { THING_LETTER_M * 0.6f, THING_LETTER_M };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 a = { middle.x + CORNERS[i].x * half.x, middle.y + CORNERS[i].y * half.y };
        const Vec2 b = { middle.x + CORNERS[i + 1].x * half.x,
                         middle.y + CORNERS[i + 1].y * half.y };
        const Vec3 side[4] = {
            { a.x, a.y, top }, { b.x, b.y, top }, { a.x, a.y, foot }, { b.x, b.y, foot }
        };
        const MeshNet net = { side, 2, 2, false, THING_PROP, MESH_KEPT + (uint32_t)i };
        mesh_add_net(&look->things, &net);
        mesh_add_letters(&look->things, &net, letter);
    }
    const Vec3 lid[4] = { { middle.x - half.x, middle.y + half.y, top },
                          { middle.x + half.x, middle.y + half.y, top },
                          { middle.x - half.x, middle.y - half.y, top },
                          { middle.x + half.x, middle.y - half.y, top } };
    const MeshNet net = { lid, 2, 2, false, THING_PROP, MESH_KEPT + 9 };
    mesh_add_net(&look->things, &net);
    mesh_add_letters(&look->things, &net, letter);
}

static void add_ball(LookScene *look, Vec3 centre, float radius_m, uint8_t stuff) {
    centre = vec3_sub(centre, look->origin);
    MeshRing rings[BALL_RINGS];
    Vec3 points[BALL_RINGS * BALL_COLS];
    for (int32_t i = 0; i < BALL_RINGS; i++) {
        const float turn = PI_F * (float)i / (BALL_RINGS - 1);
        const float wide_m = radius_m * fmaxf(sinf(turn), 1e-3f);
        rings[i] = (MeshRing){ { centre.x, centre.y, centre.z + radius_m * cosf(turn) },
                               { wide_m, 0, 0 },
                               { 0, wide_m, 0 } };
    }
    mesh_net_round(rings, BALL_RINGS, BALL_COLS, points);
    const MeshNet net = { points, BALL_COLS, BALL_RINGS, true, stuff, MESH_KEPT + 3 };
    const float letter_m = clampf(radius_m * 0.25f, STONE_LETTER_M, THING_LETTER_M);
    mesh_add_net(&look->things, &net);
    mesh_add_letters(&look->things, &net, (Vec2){ letter_m * 0.6f, letter_m });
}

static void add_sphere(LookScene *look, Vec3 at, float radius_m) {
    if (look->sphere_count < LOOK_SPHERES) {
        look->spheres[look->sphere_count++] =
            (Vec4){ at.x - look->origin.x, at.y - look->origin.y, at.z - look->origin.z, radius_m };
    }
}

static void collect_grass(LookGrass *out, const Grass *grass, float alpha) {
    if (!out->map || out->map_hash != grass->fields_hash) {
        collect_map(out, grass);
    }
    out->awake = grass->sway_rect;
    memset(out->near, 0, NEAR_CELLS * sizeof *out->near);
    memset(out->lean, 0, NEAR_CELLS * sizeof *out->lean);
    if (!grass->is_sown) {
        return;
    }
    const float back_s = (1 - alpha) * SIM_DT_S;
    const GroundRect rect = ground_clip(grass->grid, out->awake);
    const int32_t count = rect.ix1 - rect.ix0;
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        const int32_t cell = ground_index(grass->grid, rect.ix0, iy);
        const int32_t to = rect.ix0 - out->awake.ix0 + (iy - out->awake.iy0) * GROUND_ACTIVE_COLS;
        for (int32_t i = 0; i < count; i++) {
            out->near[to + i] = tuft_at(out, grass, cell + i);
        }
        for (int32_t i = 0; i < count; i++) {
            const float x = grass->lean_x[to + i] - back_s * grass->rate_x[to + i];
            const float y = grass->lean_y[to + i] - back_s * grass->rate_y[to + i];
            out->lean[to + i] = (LookLean){ lean_code(x), lean_code(y) };
        }
    }
}

static int16_t lean_code(float rad) {
    const float part = rad * (1 / LOOK_LEAN_MAX_RAD);
    return (int16_t)(32767.0f * (part > 1 ? 1 : part < -1 ? -1 : part));
}

/* One picture is drawn from below the water, so all of it lies at one height: that of the pond, of
 * fresh water beside her, or of the ground where she is. ponytail: on a slope the puddles far from
 * her show things out of place; a second plane when somebody sees it. */
static void collect_water(LookScene *look, const Puddles *puddles, const Grass *grass) {
    const Vec4 pond = look->set.pond;
    const Vec2 her = { look->her.x, look->her.y };
    const Vec2 at = pond.z > 0 ? (Vec2){ look->set.at.x + pond.x, look->set.at.y + pond.y } : her;
    look->mirror_m = look->has_fresh && pond.z <= 0 ? look->fresh_m
                                                    : terrain_height(look->terrain, at.x, at.y) -
                                                          (pond.z > 0 ? POND_UNDER_LAND_M : 0);
    look->is_wet = look->has_puddles = false;
    memset(look->wet, 0, NEAR_CELLS * sizeof *look->wet);
    const GroundRect awake = look->grass.awake, rect = ground_clip(puddles->grid, awake);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const uint32_t water = puddles->water[ground_index(puddles->grid, ix, iy)];
            if (water > 0) {
                look->wet[ix - awake.ix0 + (iy - awake.iy0) * GROUND_ACTIVE_COLS] =
                    wet_cell(water, water > PUDDLES_SKIN ? cover_over(grass, ix, iy) : 0);
                look->is_wet = true;
            }
        }
    }
    for (int32_t i = 0; look->is_wet && i < NEAR_CELLS; i++) {
        look->has_puddles |= look->wet[i].depth > 255 * PUDDLES_DEEP_MM / LOOK_WATER_MM;
    }
    for (int32_t i = 0; look->is_wet && i < 2; i++) {
        round_off(look->wet, 1);
        round_off(look->wet, GROUND_ACTIVE_COLS);
    }
    look->has_mirror = pond.z > 0 || look->has_puddles || look->has_fresh;
}

static LookWet wet_cell(uint32_t water, uint32_t cover) {
    const uint32_t hidden = PUDDLES_SKIN + cover * GRASS_HIDES;
    const uint32_t on = water > hidden ? water - hidden : 0;
    const uint32_t depth = on * 255 / (LOOK_WATER_MM * (uint32_t)PUDDLES_UNITS_PER_MM);
    const uint32_t wetness = water * 255 / PUDDLES_SKIN;
    return (LookWet){ (uint8_t)(wetness < 255 ? wetness : 255),
                      (uint8_t)(depth < 255 ? depth : 255) };
}

/* The grass over a cell (of the world); mown grass hides nothing. A gap of one metre, as sowing
 * leaves them, is hidden by the blades on both sides of it. */
static uint32_t cover_over(const Grass *grass, int32_t ix, int32_t iy) {
    const GroundGrid *grid = grass->grid;
    const uint32_t own = cover_of(grass, ix, iy);
    const int32_t col = ix - grid->origin_ix, row = iy - grid->origin_iy;
    if (own > 0 || col < CELLS_PER_M || row < CELLS_PER_M || col >= grid->cols - CELLS_PER_M ||
        row >= grid->rows - CELLS_PER_M) {
        return own;
    }
    const uint32_t west = cover_of(grass, ix - CELLS_PER_M, iy);
    const uint32_t east = cover_of(grass, ix + CELLS_PER_M, iy);
    const uint32_t south = cover_of(grass, ix, iy - CELLS_PER_M);
    const uint32_t north = cover_of(grass, ix, iy + CELLS_PER_M);
    const uint32_t across = west < east ? west : east, along = south < north ? south : north;
    return across > along ? across : along;
}

static uint32_t cover_of(const Grass *grass, int32_t ix, int32_t iy) {
    const int32_t cell = ground_index(grass->grid, ix, iy);
    return share_cut(grass, cell) > CUT_SHOWS ? 0 : grass->cover[cell];
}

/* A quarter of each neighbour along the stride, so that a shore has no corners where the cells
 * have. It runs over the seam from row to row: there is nothing to see so far out. */
static void round_off(LookWet *wet, int32_t stride) {
    enum { BYTES = NEAR_CELLS * sizeof(LookWet) };
    uint8_t was[BYTES], *restrict out = (uint8_t *)wet;
    const int32_t step = stride * (int32_t)sizeof *wet;
    memcpy(was, wet, BYTES);
    for (int32_t i = step; i < BYTES - step; i++) {
        out[i] = (uint8_t)((was[i - step] + 2 * was[i] + was[i + step]) >> 2);
    }
}

/* one cell of sixteen stands for its metre */
static void collect_map(LookGrass *out, const Grass *grass) {
    const GroundGrid *grid = grass->grid;
    const int32_t cols = grid->cols / CELLS_PER_M, rows = grid->rows / CELLS_PER_M;
    if (!out->map || cols != out->cols || rows != out->rows) {
        free(out->map);
        out->map = malloc((size_t)cols * (size_t)rows * sizeof *out->map);
        if (!out->map) { /* the far land stays bare */
            out->cols = out->rows = 0;
            return;
        }
    }
    out->cols = cols;
    out->rows = rows;
    out->map_hash = grass->fields_hash;
    for (int32_t i = 0; i < cols * rows; i++) {
        const int32_t cell = i % cols * CELLS_PER_M + i / cols * CELLS_PER_M * grid->cols;
        out->map[i] = tuft_at(out, grass, cell);
    }
}

static LookTuft tuft_at(const LookGrass *look, const Grass *grass, int32_t cell) {
    const uint8_t lying = look->lying_share[grass->lying[cell]];
    const uint8_t cut = share_cut(grass, cell);
    const bool is_stubble = cut > UINT8_MAX / 3; /* too short and stiff to be trodden flat */
    return is_stubble || lying == 0
               ? (LookTuft){ grass->cover[cell], grass->length_cm[cell], cut, 0 }
               : (LookTuft){ grass->cover[cell], grass->length_cm[cell], grass->lying_way[cell],
                             lying };
}

static uint8_t share_cut(const Grass *grass, int32_t cell) {
    const int32_t full_cm = grass->max_length_cm[cell], cm = grass->length_cm[cell];
    return cm < full_cm ? (uint8_t)(UINT8_MAX * (full_cm - cm) / full_cm) : 0;
}

/* PERF: the squares round the camera out to GRASS_REACH_M, 3 850 of them. Its right-hand axis is
 * level, so most are out of the picture before their height is asked for. */
static void collect_tiles(LookScene *look) {
    const Vec3 eye = look->camera.eye;
    const Sight sight = sight_of(look);
    const Terrain *land = look->terrain;
    const int32_t reach = (int32_t)(GRASS_REACH_M / LOOK_TILE_M);
    const int32_t mid_x = floor_to_i32(eye.x / LOOK_TILE_M);
    const int32_t mid_y = floor_to_i32(eye.y / LOOK_TILE_M);
    look->tile_count = 0;
    for (int32_t dy = -reach; dy <= reach; dy++) {
        const float y = (float)((mid_y + dy) * LOOK_TILE_M) + LOOK_TILE_M / 2.0f;
        const int32_t half = (int32_t)sqrtf((float)(reach * reach - dy * dy));
        if (y < 0 || y > land->last_y_m) {
            continue;
        }
        for (int32_t dx = -half; dx <= half; dx++) {
            const float x = (float)((mid_x + dx) * LOOK_TILE_M) + LOOK_TILE_M / 2.0f;
            Vec3 way = { x - eye.x, y - eye.y, 0 };
            const float aside_m = fabsf(vec3_dot(way, sight.right));
            const float level_m = vec3_dot(way, sight.fwd);
            if (aside_m > sight.across * (fabsf(level_m) + TILE_DROP_M) + sight.slack_m || x < 0 ||
                x > land->last_x_m) {
                continue;
            }
            way.z = terrain_height(land, x, y) + 0.5f - eye.z;
            const float ahead_m = vec3_dot(way, sight.fwd);
            if (ahead_m < -TILE_TALL_M || aside_m > sight.across * ahead_m + sight.slack_m ||
                fabsf(vec3_dot(way, sight.up)) > sight.over * ahead_m + sight.slack_m ||
                look->tile_count == LOOK_TILES_MAX) {
                continue;
            }
            look->tiles[look->tile_count++] =
                (LookTile){ x - LOOK_TILE_M / 2.0f, y - LOOK_TILE_M / 2.0f };
        }
    }
}

static Sight sight_of(const LookScene *look) {
    const float over = ORBIT_HALF_VIEW, across = over * look->aspect;
    return (Sight){ look->camera.fwd,          look->camera.right, look->camera.up, across, over,
                    TILE_TALL_M * (1 + across) };
}

static void collect_wind(LookScene *look, const WindField *wind) {
    look->wind_first_m =
        (Vec2){ (float)wind->first_ix * WIND_CELL_M, (float)wind->first_iy * WIND_CELL_M };
    look->wind_mean_mps = wind->mean_mps;
    for (int32_t iy = 0; iy < WIND_NODES; iy++) {
        float u[WIND_NODES], v[WIND_NODES];
        const WindRow row = { look->wind_first_m.x, look->wind_first_m.y + (float)iy * WIND_CELL_M,
                              WIND_CELL_M, WIND_NODES, 1 };
        wind_row(wind, row, u, v);
        for (int32_t ix = 0; ix < WIND_NODES; ix++) {
            look->wind[ix + iy * WIND_NODES] = (Vec2){ u[ix], v[ix] };
        }
    }
    collect_gusts(look, wind->centre_m);
    move_wave(&look->wave, look, wind);
}

/* Only the way since the last picture counts: when the wind turns, the wave turns round her, and
 * nothing jumps. */
static void move_wave(LookWave *wave, const LookScene *look, const WindField *wind) {
    const Vec2 to = look->gusts.heading, her = { look->her.x, look->her.y };
    const Vec2 air = { (float)(wind->drift_x_m - wave->drift_x_m),
                       (float)(wind->drift_y_m - wave->drift_y_m) };
    const Vec2 through = vec2_sub(vec2_sub(her, wave->her_m), air); /* her way in the air */
    const float at_m = wave->at_her_m + vec2_dot(through, to);
    wave->at_her_m = at_m - LOOK_AIR_M * floorf(at_m / LOOK_AIR_M);
    wave->lean_rad = WAVE_RAD * fminf(vec2_len(wind->mean_mps) / WAVE_MPS, 1.5f);
    wave->drift_x_m = wind->drift_x_m;
    wave->drift_y_m = wind->drift_y_m;
    wave->her_m = her;
}

static Vec2 air_at(const WindField *wind, float back_s) {
    const double again_m = 8 * (double)LOOK_SEED_BOX_M;
    return (Vec2){ (float)fmod(wind->drift_x_m - (double)(back_s * wind->mean_mps.x), again_m),
                   (float)fmod(wind->drift_y_m - (double)(back_s * wind->mean_mps.y), again_m) };
}

static void collect_gusts(LookScene *look, Vec2 centre_m) {
    LookGusts *gusts = &look->gusts;
    const float mean_mps = vec2_len(look->wind_mean_mps);
    memset(gusts, 0, sizeof *gusts);
    if (mean_mps < GUST_CALM_MPS) {
        return;
    }
    const Vec2 to = vec2_scale(look->wind_mean_mps, 1 / mean_mps);
    gusts->heading = to;
    gusts->first_m = vec2_dot(centre_m, to) - LOOK_GUST_BINS / 2.0f * LOOK_GUST_BIN_M;
    float sum[LOOK_GUST_BINS + 1] = { 0 }, weight[LOOK_GUST_BINS + 1] = { 0 };
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        const Vec2 at = { look->wind_first_m.x + (float)(i % WIND_NODES) * WIND_CELL_M - centre_m.x,
                          look->wind_first_m.y + (float)(i / WIND_NODES) * WIND_CELL_M -
                              centre_m.y };
        const float aside = (at.x * to.y - at.y * to.x) / GUST_ACROSS_M;
        const float bin = vec2_dot(at, to) / LOOK_GUST_BIN_M + LOOK_GUST_BINS / 2.0f;
        if (fabsf(aside) >= 1 || bin < 0 || bin >= LOOK_GUST_BINS) {
            continue;
        }
        const float w = (1 - aside * aside) * (1 - aside * aside);
        const float over = vec2_dot(look->wind[i], to) / mean_mps - 1;
        const int32_t b = (int32_t)bin;
        const float part = bin - (float)b; /* shared by two bins, so that nothing jumps */
        sum[b] += w * (1 - part) * over;
        weight[b] += w * (1 - part);
        sum[b + 1] += w * part * over;
        weight[b + 1] += w * part;
    }
    for (int32_t b = 0; b < LOOK_GUST_BINS; b++) {
        gusts->over_mean[b] = sum[b] / (weight[b] + GUST_LEAST_WEIGHT); /* no jump at the ends */
    }
}
