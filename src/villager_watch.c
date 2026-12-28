#include "villager_watch.h"

#include "villager_load.h"
#include "villager_plan.h"

#define LOOKS_UP_S 0.5f
#define LEANS_BACK_RAD 0.13f
#define POINT_SHARE 0.25f /* of the grown-ups; a child always does */
#define POINT_M 1.0f      /* farther than any arm: it is stretched */
#define LEVEL_RAD 0.01f

static Vec3 way_to(const Villager *v, const Festival *festival) {
    return vec3_sub(festival->at, v->gait.body.joint[JOINT_HEAD]);
}

void villager_watch_step(Villager *v, const Festival *festival, float dt_s) {
    const bool may = v->day.duty == DUTY_WATCH && v->day.stage == DAY_THERE &&
                     v->does < VILLAGER_BACKS_OFF && v->bow.depth <= 0;
    const bool watches = may && festival->is_in_sky;
    HeroGaze *gaze = &v->gait.gaze;
    v->watches = clampf(v->watches + (watches ? dt_s : -dt_s) / LOOKS_UP_S, 0, 1);
    if (watches) {
        const Vec3 way = way_to(v, festival);
        *gaze = (HeroGaze){ .is_led = true,
                            .left_rad = remainderf(atan2f(way.y, way.x) - v->heading_rad, TAU_F),
                            .up_rad = atan2f(way.z, vec2_len((Vec2){ way.x, way.y })) };
    } else if (gaze->is_led) { /* his chin comes back to level first */
        *gaze = (HeroGaze){ .is_led = fabsf(v->gait.look_up_rad) > LEVEL_RAD };
    }
}

void villager_watch_stance(const Villager *v, HeroStance *stance) {
    stance->bow_rad -= LEANS_BACK_RAD * smoothf(0, 1, v->watches);
}

void villager_watch_arms(Villager *v, const Festival *festival) {
    const bool points = v->kind == VILLAGER_CHILD || villager_any(v, 31) < POINT_SHARE;
    if (v->watches <= 0 || !points || !festival->is_in_sky) {
        return;
    }
    const Skeleton *body = &v->gait.body;
    const Vec3 way = vec3_norm(way_to(v, festival));
    const Vec3 there = vec3_add(body->joint[joint_of(JOINT_SHOULDER, SIDE_LEFT)],
                                vec3_scale(way, POINT_M));
    const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, SIDE_LEFT)];
    villager_arm_to(v, SIDE_LEFT, vec3_lerp(wrist, there, smoothf(0, 1, v->watches)), way);
}
