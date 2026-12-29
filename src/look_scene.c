#include "look_scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bandit_mesh.h"
#include "crew.h"
#include "grass_trail.h"
#include "hash.h"
#include "hero_hat.h"
#include "hero_head.h"
#include "hero_katana.h"
#include "hero_mesh.h"
#include "look_archery.h"
#include "look_bell.h"
#include "look_boat.h"
#include "look_knocker.h"
#include "look_river_lantern.h"
#include "look_swim.h"
#include "look_taper.h"
#include "look_things.h"
#include "look_roof_fire.h"
#include "look_jars.h"
#include "look_screens.h"
#include "look_rope_bridge.h"
#include "look_wood.h"
#include "look_whet.h"
#include "sim.h"
#include "villager_day.h"
#include "villager_door.h"
#include "villager_mesh.h"
#include "world.h"

static const float MOON_WIDE = 0.021f; /* four times the true one */
static const Vec2 MOON_HANGS = { 0.068f, -0.075f };
static const Vec3 MOUTH_M = { 0.11f, 0, -0.07f }; /* from the middle of a head */
#define SHADOW_COMES_M 8.0f /* a man's, from beside the picture into it */
#define EYES_LIT 2.5f       /* so much more light in them, by the story of her fight */
#define CRACK_REACHES_M 1.9f
#define CRACK_RUNS_S 0.10f
#define HERO_VERTICES 46000
#define HERO_INDICES 1 /* the card has them from hero_form */
#define HERO_LETTERS 1 /* hers are drawn by the card, in her.glsl */
#define FOLK_VERTICES (BANDIT_VERTICES + VILLAGER_VERTICES)
#define FOLK_INDICES (BANDIT_INDICES + VILLAGER_INDICES)
#define THING_VERTICES 60000
#define THING_INDICES 300000
#define THING_LETTERS 60000
#define LAMPS_SEEN_IN_AIR_M 60.0f
#define LAMPS_HALF_AS_BRIGHT 8.0f
#define TIME_AGAIN_S 36000 /* of play: then the waves jump once; a float knows it to 4 ms */
#define BLINK_EVERY_S 5.5f
#define BLINK_S 0.55f
#define BLINK_SALT 0xb11cu
#define FALL_MORE_SHOWN 0.6f /* what is there already hides a part of what comes in addition */
#define FULL_LOAD_N 500.0f
#define BURNS_LOW 0.40f

/* the longest first: she, the trees, the ground, the men; then the wind and the tiles */
enum { PART_HER, PART_TREES, PART_GROUND, PART_MEN, PARTS_BESIDES = PART_MEN + 2 };

typedef struct {
    LookScene *look;
    const LookFrom *from;
    FolkWork folk;
} Living;

static float lamps_round_about(const LookScene *look);
static void collect_cracks(LookScene *look, const Sim *sim);
static void place_her(LookScene *look, const LookFrom *from);
static void collect_her(LookScene *look, const LookFrom *from);
static void collect_head(LookScene *look, const Sim *sim, const BodyPose *pose);
static void collect_living(LookScene *look, const LookFrom *from);
static bool may_be_seen(const LookScene *look, Vec3 at);
static void collect_villagers(LookScene *look, const LookFrom *from);
static void add_breath(LookScene *look, const Villager *v, float alpha);
static void collect_part(void *about, int32_t part);
static float her_eyes_open(const Sim *sim, float time_s);
static float eyes_open_at(float time_s);
static void collect_set(LookScene *look, const LookFrom *from);
static void collect_village(LookScene *look, const LookFrom *from);
static void collect_bamboo(LookScene *look, const LookFrom *from);
static void collect_trees(LookScene *look, const LookFrom *from);
static void collect_lamps(LookScene *look, const LookFrom *from);
static double picture_time_s(const LookFrom *from);

bool look_scene_init(LookScene *look) {
    memset(look, 0, sizeof *look);
    look->tiles = malloc(LOOK_TILES_MAX * sizeof *look->tiles);
    look->grass.near = malloc(LOOK_NEAR_CELLS * sizeof *look->grass.near);
    look->grass.lean = malloc(LOOK_NEAR_CELLS * sizeof *look->grass.lean);
    look->wet = malloc(LOOK_NEAR_CELLS * sizeof *look->wet);
    look->hero_motion = malloc(HERO_VERTICES * sizeof *look->hero_motion);
    look->folk_motion = malloc(FOLK_VERTICES * sizeof *look->folk_motion);
    if (!look->hero_motion || !look->folk_motion || !look->tiles || !look->grass.near ||
        !look->grass.lean || !look->wet || !look_clippings_init(&look->clippings) ||
        !look_bamboo_init(&look->bamboo) || !look_trees_init(&look->trees) ||
        !look_deer_init(&look->deer) || !horse_form_init(&look->horse.form) || !look_hangings_init(&look->hangings) ||
        !mesh_init(&look->hero, HERO_VERTICES, HERO_INDICES, HERO_LETTERS) ||
        !mesh_init(&look->flash.body, HERO_VERTICES, HERO_INDICES, HERO_LETTERS) ||
        !hero_shown_init(&look->shown, HERO_VERTICES) ||
        !mesh_init(&look->folk, FOLK_VERTICES, FOLK_INDICES, 1) ||
        !look_skim_init(&look->skim) ||
        !mesh_init(&look->things, THING_VERTICES, THING_INDICES, THING_LETTERS) ||
        !mesh_init(&look->set.mesh, THING_VERTICES, THING_INDICES, THING_LETTERS)) {
        fprintf(stderr, "look: out of memory\n");
        look_scene_shutdown(look);
        return false;
    }
    for (int32_t level = 0; level < 256; level++) {
        look->grass.lying_share[level] = (uint8_t)(255 * grass_lying_share((uint8_t)level));
    }
    quality_init(&look->quality);
    return true;
}

void look_scene_shutdown(LookScene *look) {
    look_land_free(&look->land);
    look_yards_free(&look->yards);
    village_look_free(&look->village);
    look_hangings_free(&look->hangings);
    look_fall_free(&look->fall);
    free(look->tiles);
    free(look->hero_motion);
    free(look->folk_motion);
    free(look->grass.map);
    free(look->grass.near);
    free(look->grass.lean);
    free(look->wet);
    look_clippings_shutdown(&look->clippings);
    look_bamboo_shutdown(&look->bamboo);
    look_trees_shutdown(&look->trees);
    look_deer_shutdown(&look->deer);
    mesh_shutdown(&look->horse.form);
    look_reeds_free(&look->reeds);
    mesh_shutdown(&look->hero);
    mesh_shutdown(&look->flash.body);
    mesh_shutdown(&look->folk);
    hero_shown_shutdown(&look->shown);
    look_skim_shutdown(&look->skim);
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
        look_swim_clear_pool(&look->land, &sim->river_pool, &sim->terrain);
        look_swim_clear_pool(&look->land, &sim->bridge_pool, &sim->terrain);
    }
    look->camera = orbit_view(from->orbit, &sim->terrain, from->alpha);
    const Vec3 about = from->orbit->follow;
    look->origin = (Vec3){ floorf(about.x), floorf(about.y), floorf(about.z) };
    look->aspect = from->aspect;
    look->to_screen = orbit_matrix(&look->camera, look->origin, from->aspect);
    look->light = look->tricks_off & LOOK_HOUR ? look_light_at_noon()
                                               : look_light(sim_sky(sim), from->eye, from->night);
    look->time_s = (float)fmod(picture_time_s(from), TIME_AGAIN_S);
    look->back_s = (1 - from->alpha) * SIM_DT_S;
    look_storm_light(look, sim, about);
    look_fireworks_light(look, sim, from->orbit->tripod.stands ? from->orbit->tripod.to : about);
    look->sphere_count = 0;
    mesh_clear(&look->folk);
    mesh_clear(&look->things);
    collect_set(look, from);
    collect_living(look, from);
    look->is_filmed = from->orbit->tripod.stands;
    look->about = look->is_filmed ? from->orbit->tripod.to : look->her;
    collect_village(look, from);
    look_hangings_collect(look, from);
    look_yards_collect(&look->yards, &sim->village, &sim->ways);
    look_knocker_collect(look, &sim->knocker, from->alpha);
    look_tapers_collect(look, &sim->villagers, from->alpha);
    collect_lamps(look, from);
    look_fireworks_collect(look, sim);
    look_things_collect(look, from);
    look_stones_collect(look, from);
    look_whet_collect(look, from);
    look_archery_collect(look, from);
    look->steel = blade_edge_shine(&sim->edge);
    look_house_collect(look, from);
    collect_bamboo(look, from);
    const LookMoment moment = { look->origin, (1 - from->alpha) * SIM_DT_S,
                                sim->ground.calendar_day };
    look_clippings_collect(&look->clippings, &sim->clippings, &moment);
    collect_cracks(look, sim);
    look_flash_light(look, sim);
    look->swimmer = (Vec4){ look->has_her ? sim->swim.share : 0,
                            look->her.z + hero_swim_wet_up_to_m(&sim->swim) - look->origin.z,
                            look->has_her ? hero_swim_wetness(&sim->swim) : 0, sim->hero_gone };
    look_rings_collect(&look->rings, &(RingsFrom){ sim, look->leaves, look->origin, picture_time_s(from) });
    look_skim_collect(look, from);
    look->moon_hangs = MOON_HANGS;
    look->moon_wide = MOON_WIDE;
    look->rain = &sim->rain;
    look->wetness = sim->wetness;
    look->puddles = &sim->puddles;
    look->snow = &sim->snow;
    look_deer_collect(look, from);
    look_fowl_collect(look, from);
    look_horse_collect(look, from);
    look->bamboo_snow = &sim->bamboo_snow;
    look->snow_air = &sim->snow_air;
    look->snow_roofs = &sim->snow_roofs;
    look->her_mps = sim_hero_motion(sim).vel;
    look->air_c = sim_atmosphere(sim)->temp_c;
    look->mist = look_mist_in(sim_atmosphere(sim), sim_sky(sim)->sun_dir.z);
    look_life_collect(&look->life, sim, look->origin, from->alpha);
    look->air_m = look_wind_air_at(&sim->wind, look->back_s);
    look->heaven = look_sky_at(sim, look->back_s);
    look->heaven.clouds.parted_m = rain_call_parted_m(&sim->rain_call);
    look->heaven.lit_below = lamps_round_about(look);
    look->clouds = look_clouds_thrown(look->heaven.clouds, look->light.to_light);
}

/* 0..1: how much light the lamps near what the camera looks at throw up into thick air */
static float lamps_round_about(const LookScene *look) {
    float sum = 0;
    for (int32_t i = 0; i < look->set.lamp_count && i < LOOK_LAMPS; i++) {
        const float x_m = look->set.at.x + look->set.lamps[i].x - look->camera.eye.x;
        const float y_m = look->set.at.y + look->set.lamps[i].y - look->camera.eye.y;
        sum += fminf(look->lamps.state[i].w, 1) * expf(-hypotf(x_m, y_m) / LAMPS_SEEN_IN_AIR_M);
    }
    return sum / (sum + LAMPS_HALF_AS_BRIGHT);
}

/* that a blow of her power leaves in the ground */
static void collect_cracks(LookScene *look, const Sim *sim) {
    for (int32_t i = 0; i < CRACKS_MAX; i++) { /* they run outward within a tenth of a second */
        const WorldCrack *crack = &sim->fight_world.crack[i];
        const float runs = fminf(crack->age_s / CRACK_RUNS_S, 1);
        look->cracks[i] = (Vec4){ crack->at.x - look->origin.x, crack->at.y - look->origin.y,
                                  CRACK_REACHES_M * crack->hard * sqrtf(runs), (float)(i + 1) };
    }
}

static double picture_time_s(const LookFrom *from) {
    return sim_time_s(from->sim) - from->sim->duel.lost_s +
           ((double)from->alpha - 1) * (double)SIM_DT_S;
}

/* Where she stands in the picture; what is near her asks for it. */
static void place_her(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    look->has_her = sim->hero_entity != SIM_NO_HERO;
    look->her = look->has_her ? entity_at(&sim->world.ents[sim->hero_entity], from->alpha)
                              : from->orbit->follow;
    look->her.z -= look->has_her ? look_swim_in_pond_m(sim, look->her) : 0;
    const FallWater water = sim_fall_water(sim);
    look->fall_on_her =
        look->has_her
            ? fminf(fall_weight_n(&water, look->her, HERO_RADIUS_M, HERO_HEIGHT_M) / FULL_LOAD_N, 1)
            : 0;
    const OrbitTripod *camera = &from->orbit->tripod; /* one that stands looks at other water */
    const Vec3 to = { camera->to.x, camera->to.y,
                      terrain_height(&sim->terrain, camera->to.x, camera->to.y) };
    look->has_fresh = look_land_level_near(&look->land, look->her, &look->fresh_m) ||
                      (camera->stands && look_land_level_near(&look->land, to, &look->fresh_m));
}

static void collect_her(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    if (!look->has_her) {
        mesh_clear(&look->hero);
        return;
    }
    const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword,
                             &sim->sit,  &sim->thrown, sim->hero_has_hat };
    look->sleeves.now_s = picture_time_s(from);
    BodyPose pose = body_pose_at(&sim->gait.body, from->alpha);
    const Vec3 over = { 0, 0, look_swim_in_pond_m(sim, look->her) };
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        pose.joint[i] = vec3_sub(pose.joint[i], over);
    }
    hero_hat_sway(&look->hat_sway, &pose, look->sleeves.now_s);
    look->sleeves.hat_turn = vec3_add(look->hat_sway.turn,
                                      archery_hat_turn(&sim->archery, &pose.axes[TURNS_WITH_HEAD]));
    const bool is_new = look->hero.vertex_count == 0;
    hero_mesh_add(&look->hero, &her, vec3_add(look->origin, over), from->alpha, &look->bones, &look->sleeves);
    const FormFrame hips = { vec3_sub(pose.joint[JOINT_PELVIS], look->origin),
                             pose.axes[TURNS_WITH_PELVIS],
                             { 0, 0, 0 } };
    const VertexRange moving = { look->bones.moving_first, look->bones.moving_end };
    if (look->flash.made != sim->flash.count) { /* she is not led there from where she was */
        look->shown.count = 0;
    }
    hero_shown_glide(&look->shown, &look->hero, moving, &hips, picture_time_s(from));
    /* the forms on her bones lie there from the first picture on */
    mesh_motion(&look->hero, is_new ? 0 : moving.first,
                is_new ? look->hero.vertex_count : moving.end, look->hero_motion);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        look_add_sphere(look, pose.joint[joint_of(JOINT_ANKLE, (Side)side)], 0.13f);
        look_add_sphere(look, pose.joint[joint_of(JOINT_KNEE, (Side)side)], 0.16f);
    }
    look_add_sphere(look, pose.joint[JOINT_PELVIS], 0.24f);
    collect_head(look, sim, &pose);
    look->eyes_open = her_eyes_open(sim, look->time_s);
}

/* her eyes and her hat */
static void collect_head(LookScene *look, const Sim *sim, const BodyPose *pose) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 eye = { HEAD_EYE_M.x, HEAD_EYE_M.y * side_sign(side), HEAD_EYE_M.z };
        look->eyes[side] =
            vec3_add(pose->joint[JOINT_HEAD], body_axes_vector(&pose->axes[TURNS_WITH_HEAD], eye));
    }
    look->hat = (Vec4){ 0 };
    if (sim->hero_has_hat) {
        const FormFrame skull = { pose->joint[JOINT_HEAD],
                                  pose->axes[TURNS_WITH_HEAD],
                                  { 0, 0, 0 } };
        const FormFrame hat =
            hero_hat_turned(hero_hat_frame(&skull, &sim->sit, look->back_s), look->sleeves.hat_turn);
        const Vec3 at = vec3_sub(form_frame_point(&hat, (Vec3){ 0, 0, HAT_APEX_M }), look->origin);
        look->hat = (Vec4){ at.x, at.y, at.z, HAT_RADIUS_M };
        look->hat_up = hat.axes.up;
    }
}

/* PERF: she, each man, the ground near her and the wind take 1.7 ms together, and no part reads or
 * writes what another writes: with two hands of the crew a third of that. */
static void collect_living(LookScene *look, const LookFrom *from) {
    const Bandits *bandits = &from->sim->bandits;
    place_her(look, from);
    Living living = { look, from,
                      folk_work_begin(&(FolkWork){ .mesh = &look->folk,
                                                   .motion = look->folk_motion,
                                                   .places = &look->folk_places,
                                                   .bandits = bandits,
                                                   .origin = look->origin,
                                                   .alpha = from->alpha }) };
    crew_share(look->crew, collect_part, &living, PARTS_BESIDES + folk_work_parts(&living.folk));
    folk_work_end(&living.folk);
    for (int32_t i = 0; i < bandits->count; i++) {
        const Skeleton *body = &bandits->all[i].body;
        look_add_sphere(look, skeleton_joint_at(body, JOINT_PELVIS, from->alpha), 0.24f);
    }
    collect_villagers(look, from);
}

static void collect_part(void *about, int32_t part) {
    Living *living = about;
    LookScene *look = living->look;
    const Sim *sim = living->from->sim;
    const int32_t man = part - PART_MEN, men = folk_work_parts(&living->folk);
    if (part == PART_HER) {
        collect_her(look, living->from);
    } else if (part == PART_TREES) { /* seen level a forest takes as long as she does */
        collect_trees(look, living->from);
    } else if (part == PART_GROUND) {
        look_grass_collect(&look->grass, &sim->grass, living->from->alpha);
        look_wet_collect(look, &sim->puddles, &sim->grass);
        look_wet_add_burnt(look, &sim->grass_fire, &sim->grass);
    } else if (man < men) {
        folk_work_do(&living->folk, man);
    } else if (man == men) {
        look_wind_collect(look, &sim->wind);
    } else {
        look_tiles_collect(look);
    }
}

/* PERF: whether somebody there or his shadow may be in the picture: each takes 0.1 ms to make */
static bool may_be_seen(const LookScene *look, Vec3 at) {
    const Vec4 seen = mat4_point(&look->to_screen, vec3_sub(at, look->origin));
    return fmaxf(fabsf(seen.x), fabsf(seen.y)) < seen.w + SHADOW_COMES_M / look->camera.half_view;
}

static void add_breath(LookScene *look, const Villager *v, float alpha) {
    const BodyPose pose = body_pose_at(&v->gait.body, alpha);
    const BodyAxes *head = &pose.axes[TURNS_WITH_HEAD];
    const Vec3 mouth = vec3_add(pose.joint[JOINT_HEAD], body_axes_vector(head, MOUTH_M));
    look->breaths[look->breath_count++] =
        (LookBreath){ vec3_sub(mouth, look->origin),
                      body_axes_vector(head, (Vec3){ 1, 0, 0 }), v->body.vel };
}

/* after the bandits in their mesh; the card takes the triangles anew when others are awake */
static void collect_villagers(LookScene *look, const LookFrom *from) {
    const Villagers *folk = &from->sim->villagers;
    const int32_t first = look->folk.vertex_count;
    uint32_t who = 0;
    look->breath_count = 0;
    for (int32_t i = 0; i < folk->count; i++) {
        const Villager *v = &folk->all[i];
        if (v->sleeps) {
            continue;
        }
        if (v->day.door > 0) {
            const VillageSpot *home = &from->sim->ways.spot[v->day.home];
            if (!look_screens_has_way_in(from->sim, home->of)) {
                villager_door_add(&look->folk, &from->sim->village.houses[home->of], v->day.door,
                                  look->origin);
            }
            who = who * 31 + 7;
        }
        const int32_t lives_in = from->sim->ways.spot[v->day.home].of;
        const bool shows =
            !villager_is_in(v) || look_screens_shows_room(look, from->sim, lives_in);
        if (shows && may_be_seen(look, entity_at(&v->body, from->alpha))) {
            villager_mesh_add(&look->folk, v, look->origin, from->alpha);
            look_add_sphere(look, entity_at(&v->body, from->alpha), 0.24f);
            add_breath(look, v, from->alpha);
            who = who * 31 + 8 * (uint32_t)(v->id + 1) + (uint32_t)v->tool + 1 +
                  (v->day.cape ? 1000 : 0);
        }
    }
    mesh_motion(&look->folk, first, look->folk.vertex_count, look->folk_motion);
    look->folk_places.made += who != look->folk_who;
    look->folk_who = who;
}

/* above 1: wide open and lit, while she uses her power */
static float her_eyes_open(const Sim *sim, float time_s) {
    const float open = sim->sit.sits ? sim->sit.eyes_open : eyes_open_at(time_s);
    const float lit = sim->duel.runs ? sim->duel.tale.eyes : flash_crouch(&sim->flash);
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
    set->hanging_count = 0;
    set->is_in_the_wild = false;
    memset(set->lamp, 0, sizeof set->lamp);
    set->pond = (Vec4){ 0, 0, 0, 0 };
    look->dressed_by = from->dress;
    if (from->dress) {
        from->dress(set);
        set->at.z = terrain_height(look->terrain, set->at.x, set->at.y);
    }
    look->lamps_of_set = set->lamp_count;
}

/* its lamps take the place of those of a set: a scene has one or the other */
static void collect_village(LookScene *look, const LookFrom *from) {
    const Village *village = &from->sim->village;
    village_look_collect(&look->village, village, look->terrain);
    look_screens_hide(&look->village, from->sim);
    look_roof_fire_collect(&look->village, from->sim);
    look_wood_collect(&look->village, &from->sim->wood, from->alpha);
    look_jars_collect(&look->village, from->sim, from->alpha);
    look_screens_collect(&look->village, from->sim, from->alpha);
    look_boat_collect(&look->village, from->sim, from->alpha);
    look_rope_bridge_collect(&look->village, &from->sim->bridge, look->terrain, from->alpha);
    look_bell_collect(&look->village, from->sim, from->alpha);
    if (village->is_there) {
        look->set.at = (Vec3){ 0, 0, 0 };
        look->set.lamp_count = look->village.lamp_count;
        for (int32_t i = 0; i < look->village.lamp_count; i++) {
            const Vec4 lamp = look->village.lamps[i];
            look->set.lamps[i] = (Vec4){ look->village.at.x + lamp.x, look->village.at.y + lamp.y,
                                         look->village.at.z + lamp.z, lamp.w };
            look->set.lamp[i] = (LookLamp){ .kind = look->village.is_on_post[i] ? LAMP_ON_POST
                                                                                : LAMP_PLAIN,
                                            .moved_m = look->village.lamps_moved_m[i] };
        }
        look->set.lamp_count = look_screens_lamps(look, from->sim, look->set.lamp_count);
    }
}

/* How much of the house's inside counts: all of it with her in there. A camera that stands in the
 * empty room sees the fire burn low. */
static float seen_within(const LookScene *look, const LookFrom *from) {
    const Dwelling *house = &from->sim->house;
    const bool eye_is_in = house->is_there && house_is_inside(house, look->camera.eye);
    return fmaxf(lerpf(house->prev_within, house->within, from->alpha), eye_is_in ? BURNS_LOW : 0);
}

static void collect_lamps(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    const float alpha = from->alpha;
    const int32_t of_wood = look_fires_collect(
        look, from, sim->village.is_there ? look->set.lamp_count : look->lamps_of_set);
    const int32_t fixed = look_grass_fire_collect(look, sim, of_wood);
    const int32_t with_shells = look_fireworks_lamps(look, sim, fixed);
    const int32_t with_arrows = look_archery_lamps(look, sim, with_shells, alpha);
    look_river_lanterns_collect(look, &sim->lanterns, with_arrows, alpha);
    const LampMoment moment = { .sky = sim_sky(sim),
                                .wind = &sim->wind,
                                .shock = &sim->shock,
                                .orders = &sim->lamp_orders,
                                .now_s = sim_time_s(sim) - (double)look->back_s,
                                .calendar_day = clock_calendar_day(sim_clock(sim)),
                                .time_s = look->time_s,
                                .seed = rng_stream_seed(sim_seed(sim), RNG_STREAM_LAMPS),
                                .dusk = look->light.lamps,
                                .origin = look->origin,
                                .her = look->her,
                                .door_open_m = lerpf(sim->house.prev_open_m, sim->house.open_m,
                                                     from->alpha),
                                .within = seen_within(look, from) };
    look_lamps_collect(&look->lamps, &look->set, &moment);
    look_river_lanterns_glow(look, &sim->lanterns, with_arrows, alpha);
    look->lamps.haze = look_lamp_haze(atmosphere_relative_humidity(sim_atmosphere(sim)));
    const Vec3 her = vec3_sub(look->her, look->origin);
    if (!look->is_filmed) {
        lamp_eye_look(&look->lamp_eye, look_lamps_on(&look->lamps, her), look->time_s);
    }
}

static void collect_bamboo(LookScene *look, const LookFrom *from) {
    const BambooSight sight = { .camera = look->camera,
                                .across = look->camera.half_view * look->aspect,
                                .over = look->camera.half_view,
                                .origin = look->origin,
                                .her = look->about,
                                .to_light = look->light.to_light,
                                .shadow_near_m = LOOK_SHADOW_NEAR_M,
                                .snow = from->sim->bamboo_snow.load,
                                .back_s = (1 - from->alpha) * SIM_DT_S };
    look_bamboo_collect(&look->bamboo, &from->sim->bamboo, &sight);
}

static void collect_trees(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    look_trees_collect(&look->trees, &(TreesSeen){
                                         .trees = &sim->trees,
                                         .wood = &sim->wood,
                                         .terrain = &sim->terrain,
                                         .camera = &look->camera,
                                         .origin = look->origin,
                                         .about = from->orbit->follow,
                                         .to_light = look->light.to_light,
                                         .wind = &sim->wind,
                                         .aspect = look->aspect,
                                         .alpha = from->alpha,
                                         .time_s = look->time_s,
                                         .far_quality = look->quality.of[QUALITY_FAR],
                                         .canal = look_canal(look),
                                         .day_of_year = sim->clock.day_of_year,
                                         .on_trees = &sim->snow_trees,
                                         .snow = &sim->snow,
                                     });
    look_reeds_collect(&look->reeds,
                       &(ReedsSeen){ &look->land, &look->camera, &sim->boat, look->origin, from->orbit->follow,
                                     look->aspect, sim->clock.day_of_year });
}
