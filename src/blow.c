#include "blow.h"

#include "hash.h"
#include "hero_shape.h"
#include "sim.h"

#define WAY_AGAIN_M 4096.0f /* then the letters are dealt anew; a float knows it to 0.5 mm */
#define MARK_FROM_J 3.0f    /* less is a touch */
#define MARK_FULL_J 60.0f
#define MARK_LEAST 0.45f
#define MARK_LINE_M 0.16f   /* half of a line on a wall */
#define MARK_STEEPEST 0.35f /* m/m; one as steep as the blow is often seen as a mere line */
#define SPARK_SALT 0x5baau
/* a culm of bamboo and more; a cut that lands gives 40 to 110 J, a graze or a twig less than 10 */
#define BREATH_FROM_J 10.0f
#define BREATH_AGAIN_STEPS 90
#define DIM_MOST 0.65f
#define DIM_FALLS_S 0.30f
#define DIM_HOLDS_S 0.20f
#define DIM_RISES_S 0.30f
#define SLOWEST 0.4f
#define SLOW_HOLDS_STEPS 4.0f /* with the ease 0.3 s for who plays */
#define SLOW_EASES_STEPS 6.0f
/* until what was cut has slid off its stump: some 0.8 s for who plays */
#define SEVERED_HOLDS_STEPS 18.0f
#define SEVERED_EASES_STEPS 10.0f
#define SAME_CUT_STEPS 8 /* the edge on its way through one thing is one mark */

static void note_way(Blow *blow, const HeroSword *sword);
static void note_mark(Blow *blow, const Sim *sim, const BladeStrike *strike);
static BladeStrike strike_of(const BladeStrike *strike, const BladeThrough *through);
static bool severs(const BladeStrike *strike);
static BlowMark mark_of(const Blow *blow, const BladeStrike *strike, const HeroSword *sword,
                        const Sim *sim);
static void lay_round(BlowMark *mark, const Shape *shape, Vec3 plane);
static void lay_on_wall(BlowMark *mark, const Shape *shape, Vec3 plane, Vec3 normal);

void blow_step(Blow *blow, const Sim *sim) {
    for (int32_t i = 0; i < blow->mark_count; i++) {
        blow->marks[i].age++;
    }
    const bool holds = blow->breath_steps > 0 && blow->breath_steps < BREATH_AGAIN_STEPS;
    blow->breath_steps = holds ? blow->breath_steps + 1 : 0;
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    note_way(blow, &sim->sword);
    if (sim->sword.steps_since_strike == 0 && sim->sword.last_strike.kind != STRIKE_NONE) {
        const BladeStrike *strike = &sim->sword.last_strike;
        for (int32_t i = 0; i < strike->through_count; i++) {
            const BladeStrike one = strike_of(strike, &strike->through[i]);
            if (strike->through[i].is_out) {
                note_mark(blow, sim, &one);
            }
        }
        note_mark(blow, sim, strike);
        const bool lands = strike->energy_j >= BREATH_FROM_J || severs(strike);
        if (blow->breath_steps == 0 && lands) {
            blow->severed = false;
            blow->dims = !sim->wood.is_struck;
            blow->breath_steps = 1;
        }
        /* boards slide at once; the culm of a bamboo stands for a while */
        blow->severed = blow->severed || (severs(strike) && !sim->wood.is_struck);
    }
}

float blow_dim(const Blow *blow, float alpha) {
    const float s = ((float)blow->breath_steps - 2 + alpha) * SIM_DT_S;
    const float back_s = DIM_FALLS_S + DIM_HOLDS_S;
    return blow->breath_steps == 0 || !blow->dims
               ? 0
                                   : DIM_MOST * (shape_smooth(0, DIM_FALLS_S, s) -
                                                 shape_smooth(back_s, back_s + DIM_RISES_S, s));
}

float blow_pace(const Blow *blow) {
    const float holds = blow->severed ? SEVERED_HOLDS_STEPS : SLOW_HOLDS_STEPS;
    const float eases = blow->severed ? SEVERED_EASES_STEPS : SLOW_EASES_STEPS;
    const float eased = shape_smooth(holds, holds + eases, (float)(blow->breath_steps - 1));
    return blow->breath_steps == 0 ? 1 : lerpf(SLOWEST, 1, eased);
}

static void note_way(Blow *blow, const HeroSword *sword) {
    const int32_t now = blow_trail_slot(sword, 0), before = blow_trail_slot(sword, 1);
    const float by_m = vec3_len(vec3_sub(sword->trail[now][1], sword->trail[before][1]));
    blow->tip_way_m[now] = blow->tip_way_m[before] + by_m;
    if (blow->tip_way_m[now] > WAY_AGAIN_M) {
        for (int32_t i = 0; i < SWORD_TRAIL_STEPS; i++) {
            blow->tip_way_m[i] -= WAY_AGAIN_M;
        }
    }
}

/* each of several that were cut in one step gets its own ring */
static BladeStrike strike_of(const BladeStrike *strike, const BladeThrough *through) {
    BladeStrike one = *strike;
    one.kind = STRIKE_THROUGH;
    one.collider = through->collider;
    one.body = BODY_NONE;
    one.at = through->at;
    one.energy_j = fmaxf(through->energy_j, through->is_severed ? MARK_FROM_J : 0);
    return one;
}

static bool severs(const BladeStrike *strike) {
    bool any = false;
    for (int32_t i = 0; i < strike->through_count; i++) {
        any = any || (strike->through[i].is_out && strike->through[i].is_severed);
    }
    return any;
}

static void note_mark(Blow *blow, const Sim *sim, const BladeStrike *strike) {
    for (int32_t i = 0; i < blow->mark_count; i++) {
        const BlowMark *old = &blow->marks[i];
        if (strike->collider != COLLIDER_NONE && old->thing == strike->collider &&
            old->age <= SAME_CUT_STEPS) {
            return;
        }
    }
    if (strike->energy_j < MARK_FROM_J) {
        return;
    }
    blow->marks[blow->next_mark] = mark_of(blow, strike, &sim->sword, sim);
    blow->next_mark = (blow->next_mark + 1) % BLOW_MARKS;
    blow->mark_count += blow->mark_count < BLOW_MARKS;
}

static BlowMark mark_of(const Blow *blow, const BladeStrike *strike, const HeroSword *sword,
                        const Sim *sim) {
    const SwordSweep *sweep = &sword->sweep;
    const Vec3 blade = vec3_sub(sweep->prev_tip, sweep->prev_base);
    /* square to the surface that the blade goes along */
    const Vec3 plane = vec3_norm(vec3_cross(blade, sweep->edge));
    BlowMark mark = { .strength = clampf(sqrtf(strike->energy_j / MARK_FULL_J), MARK_LEAST, 1),
                      .thing = strike->collider };
    Shape shape = shape_ball(vec3_sub(strike->at, vec3_scale(strike->normal, STONE_RADIUS_M)),
                             STONE_RADIUS_M);
    if (strike->collider != COLLIDER_NONE) { /* its shape is there even if it fell in this step */
        shape = colliders_get(&sim->colliders, strike->collider)->shape;
    } else if (strike->body != BODY_NONE) {
        shape.radius_m = sim->bodies.radius_m[strike->body];
    }
    mark.middle = mark.hit = strike->at;
    mark.normal = strike->normal;
    mark.away = vec3_norm(vec3_add(strike->normal, vec3_scale(sweep->edge, 0.6f)));
    mark.is_wood = strike->collider != COLLIDER_NONE &&
                   colliders_get(&sim->colliders, strike->collider)->surface.cut_j_per_m2 > 0;
    mark.is_board = mark.is_wood && sim->wood.is_struck;
    mark.flies = strike->body != BODY_NONE;
    mark.seed = hash2_u32(blow->next_mark, (int32_t)(sim_step_count(sim) & INT32_MAX), SPARK_SALT);
    if (shape.half_m.x > 0 || shape.half_m.y > 0) {
        lay_on_wall(&mark, &shape, plane, strike->normal);
        return mark;
    }
    lay_round(&mark, &shape, plane);
    const Vec3 out = vec3_sub(strike->at, mark.middle);
    const float at_rad = atan2f(vec3_dot(out, mark.ahead), vec3_dot(out, mark.right));
    const float part_rad =
        fminf(MARK_PART_M / fmaxf(vec3_len(mark.right), 1e-3f), MARK_PART_MOST_RAD);
    const float half_rad = strike->kind == STRIKE_THROUGH ? PI_F : part_rad;
    mark.from_rad = at_rad - half_rad;
    mark.to_rad = at_rad + half_rad;
    return mark;
}

/* where the plane of the blow cuts a post or a ball */
static void lay_round(BlowMark *mark, const Shape *shape, Vec3 plane) {
    const Vec3 at = mark->middle;
    float r = shape->radius_m + MARK_OFF_M;
    if (shape->round_ends) {
        const Vec3 centre = { shape->at.x, shape->at.y, clampf(at.z, shape->z0, shape->z1) };
        const float off_m = vec3_dot(vec3_sub(at, centre), plane);
        const Vec3 any = fabsf(plane.z) < 0.9f ? (Vec3){ 0, 0, 1 } : (Vec3){ 1, 0, 0 };
        r = sqrtf(fmaxf(r * r - off_m * off_m, 0));
        mark->middle = vec3_add(centre, vec3_scale(plane, off_m));
        mark->right = vec3_scale(vec3_norm(vec3_cross(any, plane)), r);
        mark->ahead = vec3_cross(plane, mark->right);
        return;
    }
    const float up = copysignf(fmaxf(fabsf(plane.z), 1e-3f), plane.z);
    Vec2 rise = { -plane.x / up, -plane.y / up };
    rise = vec2_scale(rise, fminf(1, MARK_STEEPEST / fmaxf(vec2_len(rise), 1e-3f)));
    const Vec2 out = { at.x - shape->at.x, at.y - shape->at.y };
    mark->middle = (Vec3){ shape->at.x, shape->at.y, at.z - vec2_dot(out, rise) };
    mark->right = (Vec3){ r, 0, r * rise.x };
    mark->ahead = (Vec3){ 0, r, r * rise.y };
}

/* a short line on the side that was hit */
static void lay_on_wall(BlowMark *mark, const Shape *shape, Vec3 plane, Vec3 normal) {
    Vec3 along = vec3_cross(plane, normal);
    const float len = vec3_len(along);
    along = len > 1e-3f ? vec3_scale(along, 1 / len) : (Vec3){ 0, 0, 1 };
    float half_m = MARK_LINE_M;
    const float wide[2] = { shape->half_m.x + shape->radius_m, shape->half_m.y + shape->radius_m };
    const float room[3] = { wide[0] - fabsf(mark->middle.x - shape->at.x),
                            wide[1] - fabsf(mark->middle.y - shape->at.y),
                            fminf(shape->z1 - mark->middle.z, mark->middle.z - shape->z0) };
    const float goes[3] = { fabsf(along.x), fabsf(along.y), fabsf(along.z) };
    for (int32_t i = 0; i < 3; i++) { /* it does not stick out over an edge */
        half_m = goes[i] > 0.05f ? fminf(half_m, fmaxf(room[i], 0.04f) / goes[i]) : half_m;
    }
    mark->is_line = true;
    mark->right = vec3_scale(along, half_m);
    mark->middle = vec3_add(mark->middle, vec3_scale(normal, MARK_OFF_M));
}
