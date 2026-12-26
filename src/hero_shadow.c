#include "hero_shadow.h"

#include <math.h>

#include "hero_sword_draw.h"

/* half its thickness, in parts of the distance of two columns: they have to overlap, or light falls
 * between them and a sleeve is three threads */
#define SLEEVE_RADIUS 0.6f
#define HAKAMA_ROUND 6         /* rods round a row */
#define HAKAMA_RADIUS 0.46f    /* in parts of the way from the middle to the cloth */
#define ROUND_END 0.7f         /* so much of its radius is taken off the end of a rod at a hem */
#define THREAD_RADIUS_M 0.015f /* of a ribbon and the ends of the sash */

static void cast_body(const Skeleton *body, float alpha, Shadows *shadows);
static void cast_outfit(const HeroCloth *outfit, float alpha, Shadows *shadows);
static void cast_strand(const HeroCloth *outfit, OutfitPart part, float alpha, Shadows *shadows);
static void cast_sleeve(const HeroCloth *outfit, OutfitPart part, float alpha, Shadows *shadows);
static void cast_hakama(const HeroCloth *outfit, float alpha, Shadows *shadows);
static Vec3 drawn_in(Vec3 end, Vec3 other, float radius_m);
static void cast_sword(const HeroSword *sword, float alpha, Shadows *shadows);
static void cast_oval(Shadows *shadows, const BodyAxes *axes, Vec3 middle, Vec3 half);

void hero_cast_shadow(const HeroFigure *her, float alpha, Shadows *shadows) {
    cast_body(&her->gait->body, alpha, shadows);
    cast_outfit(her->outfit, alpha, shadows);
    cast_sword(her->sword, alpha, shadows);
}

static void cast_body(const Skeleton *body, float alpha, Shadows *shadows) {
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

static void cast_outfit(const HeroCloth *outfit, float alpha, Shadows *shadows) {
    for (int32_t part = 0; part <= OUTFIT_HAKAMA; part++) { /* the flat views have no scarf */
        if (part == OUTFIT_HAKAMA) {
            cast_hakama(outfit, alpha, shadows);
        } else if (part == OUTFIT_SLEEVE_LEFT || part == OUTFIT_SLEEVE_RIGHT) {
            cast_sleeve(outfit, part, alpha, shadows);
        } else {
            cast_strand(outfit, part, alpha, shadows);
        }
    }
}

/* two links at a time: it hangs in wide curves */
static void cast_strand(const HeroCloth *outfit, OutfitPart part, float alpha, Shadows *shadows) {
    const ClothPiece *piece = &outfit->cloth.pieces[part];
    const int32_t end = piece->rows - 1;
    const float thickest_m = part == OUTFIT_TAIL ? HERO_TAIL_RADIUS_M : 0;
    for (int32_t row = 0; row < end; row += 2) {
        const int32_t to = row + 2 < end ? row + 2 : end;
        const float down = (float)row / (float)end, down_to = (float)to / (float)end;
        shadow_add_rod(shadows, hero_cloth_at(outfit, piece->first + row, alpha),
                       fmaxf(hero_strand_radius_m(thickest_m, down), THREAD_RADIUS_M),
                       hero_cloth_at(outfit, piece->first + to, alpha),
                       fmaxf(hero_strand_radius_m(thickest_m, down_to), THREAD_RADIUS_M));
    }
}

/* a rod from its seam to its hem between each two columns; the round ends stay inside */
static void cast_sleeve(const HeroCloth *outfit, OutfitPart part, float alpha, Shadows *shadows) {
    const ClothPiece *piece = &outfit->cloth.pieces[part];
    const int32_t hem = piece->first + (piece->rows - 1) * piece->cols;
    for (int32_t col = 0; col + 1 < piece->cols; col++) {
        const Vec3 up = hero_cloth_at(outfit, piece->first + col, alpha);
        const Vec3 up_on = hero_cloth_at(outfit, piece->first + col + 1, alpha);
        const Vec3 low = hero_cloth_at(outfit, hem + col, alpha);
        const Vec3 low_on = hero_cloth_at(outfit, hem + col + 1, alpha);
        const float up_m = vec3_len(vec3_sub(up_on, up)) * SLEEVE_RADIUS;
        const float low_m = vec3_len(vec3_sub(low_on, low)) * SLEEVE_RADIUS;
        const Vec3 a = vec3_lerp(up, up_on, 0.5f), b = vec3_lerp(low, low_on, 0.5f);
        shadow_add_rod(shadows, drawn_in(a, b, up_m), up_m, drawn_in(b, a, low_m), low_m);
    }
}

/* Filled and not a ring of threads: in each row HAKAMA_ROUND balls, from the middle of
 * the ring nearly to the cloth, and rods from row to row. */
static void cast_hakama(const HeroCloth *outfit, float alpha, Shadows *shadows) {
    const ClothPiece *piece = &outfit->cloth.pieces[OUTFIT_HAKAMA];
    Vec3 middle_above = { 0, 0, 0 };
    for (int32_t row = 0; row < piece->rows; row++) {
        const int32_t first = piece->first + row * piece->cols;
        Vec3 middle = { 0, 0, 0 };
        for (int32_t col = 0; col < piece->cols; col++) {
            middle = vec3_add(middle, hero_cloth_at(outfit, first + col, alpha));
        }
        middle = vec3_scale(middle, 1 / (float)piece->cols);
        for (int32_t col = 0; col < piece->cols && row > 0; col += piece->cols / HAKAMA_ROUND) {
            const Vec3 up = hero_cloth_at(outfit, first - piece->cols + col, alpha);
            const Vec3 low = hero_cloth_at(outfit, first + col, alpha);
            const float up_m = vec3_len(vec3_sub(up, middle_above)) * HAKAMA_RADIUS;
            const float low_m = vec3_len(vec3_sub(low, middle)) * HAKAMA_RADIUS;
            const Vec3 a = vec3_lerp(middle_above, up, HAKAMA_RADIUS);
            Vec3 b = vec3_lerp(middle, low, HAKAMA_RADIUS);
            /* straight up at the hem, so that it stays as wide from above */
            b.z += row + 1 == piece->rows ? ROUND_END * low_m : 0;
            shadow_add_rod(shadows, a, up_m, b, low_m);
        }
        middle_above = middle;
    }
}

/* the end of a rod so far towards the other one that its ball sticks out by little */
static Vec3 drawn_in(Vec3 end, Vec3 other, float radius_m) {
    const float long_m = fmaxf(vec3_len(vec3_sub(other, end)), 1e-3f);
    return vec3_lerp(end, other, fminf(ROUND_END * radius_m / long_m, 0.5f));
}

static void cast_sword(const HeroSword *sword, float alpha, Shadows *shadows) {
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
