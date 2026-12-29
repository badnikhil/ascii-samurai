#include "look_grass_fire.h"

#include "hash.h"
#include "noise.h"
#include "look_flames.h"
#include "look_scene.h"
#include "sim.h"

#define RESTS_STEPS 60      /* the longest life of a flame */
#define STEAMS_STEPS 120    /* and so much longer it steams in the rain */
#define OUT_BELOW 0.05f /* flames so low are none */
#define SPOTS_IN_USE 230.0f /* of a large fire: the rest are for its last flames */
#define CELL_WIDE_M 0.26f    /* flames stand all over a cell */
#define ASIDE_M 0.22f       /* of the middle of a cell, or the flames would stand in rows */

/* the oil of a lantern that bursts */
#define SPLASH_SPARKS 420
#define SPLASH_MPS 6.5f
#define ROOF_SPARKS 700
#define ROOF_SPARKS_MPS 8.0f

/* the lamps */
#define LAMP_UP 0.35f /* of its flames */
#define LAMP_LEAST_UP_M 0.3f
#define LAMP_GAIN 1.0f /* times the root of the metres of flame that it stands for */
#define LAMP_MOST 4.5f
#define HOUSE_GAIN 1.4f /* the same for a house, and there is no most */
#define LAMP_FULL_M 0.4f /* lower flames, and embers, give less light, however many there are */
#define EMBERS_SHINE_M 0.015f /* as flames so high */
#define LAMP_GLIDES_PER_S 5.0f
#define LAMP_WAITS_S 0.35f /* the flames that it is the light of have to rise first */
#define LAMP_LEAPS 0.45f   /* its light goes so far up and down, */
#define LAMP_LEAPS_HZ 5.0f
#define LAMPS_BEGIN_M 0.4f /* apart: so each of them takes another side of the fire */

typedef struct {
    LookFlame all[LOOK_FLAMES_MAX];
    int32_t count;
} OnThings;

static const LookFlame *flame_of(const OnThings *things, uint32_t who);
static void free_spots(LookGrassFire *look, const GrassFire *fire, const OnThings *things,
                       int32_t new_steps);
static void give_spots_to_things(LookGrassFire *look, const OnThings *things);
static int32_t next_free(const LookGrassFire *look, int32_t from);
static void take_spot(LookGrassFire *look, int32_t place, GrassSpot spot);
static void give_spots(LookGrassFire *look, const GrassFire *fire);
static void place_spots(LookScene *scene, const Sim *sim, const OnThings *things);
static void burst_lanterns(LookScene *scene, const Wood *wood);
static void burst_roofs(LookScene *scene, const Sim *sim);
static void begin_lamps(LookGrassFire *look, Vec2 middle_m);
static void move_lamps(LookGrassFire *look, const Sim *sim, const OnThings *things, float dt_s);
static int32_t nearest_lamp(const LookGrassFire *look, Vec2 at_m, float *out_far_m);

int32_t look_grass_fire_collect(LookScene *scene, const Sim *sim, int32_t lamps) {
    LookGrassFire *look = &scene->grass_fire;
    const GrassFire *fire = &sim->grass_fire;
    const int32_t new_steps = scene->fires.new_steps;
    burst_lanterns(scene, &sim->wood);
    burst_roofs(scene, sim);
    OnThings things;
    things.count = look_flames_gather(scene, sim, things.all);
    if (!fire->is_alive && look->spot_count == 0 && things.count == 0) {
        look->is_lit = false;
        return lamps;
    }
    free_spots(look, fire, &things, new_steps);
    give_spots_to_things(look, &things);
    give_spots(look, fire);
    place_spots(scene, sim, &things);
    if (!look->is_lit) {
        begin_lamps(look, fire->middle_m);
    }
    move_lamps(look, sim, &things, fminf((float)new_steps * SIM_DT_S, 0.1f));
    const LookSet *from = &scene->set;
    for (int32_t i = 0; i < GRASS_FIRE_LAMPS && lamps < LOOK_LAMPS; i++) {
        const GrassFireLamp *lamp = &look->lamp[i];
        const float leaps = 2 * noise2(scene->time_s * LAMP_LEAPS_HZ, 0.5f, (uint32_t)i) - 1;
        const float up_m = terrain_height(&sim->terrain, lamp->at_m.x, lamp->at_m.y) +
                           lamp->foot_m + fmaxf(LAMP_UP * lamp->flames_m, LAMP_LEAST_UP_M);
        scene->set.lamp[lamps] = (LookLamp){ .kind = LAMP_FIRE };
        scene->set.lamps[lamps++] = (Vec4){ lamp->at_m.x - from->at.x, lamp->at_m.y - from->at.y,
                                            up_m - from->at.z,
                                            lamp->strong * (1 + LAMP_LEAPS * leaps) };
    }
    return lamps;
}

static bool is_same(GroundCell a, GroundCell b) {
    return a.ix == b.ix && a.iy == b.iy;
}

/* NULL: it is out */
static const LookFlame *flame_of(const OnThings *things, uint32_t who) {
    const LookFlame *found = NULL;
    for (int32_t i = 0; i < things->count && !found; i++) {
        found = things->all[i].who == who ? &things->all[i] : NULL;
    }
    return found;
}

static void free_spots(LookGrassFire *look, const GrassFire *fire, const OnThings *things,
                       int32_t new_steps) {
    const int32_t rests = RESTS_STEPS + (int32_t)(STEAMS_STEPS * fire->hisses);
    int32_t last = 0;
    for (int32_t i = 0; i < look->spot_count; i++) {
        GrassSpot *spot = &look->spot[i];
        const GrassFireCell *cell = grass_fire_at(fire, spot->cell);
        const bool burns = spot->who > 0 ? flame_of(things, spot->who) != NULL
                                         : cell && cell->burns_s > 0;
        spot->rests_steps = burns ? 0 : spot->rests_steps + new_steps;
        if (spot->is_used && spot->rests_steps > rests) {
            spot->is_used = false;
            if (spot->who > 0) {
                continue;
            }
            uint16_t *of = &look->spot_of[grass_fire_index(spot->cell)];
            *of = *of == i + 1 ? 0 : *of;
        }
        last = spot->is_used ? i + 1 : last;
    }
    look->spot_count = last;
}

/* GRASS_SPOTS: there is none */
static int32_t next_free(const LookGrassFire *look, int32_t from) {
    while (from < GRASS_SPOTS && look->spot[from].is_used) {
        from++;
    }
    return from;
}

static void take_spot(LookGrassFire *look, int32_t place, GrassSpot spot) {
    look->spot[place] = spot;
    look->spot[place].is_used = true;
    look->spot_count = place + 1 > look->spot_count ? place + 1 : look->spot_count;
}

static void give_spots_to_things(LookGrassFire *look, const OnThings *things) {
    for (int32_t i = 0; i < things->count; i++) {
        bool has_one = false;
        for (int32_t k = 0; k < look->spot_count && !has_one; k++) {
            has_one = look->spot[k].is_used && look->spot[k].who == things->all[i].who;
        }
        const int32_t place = has_one ? GRASS_SPOTS : next_free(look, 0);
        if (place < GRASS_SPOTS) {
            take_spot(look, place, (GrassSpot){ .who = things->all[i].who });
        }
    }
}

static void give_spots(LookGrassFire *look, const GrassFire *fire) {
    const float share = SPOTS_IN_USE / fmaxf((float)fire->burning, 1);
    int32_t next = 0;
    for (int32_t iy = fire->rect.iy0; iy < fire->rect.iy1 && fire->burning > 0; iy++) {
        for (int32_t ix = fire->rect.ix0; ix < fire->rect.ix1; ix++) {
            const GroundCell cell = { ix, iy };
            const int32_t index = grass_fire_index(cell);
            const int32_t has = look->spot_of[index];
            if (fire->cells[index].burns_s <= 0 || hash_unit(ix, iy, 1) > share ||
                (has > 0 && is_same(look->spot[has - 1].cell, cell))) {
                continue;
            }
            next = next_free(look, next);
            if (next == GRASS_SPOTS) {
                return;
            }
            take_spot(look, next, (GrassSpot){ .cell = cell });
            look->spot_of[index] = (uint16_t)(next + 1);
        }
    }
}

static float flames_or_embers(const GrassFireCell *cell, Vec2 wind_mps) {
    return cell->flames > OUT_BELOW ? grass_fire_flame_m(cell, wind_mps) / cell->flames
                                    : -cell->glows;
}

static void place_spots(LookScene *scene, const Sim *sim, const OnThings *things) {
    const GrassFire *fire = &sim->grass_fire;
    LookGrassFire *look = &scene->grass_fire;
    look->steams = fire->hisses;
    for (int32_t i = 0; i < look->spot_count; i++) {
        const GroundCell at = look->spot[i].cell;
        if (look->spot[i].who > 0) {
            const LookFlame *flame = flame_of(things, look->spot[i].who);
            look->steams = flame && flame->long_m < 0 ? 1 : look->steams;
            look->spot_is[i].x = flame ? flame->burns : 0;
            if (flame) { /* else its last flames end where they stood */
                const Vec3 foot = vec3_sub(flame->foot_m, scene->origin);
                look->spot_at[i] = (Vec4){ foot.x, foot.y, foot.z, flame->long_m };
                look->spot_is[i].y = flame->wide_m;
            } else if (fire->hisses > 0) { /* and what the rain put out steams for a while */
                const float cools = (float)look->spot[i].rests_steps / (RESTS_STEPS + STEAMS_STEPS);
                look->spot_at[i].w = -fmaxf(1 - cools, 0);
            }
            continue;
        }
        const GrassFireCell *cell = grass_fire_at(fire, at);
        const Vec2 aside = { 2 * ASIDE_M * (hash_unit(at.ix, at.iy, 2) - 0.5f),
                             2 * ASIDE_M * (hash_unit(at.ix, at.iy, 3) - 0.5f) };
        const Vec2 on = vec2_add(grass_fire_centre(at), aside);
        look->spot_is[i] =
            (Vec2){ look->spot[i].is_used && cell ? cell->flames : 0, CELL_WIDE_M };
        look->spot_at[i] = (Vec4){ on.x - scene->origin.x, on.y - scene->origin.y,
                                   terrain_height(scene->terrain, on.x, on.y) - scene->origin.z,
                                   cell ? flames_or_embers(cell, sim->wind.mean_mps) : 0 };
    }
}

/* sparks of burning oil and paper, as it hits the ground */
static void burst_lanterns(LookScene *scene, const Wood *wood) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        const WoodPiece *piece = &wood->pieces[i];
        if (!piece->has_flame || piece->torn_steps == 0 || piece->torn_steps > scene->fires.new_steps) {
            continue;
        }
        const Vec3 at = vec3_sub(vec3_add(wood->origin, piece->at), scene->origin);
        look_fires_burst(&scene->fires, (LookBurst){ .at = at,
                                                     .mps = { 0, 0, SPLASH_MPS },
                                                     .count = SPLASH_SPARKS });
    }
}

/* a timber breaks and falls in with its straw */
static void burst_roofs(LookScene *scene, const Sim *sim) {
    const RoofFires *fires = &sim->roof_fires;
    for (uint32_t i = 0; i < ROOF_FALLS && i < fires->fell; i++) {
        const RoofFall *fall = &fires->falls[i];
        if ((int32_t)(fires->steps - fall->step) >= scene->fires.new_steps) {
            continue;
        }
        const RoofFire *roof = &fires->all[fall->house];
        const RoofTimber *timber = &roof->timbers[fall->timber];
        const Vec3 on = vec3_lerp(timber->low, timber->high, 0.5f);
        const Vec2 at = plot_to_world(&roof->house.walls, (Vec2){ on.x, on.y });
        look_fires_burst(&scene->fires,
                         (LookBurst){ .at = vec3_sub((Vec3){ at.x, at.y, on.z }, scene->origin),
                                      .mps = { 0, 0, ROOF_SPARKS_MPS },
                                      .count = ROOF_SPARKS });
    }
}

static void begin_lamps(LookGrassFire *look, Vec2 middle_m) {
    for (int32_t i = 0; i < GRASS_FIRE_LAMPS; i++) {
        const Vec2 off = vec2_rot((Vec2){ LAMPS_BEGIN_M, 0 }, TAU_F * (float)i / GRASS_FIRE_LAMPS);
        look->lamp[i] = (GrassFireLamp){ .at_m = vec2_add(middle_m, off) };
    }
    look->is_lit = true;
}

typedef struct { /* the flames nearest to each lamp */
    Vec2 sum_m[GRASS_FIRE_LAMPS];
    float flames_m[GRASS_FIRE_LAMPS], highest_m[GRASS_FIRE_LAMPS], feet_m[GRASS_FIRE_LAMPS];
    float of_house_m[GRASS_FIRE_LAMPS]; /* of flames_m */
    float farthest_m; /* from any lamp */
    Vec2 loneliest_m;
} Shares;

/* foot_m: over the ground; returns the lamp */
static int32_t add_to_nearest(const LookGrassFire *look, Shares *to, Vec2 at, float shines_m,
                           float foot_m) {
    float far_m;
    const int32_t lamp = nearest_lamp(look, at, &far_m);
    to->sum_m[lamp] = vec2_add(to->sum_m[lamp], vec2_scale(at, shines_m));
    to->feet_m[lamp] += foot_m * shines_m;
    to->flames_m[lamp] += shines_m;
    to->highest_m[lamp] = fmaxf(to->highest_m[lamp], shines_m);
    if (far_m > to->farthest_m) {
        to->farthest_m = far_m;
        to->loneliest_m = at;
    }
    return lamp;
}

/* Each lamp goes to the middle of the flames that are nearer to it than to the others: so they
 * spread along the front by themselves. One that has none left goes, dark, to the flames that are
 * farthest from any lamp. */
static void move_lamps(LookGrassFire *look, const Sim *sim, const OnThings *things, float dt_s) {
    const GrassFire *fire = &sim->grass_fire;
    Shares shares = { .loneliest_m = fire->middle_m };
    for (int32_t iy = fire->rect.iy0; iy < fire->rect.iy1 && fire->is_alive; iy++) {
        for (int32_t ix = fire->rect.ix0; ix < fire->rect.ix1; ix++) {
            const GroundCell cell = { ix, iy };
            const GrassFireCell *burns = &fire->cells[grass_fire_index(cell)];
            const float shines =
                grass_fire_flame_m(burns, sim->wind.mean_mps) + EMBERS_SHINE_M * burns->glows;
            if (shines > 0) {
                (void)add_to_nearest(look, &shares, grass_fire_centre(cell), shines, 0);
            }
        }
    }
    for (int32_t i = 0; i < things->count; i++) {
        const LookFlame *flame = &things->all[i];
        const Vec2 at = { flame->foot_m.x, flame->foot_m.y };
        const float foot_m = flame->foot_m.z - terrain_height(&sim->terrain, at.x, at.y);
        const float shines_m = flame->long_m * flame->burns;
        const int32_t lamp = add_to_nearest(look, &shares, at, shines_m, foot_m);
        shares.of_house_m[lamp] += flame->of_house ? shines_m : 0;
    }
    const float glides = fminf(LAMP_GLIDES_PER_S * dt_s, 1);
    for (int32_t i = 0; i < GRASS_FIRE_LAMPS; i++) {
        GrassFireLamp *lamp = &look->lamp[i];
        const float flames_m = shares.flames_m[i];
        const float tall = fminf(shares.highest_m[i] / LAMP_FULL_M, 1);
        const float low_m = flames_m - shares.of_house_m[i];
        const float strong = (fminf(LAMP_GAIN * sqrtf(low_m), LAMP_MOST) +
                              HOUSE_GAIN * sqrtf(shares.of_house_m[i])) * tall;
        const bool grows = strong > lamp->strong;
        lamp->strong += (strong - lamp->strong) * (grows ? fminf(dt_s / LAMP_WAITS_S, 1) : glides);
        lamp->flames_m += (shares.highest_m[i] - lamp->flames_m) * glides;
        if (flames_m > 0) {
            const Vec2 to = vec2_scale(shares.sum_m[i], 1 / flames_m);
            lamp->at_m = vec2_lerp(lamp->at_m, to, glides);
            lamp->foot_m += (shares.feet_m[i] / flames_m - lamp->foot_m) * glides;
        } else if (lamp->strong < 0.05f) {
            lamp->at_m = shares.loneliest_m;
        }
    }
}

static int32_t nearest_lamp(const LookGrassFire *look, Vec2 at_m, float *out_far_m) {
    int32_t nearest = 0;
    *out_far_m = INFINITY;
    for (int32_t i = 0; i < GRASS_FIRE_LAMPS; i++) {
        const float far_m = vec2_len(vec2_sub(at_m, look->lamp[i].at_m));
        if (far_m < *out_far_m) {
            *out_far_m = far_m;
            nearest = i;
        }
    }
    return nearest;
}
