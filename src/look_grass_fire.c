#include "look_grass_fire.h"

#include "hash.h"
#include "look_scene.h"
#include "sim.h"

#define RESTS_STEPS 60      /* the longest life of a flame */
#define STEAMS_STEPS 120    /* and so much longer it steams in the rain */
#define SPOTS_IN_USE 230.0f /* of a large fire: the rest are for its last flames */
#define ASIDE_M 0.22f       /* of the middle of a cell, or the flames would stand in rows */
#define WIDE_PER_FUEL 0.75f /* by eye: grass a metre high burns with flames of some 1.9 m */
#define LEAST_WIDE_M 0.03f

/* the lamps */
#define LAMP_UP_M 0.55f
#define LAMP_GAIN 1.6f /* times the root of the cells in full flames that it stands for */
#define LAMP_MOST 4.5f
#define LAMP_GLIDES_PER_S 5.0f
#define LAMPS_BEGIN_M 0.4f /* apart: so each of them takes another side of the fire */

static void free_spots(LookGrassFire *look, const GrassFire *fire, int32_t new_steps);
static void give_spots(LookGrassFire *look, const GrassFire *fire);
static void place_spots(LookScene *scene, const GrassFire *fire);
static void begin_lamps(LookGrassFire *look, Vec2 middle_m);
static void move_lamps(LookGrassFire *look, const GrassFire *fire, float dt_s);
static int32_t nearest_lamp(const LookGrassFire *look, Vec2 at_m, float *out_far_m);

int32_t look_grass_fire_collect(LookScene *scene, const Sim *sim, int32_t lamps) {
    LookGrassFire *look = &scene->grass_fire;
    const GrassFire *fire = &sim->grass_fire;
    const int32_t new_steps = scene->fires.new_steps;
    if (fire->burning == 0 && look->spot_count == 0) {
        look->is_lit = false;
        return lamps;
    }
    free_spots(look, fire, new_steps);
    give_spots(look, fire);
    place_spots(scene, fire);
    if (!look->is_lit) {
        begin_lamps(look, fire->middle_m);
    }
    move_lamps(look, fire, fminf((float)new_steps * SIM_DT_S, 0.1f));
    const LookSet *from = &scene->set;
    for (int32_t i = 0; i < GRASS_FIRE_LAMPS && lamps < LOOK_LAMPS; i++) {
        const GrassFireLamp *lamp = &look->lamp[i];
        const float up_m = terrain_height(&sim->terrain, lamp->at_m.x, lamp->at_m.y) + LAMP_UP_M;
        scene->set.lamp[lamps] = (LookLamp){ .kind = LAMP_FIRE };
        scene->set.lamps[lamps++] = (Vec4){ lamp->at_m.x - from->at.x, lamp->at_m.y - from->at.y,
                                            up_m - from->at.z, lamp->strong };
    }
    return lamps;
}

static bool is_same(GroundCell a, GroundCell b) {
    return a.ix == b.ix && a.iy == b.iy;
}

static void free_spots(LookGrassFire *look, const GrassFire *fire, int32_t new_steps) {
    const int32_t rests = RESTS_STEPS + (int32_t)(STEAMS_STEPS * fire->hisses);
    int32_t last = 0;
    for (int32_t i = 0; i < look->spot_count; i++) {
        GrassSpot *spot = &look->spot[i];
        const GrassFireCell *cell = grass_fire_at(fire, spot->cell);
        spot->rests_steps = cell && cell->burns_s > 0 ? 0 : spot->rests_steps + new_steps;
        if (spot->is_used && spot->rests_steps > rests) {
            spot->is_used = false;
            uint16_t *of = &look->spot_of[grass_fire_index(spot->cell)];
            *of = *of == i + 1 ? 0 : *of;
        }
        last = spot->is_used ? i + 1 : last;
    }
    look->spot_count = last;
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
            while (next < GRASS_SPOTS && look->spot[next].is_used) {
                next++;
            }
            if (next == GRASS_SPOTS) {
                return;
            }
            look->spot[next] = (GrassSpot){ .cell = cell, .is_used = true };
            look->spot_of[index] = (uint16_t)(next + 1);
            look->spot_count = next + 1 > look->spot_count ? next + 1 : look->spot_count;
        }
    }
}

static void place_spots(LookScene *scene, const GrassFire *fire) {
    LookGrassFire *look = &scene->grass_fire;
    look->steams = fire->hisses;
    for (int32_t i = 0; i < look->spot_count; i++) {
        const GroundCell at = look->spot[i].cell;
        const GrassFireCell *cell = grass_fire_at(fire, at);
        const Vec2 aside = { 2 * ASIDE_M * (hash_unit(at.ix, at.iy, 2) - 0.5f),
                             2 * ASIDE_M * (hash_unit(at.ix, at.iy, 3) - 0.5f) };
        const Vec2 on = vec2_add(grass_fire_centre(at), aside);
        look->spot_burns[i] = look->spot[i].is_used && cell ? cell->flames : 0;
        look->spot_at[i] = (Vec4){ on.x - scene->origin.x, on.y - scene->origin.y,
                                   terrain_height(scene->terrain, on.x, on.y) - scene->origin.z,
                                   LEAST_WIDE_M + WIDE_PER_FUEL * (cell ? cell->fuel_m : 0) };
    }
}

static void begin_lamps(LookGrassFire *look, Vec2 middle_m) {
    for (int32_t i = 0; i < GRASS_FIRE_LAMPS; i++) {
        const Vec2 off = vec2_rot((Vec2){ LAMPS_BEGIN_M, 0 }, TAU_F * (float)i / GRASS_FIRE_LAMPS);
        look->lamp[i] = (GrassFireLamp){ vec2_add(middle_m, off), 0 };
    }
    look->is_lit = true;
}

/* Each lamp goes to the middle of the flames that are nearer to it than to the others: so they
 * spread along the front by themselves. One that has none left goes, dark, to the flames that are
 * farthest from any lamp. */
static void move_lamps(LookGrassFire *look, const GrassFire *fire, float dt_s) {
    Vec2 sum_m[GRASS_FIRE_LAMPS] = { { 0, 0 } }, loneliest_m = fire->middle_m;
    float flames[GRASS_FIRE_LAMPS] = { 0 }, farthest_m = 0;
    for (int32_t iy = fire->rect.iy0; iy < fire->rect.iy1 && fire->burning > 0; iy++) {
        for (int32_t ix = fire->rect.ix0; ix < fire->rect.ix1; ix++) {
            const GroundCell cell = { ix, iy };
            const float high = fire->cells[grass_fire_index(cell)].flames;
            if (high <= 0) {
                continue;
            }
            const float shines = high * high; /* the tall front, not the low flames behind it */
            const Vec2 at = grass_fire_centre(cell);
            float far_m;
            const int32_t lamp = nearest_lamp(look, at, &far_m);
            sum_m[lamp] = vec2_add(sum_m[lamp], vec2_scale(at, shines));
            flames[lamp] += shines;
            if (far_m > farthest_m) {
                farthest_m = far_m;
                loneliest_m = at;
            }
        }
    }
    const float glides = fminf(LAMP_GLIDES_PER_S * dt_s, 1);
    for (int32_t i = 0; i < GRASS_FIRE_LAMPS; i++) {
        GrassFireLamp *lamp = &look->lamp[i];
        const float strong = fminf(LAMP_GAIN * sqrtf(flames[i]), LAMP_MOST);
        lamp->strong += (strong - lamp->strong) * glides;
        if (flames[i] > 0) {
            const Vec2 to = vec2_scale(sum_m[i], 1 / flames[i]);
            lamp->at_m = vec2_lerp(lamp->at_m, to, glides);
        } else if (lamp->strong < 0.05f) {
            lamp->at_m = loneliest_m;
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
