#include "hero_sword_place.h"

#include "hero_hat.h"
#include "hero_shape.h"
#include "hero_sword_axes.h"

/* the sheath in her sash at the left hip, (forward, left, up) from the pelvis, turning with it: as
 * she wears it, and drawn back and laid flat for the draw */
static const Sheath SHEATH_WORN = { { 0.10f, 0.150f, 0.185f }, { -0.779f, 0.120f, -0.616f } };
/* the way she wears it when she learnt from swordsmen: its mouth at the lower edge of the sash, and
 * steep, so that her hand finds it by her hip */
static const Sheath SHEATH_STEEP = { { 0.150f, 0.140f, 0.170f }, { -0.690f, 0.170f, -0.704f } };
static const Sheath SHEATH_FLAT = { { -0.08f, 0.170f, 0.185f }, { -0.870f, 0.480f, -0.113f } };
static const Vec3 EDGE_WORN = { 0, 0, 1 }; /* a katana is worn edge up */
static const Vec3 EDGE_FLAT = { 0.48f, 0.87f, 0 };
/* on its way home the back of the blade lies on the hand at the mouth: out to her left, level */
static const Vec3 LIES_ACROSS = { 0.30f, 0.95f, 0.10f };

/* The slope she stands on, over so far each way: the length of her lunge. A low cut goes along it
 * up to 20 degrees; on a steeper one her arms and knees would not take the hilt there. */
#define FEELS_SLOPE_M 0.5f
#define FOLLOWS_SLOPE 0.364f

#define OVER_HAT_M 0.05f    /* the blade passes so far over it */
#define HAT_FEELS_M 0.06f   /* and begins to give way so much earlier */
#define UNDER_BRIM_M 0.18f  /* what is so far under its rim does not come through it */
#define HAT_ROUNDS 6
#define HAT_LOOKS 16 /* places along the blade */
#define HANDS_LIFT 0.6f /* of the way that the blade is missing; the rest is a turn of her wrists */

static float missing_over_hat(const FormFrame *hat, Vec3 at);
static SwordHold hold_in_line(const HeroSword *sword, const Skeleton *body);

static SwordHold hold_raised(SwordHold hold, float raise_rad);

SwordHold hero_sword_wanted_hold(const HeroSword *sword, const Skeleton *body) {
    const SwordMove *move = hero_sword_move(sword, sword->move);
    const float *channel = sword->channel;
    if (move->moment) {
        return hold_raised(hero_sword_moment(move, sword->time_s).hold, sword->raised_rad);
    }
    return move->in_line
               ? hold_in_line(sword, body)
               : hero_sword_move_hold(move,
                                      (SwordPlace){ move->from_deg * RAD_PER_DEG,
                                                    channel[SWORD_ARM], channel[SWORD_REACH],
                                                    channel[SWORD_BLADE] + sword->raised_rad },
                                      &body->chest, &sword->ground);
}

Sheath hero_sword_sheath_now(const HeroSword *sword, const Skeleton *body) {
    const float turn = sword->channel[SWORD_SHEATH_TURN];
    const Sheath *worn = sword->moves ? &SHEATH_STEEP : &SHEATH_WORN;
    const Vec3 mouth = vec3_lerp(worn->mouth, SHEATH_FLAT.mouth, turn);
    const Vec3 to_tip = vec3_norm(vec3_lerp(worn->to_tip, SHEATH_FLAT.to_tip, turn));
    return (Sheath){ vec3_add(body->joint[JOINT_PELVIS], body_axes_vector(&body->pelvis, mouth)),
                     body_axes_vector(&body->pelvis, to_tip) };
}

SwordGround hero_sword_ground_under(const Skeleton *body, const Terrain *terrain) {
    const Vec3 at = body->joint[JOINT_PELVIS];
    const float per_m = 1 / (2 * FEELS_SLOPE_M);
    Vec2 slope = { (terrain_height(terrain, at.x + FEELS_SLOPE_M, at.y) -
                    terrain_height(terrain, at.x - FEELS_SLOPE_M, at.y)) *
                       per_m,
                   (terrain_height(terrain, at.x, at.y + FEELS_SLOPE_M) -
                    terrain_height(terrain, at.x, at.y - FEELS_SLOPE_M)) *
                       per_m };
    slope = vec2_scale(slope, fminf(1, FOLLOWS_SLOPE / fmaxf(vec2_len(slope), 1e-6f)));
    const Vec3 up = vec3_norm((Vec3){ -slope.x, -slope.y, 1 });
    const Vec3 soil = { at.x, at.y, terrain_height(terrain, at.x, at.y) };
    const Vec3 shoulders = vec3_sub(hero_shoulders_middle(body), soil);
    return (SwordGround){ up, shoulders.z - vec3_dot(shoulders, up) };
}

SwordHold hero_sword_free_hold(SwordPlace place) {
    const float from_rad = place.from_rad, arm_rad = place.arm_rad, blade_rad = place.blade_rad;
    const Vec3 ahead = { 1, 0, 0 }, side = { 0, -cosf(from_rad), sinf(from_rad) };
    const Vec3 arm = vec3_add(vec3_scale(ahead, cosf(arm_rad)), vec3_scale(side, sinf(arm_rad)));
    const Vec3 blade =
        vec3_add(vec3_scale(ahead, cosf(blade_rad)), vec3_scale(side, sinf(blade_rad)));
    /* the way the blade goes as its angle falls */
    const Vec3 edge =
        vec3_sub(vec3_scale(ahead, sinf(blade_rad)), vec3_scale(side, cosf(blade_rad)));
    const Vec3 palm = vec3_scale(arm, place.reach_m);
    return (SwordHold){ vec3_add(palm, vec3_scale(blade, RIGHT_GRIP_M)), axes_along(blade, edge) };
}

SwordHold hero_sword_move_hold(const SwordMove *move, SwordPlace place, const BodyAxes *chest,
                               const SwordGround *ground) {
    SwordHold hold = hero_sword_free_hold(place);
    if (move->hands_low_m == 0) {
        return hold;
    }
    const Vec3 upright = { 0, 0, 1 }; /* within the frame that lies along the ground */
    const Vec3 fwd = vec3_cross((Vec3){ chest->left.x, chest->left.y, 0 }, ground->up);
    const BodyAxes level = body_axes_from(vec3_cross(ground->up, fwd), ground->up);
    const Vec3 blade = hold.axes.fwd, palm = vec3_sub(hold.base, vec3_scale(blade, RIGHT_GRIP_M));
    const float across = sqrtf(1 - move->point_low * move->point_low);
    const Vec3 hangs = vec3_sub(vec3_scale(blade, across), vec3_scale(upright, move->point_low));
    hold.axes = axes_along(hangs, hold.axes.up);
    const Vec3 low = vec3_sub(palm, vec3_scale(upright, move->hands_low_m - ground->nearer_m));
    const BodyAxes axes = axes_from_within(&level, &hold.axes);
    const Vec3 base = vec3_add(low, vec3_scale(hangs, RIGHT_GRIP_M));
    return (SwordHold){ against(chest, body_axes_vector(&level, base)),
                        axes_against(chest, &axes) };
}

SwordHold hero_sword_first_hold(const SwordMove *move, float raise_rad) {
    if (move->moment) {
        return hold_raised(move->moment[0].hold, raise_rad);
    }
    const float *first = move->keys[0].channel;
    return hero_sword_free_hold((SwordPlace){ move->from_deg * RAD_PER_DEG,
                                              first[SWORD_ARM] * RAD_PER_DEG, first[SWORD_REACH],
                                              first[SWORD_BLADE] * RAD_PER_DEG + raise_rad });
}

SwordMoment hero_sword_moment(const SwordMove *move, float time_s) {
    const float last = (float)(move->moments - 1);
    const float at = clampf(move->then == MOVE_GUARD && move->over_s == 0
                                ? fmodf(fmaxf(time_s, 0), last * MOMENT_S) / MOMENT_S
                                : time_s / MOMENT_S,
                            0, last);
    const int32_t i = (int32_t)fminf(at, last - 1);
    const SwordMoment *a = &move->moment[i], *b = a + 1;
    const float share = at - (float)i;
    return (SwordMoment){
        { vec3_lerp(a->hold.base, b->hold.base, share),
          axes_along(vec3_lerp(a->hold.axes.fwd, b->hold.axes.fwd, share),
                     vec3_lerp(a->hold.axes.up, b->hold.axes.up, share)) },
        lerpf(a->pelvis_rad, b->pelvis_rad, share),
        lerpf(a->chest_rad, b->chest_rad, share),
        lerpf(a->lean, b->lean, share),
    };
}

/* about her hand on the hilt */
static SwordHold hold_raised(SwordHold hold, float raise_rad) {
    if (raise_rad == 0) {
        return hold;
    }
    const Vec3 palm = vec3_sub(hold.base, vec3_scale(hold.axes.fwd, RIGHT_GRIP_M));
    hold.axes = axes_turned(&hold.axes, (Vec3){ 0, -raise_rad, 0 });
    hold.base = vec3_add(palm, vec3_scale(hold.axes.fwd, RIGHT_GRIP_M));
    return hold;
}

SwordHold hero_sword_over_hat(const Skeleton *body, SwordHold hold) {
    const FormFrame skull = { body->joint[JOINT_HEAD], body->head, { 0, 0, 0 } };
    const FormFrame hat = hero_hat_frame(&skull, NULL, 0);
    for (int32_t round = 0; round < HAT_ROUNDS; round++) {
        float sum = 0, lift_m = 0, turn_rad = 0; /* means: what misses most counts most */
        for (int32_t i = 0; i <= HAT_LOOKS; i++) {
            const float along_m = BLADE_M * (float)i / HAT_LOOKS;
            const float missing_m = missing_over_hat(
                &hat, vec3_add(hold.base, vec3_scale(hold.axes.fwd, along_m)));
            const float from_hand_m = along_m + RIGHT_GRIP_M;
            sum += missing_m;
            lift_m += missing_m * missing_m * HANDS_LIFT;
            turn_rad += missing_m * missing_m * (1 - HANDS_LIFT) / fmaxf(from_hand_m, 0.2f);
        }
        if (sum <= 0) {
            break;
        }
        const Vec3 palm = vec3_sub(hold.base, vec3_scale(hold.axes.fwd, RIGHT_GRIP_M));
        const Vec3 up_from_blade = vec3_cross(hold.axes.fwd, hat.axes.up);
        hold.axes = axes_turned(&hold.axes, vec3_scale(up_from_blade, turn_rad / sum));
        hold.base = vec3_add(vec3_add(palm, vec3_scale(hold.axes.fwd, RIGHT_GRIP_M)),
                             vec3_scale(hat.axes.up, lift_m / sum));
    }
    return hold;
}

/* metres that a place of the blade has to rise */
static float missing_over_hat(const FormFrame *hat, Vec3 at) {
    const Vec3 in_hat = against(&hat->axes, vec3_sub(at, hat->at));
    const float out_m = hypotf(in_hat.x, in_hat.y), rim_up_m = HAT_APEX_M - HAT_DEEP_M;
    const float deep_m = HAT_APEX_M - hero_hat_down_m(out_m) + OVER_HAT_M + HAT_FEELS_M - in_hat.z;
    const float missing_m =
        shape_smooth(0, HAT_FEELS_M, deep_m) * fmaxf(deep_m - 0.5f * HAT_FEELS_M, 0);
    return missing_m * shape_smooth(HAT_RADIUS_M + 0.10f, HAT_RADIUS_M, out_m) *
           shape_smooth(rim_up_m - UNDER_BRIM_M, rim_up_m, in_hat.z);
}

Vec3 hero_shoulders_middle(const Skeleton *body) {
    return vec3_lerp(body->joint[JOINT_SHOULDER + SIDE_LEFT],
                     body->joint[JOINT_SHOULDER + SIDE_RIGHT], 0.5f);
}

static SwordHold hold_in_line(const HeroSword *sword, const Skeleton *body) {
    const Sheath sheath = hero_sword_sheath_now(sword, body);
    const Vec3 worn = body_axes_vector(&body->pelvis, EDGE_WORN);
    const Vec3 flat = body_axes_vector(&body->pelvis, EDGE_FLAT);
    const Vec3 edge = vec3_lerp(worn, flat, sword->channel[SWORD_SHEATH_TURN]);
    const Vec3 across = body_axes_vector(&body->pelvis, LIES_ACROSS);
    const Vec3 off = vec3_scale(vec3_norm(vec3_cross(sheath.to_tip, across)),
                                sword->channel[SWORD_BLADE]);
    const BodyAxes axes =
        axes_along(rotation_apply(off, sheath.to_tip), rotation_apply(off, edge));
    const Vec3 base = vec3_sub(sheath.mouth, vec3_scale(axes.fwd, sword->channel[SWORD_OUT]));
    return (SwordHold){ against(&body->chest, vec3_sub(base, hero_shoulders_middle(body))),
                        axes_against(&body->chest, &axes) };
}
