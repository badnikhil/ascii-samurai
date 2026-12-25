/* fight_hands: hands of limited strength pull at the hilt. Where they want it says the move, or in
 * a parry the blade that comes; the sword goes after them as a weight on two springs. */
#include "fighter_parts.h"
#include "physics_constants.h"
#include "rotation.h"

#define HANDS_KG 1.0f     /* both, with what of the forearms goes along */
#define HANDS_RADPS 38.0f /* how stiff the arms are: of the springs that pull at the hilt */
#define HANDS_MPS2 170.0f /* and what they can do at most */
#define HANDS_MOST_MPS 7.5f
#define TURNS_RADPS2 420.0f
#define TURNS_MOST_RADPS 32.0f
#define FIRM_REELING 0.35f
#define FIRM_PRESSED 0.6f
#define LEFT_HAND_PER_S 2.2f
#define ROD_BALANCE 0.6f /* a blade is lighter to its tip than a rod */
/* a parry: his blade across the other's strong part, then he beats it back */
#define PARRY_STRONG 0.65f  /* of that blade, from its guard */
#define PARRY_WITH 0.30f    /* of his own */
#define PARRY_FROM_MPS 2.0f /* what comes slower he waits for */
#define PARRY_AHEAD_S 0.05f
#define PARRY_MEETS_M 0.03f
#define PARRY_BEATS_M 0.14f
#define PARRY_NEAR_M 0.34f /* from his neck, for arms like hers */
#define PARRY_FAR_M 0.62f
#define PARRY_BESIDE_M 0.36f
#define PARRY_LOW_M 0.35f
#define PARRY_HIGH_M 0.36f
#define PARRY_FWD 0.35f /* the point goes ahead and up, against 1 across */
#define PARRY_UP 0.55f

static KatanaPose where_hands_go(const Fight *fight, int32_t which);
static KatanaPose parry_pose(const Fight *fight, int32_t which);
static void hands_pull(Fighter *f, const KatanaPose *wants, float dt_s);
static void hands_hold(Fighter *f, float dt_s);
static KatanaPose towards_sheath(const Fighter *f, const KatanaPose *from);

void fighter_hands_move(Fight *fight, int32_t which, float dt_s) {
    Fighter *f = &fight->all[which];
    if (f->make.legend) {
        hands_hold(f, dt_s);
        return;
    }
    const KatanaPose wants = where_hands_go(fight, which);
    hands_pull(f, &wants, dt_s);
}

float fighter_sword_kg(const Fighter *f) {
    return f->make.sword_kg + HANDS_KG;
}

/* about the guard: the sword as a rod, and the hands */
float fighter_sword_turn_kgm2(const Fighter *f) {
    const float all_m = f->make.blade_m + f->make.hilt_m, middle_m = 0.5f * all_m - f->make.hilt_m;
    return f->make.sword_kg * (all_m * all_m / 12 + ROD_BALANCE * middle_m * middle_m) +
           HANDS_KG * HANDS_BACK_M * HANDS_BACK_M;
}

static BodyAxes level_axes(const Fighter *f) { /* ahead of him, to his left, up */
    const float c = cosf(f->face_rad), s = sinf(f->face_rad);
    return (BodyAxes){ { c, s, 0 }, { -s, c, 0 }, { 0, 0, 1 } };
}

KatanaPose fighter_in_world(const Fighter *f, const MovePose *pose) {
    const float size = size_of(f);
    const BodyAxes level = level_axes(f);
    const Vec3 fwd = body_axes_vector(&level, pose->fwd),
               edge = body_axes_vector(&level, pose->edge);
    return (KatanaPose){ vec3_add(f->body.joint[JOINT_NECK],
                                  body_axes_vector(&level, vec3_scale(pose->guard, size))),
                         body_axes_from(vec3_cross(edge, fwd), edge) };
}

MovePose fighter_in_his_frame(const Fighter *f, const KatanaPose *pose) {
    const float size = size_of(f), c = cosf(f->face_rad), s = sinf(f->face_rad);
    const Vec3 off = vec3_scale(vec3_sub(pose->guard, f->body.joint[JOINT_NECK]), 1 / size);
    const Vec3 fwd = pose->axes.fwd, edge = pose->axes.up;
    return (MovePose){ .guard = { c * off.x + s * off.y, -s * off.x + c * off.y, off.z },
                       .fwd = { c * fwd.x + s * fwd.y, -s * fwd.x + c * fwd.y, fwd.z },
                       .edge = { c * edge.x + s * edge.y, -s * edge.x + c * edge.y, edge.z } };
}

static KatanaPose where_hands_go(const Fight *fight, int32_t which) {
    const Fighter *f = &fight->all[which];
    if (f->move == MOVE_PARRY && (f->phase == PHASE_WIND_UP || f->phase == PHASE_CUT) &&
        f->wish.at >= 0 && f->wish.at < fight->count) {
        return parry_pose(fight, which);
    }
    KatanaPose there = fighter_in_world(f, &f->wants);
    there.guard.z += f->run.carried_m;
    return there;
}

/* His blade meets the other's across it with its strong part, then beats it back. */
static KatanaPose parry_pose(const Fight *fight, int32_t which) {
    const Fighter *f = &fight->all[which], *o = &fight->all[f->wish.at];
    const KatanaPose plain = fighter_in_world(f, &f->wants);
    const Vec3 theirs = o->sword.pose.axes.fwd,
               r = vec3_scale(theirs, PARRY_STRONG * o->make.blade_m);
    const Vec3 mps = vec3_add(o->sword.vel_mps, vec3_cross(o->sword.spin_radps, r));
    const float fast = vec3_len(mps);
    if (fast < PARRY_FROM_MPS) {
        return plain;
    }
    const float size = size_of(f);
    const BodyAxes level = level_axes(f);
    const Vec3 neck = f->body.joint[JOINT_NECK];
    const Vec3 off =
        vec3_sub(vec3_add(vec3_add(o->sword.pose.guard, r), vec3_scale(mps, PARRY_AHEAD_S)), neck);
    const Vec3 meets = { clampf(vec3_dot(off, level.fwd), PARRY_NEAR_M * size, PARRY_FAR_M * size),
                         clampf(vec3_dot(off, level.left), -PARRY_BESIDE_M * size,
                                PARRY_BESIDE_M * size),
                         clampf(off.z, -PARRY_LOW_M * size, PARRY_HIGH_M * size) };
    Vec3 across = vec3_cross(theirs, vec3_scale(mps, 1 / fast));
    across = vec3_scale(across, across.z < 0 ? -1.0f : 1.0f);
    const Vec3 fwd = vec3_norm(
        vec3_add(across, vec3_add(vec3_scale(level.fwd, PARRY_FWD), (Vec3){ 0, 0, PARRY_UP })));
    const float beats = f->phase == PHASE_CUT ? f->phase_s / f->phase_long_s : 0;
    const Vec3 back = vec3_scale(mps, -1 / fast);
    const Vec3 at = vec3_add(vec3_add(neck, body_axes_vector(&level, meets)),
                             vec3_scale(back, -PARRY_MEETS_M + PARRY_BEATS_M * beats));
    const Vec3 left = vec3_cross(back, fwd);
    const KatanaPose there = { vec3_sub(at, vec3_scale(fwd, PARRY_WITH * f->make.blade_m)),
                               vec3_len(left) > 0.05f ? body_axes_from(left, back) : plain.axes };
    if (f->phase == PHASE_CUT) {
        return there;
    }
    /* from where the hands were, not in a jump */
    const KatanaPose was = fighter_in_world(f, &f->from);
    const float t = shape_smooth(0, 1, f->phase_s / f->phase_long_s);
    return (KatanaPose){ vec3_lerp(was.guard, there.guard, t),
                         body_axes_from(vec3_lerp(was.axes.left, there.axes.left, t),
                                        vec3_lerp(was.axes.up, there.axes.up, t)) };
}

/* As springs: towards where it should be and how fast that goes, as hard as hands can. */
static void hands_pull(Fighter *f, const KatanaPose *wants, float dt_s) {
    f->grip[SIDE_LEFT] = fminf(f->grip[SIDE_LEFT] + LEFT_HAND_PER_S * dt_s, 1);
    FighterSword *sword = &f->sword;
    const float w = HANDS_RADPS, firm = f->phase == PHASE_REELS ? FIRM_REELING
                                        : f->pressed            ? FIRM_PRESSED
                                                                : 1;
    if (f->pressed) { /* he leans on what stands, he does not beat on it */
        const float stays = 1 - fminf(PRESSED_PER_S * dt_s, 1);
        sword->vel_mps = vec3_scale(sword->vel_mps, stays);
        sword->spin_radps = vec3_scale(sword->spin_radps, stays);
    }
    const Vec3 wants_mps = no_more_than(
        vec3_scale(vec3_sub(wants->guard, f->wants_was.guard), 1 / dt_s), HANDS_MOST_MPS);
    const Vec3 wants_radps = no_more_than(
        vec3_scale(rotation_between(&f->wants_was.axes, &wants->axes), 1 / dt_s), TURNS_MOST_RADPS);
    f->wants_was = *wants;
    const Vec3 off = vec3_sub(wants->guard, sword->pose.guard),
               turn = rotation_between(&sword->pose.axes, &wants->axes);
    const Vec3 pull = vec3_add(vec3_scale(off, firm * w * w),
                               vec3_scale(vec3_sub(wants_mps, sword->vel_mps), 2 * firm * w));
    const Vec3 twist = vec3_add(vec3_scale(turn, firm * w * w),
                                vec3_scale(vec3_sub(wants_radps, sword->spin_radps), 2 * firm * w));
    const float strong = f->make.strength * firm;
    sword->vel_mps =
        vec3_add(sword->vel_mps, vec3_scale(no_more_than(pull, HANDS_MPS2 * strong), dt_s));
    sword->vel_mps = no_more_than(sword->vel_mps, HANDS_MOST_MPS);
    sword->spin_radps =
        vec3_add(sword->spin_radps, vec3_scale(no_more_than(twist, TURNS_RADPS2 * strong), dt_s));
}

/* Hers go where they go: the speed that takes the sword there within this part of a step. */
static void hands_hold(Fighter *f, float dt_s) {
    FighterSword *sword = &f->sword;
    KatanaPose wants = fighter_in_world(f, &f->wants);
    if (f->wish.to_sheath > 0) {
        wants = towards_sheath(f, &wants);
    }
    sword->vel_mps = vec3_scale(vec3_sub(wants.guard, sword->pose.guard), 1 / dt_s);
    sword->spin_radps = vec3_scale(rotation_between(&sword->pose.axes, &wants.axes), 1 / dt_s);
    f->wants_was = wants;
}

Sheath fighter_sheath(const Fighter *f) {
    HeroSword probe = { 0 }; /* it knows where the sheath hangs on her */
    probe.channel[SWORD_SHEATH_TURN] = f->wish.sheath_turn;
    hero_sword_follow(&probe, &f->body, f->sword.pose.guard, &f->sword.pose.axes, false);
    return probe.sheath;
}

/* in line with it, her edge up as she wears it or outward as it lies flat */
static KatanaPose towards_sheath(const Fighter *f, const KatanaPose *from) {
    const Sheath sheath = fighter_sheath(f);
    const Vec3 edge = vec3_lerp(f->body.pelvis.up, f->body.pelvis.left, f->wish.sheath_turn);
    const Vec3 left = vec3_cross(edge, sheath.to_tip);
    const BodyAxes axes = body_axes_from(left, vec3_cross(sheath.to_tip, left));
    const Vec3 guard = vec3_sub(sheath.mouth, vec3_scale(sheath.to_tip, f->wish.out_m));
    const float share = f->wish.to_sheath;
    if (share >= 1) {
        return (KatanaPose){ guard, axes };
    }
    const Vec3 turn = vec3_scale(rotation_between(&from->axes, &axes), share);
    return (KatanaPose){ vec3_lerp(from->guard, guard, share),
                         body_axes_from(rotation_apply(turn, from->axes.left),
                                        rotation_apply(turn, from->axes.up)) };
}
