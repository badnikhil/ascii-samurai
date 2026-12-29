#include "hero_swim.h"

#include "fnv.h"
#include "physics_constants.h"

#define FLOATS_FROM_M 1.05f /* to the lower edge of her breast: she lets go of the ground ... */
#define STANDS_FROM_M 0.90f /* ... and here she stands up again */
#define IN_IT_M 0.75f       /* a leaper floats once her feet are so far under */
#define SINKS_MPS 1.2f       /* down from the edge of a pool, and up onto it */
#define CLOTHES_KG 3.0f     /* the water in them */
#define SWIMMER_KG (HERO_MASS_KG + CLOTHES_KG)
#define TAKES_ALONG 1.25f /* the water that has to be sped up with her counts as mass */
/* Of water, with air in her lungs: 985 kg/m^3 */
#define FULL_LIFT (1 / 0.985f)
#define TREADS_LIFT 0.11f /* of her weight: her legs and hands hold her head up */
#define SINK_DRAG_NS2_M2 75.0f
#define SINK_DRAG_NS_M 120.0f /* the rings she sends out take it */
#define LOAD_FADES_M 0.4f     /* a jet that strikes deep water is slowed over that way */
/* Drag: 25 N s^2/m^2 for a woman who glides (Pendergast), nearly twice that in clothes; upright
 * she is a post. */
#define DRAG_LIES 45.0f
#define DRAG_UPRIGHT 170.0f
#define STROKE_S 1.5f
#define FAST_STROKE_S 1.1f
#define TREAD_S 1.3f
#define FAST_HARDER 1.35f
/* the moments of a stroke, and what pushes her then, at most */
#define PULL_FROM 0.10f
#define PULL_TO 0.42f
#define PULL_N 62.0f
#define KICK_FROM 0.50f
#define KICK_TO 0.68f
#define KICK_N 205.0f
#define KICK_LIFT 0.05f /* of her weight, up in the pull and down in the kick */
#define TURN_RADPS 1.9f
#define TURN_EASE_S 0.35f
#define LIES_EASE_S 0.45f
#define SHARE_IN_S 0.55f
#define SHARE_OUT_S 0.75f
#define HARD_EASE_S 0.25f
#define FULL_PLUNGE_MPS 4.0f
#define CLOTH_LIFT 1.10f          /* of its weight */
#define SCARF_OVER_NECK_M 0.03f
#define CLOTH_DIPS_M 0.03f        /* so deep it lies in the surface */
#define CLOTH_FOLLOWS_PER_S 14.0f /* a sheet of 0.2 kg/m^2 has no way of its own in water */

static float under_water(float depth_m);
static float push_in(float stroke, float from, float to);
static void turn_to(Hero *hero, Vec2 way, float dt_s);
static float toward(float value, float to, float most);
static void keep_scarf_behind(HeroCloth *outfit, const Skeleton *body);

void hero_swim_reset(HeroSwim *swim) {
    *swim = (HeroSwim){ .water = { .level_m = -INFINITY } };
}

Input hero_swim_input(const HeroSwim *swim, const Input *in, bool sword_is_out) {
    Input hers = *in;
    if (swim->floats) {
        hers.pressed[ACT_ATTACK] = hers.held[ACT_ATTACK] = false;
        hers.pressed[ACT_THROW] = hers.held[ACT_THROW] = hers.released[ACT_THROW] = false;
        hers.pressed[ACT_JUMP] = false;
        hers.pressed[ACT_INTERACT] = hers.held[ACT_INTERACT] = false; /* nor does she kneel */
        hers.pressed[ACT_SIT] = hers.held[ACT_SIT] = false;
        hers.pressed[ACT_SHEATHE] = sword_is_out;
    }
    return hers;
}

bool hero_swim_begin(HeroSwim *swim, const HeroWater *water, const Entity *body) {
    const bool had = swim->floats;
    swim->water = *water;
    const float depth_m = hero_swim_depth_m(swim), in_it_m = water->level_m - body->pos.z;
    swim->floats = had ? depth_m > STANDS_FROM_M : depth_m > FLOATS_FROM_M && in_it_m > IN_IT_M;
    if (swim->floats && !had) {
        swim->stroke = 0;
        const float falls_mps = fmaxf(-body->vel.z, 0);
        hero_swim_mark(swim, SWIM_PLUNGE, (Vec2){ body->pos.x, body->pos.y },
                       clampf(falls_mps / FULL_PLUNGE_MPS, 0.25f, 1));
    }
    if (had && !swim->floats) {
        hero_swim_mark(swim, SWIM_OUT, (Vec2){ body->pos.x, body->pos.y }, 0.5f);
    }
    return swim->floats;
}

float hero_swim_sinks_m(const HeroSwim *swim, float ground_m, float sunk_m, float dt_s) {
    const bool is_deep =
        hero_swim_depth_m(swim) > (swim->floats ? STANDS_FROM_M : FLOATS_FROM_M);
    return toward(sunk_m, is_deep ? ground_m - swim->water.bed_m : 0, SINKS_MPS * dt_s);
}

void hero_swim_control(HeroSwim *swim, Hero *hero, Entity *body, const Input *in,
                       const Terrain *terrain, float dt_s) {
    const HeroWater *water = &swim->water;
    const float wants = fminf(vec2_len(in->move), 1);
    const bool fast = in->held[ACT_RUN] && wants > 0;
    turn_to(hero, in->move, dt_s);
    swim->held += (wants - swim->held) * (1 - expf(-dt_s / HARD_EASE_S));
    swim->lies = toward(swim->lies, wants > 0 ? 1 : 0, dt_s / LIES_EASE_S * (wants > 0 ? 1 : 0.6f));

    /* the stroke */
    const float was = swim->stroke;
    const float takes_s = wants > 0 ? (fast ? FAST_STROKE_S : STROKE_S) : TREAD_S;
    swim->stroke += dt_s / takes_s;
    const Vec2 ahead = { cosf(hero->heading_rad), sinf(hero->heading_rad) };
    const Vec2 at = { body->pos.x, body->pos.y };
    if (swim->lies > 0.5f && was < PULL_FROM && swim->stroke >= PULL_FROM) {
        hero_swim_mark(swim, SWIM_PULL, vec2_add(at, vec2_scale(ahead, 0.95f)), fast ? 0.6f : 0.4f);
    }
    if (swim->lies > 0.5f && was < KICK_FROM && swim->stroke >= KICK_FROM) {
        hero_swim_mark(swim, SWIM_KICK, vec2_add(at, vec2_scale(ahead, -0.55f)),
                       fast ? 1 : 0.65f);
    }
    swim->stroke -= floorf(swim->stroke);
    const float pull = push_in(swim->stroke, PULL_FROM, PULL_TO);
    const float kick = push_in(swim->stroke, KICK_FROM, KICK_TO);
    const float push_n =
        (pull * PULL_N + kick * KICK_N) * swim->lies * wants * (fast ? FAST_HARDER : 1);

    /* over the ground: her push, and the drag of the water, which itself moves */
    const Vec2 vel = { body->vel.x, body->vel.y };
    Vec2 through = vec2_sub(vel, water->flow_mps);
    through = vec2_add(through, vec2_scale(ahead, push_n / (SWIMMER_KG * TAKES_ALONG) * dt_s));
    const float drag = lerpf(DRAG_UPRIGHT, DRAG_LIES, swim->lies) / (SWIMMER_KG * TAKES_ALONG);
    through = vec2_scale(through, 1 / (1 + drag * vec2_len(through) * dt_s));
    body->vel.x = through.x + water->flow_mps.x;
    body->vel.y = through.y + water->flow_mps.y;

    /* up and down; entity_step takes gravity off once more */
    const float in_it_m = water->level_m - body->pos.z, over_head_m = in_it_m - body->height_m;
    const float lift = under_water(in_it_m) *
                       (FULL_LIFT + TREADS_LIFT + KICK_LIFT * swim->lies * (pull - kick));
    const float load_n = water->load_n * expf(-fmaxf(over_head_m, 0) / LOAD_FADES_M);
    const float up_n = lift * SWIMMER_KG * GRAVITY_MPS2 - load_n;
    const float slows = (SINK_DRAG_NS_M + SINK_DRAG_NS2_M2 * fabsf(body->vel.z)) / SWIMMER_KG;
    const float gains_mps = (up_n / SWIMMER_KG - GRAVITY_MPS2) * dt_s;
    body->vel.z = (body->vel.z + gains_mps) / (1 + slows * dt_s) + GRAVITY_MPS2 * dt_s;
    body->grounded = false;
    body->off_floor_m = body->lifts_mps = 0;

    hero->key = in->move;
    hero->step_to = hero->wants_mps = hero->called = hero->kept_off = (Vec2){ 0, 0 };
    hero->bows = hero->faces_on = false;
    entity_stop_at_edge(body, terrain);
}

void hero_swim_end(HeroSwim *swim, const Entity *body, float dt_s) {
    const bool swims = swim->floats;
    swim->share = toward(swim->share, swims ? 1 : 0, dt_s / (swims ? SHARE_IN_S : SHARE_OUT_S));
    swim->lies = swims ? swim->lies : toward(swim->lies, 0, dt_s / SHARE_OUT_S);
    swim->held = swims ? swim->held : 0;
    const float in_it_m = fmaxf(swim->water.level_m - body->pos.z, 0);
    if (in_it_m > 0.05f) {
        swim->wet_m = fmaxf(swim->wet_m, fminf(in_it_m, body->height_m));
        swim->dry_s = 0;
    } else if (swim->wet_m > 0) {
        swim->dry_s += dt_s;
        swim->wet_m = swim->dry_s < SWIM_DRIES_S ? swim->wet_m : 0;
    }
    for (int32_t i = 0; i < SWIM_MARKS && i < swim->marked; i++) {
        SwimMark *mark = &swim->marks[i];
        mark->age_s = fminf(mark->age_s + dt_s, 2 * SWIM_MARK_LASTS_S);
    }
}

void hero_swim_mark(HeroSwim *swim, SwimMarkKind kind, Vec2 at, float hard) {
    swim->marks[swim->marked++ % SWIM_MARKS] =
        (SwimMark){ kind, { at.x, at.y, swim->water.level_m }, swim->water.flow_mps, hard, 0,
                    { 0, 0 } };
}

uint32_t hero_swim_hash(const HeroSwim *swim) {
    if (swim->marked == 0) {
        return 0;
    }
    const float state[] = { swim->share, swim->lies,  swim->stroke, swim->held,
                            swim->wet_m, swim->dry_s, (float)swim->floats };
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, state, sizeof state), &swim->marked,
                       sizeof swim->marked);
}

/* The share of her volume that is below the surface when her soles are so deep, from the masses of
 * a woman's legs, trunk, arms and head (Winter): hips 0.53, shoulders 0.80 of her height. */
static float under_water(float depth_m) {
    const float part = clampf(depth_m / HERO_HEIGHT_M, 0, 1);
    return part < 0.53f ? 0.36f * part / 0.53f
         : part < 0.80f ? lerpf(0.36f, 0.90f, (part - 0.53f) / 0.27f)
                        : lerpf(0.90f, 1, (part - 0.80f) / 0.20f);
}

static float push_in(float stroke, float from, float to) {
    const float part = clampf((stroke - from) / (to - from), 0, 1), up = sinf(PI_F * part);
    return up * up;
}

/* the whole body has to come round through the water */
static void turn_to(Hero *hero, Vec2 way, float dt_s) {
    if (vec2_dot(way, way) > 0) {
        hero->facing_rad = atan2f(way.y, way.x);
    }
    const float gap_rad = remainderf(hero->facing_rad - hero->heading_rad, TAU_F);
    const float wants_radps = clampf(gap_rad / TURN_EASE_S, -TURN_RADPS, TURN_RADPS);
    hero->turn_radps += (wants_radps - hero->turn_radps) * (1 - expf(-dt_s / (0.4f * TURN_EASE_S)));
    hero->heading_rad = remainderf(hero->heading_rad + hero->turn_radps * dt_s, TAU_F);
}

static float toward(float value, float to, float most) {
    return value + clampf(to - value, -most, most);
}

/* It trails on the surface behind her neck. As she stands up her head must not come up under it, or
 * she would wear it as a hood. */
static void keep_scarf_behind(HeroCloth *outfit, const Skeleton *body) {
    Cloth *cloth = &outfit->cloth;
    const Vec3 neck = vec3_sub(body->joint[JOINT_NECK], outfit->origin), up = body->chest.up;
    for (int32_t part = OUTFIT_SCARF_LONG; part <= OUTFIT_SCARF_SHORT; part++) {
        const ClothPiece *piece = &cloth->pieces[part];
        const int32_t end = piece->first + piece->cols * piece->rows;
        for (int32_t i = piece->first + piece->cols; i < end; i++) {
            const float over_m = vec3_dot(vec3_sub(cloth->pos[i], neck), up) - SCARF_OVER_NECK_M;
            cloth->pos[i] = vec3_sub(cloth->pos[i], vec3_scale(up, fmaxf(over_m, 0)));
        }
    }
}

/* Wet silk weighs little more than the water it pushes aside, and with the air in its folds less:
 * it rises to the surface and goes wherever the water goes. */
void hero_swim_float_cloth(const HeroSwim *swim, HeroCloth *outfit, const Skeleton *body,
                           float dt_s) {
    Cloth *cloth = &outfit->cloth;
    keep_scarf_behind(outfit, body);
    const Vec3 water_mps = { swim->water.flow_mps.x, swim->water.flow_mps.y, 0 };
    for (int32_t i = 0; i < cloth->node_count; i++) {
        const float under_m = swim->water.level_m - outfit->origin.z - cloth->pos[i].z;
        if (under_m <= 0 || cloth->lightness[i] == 0) {
            continue;
        }
        const float in_it = fminf(under_m / CLOTH_DIPS_M, 1);
        Vec3 *vel = &cloth->vel_mps[i];
        *vel = vec3_lerp(water_mps, *vel, expf(-CLOTH_FOLLOWS_PER_S * in_it * dt_s));
        vel->z += CLOTH_LIFT * in_it * GRAVITY_MPS2 * dt_s;
    }
}
