/* fighter_parts: what the files of a fighter share among themselves; nobody else includes it.
 * fighter.c leads him through a step, fight_body.c carries him, fight_hands.c pulls at the hilt,
 * fight_solid.c lets nothing into anything, fight_touch.c is what the steel gives back,
 * fight_down.c is he on the ground, fight_disarm.c the sword out of his hands. */
#ifndef FIGHTER_PARTS_H
#define FIGHTER_PARTS_H
#include "fighter.h"
#include "hero_shape.h"

#define HER_ARM_M (UPPER_ARM_M + FOREARM_M + 0.5f * HAND_M)
#define ARM_MOST 0.985f    /* of its length: never quite straight */
#define HANDS_BACK_M 0.14f /* behind the guard, on average */
#define HIPS_HIGH 0.895f   /* of standing upright */
#define BODIES_APART_M 0.56f
#define APART_SHARE 0.02f /* of what lacks to that, in a part of a step: a shove, no jump */
#define REELS_S 0.42f
#define PRESSED_PER_S 40.0f /* so fast he stops against what stands */
/* he takes his sword up again: the body goes first, the hand comes with it */
#define BENDS_S 0.20f
#define REACHES_S 0.42f
#define DRAWS_S 0.24f

typedef struct { /* what one goes back to when a part of a step is not taken */
    Vec3 hips, hips_mps;
    float face_rad, chest_rad;
    Vec2 lean;
    FighterSword sword;
    FighterFoot foot[SIDE_COUNT];
    MovePose wants;
} FighterBefore;

typedef struct {
    FighterBefore of[FIGHTERS_MAX];
    Vec3 joint[FIGHTERS_MAX][JOINT_COUNT];
    SteelFighter steel[FIGHTERS_MAX];
} FightBefore;

static inline float angle_to(float from_rad, float to_rad) {
    return remainderf(to_rad - from_rad, TAU_F);
}

static inline Vec3 no_more_than(Vec3 v, float most) {
    const float is = vec3_len(v);
    return is > most ? vec3_scale(v, most / is) : v;
}

/* of his time against hers */
static inline float pace_of(const Fighter *f) {
    return f->make.legend ? 1 : 1 - clampf(f->wish.slow, 0, 0.98f);
}

/* from the shoulder to the middle of a fist */
static inline float arm_m_of(const Fighter *f) {
    const BodyBuild *b = &f->make.build;
    return b->upper_arm_m + b->forearm_m + 0.5f * b->hand_m;
}

/* his arms against hers */
static inline float size_of(const Fighter *f) {
    return arm_m_of(f) / HER_ARM_M;
}

/* how fast his hips go that way */
static inline float goes_mps(const Fighter *f, Vec2 way) {
    return f->hips_mps.x * way.x + f->hips_mps.y * way.y;
}

/* so high his hips are when he stands there on guard */
static inline Vec3 hips_over(const Fighter *f, const Terrain *terrain, Vec2 at) {
    return (Vec3){ at.x, at.y,
                   terrain_height(terrain, at.x, at.y) + HIPS_HIGH * f->make.build.hip_m };
}

/* everybody falls in his own way */
static inline uint32_t fight_fall_seed(const Fight *fight, int32_t which) {
    return fight->seed * 7u + (uint32_t)which;
}

static inline bool is_cutting(const Fighter *f) {
    return f->phase == PHASE_CUT || f->phase == PHASE_THROUGH;
}

/* fighter.c */
void fighter_enter(Fighter *f, FighterPhase phase, float long_s);

/* fight_body.c */
void fighter_body_moves(Fight *fight, int32_t which, const Terrain *terrain, float dt_s);
void fighters_apart(Fight *fight);
void fighter_pose_body(Fighter *f); /* all joints, from the hips, the feet and the sword */

/* fight_hands.c */
KatanaPose fighter_in_world(const Fighter *f, const MovePose *pose);
MovePose fighter_in_his_frame(const Fighter *f, const KatanaPose *pose);
/* they pull at the hilt: for one who is on his feet and has his sword */
void fighter_hands_move(Fight *fight, int32_t which, float dt_s);
float fighter_sword_kg(const Fighter *f); /* with his hands on it */
float fighter_sword_turn_kgm2(const Fighter *f);

/* fight_disarm.c */
void fighter_put_sword(Fighter *f, SwordWhere where);
void fighter_sword_elsewhere(Fight *fight, int32_t which, float dt_s);

/* fight_down.c */
void fighter_falls(Fight *fight, int32_t which, const Terrain *terrain, float dt_s);
void fighter_sword_drops(Fighter *f, float dt_s);

/* fight_solid.c */
SteelFighter fighter_steel(const Fighter *f, const Vec3 was[JOINT_COUNT], const Terrain *terrain,
                           float dt_s);
void fight_remember(FightBefore *before, const Fight *fight, const Terrain *terrain, float part_s);
/* what would have gone into another in this part of a step is as it was before */
void fight_hold_back(Fight *fight, FightBefore *before, const Terrain *terrain, float part_s);

/* fight_touch.c */
void fighter_takes_push(Fighter *f, const SteelFighter *steel);
void fight_give_way(Fight *fight, const SteelFighter steel[], const Terrain *terrain);
void fight_tell(Fight *fight, const FightEvent *event);
#endif
