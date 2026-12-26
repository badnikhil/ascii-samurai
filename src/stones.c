#include "stones.h"

#include <math.h>

#include "fnv.h"
#include "physics_constants.h"

#define STONE_MASS_KG 1.4f /* granite, 2700 kg/m^3 */
/* two metre-sized granite spheres meeting at 1.5 m/s: 0.83 (Durda and others, Icarus 211, 2011) */
#define STONE_RESTITUTION 0.83f
#define STONE_FRICTION 0.65f
#define HAND_HEIGHT_M 1.5f  /* above the thrower's feet */
#define HAND_GAP_M 0.01f    /* between the thrower and the stone when it leaves the hand */
#define THROW_MIN_MPS 4.0f  /* a tap: a toss of about 3 m */
#define THROW_MAX_MPS 12.0f /* a hard throw of a stone this heavy: about 16 m */
#define FULL_CHARGE_S 1.0f
#define SIN_45 0.70710678f

#define MAP_CPM 2.0f      /* below this many cells per metre it is a map, which shows no stones */
#define SHADE_LIGHT 0.38f /* of the colour, on the side away from the light */

static const Rgb GRANITE = { 78, 80, 85 };
/* the light on the ground: from the south, half as much from the west, and from above */
static const Vec3 LIGHT = { -0.29f, -0.59f, 0.75f };

static void draw_stone(Grid *fine, const ViewFrame *frame, Vec3 centre, float brightness);
static float light_on(const ViewFrame *frame, Vec2 from_middle);
static int32_t stones_lying(const Stones *s);

bool stones_add(Stones *s, Bodies *bodies, Vec3 from, Vec3 vel_mps) {
    const BodySpawn size = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
    return stones_add_as(s, bodies, &size, vel_mps);
}

bool stones_add_as(Stones *s, Bodies *bodies, const BodySpawn *size, Vec3 vel_mps) {
    BodyId *slot = &s->ids[s->thrown % STONES_MAX];
    BodySpawn stone = *size;
    stone.vel_mps = vel_mps;
    stone.restitution = STONE_RESTITUTION;
    stone.friction = STONE_FRICTION;
    if (s->thrown >= STONES_MAX) {
        bodies_remove(bodies, *slot);
    }
    BodyId id = bodies_add(bodies, &stone);
    if (id != BODY_NONE) {
        *slot = id;
        s->thrown++;
    }
    return id != BODY_NONE;
}

void stones_throw(Stones *s, const StoneThrow *how, Bodies *bodies, const Colliders *colliders) {
    const Entity *thrower = how->thrower;
    float charge = clampf(how->charge_s / FULL_CHARGE_S, 0, 1);
    float each_way_mps = lerpf(THROW_MIN_MPS, THROW_MAX_MPS, charge) * SIN_45;
    float arm_m = thrower->radius_m + STONE_RADIUS_M + HAND_GAP_M;
    ShapePath reach = { { thrower->pos.x, thrower->pos.y, thrower->pos.z + HAND_HEIGHT_M },
                        { how->aim.x * arm_m, how->aim.y * arm_m, 0 },
                        STONE_RADIUS_M };
    ColliderHit in_the_way;
    float share = colliders_sweep(colliders, &reach, 0, &in_the_way) ? in_the_way.share : 1;
    Vec3 hand = vec3_add(reach.from, vec3_scale(reach.by, share));
    Vec3 vel_mps = { how->aim.x * each_way_mps, how->aim.y * each_way_mps, each_way_mps };
    stones_add(s, bodies, hand, vec3_add(vel_mps, thrower->vel));
}

uint32_t stones_hash(const Stones *s) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &s->thrown, sizeof s->thrown);
    return fnv1a_bytes(hash, s->ids, (size_t)stones_lying(s) * sizeof *s->ids);
}

void stones_draw_topdown(const Stones *s, const Bodies *bodies, const ViewFrame *frame,
                         ViewOut *out) {
    for (int32_t i = 0; i < stones_lying(s) && frame->cpm > MAP_CPM; i++) {
        draw_stone(&out->fine, frame, bodies_pos_at(bodies, s->ids[i], frame->alpha), 1);
    }
}

void stones_draw_side(const Stones *s, const Bodies *bodies, const ViewFrame *frame, ViewOut *out) {
    for (int32_t i = 0; i < stones_lying(s); i++) {
        const Vec3 centre = bodies_pos_at(bodies, s->ids[i], frame->alpha);
        const Vec3 foot = { centre.x, centre.y, centre.z - STONE_RADIUS_M };
        const SlabLook look = view_slab_look(frame, foot, 2 * STONE_RADIUS_M);
        if (look.slab != SLAB_OUT) { /* never a ghost: it is too small to hide anything */
            draw_stone(&out->fine, frame, centre, look.slab == SLAB_FAR ? look.brightness : 1);
        }
    }
}

/* A ball, column by column from its upper edge to its lower one; the upper cells are filled to an
 * eighth, so that it is round and glides. It is one cell at least. */
static void draw_stone(Grid *fine, const ViewFrame *frame, Vec3 centre, float brightness) {
    const ScreenPos at = view_project(frame, centre);
    const float middle_col = at.col * FINE_SCALE, middle_row = at.row * FINE_SCALE;
    const float rows_per_m = hypotf(frame->row_per_y_m, frame->row_per_z_m) * FINE_SCALE;
    const float half_cols = fmaxf(STONE_RADIUS_M * frame->cpm * FINE_SCALE, 0.5f);
    const float half_rows = fmaxf(STONE_RADIUS_M * rows_per_m, 0.5f);
    for (int32_t col = floor_to_i32(middle_col - half_cols); col <= middle_col + half_cols; col++) {
        const float across = ((float)col + 0.5f - middle_col) / half_cols;
        if (across < -1 || across >= 1) {
            continue;
        }
        const float half = half_rows * sqrtf(1 - across * across);
        const float top = middle_row - half, bottom = fmaxf(middle_row + half, top + 1);
        for (int32_t row = floor_to_i32(top); (float)row + 0.7f < bottom; row++) {
            const int32_t eighths = (int32_t)(8 * ((float)row + 1 - top) + 0.5f);
            const CellPos cell = { col, row };
            if (eighths < 1) {
                continue;
            }
            const int32_t glyph = GLYPH_BLOCK_1 + (eighths < 8 ? eighths : 8) - 1;
            const float up = clampf((middle_row - (float)row - 0.5f) / half_rows, -1, 1);
            const float light = light_on(frame, (Vec2){ across, up }) * brightness;
            /* where its upright axis is on this row, but its foot on the rows below that */
            const float up_m =
                fmaxf(up * half_rows / (frame->row_per_z_m * FINE_SCALE), -STONE_RADIUS_M);
            grid_put_flagged(fine, cell, at.depth_m + up_m * frame->depth_per_z_m,
                             (FlaggedCell){ cell_glyph((uint8_t)glyph, rgb_scaled(GRANITE, light)),
                                            CELL_SOLID });
        }
    }
}

/* on the ball where the view meets it; from_middle: in radii, y up the picture */
static float light_on(const ViewFrame *frame, Vec2 from_middle) {
    const float length = hypotf(frame->row_per_y_m, frame->row_per_z_m);
    const float north = frame->row_per_y_m / length, up = frame->row_per_z_m / length;
    const float beside = vec2_len(from_middle);
    const Vec2 at = beside > 1 ? vec2_scale(from_middle, 1 / beside) : from_middle;
    const float to_eye = sqrtf(fmaxf(1 - vec2_dot(at, at), 0));
    const Vec3 normal = { at.x, at.y * north - to_eye * up, at.y * up + to_eye * north };
    return lerpf(SHADE_LIGHT, 1, fmaxf(vec3_dot(normal, LIGHT), 0));
}

static int32_t stones_lying(const Stones *s) {
    return s->thrown < STONES_MAX ? s->thrown : STONES_MAX;
}
