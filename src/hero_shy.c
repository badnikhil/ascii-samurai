#include "hero_shy.h"

/* All by eye. Heat 1 is where she steps back (sim_grass_fire.c). */
#define FELT_FROM 0.04f /* she looks at it */
#define SLEEVE_FROM 0.30f
#define SLEEVE_WHOLE 0.65f
#define RAISES_S 0.45f
#define LOWERS_S 0.9f
#define FLAMES_UP_M 0.7f /* over the ground: there she looks */
#define FLAMES_AWAY_M 3.0f

#define STAYS_S 3.0f /* after all that, before she goes back to her guard */

#define RAINS_FROM_MM_H 1.0f
#define LOOKS_UP_S 2.2f
#define NOTICES_S 0.35f /* of that: until she has felt the first drops */
#define LOOKS_UP_RAD 0.5f

/* her wrist, from the middle of her head */
#define BEFORE_FACE_M 0.27f
#define TO_HER_LEFT_M 0.05f
#define UNDER_BRIM_M 0.03f
#define ASIDE_MOST 0.8f /* against 1 ahead: farther round her arm does not go */

void hero_shy_feel(HeroShy *shy, GrassFireHeat heat, float rain_mm_h, bool may, bool calls,
                   Vec3 her, float dt_s) {
    shy->calls = calls;
    shy->heat = heat.strong;
    if (heat.strong > 0) {
        shy->fire = vec3_add(her, (Vec3){ -FLAMES_AWAY_M * heat.way.x, -FLAMES_AWAY_M * heat.way.y,
                                          FLAMES_UP_M });
    }
    const bool rains = rain_mm_h > RAINS_FROM_MM_H;
    shy->looks_up_s = rains && !shy->was_raining ? LOOKS_UP_S : fmaxf(shy->looks_up_s - dt_s, 0);
    shy->was_raining = rains;
    const bool minds = heat.strong > FELT_FROM || shy->looks_up_s > 0;
    shy->minds_s = minds ? STAYS_S : fmaxf(shy->minds_s - dt_s, 0);
    const float wanted = may && !calls ? smoothf(SLEEVE_FROM, SLEEVE_WHOLE, heat.strong) : 0;
    const float most = dt_s / (wanted > shy->sleeve ? RAISES_S : LOWERS_S);
    shy->sleeve += clampf(wanted - shy->sleeve, -most, most);
}

void hero_shy_look_up(HeroShy *shy) {
    shy->looks_up_s = LOOKS_UP_S;
}

void hero_shy_look(HeroShy *shy, HeroGait *gait) {
    HeroGaze *gaze = &gait->gaze;
    if (gaze->is_cued) {
        return;
    }
    const bool looks_up =
        shy->calls || (shy->looks_up_s > 0 && shy->looks_up_s < LOOKS_UP_S - NOTICES_S);
    if (looks_up) {
        *gaze = (HeroGaze){ .is_led = true, .up_rad = LOOKS_UP_RAD };
    } else if (shy->heat > FELT_FROM) {
        const Vec3 way = vec3_sub(shy->fire, gait->body.joint[JOINT_HEAD]);
        *gaze = (HeroGaze){ .is_led = true,
                            .left_rad = remainderf(atan2f(way.y, way.x) - gait->heading_rad, TAU_F),
                            .up_rad = atan2f(way.z, vec2_len((Vec2){ way.x, way.y })) };
    } else if (shy->leads_gaze) { /* only one who is led brings her chin back to level */
        *gaze = (HeroGaze){ .is_led = fabsf(gait->look_up_rad) > 0.01f };
    }
    shy->leads_gaze = gaze->is_led;
}

float hero_shy_reach(const HeroShy *shy, Skeleton *body) {
    if (shy->sleeve == 0) {
        return 0;
    }
    const float share = smoothf(0, 1, shy->sleeve);
    const Vec3 head = body->joint[JOINT_HEAD];
    const Vec3 way = vec3_sub(shy->fire, head);
    /* against her breast: ahead and to the left */
    const float ahead = vec3_dot(way, body->chest.fwd), left = vec3_dot(way, body->chest.left);
    const float round = clampf(left / fmaxf(ahead, 0.01f), -ASIDE_MOST, ASIDE_MOST);
    const Vec3 to = vec3_norm(body_axes_vector(&body->chest, (Vec3){ 1, round, 0 }));
    const Vec3 left_of_it = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, to));
    const Vec3 wrist = vec3_add(vec3_add(head, vec3_scale(to, BEFORE_FACE_M)),
                                vec3_add(vec3_scale(left_of_it, TO_HER_LEFT_M),
                                         (Vec3){ 0, 0, -UNDER_BRIM_M }));
    const ArmGoal goal = {
        .wrist = wrist,
        .fingers = vec3_norm(vec3_add(vec3_scale(left_of_it, -1), (Vec3){ 0, 0, 0.45f })),
        .pole = vec3_add(left_of_it, (Vec3){ 0, 0, -0.6f }),
        .share = share,
        .palm = to,
    };
    skeleton_reach(body, SIDE_LEFT, &goal);
    return share;
}

bool hero_shy_minds(const HeroShy *shy) {
    return shy->minds_s > 0;
}
