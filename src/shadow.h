/* shadow: what stands in the way of the sun, or of the moon when it is the stronger light. Each
 * display frame the view collects it here (view_shadows.h) and the renderer works out for every
 * cell how much of that light arrives there (glr_shadow.c). A shadow takes away nothing but the
 * direct light; how much that is of the whole is GlrGrade.shade.
 *
 * To give something a shadow add its form each frame, in one of two ways: a rod, a row of balls
 * between two points, for limbs, blades, twigs, strands; or a Shape, as the colliders have it. All
 * colliders cast one without being asked. The land casts its own. */
#ifndef SHADOW_H
#define SHADOW_H
#include <stdbool.h>
#include <stdint.h>

#include "shape.h"
#include "vec.h"

#define SHADOW_CASTERS_MAX 256 /* the renderer looks at all of them for every cell */

typedef struct { /* as the shader reads it */
    float a[4];  /* rod: one end and the radius there. Shape: at.x, at.y, z0, z1 */
    float b[4];  /* rod: the other end. Shape: half_m.x, half_m.y, radius_m, SHADOW_IS_SHAPE */
} ShadowCaster;
#define SHADOW_IS_SHAPE -1.0f

typedef struct {
    bool on;       /* false: no light worth a shadow, the rest is not read */
    Vec3 to_light; /* unit */

    const float *posts_m; /* the land: 1 m apart, posts_x * posts_y, row-major; borrowed */
    int32_t posts_x, posts_y;
    uint32_t posts_hash; /* another one: the posts have changed */
    float highest_m;
    float sea_level_m; /* TERRAIN_NO_SEA: there is none */

    ShadowCaster casters[SHADOW_CASTERS_MAX];
    int32_t count, hero_count; /* the first hero_count are hers: they do not darken herself */
    Vec3 hero_middle;          /* all of hers lie in this ball */
    float hero_radius_m;

    /* the world point of a cell of the figure grid: corner + col * per_col + row * per_row +
     * depth_m * per_depth */
    Vec3 corner, per_col, per_row, per_depth;
    float cell_m; /* how wide such a cell is */
    Vec3 focus;   /* her feet */
    bool is_cut;  /* the side view, whose ground ends at focus.y */
} Shadows;

/* When there is no room for all, those nearest to `focus` stay, and everything of hers. */
void shadow_add_rod(Shadows *shadows, Vec3 a, float radius_a_m, Vec3 b, float radius_b_m);
void shadow_add_shape(Shadows *shadows, const Shape *shape);
/* All added so far are the hero's. Everything of hers comes before it: body, clothes, sword. */
void shadow_end_hero(Shadows *shadows);
#endif
