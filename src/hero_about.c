#include "hero_about.h"

#include <math.h>

#include "hero_shape.h"

#define FROM_RAD 1.92f  /* 110 degrees: less is a curve, as quick as ever */
#define RUNS_MPS 1.7f   /* faster than that she has to brake before */
#define BRAKES_MPS 0.3f /* what she pushes for meanwhile, against her way */
/* She gives this share of the way in the time that is asked for; the last of it is slow. */
#define TIME_FOR_SHARE 0.865f
/* she sets off between these parts of it */
#define SETS_OFF 0.35f
#define GOES 0.85f
#define CREEPS 0.08f     /* of the wanted speed before: she brakes on the foot that is ahead */
#define NEW_WAY_RAD 0.7f /* the keys point so far elsewhere: it is a new turn */

static float gap_to(const Hero *hero, float facing_rad, float sign);

Vec2 hero_about_steer(Hero *hero, Vec2 vel, Vec2 wanted) {
    const float wants_mps = vec2_len(wanted);
    if (wants_mps > 0 && hero->about_rad == 0) {
        const float key_rad = atan2f(wanted.y, wanted.x);
        const float gap_rad = remainderf(key_rad - hero->heading_rad, TAU_F);
        if (fabsf(gap_rad) < FROM_RAD) {
            return wanted;
        }
        if (vec2_len(vel) > RUNS_MPS) {
            return vec2_scale(wanted, BRAKES_MPS / wants_mps);
        }
        hero->about_rad = gap_rad;
        hero->about_s = 0;
    }
    if (hero->about_rad == 0) {
        return wanted;
    }
    const float part = hero->about_s * TIME_FOR_SHARE / hero->pace.turn_about_s;
    return vec2_scale(wanted, fmaxf(shape_smooth(SETS_OFF, GOES, part), CREEPS));
}

bool hero_about_turn(Hero *hero, Vec2 wanted, float dt_s) {
    if (hero->about_rad == 0 || hero->faces_on) {
        hero->about_rad = 0;
        return false;
    }
    if (vec2_dot(wanted, wanted) > 0) {
        hero->facing_rad = atan2f(wanted.y, wanted.x);
    }
    hero->about_s += dt_s;
    const float part = hero->about_s * TIME_FOR_SHARE / hero->pace.turn_about_s;
    const float sign = copysignf(1, hero->about_rad);
    const float left_rad = fabsf(hero->about_rad) * (1 - shape_smooth(0, 1, part));
    const float gap_rad = gap_to(hero, hero->facing_rad, sign);
    if (part >= 1 || fabsf(gap_rad - left_rad) > NEW_WAY_RAD) {
        hero->about_rad = 0;
        return false;
    }
    const float by_rad = sign * fmaxf(gap_rad - left_rad, 0);
    hero->heading_rad = remainderf(hero->heading_rad + by_rad, TAU_F);
    hero->turn_radps = by_rad / dt_s;
    return true;
}

/* how far she still has to go that way round, 0 to a whole turn */
static float gap_to(const Hero *hero, float facing_rad, float sign) {
    const float gap_rad = sign * remainderf(facing_rad - hero->heading_rad, TAU_F);
    return gap_rad < -0.5f * PI_F ? gap_rad + TAU_F : gap_rad;
}
