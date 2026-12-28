#include "look_lamps.h"

#include <math.h>
#include <string.h>

#include "clock.h"
#include "hash.h"
#include "hero_shape.h"
#include "noise.h"
#include "physics_constants.h"
#include "set_build.h"

/* the hours of a house, by hash of its number and the day */
#define MIST_GONE_C 2.5f    /* so far from its dew point the air is clear */
#define SUN_DRIES_C 5.0f    /* a sun overhead counts for so much; by eye: clear 2 h after dawn */
#define MIST_CALM_MPS 2.5f
#define MIST_BLOWN_MPS 5.0f
#define LIT_SUN_Z_FIRST 0.09f /* the sun stands 5 degrees high: the first house lights up */
#define LIT_SUN_Z_LAST -0.06f /* 3.5 below the horizon: the last one */
#define OUT_FIRST_H 23.25     /* and so late the first goes to bed */
#define OUT_LAST_H 25.5
#define ROOM_APART_H 0.12    /* the rooms of a house one after the other */
#define KINDLE_SUN_Z 0.0025f /* about a minute of a sinking sun, a second of play */
#define BLOWN_OUT_H 0.004    /* 14 s of the day, a quarter of a second of play */

/* A flame that breathes: gradient noise of three speeds, all below the 12 Hz that LIGHT-03 allows.
 * By eye: at most 3 % from one frame to the next, or it looks like a bad lamp. */
#define FLICKER_SLOW_HZ 0.9f
#define FLICKER_HZ 2.7f
#define FLICKER_FAST_HZ 6.1f
#define FLICKER_SLOW 0.24f /* times the noise's 0.5 to each side */
#define FLICKER 0.16f
#define FLICKER_FAST 0.07f
#define DIP_HZ 0.45f
#define DIP_FROM 0.76f /* of the noise: a dip every half minute or so */
#define DIP 0.9f

#define YARD_ROUGHNESS_M 0.10f
#define UNDER_EAVES 0.75f /* of the wind that blows in the yard; by eye */
#define SWINGS_AFTER 60 /* steps: who was not looked at for longer begins again, held by the wind */

/* A door slides as something swings that hangs from a hook so high: its foot and its head go
 * equally far, to a tenth of a millimetre. */
#define SLIDES_FROM_M 1e4f
/* The fire leaps about: what it lights has shadows that move. By eye. */
#define FIRE_LEAPS_M 0.075f
#define FIRE_LEAPS_HZ 2.3f
#define FIRE_BY_DAY 0.45f
#define FIRE_SHOWS_M 0.25f /* the door is so far open when all of its light comes out */
#define FIRE_FLICKERS 2.2f /* times what an oil lamp does */

/* a lantern that falls: its flame is shaken; by eye, and no faster than LIGHT-03 allows */
#define SHAKEN_FASTER 1.8f
#define SHAKEN_FLICKERS 2.5f

#define DOOR_LAMP_IN_M 2.2f /* so far behind the paper stands the lamp in the room */
#define DOOR_LAMP_UP 0.70f  /* of the paper's height */
#define DOOR_CLEAR_M 0.05f  /* the paper and its frame do not shade themselves */
#define DRY_AIR 0.30f       /* relative humidity: at the first a lamp has no halo yet, */
#define DAMP_AIR 0.95f      /* at the second it hangs in mist */
#define HAZE_WHEN_DRY 0.04f
#define HALO_FADE_M 0.8f    /* and its halo: shorter, or four in a tight row would all be dim */
#define OUT_IS_FAR_M 100.0f /* a lamp that is out stands behind all that burn, */
#define GOES_BACK_AT 0.01f   /* and goes there when so little of its light is left */
#define LAMPLIGHT_HALF 0.5f /* so much of it, near one lamp, is half of the brightest place */
/* Close to a lamp the ground is as bright as it gets long before the flame is whole (lamp_seen in
 * lamps.glsl): so many times over, by eye. */
#define LIGHT_IN_PLENTY 4.0f
#define ROOM_COUNTS 0.25f   /* of its distance */
#define FADE_M 1.5f         /* a lamp loses its shadow, or its light, over so much distance */

typedef struct {
    int32_t lamp;
    float far_m;
} Near;

static LookLamp *last_lamp(LookSet *set);
static float hour_draw(uint8_t house, int32_t night, uint32_t seed);
static Vec4 state_of(const LookLamps *lamps, const LookSet *set, int32_t i,
                     const LampMoment *moment);
static void swing_on(LookLamps *lamps, const LookSet *set, const LampMoment *moment);
static Vec2 air_at(const LookSet *set, int32_t i, const LampMoment *moment);
static Vec2 lean_of(const LookLamps *lamps, int32_t i, const LampMoment *moment);
static Vec3 fire_leaps(float time_s, uint32_t seed);
static int32_t nearest(const LookLamps *lamps, const LookSet *set, const LampMoment *moment,
                       Near out_near[LAMPS_SHINING + 1]);
static void keep_places(LampLight *lights, int32_t places, const Near *near, int32_t count);
static float fade(const Near *near, int32_t count, int32_t places, int32_t lamp, float over_m);
static void shine(LampLight *light, const LookLamps *lamps, const LookSet *set,
                  const LampMoment *moment);
static float light_for(float lit);
static void look_through_door(LampLight *light, const LookLamp *lamp, Vec3 set_at);

LampMark look_lamps_mark(const LookSet *set) {
    return (LampMark){ set->mesh.vertex_count, set->mesh.letter_count };
}

void look_lamps_own(LookSet *set, LampMark since, uint8_t house) {
    const uint8_t number = (uint8_t)set->lamp_count;
    last_lamp(set)->house = house;
    for (int32_t i = since.vertices; i < set->mesh.vertex_count; i++) {
        set->mesh.vertices[i].part = number;
    }
    for (int32_t i = since.letters; i < set->mesh.letter_count; i++) {
        set->mesh.letters[i].lamp = number;
    }
}

void look_lamps_is_flame(LookSet *set) {
    last_lamp(set)->kind = LAMP_FLAME;
}

void look_lamps_is_in_room(LookSet *set) {
    last_lamp(set)->kind = LAMP_IN_ROOM;
}

void look_lamps_is_hearth(LookSet *set) {
    last_lamp(set)->kind = LAMP_HEARTH;
}

void look_lamps_slides(LookSet *set, LampMark since) {
    set_lamp(set, (Vec3){ 0, 0, 0 }, 0);
    last_lamp(set)->kind = LAMP_SLIDES;
    look_lamps_own(set, since, 0);
}

void look_lamps_hangs(LookSet *set, float cord_m) {
    LookLamp *lamp = last_lamp(set);
    lamp->kind = LAMP_HANGS;
    lamp->cord_m = cord_m;
}

void look_lamps_behind(LookSet *set, const LampDoor *door) {
    LookLamp *lamp = last_lamp(set);
    lamp->kind = LAMP_DOOR;
    lamp->left_up = door->left_up;
    lamp->right_up = door->right_up;
    lamp->left_low = door->left_low;
    lamp->squares = door->squares;
}

static LookLamp *last_lamp(LookSet *set) {
    return &set->lamp[set->lamp_count > 0 ? set->lamp_count - 1 : 0];
}

float look_lamp_lit(double calendar_day, float sun_z, uint8_t house, int32_t lamp, uint32_t seed) {
    /* a night runs from noon to noon */
    const double since_noon = calendar_day - 0.5;
    const int32_t night = (int32_t)floor(since_noon);
    const double hour = 12 + 24 * (since_noon - floor(since_noon));
    const float own = hour_draw(house, night, seed);
    const float late = hour_draw(house, night, hash_u32(seed));
    const double room = ROOM_APART_H * (double)hash_unit(lamp, night, seed);
    const double out_h = OUT_FIRST_H + (OUT_LAST_H - OUT_FIRST_H) * (double)late + room;
    const float from_z = lerpf(LIT_SUN_Z_FIRST, LIT_SUN_Z_LAST, own) - 0.02f * (float)room;
    const float kindled = clampf((from_z - sun_z) / KINDLE_SUN_Z, 0, 1);
    return kindled * clampf((float)((out_h - hour) / BLOWN_OUT_H), 0, 1);
}

static float hour_draw(uint8_t house, int32_t night, uint32_t seed) {
    return hash_unit(house + 1000, night, seed);
}

float look_lamp_flicker(float time_s, uint32_t seed) {
    const float row = 0.37f; /* the noise is 0.5 on whole rows */
    const float slow = noise2(time_s * FLICKER_SLOW_HZ, row, seed) - 0.5f;
    const float quick = noise2(time_s * FLICKER_HZ, row, seed + 1) - 0.5f;
    const float fast = noise2(time_s * FLICKER_FAST_HZ, row, seed + 2) - 0.5f;
    const float dip = fmaxf(noise2(time_s * DIP_HZ, row, seed + 3) - DIP_FROM, 0);
    return 1 + FLICKER_SLOW * slow + FLICKER * quick + FLICKER_FAST * fast - DIP * dip;
}

/* where the brightest of its flames is */
static Vec3 fire_leaps(float time_s, uint32_t seed) {
    const float t = time_s * FIRE_LEAPS_HZ;
    return (Vec3){ 2 * FIRE_LEAPS_M * (noise2(t, 0.37f, seed + 4) - 0.5f),
                   2 * FIRE_LEAPS_M * (noise2(t, 0.37f, seed + 5) - 0.5f),
                   2 * FIRE_LEAPS_M * (noise2(t, 0.37f, seed + 6) - 0.5f) };
}

float look_mist_in(const Atmosphere *air, float sun_z) {
    const float dry_c = air->temp_c - air->dew_point_c +
                        SUN_DRIES_C * fmaxf(sun_z, 0) * (1 - air->cloud_cover);
    const float calm = 1 - smoothf(MIST_CALM_MPS, MIST_BLOWN_MPS, vec2_len(air->wind_mean_mps));
    return calm * (1 - smoothf(0, MIST_GONE_C, dry_c));
}

float look_lamp_haze(float relative_humidity) {
    const float damp = clampf((relative_humidity - DRY_AIR) / (DAMP_AIR - DRY_AIR), 0, 1);
    return HAZE_WHEN_DRY + (1 - HAZE_WHEN_DRY) * sqrtf(damp); /* a common evening shows it */
}

float look_lamps_on(const LookLamps *lamps, Vec3 at) {
    float sum = 0;
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        const LampLight *light = &lamps->lights[i];
        if (light->lamp < 0) {
            continue;
        }
        const float lit = light->steady * lamps->state[light->lamp].w;
        const float part = vec3_len(vec3_sub(light->rest, at)) / look_lamp_reach_m(light->steady);
        const float left = fmaxf(1 - part * part, 0);
        sum += lit * left * left;
    }
    return sum / (sum + LAMPLIGHT_HALF);
}

void look_lamps_collect(LookLamps *lamps, const LookSet *set, const LampMoment *moment) {
    swing_on(lamps, set, moment);
    lamps->door_open_m = moment->door_open_m;
    for (int32_t i = 0; i < set->lamp_count; i++) {
        lamps->state[i] = state_of(lamps, set, i, moment);
    }
    Near near[LAMPS_SHINING + 1];
    const int32_t count = nearest(lamps, set, moment, near);
    Near airy[LAMPS_SHINING + 1]; /* without the doors: their light comes from a whole wall */
    int32_t airy_count = 0;
    for (int32_t n = 0; n < count; n++) {
        if (set->lamp[near[n].lamp].kind != LAMP_DOOR) {
            airy[airy_count++] = near[n];
        }
    }
    keep_places(lamps->lights, LAMPS_WITH_SHADOW, near, count);
    keep_places(lamps->lights + LAMPS_WITH_SHADOW, LAMPS_SHINING - LAMPS_WITH_SHADOW,
                near + LAMPS_WITH_SHADOW, count - LAMPS_WITH_SHADOW);
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        LampLight *light = &lamps->lights[i];
        if (light->lamp < 0) {
            *light = (LampLight){ .lamp = -1 };
            continue;
        }
        shine(light, lamps, set, moment);
        const float share = fade(near, count, LAMPS_SHINING, light->lamp, FADE_M);
        light->now *= share;
        light->steady *= share;
        light->halo = fade(airy, airy_count, LAMPS_WITH_HALO, light->lamp, HALO_FADE_M);
        light->shadow = i < LAMPS_WITH_SHADOW && set->lamp[light->lamp].kind != LAMP_PLAIN
                            ? fade(near, count, LAMPS_WITH_SHADOW, light->lamp, FADE_M)
                            : 0;
        if (light->is_in_house && light->shadow <= 0) { /* or it would shine through its walls */
            light->now = 0;
        }
    }
}

static Vec4 state_of(const LookLamps *lamps, const LookSet *set, int32_t i,
                     const LampMoment *moment) {
    const LookLamp *lamp = &set->lamp[i];
    /* of no house that could go dark */
    const bool is_plain = lamp->kind == LAMP_PLAIN || lamp->kind == LAMP_ON_POST ||
                          lamp->kind == LAMP_IN_HOUSE;
    const float own = is_plain ? 1
                               : look_lamp_lit(moment->calendar_day, moment->sky->sun_dir.z,
                                               lamp->house, i, moment->seed);
    const Vec2 at = { set->at.x + set->lamps[i].x, set->at.y + set->lamps[i].y };
    const float lit =
        moment->orders ? lamp_orders_lit(moment->orders, at, moment->now_s, own) : own;
    if (lamp->kind == LAMP_SLIDES) {
        return (Vec4){ -moment->door_open_m / SLIDES_FROM_M, 0, SLIDES_FROM_M, lit };
    }
    if (lamp->kind == LAMP_FIRE) { /* how high it burns is in its strength */
        return (Vec4){ 0, 0, 0, 1 };
    }
    if (lamp->kind == LAMP_HEARTH) {
        /* behind a shut door it is no lamp for those outside: it would choose signs there by day */
        const float shows = shape_smooth(0, FIRE_SHOWS_M, moment->door_open_m);
        /* and it is only embers when the house has gone to bed */
        const float burns = fmaxf(own, 1 - moment->dusk);
        return (Vec4){ 0, 0, 0, fmaxf(moment->within, shows * burns) };
    }
    if (vec3_len(lamp->moved_m) > 0) {
        const float flicker =
            look_lamp_flicker(SHAKEN_FASTER * moment->time_s, hash2_u32(i, 1, moment->seed));
        return (Vec4){ 0, 0, 0, lit * fmaxf(1 + SHAKEN_FLICKERS * (flicker - 1), 0) };
    }
    if (lamp->kind != LAMP_HANGS) {
        return (Vec4){ 0, 0, 0, lit };
    }
    const Vec2 lean = lean_of(lamps, i, moment);
    const float hook_m = set->at.z + set->lamps[i].z + lamp->cord_m;
    return (Vec4){ lean.x, lean.y, hook_m - moment->origin.z, lit };
}

/* A lantern that hangs has a weight, and so a past: it goes on by as many steps as the simulation
 * has made since the last picture. */
static void swing_on(LookLamps *lamps, const LookSet *set, const LampMoment *moment) {
    const int32_t now = (int32_t)floorf(moment->time_s * SIM_HZ);
    const int32_t steps = now - lamps->swung_steps;
    const bool begins =
        lamps->swinging != set->lamp_count || steps < 0 || steps > SWINGS_AFTER;
    for (int32_t i = 0; i < set->lamp_count; i++) {
        if (set->lamp[i].kind != LAMP_HANGS) {
            continue;
        }
        const Vec2 air = air_at(set, i, moment);
        if (begins) {
            lamps->swing[i] = lamps->swing_before[i] = lantern_swing_held(air);
        }
        for (int32_t step = 0; !begins && step < steps; step++) {
            lamps->swing_before[i] = lamps->swing[i];
            lantern_swing_step(&lamps->swing[i], air, set->lamp[i].cord_m);
        }
    }
    lamps->swung_steps = now;
    lamps->swinging = set->lamp_count;
}

static Vec2 air_at(const LookSet *set, int32_t i, const LampMoment *moment) {
    const Vec4 at = set->lamps[i];
    const float up_m = fmaxf(set->at.z + at.z - moment->her.z, 1);
    const Vec2 there = { set->at.x + at.x, set->at.y + at.y };
    const Vec2 gust = moment->shock ? shock_wind(moment->shock, there) : (Vec2){ 0, 0 };
    return vec2_add(gust, vec2_scale(wind_at_ref(moment->wind, there.x, there.y),
                                     UNDER_EAVES * wind_height_factor(up_m, YARD_ROUGHNESS_M)));
}

/* a picture may lie between two steps */
static Vec2 lean_of(const LookLamps *lamps, int32_t i, const LampMoment *moment) {
    const float part = moment->time_s * SIM_HZ - (float)lamps->swung_steps;
    return vec2_lerp(lamps->swing_before[i].lean, lamps->swing[i].lean, part);
}

/* Those that burn, the nearest first, then those that are out: they still choose signs. A lamp that
 * is blown out gives up its place in that quarter of a second. One more than there are
 * lights, for `fade`. */
static int32_t nearest(const LookLamps *lamps, const LookSet *set, const LampMoment *moment,
                       Near out_near[LAMPS_SHINING + 1]) {
    int32_t count = 0;
    for (int32_t i = 0; i < set->lamp_count; i++) {
        const uint8_t kind = set->lamp[i].kind;
        /* PERF: from outside, only the fire of the room is seen through its door */
        if (kind == LAMP_SLIDES || (kind == LAMP_IN_ROOM && moment->within <= 0) ||
            (lamps->state[i].w <= 0 && (kind == LAMP_HEARTH || moment->dusk <= 0))) {
            continue;
        }
        const Vec2 way = { set->at.x + set->lamps[i].x - moment->her.x,
                           set->at.y + set->lamps[i].y - moment->her.y };
        const float out_m = OUT_IS_FAR_M * fmaxf(1 - lamps->state[i].w / GOES_BACK_AT, 0);
        /* as nearer; without its shadows a room would shine through its walls */
        const float counts = kind == LAMP_IN_HOUSE
                                 ? ROOM_COUNTS
                                 : LAMP_REACH_M / look_lamp_reach_m(set->lamps[i].w);
        const Near here = { i, vec2_len(way) * counts + out_m };
        int32_t to = count < LAMPS_SHINING + 1 ? count++ : LAMPS_SHINING + 1;
        while (to > 0 && out_near[to - 1].far_m > here.far_m) {
            if (to < LAMPS_SHINING + 1) {
                out_near[to] = out_near[to - 1];
            }
            to--;
        }
        if (to < LAMPS_SHINING + 1) {
            out_near[to] = here;
        }
    }
    return count;
}

/* Who has a place and is still among the first keeps it: its shadow map need not be drawn anew. */
static void keep_places(LampLight *lights, int32_t places, const Near *near, int32_t count) {
    const int32_t wanted = count < places ? count : places;
    bool has_place[LAMPS_SHINING] = { false };
    for (int32_t p = 0; p < places; p++) {
        bool stays = false;
        for (int32_t n = 0; n < wanted; n++) {
            if (near[n].lamp == lights[p].lamp && !has_place[n]) {
                has_place[n] = stays = true;
                break;
            }
        }
        if (!stays) {
            lights[p].lamp = -1;
        }
    }
    for (int32_t n = 0, p = 0; n < wanted; n++) {
        if (has_place[n]) {
            continue;
        }
        while (lights[p].lamp >= 0) {
            p++;
        }
        lights[p].lamp = near[n].lamp;
    }
}

/* 1, and 0 when the lamp is as far away as the first one without a place: then they can change over
 * and nobody sees it */
static float fade(const Near *near, int32_t count, int32_t places, int32_t lamp, float over_m) {
    for (int32_t n = 0; n < places && n < count; n++) {
        if (near[n].lamp == lamp) {
            return count <= places ? 1
                                   : clampf((near[places].far_m - near[n].far_m) / over_m, 0, 1);
        }
    }
    return 0;
}

static void shine(LampLight *light, const LookLamps *lamps, const LookSet *set,
                  const LampMoment *moment) {
    const int32_t i = light->lamp;
    const Vec4 at = set->lamps[i], state = lamps->state[i];
    const Vec3 from = vec3_sub(set->at, moment->origin);
    const float cord_m = set->lamp[i].cord_m;
    light->rest = vec3_add(vec3_add(from, (Vec3){ at.x, at.y, at.z }), set->lamp[i].moved_m);
    const Vec3 below = lantern_swing_turned((Vec2){ state.x, state.y }, (Vec3){ 0, 0, -cord_m });
    light->at = vec3_add(light->rest, (Vec3){ below.x, below.y, below.z + cord_m });
    const uint32_t own = hash2_u32(i, 0, moment->seed);
    float flicker = look_lamp_flicker(moment->time_s, own);
    light->steady = at.w * moment->dusk;
    light->is_hearth = set->lamp[i].kind == LAMP_HEARTH;
    light->is_fire = light->is_hearth || set->lamp[i].kind == LAMP_FIRE;
    if (light->is_fire) {
        light->at = vec3_add(light->at, fire_leaps(moment->time_s, own));
        light->steady = at.w * fmaxf(moment->dusk, FIRE_BY_DAY);
        flicker = 1 + FIRE_FLICKERS * (flicker - 1);
    }
    const float lit = light_for(state.w);
    const bool falls = vec3_len(set->lamp[i].moved_m) > 0;
    /* its flicker is in its state already, and so in its paper */
    light->now = light->steady * lit * (falls ? 1 : flicker);
    light->steady *= falls ? fminf(lit, 1) : 1; /* it goes out for good */
    light->steady *= light->is_hearth ? state.w : 1;
    light->door_near_m = 0;
    light->is_in_house = set->lamp[i].kind == LAMP_IN_HOUSE;
    light->is_in_room =
        set->lamp[i].kind == LAMP_IN_ROOM || light->is_hearth || light->is_in_house;
    if (set->lamp[i].kind == LAMP_DOOR) {
        look_through_door(light, &set->lamp[i], from);
    }
}

/* How strong a lamp has to be for the ground to look as bright as its paper, which is `lit` of what
 * it is when the lamp burns. */
static float light_for(float lit) {
    const float most = 1 - expf(-LIGHT_IN_PLENTY);
    return lit < 1 ? -logf(1 - fmaxf(lit, 0) * most) / LIGHT_IN_PLENTY : lit;
}

static void look_through_door(LampLight *light, const LookLamp *lamp, Vec3 set_at) {
    const Vec3 across = vec3_scale(vec3_sub(lamp->right_up, lamp->left_up), 0.5f);
    const Vec3 up = vec3_scale(vec3_sub(lamp->left_up, lamp->left_low), 0.5f);
    const Vec3 out = vec3_norm(vec3_cross(across, up));
    const Vec3 middle =
        vec3_add(set_at, vec3_scale(vec3_add(lamp->right_up, lamp->left_low), 0.5f));
    light->inside = vec3_add(vec3_sub(middle, vec3_scale(out, DOOR_LAMP_IN_M)),
                             vec3_scale(up, 2 * DOOR_LAMP_UP - 1));
    /* so that the edges of the paper are at 1 when divided by how far ahead */
    const Vec3 ways[2] = { across, up };
    const Vec3 back = vec3_sub(light->inside, middle);
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 way = vec3_scale(ways[i], 1 / vec3_dot(ways[i], ways[i]));
        /* a point p ahead by d lies on the paper at inside + (p - inside) * IN / d */
        const float shift = vec3_dot(way, back);
        const Vec3 row = vec3_add(vec3_scale(way, DOOR_LAMP_IN_M), vec3_scale(out, shift));
        light->to_door[i] = (Vec4){ row.x, row.y, row.z, -vec3_dot(row, light->inside) };
    }
    light->to_door[2] = (Vec4){ out.x, out.y, out.z, -vec3_dot(out, light->inside) };
    light->door_near_m = DOOR_LAMP_IN_M + DOOR_CLEAR_M;
    light->squares = lamp->squares;
}
