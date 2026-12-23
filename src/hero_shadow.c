#include "hero_shadow.h"

#include "hero_sword_draw.h"

static void cast_oval(Shadows *shadows, const BodyAxes *axes, Vec3 middle, Vec3 half);

void hero_cast_shadow(const Skeleton *body, float alpha, Shadows *shadows) {
    const BodyPose pose = body_pose_at(body, alpha);
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        const BodyRod *rod = &BODY_RODS[i];
        for (int32_t side = 0; side < body_sides(rod->twice); side++) {
            shadow_add_rod(shadows, body_point(&pose, &rod->a, side), rod->radius_a_m,
                           body_point(&pose, &rod->b, side), rod->radius_b_m);
        }
    }
    for (int32_t i = 0; i < BODY_OVAL_COUNT; i++) {
        const BodyOval *oval = &BODY_OVALS[i];
        for (int32_t side = 0; side < body_sides(oval->twice); side++) {
            cast_oval(shadows, &pose.axes[oval->middle.turn],
                      body_point(&pose, &oval->middle, side), oval->half);
        }
    }
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        const BodyStack *stack = &BODY_STACKS[i];
        const BodyAxes *axes = &pose.axes[stack->turn];
        for (int32_t k = 0; k < stack->count; k++) {
            const BodySlice s = stack->slices[k];
            const Vec3 middle = vec3_add(pose.joint[stack->joint],
                                         body_axes_vector(axes, (Vec3){ s.fwd_m, 0, s.up_m }));
            cast_oval(shadows, axes, middle, (Vec3){ s.half_fwd_m, s.half_left_m, s.half_fwd_m });
        }
    }
}

void hero_cast_sword_shadow(const HeroSword *sword, float alpha, Shadows *shadows) {
    SwordRod rods[SWORD_RODS];
    const int32_t count = hero_sword_rods(sword, alpha, rods);
    for (int32_t i = 0; i < count; i++) {
        shadow_add_rod(shadows, rods[i].a, rods[i].radius_m, rods[i].b, rods[i].radius_m);
    }
}

/* a rod as long as the oval, along the longest of its axes, and as thick as the mean of the others:
 * within 2 cm of its outline for every oval of the table */
static void cast_oval(Shadows *shadows, const BodyAxes *axes, Vec3 middle, Vec3 half) {
    const bool is_wide = half.y >= half.x && half.y >= half.z;
    const bool is_tall = !is_wide && half.z >= half.x;
    const Vec3 along = is_wide ? axes->left : is_tall ? axes->up : axes->fwd;
    const float longest_m = is_wide ? half.y : is_tall ? half.z : half.x;
    const float radius_m = (half.x + half.y + half.z - longest_m) / 2;
    const Vec3 reach = vec3_scale(along, longest_m - radius_m);
    shadow_add_rod(shadows, vec3_sub(middle, reach), radius_m, vec3_add(middle, reach), radius_m);
}
