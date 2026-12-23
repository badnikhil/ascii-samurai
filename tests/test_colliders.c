/* the static colliders: where a point is from a shape, the first touch along a path, and the
 * searches against a look at every one of them */
#include "colliders.h"

#include <math.h>
#include <stdlib.h>

#include "check.h"
#include "rng.h"

#define CAPACITY 512
#define FIELD_M 60.0f
#define RANDOM_QUERIES 1000
#define RANDOM_PATHS 2000
#define MOST_FOUND 512

typedef struct {
    Colliders colliders;
} Field;

static bool field_setup(Field *fixture);
static void field_teardown(Field *fixture);
static void plant(Field *field, int32_t count, Rng *rng);
static Vec3 random_point(Rng *rng);
static int32_t brute_circle(const Colliders *c, Vec2 at, float radius_m, ColliderId *out);
static ColliderHit brute_sweep(const Colliders *c, const ShapePath *path, float shaft_m);

static const SurfaceProps WOOD = { .friction = 0.4f,
                                   .restitution = 0.5f,
                                   .rolling_resistance = 0.02f };

FIXTURE(Field, field_setup, field_teardown)

/* worked out by hand: a post of radius 0.5 and height 2 at (3, 4), a wall 4 x 1 x 2 at the origin
 */
TEST(gap_to_a_post_and_a_wall_is_the_distance_to_the_nearest_point) {
    Shape post = shape_post((Vec3){ 3, 4, 0 }, 0.5f, 2);
    ShapeGap side = shape_gap(&post, (Vec3){ 5, 4, 1 });
    CHECK_NEAR(side.gap_m, 1.5, 1e-6);
    CHECK_NEAR(side.normal.x, 1, 1e-6);
    ShapeGap above = shape_gap(&post, (Vec3){ 3.1f, 4, 2.7f });
    CHECK_NEAR(above.gap_m, 0.7, 1e-6);
    CHECK_NEAR(above.normal.z, 1, 1e-6);
    ShapeGap rim = shape_gap(&post, (Vec3){ 3, 4.5f + 0.3f, 2.4f }); /* 3-4-5 from the rim */
    CHECK_NEAR(rim.gap_m, 0.5, 1e-6);
    CHECK_NEAR(rim.normal.y, 0.6, 1e-6);
    CHECK_NEAR(rim.normal.z, 0.8, 1e-6);

    Shape wall = shape_wall((Vec3){ 0, 0, -1 }, (Vec2){ 2, 0.5f }, 2);
    ShapeGap corner = shape_gap(&wall, (Vec3){ -2.3f, 0.9f, 0 });
    CHECK_NEAR(corner.gap_m, 0.5, 1e-6);
    CHECK_NEAR(corner.normal.x, -0.6, 1e-6);
    CHECK_NEAR(corner.normal.y, 0.8, 1e-6);
    ShapeGap inside = shape_gap(&wall, (Vec3){ 0.5f, -0.4f, 0 }); /* the nearest way out: south */
    CHECK_NEAR(inside.gap_m, -0.1, 1e-6);
    CHECK_NEAR(inside.normal.y, -1, 1e-6);
}

TEST(gap_to_a_ball_and_at_its_very_centre) {
    Shape ball = shape_ball((Vec3){ 1, 2, 3 }, 0.25f);
    ShapeGap at = shape_gap(&ball, (Vec3){ 1, 2 - 0.6f, 3 + 0.8f });
    CHECK_NEAR(at.gap_m, 0.75, 1e-6);
    CHECK_NEAR(at.normal.y, -0.6, 1e-6);
    CHECK_NEAR(shape_gap(&ball, (Vec3){ 1, 2, 3 }).gap_m, -0.25, 1e-6);
    CHECK_NEAR(vec3_len(shape_gap(&ball, (Vec3){ 1, 2, 3 }).normal), 1, 1e-6);
}

/* A ball of radius 0.1 flies east at height 1 towards a post of radius 0.2 at x = 10, 0.18 off
 * its middle: they touch where the centres are 0.3 apart, x = 10 - sqrt(0.09 - 0.0324). */
TEST_F(Field, sweep_stops_where_the_ball_touches_the_post) {
    Shape post = shape_post((Vec3){ 10, 20, 0 }, 0.2f, 3);
    ColliderId id = colliders_add(&fixture->colliders, &post, &WOOD);
    ShapePath path = { { 5, 20.18f, 1 }, { 10, 0, 0 }, 0.1f };
    ColliderHit hit;
    REQUIRE(colliders_sweep(&fixture->colliders, &path, 0, &hit));
    CHECK_INT(hit.id, id);
    CHECK_NEAR(5 + 10 * hit.share, 10 - 0.24, 2 * SHAPE_SINK_M);
    CHECK_NEAR(hit.normal.x, -0.8, 1e-3);
    CHECK_NEAR(hit.normal.y, 0.6, 1e-3);
    path.from.y = 20.301f; /* a millimetre clear of it */
    CHECK(!colliders_sweep(&fixture->colliders, &path, 0, &hit));
    path.from.y = 20.18f; /* over the top */
    path.from.z = 3.101f;
    CHECK(!colliders_sweep(&fixture->colliders, &path, 0, &hit));
}

/* a path that leaves, slides along or ends short of a shape does not hit it */
TEST_F(Field, sweep_ignores_what_it_leaves_or_slides_along) {
    Shape wall = shape_wall((Vec3){ 10, 10, 0 }, (Vec2){ 3, 0.5f }, 2);
    colliders_add(&fixture->colliders, &wall, &WOOD);
    ColliderHit hit;
    Vec3 touching = { 10, 10 + 0.5f + 0.1f, 1 };
    ShapePath along = { touching, { 1, 0, 0 }, 0.1f }, off = { touching, { 0, 1, 0 }, 0.1f };
    ShapePath into = { touching, { 0, -1, 0 }, 0.1f };
    ShapePath short_of = { { 10, 12, 1 }, { 0, -1.39f, 0 }, 0.1f };
    CHECK(!colliders_sweep(&fixture->colliders, &along, 0, &hit));
    CHECK(!colliders_sweep(&fixture->colliders, &off, 0, &hit));
    CHECK(colliders_sweep(&fixture->colliders, &into, 0, &hit));
    CHECK_NEAR(hit.share, 0, 1e-3);
    CHECK(!colliders_sweep(&fixture->colliders, &short_of, 0, &hit));
}

/* out through the top, the farthest way, although the nearest is down; and from just outside in */
TEST_F(Field, sweep_lets_out_what_starts_inside) {
    Shape wall = shape_wall((Vec3){ 10, 10, 0 }, (Vec2){ 3, 0.5f }, 2);
    colliders_add(&fixture->colliders, &wall, &WOOD);
    ColliderHit hit;
    ShapePath out = { { 10, 10, 0.1f }, { 0, 0, 5 }, 0.1f };
    ShapePath deeper = { { 10, 10.55f, 1 },
                         { 0, -1, 0 },
                         0.1f }; /* its rim is in, not its middle */
    CHECK(!colliders_sweep(&fixture->colliders, &out, 0, &hit));
    CHECK(colliders_sweep(&fixture->colliders, &deeper, 0, &hit));
}

/* an upright capsule 1.7 m tall passes under a beam at 2 m, not under one at 1.6 m */
TEST_F(Field, a_capsule_hits_what_only_its_head_reaches) {
    Shape beam = shape_wall((Vec3){ 10, 10, 1.6f }, (Vec2){ 0.1f, 3 }, 0.2f);
    ColliderId id = colliders_add(&fixture->colliders, &beam, &WOOD);
    ShapePath walk = { { 8, 10, 0.3f }, { 4, 0, 0 }, 0.3f };
    ColliderHit hit;
    CHECK(colliders_sweep(&fixture->colliders, &walk, 1.7f - 0.6f, &hit));
    CHECK(!colliders_sweep(&fixture->colliders, &walk, 0, &hit));
    colliders_remove(&fixture->colliders, id);
    beam = shape_wall((Vec3){ 10, 10, 2 }, (Vec2){ 0.1f, 3 }, 0.2f);
    colliders_add(&fixture->colliders, &beam, &WOOD);
    CHECK(!colliders_sweep(&fixture->colliders, &walk, 1.7f - 0.6f, &hit));
}

/* of posts, walls and balls from 1 cm to 6 m across, after a third were taken away again */
TEST_F(Field, circle_query_finds_exactly_what_a_look_at_all_finds) {
    Rng rng;
    rng_seed(&rng, 11);
    plant(fixture, 400, &rng);
    for (ColliderId id = 0; id < 400; id += 3) {
        colliders_remove(&fixture->colliders, id);
    }
    int32_t wrong = 0, found_in_all = 0;
    for (int32_t i = 0; i < RANDOM_QUERIES; i++) {
        ColliderId found[MOST_FOUND], expected[MOST_FOUND];
        Vec3 at = random_point(&rng);
        float radius_m = 5 * rng_unit(&rng);
        int32_t n = colliders_query_circle(&fixture->colliders, (Vec2){ at.x, at.y }, radius_m,
                                           found, MOST_FOUND);
        wrong += n != brute_circle(&fixture->colliders, (Vec2){ at.x, at.y }, radius_m, expected);
        for (int32_t k = 0; k < n; k++) {
            wrong += found[k] != expected[k];
        }
        found_in_all += n;
    }
    CHECK_INT(wrong, 0);
    CHECK(found_in_all > RANDOM_QUERIES);
}

TEST_F(Field, circle_query_keeps_the_lowest_ids_when_there_is_no_room_for_all) {
    for (int32_t i = 0; i < 6; i++) {
        Shape post = shape_post((Vec3){ 10 + 0.1f * (float)i, 10, 0 }, 0.05f, 1);
        colliders_add(&fixture->colliders, &post, &WOOD);
    }
    ColliderId found[4];
    CHECK_INT(colliders_query_circle(&fixture->colliders, (Vec2){ 10, 10 }, 2, found, 4), 4);
    for (int32_t i = 0; i < 4; i++) {
        CHECK_INT(found[i], i);
    }
}

/* up to 30 m long, against a step of a millimetre along the path past every shape */
TEST_F(Field, sweep_finds_exactly_what_a_look_at_all_finds) {
    Rng rng;
    rng_seed(&rng, 12);
    plant(fixture, 300, &rng);
    int32_t wrong = 0, hits = 0;
    for (int32_t i = 0; i < RANDOM_PATHS; i++) {
        Vec3 from = random_point(&rng);
        Vec3 by = { 40 * rng_unit(&rng) - 20, 40 * rng_unit(&rng) - 20, 4 * rng_unit(&rng) - 2 };
        ShapePath path = { from, by, 0.2f * rng_unit(&rng) };
        float shaft_m = i % 2 ? 1.0f : 0.0f;
        ColliderHit hit, expected = brute_sweep(&fixture->colliders, &path, shaft_m);
        colliders_sweep(&fixture->colliders, &path, shaft_m, &hit);
        wrong += hit.id != expected.id || hit.share != expected.share;
        hits += hit.id != COLLIDER_NONE;
    }
    CHECK_INT(wrong, 0);
    CHECK(hits > RANDOM_PATHS / 4);
    CHECK(hits < RANDOM_PATHS);
}

/* The rule that lets the sweep jump: walked in small steps, no path is inside a shape before the
 * share the sweep gives, and it is at the surface there. */
TEST(sweep_never_passes_the_first_contact) {
    Rng rng;
    rng_seed(&rng, 13);
    int32_t hits = 0;
    float worst_before_m = 1, worst_at_m = 0;
    for (int32_t i = 0; i < 600; i++) {
        Shape shapes[] = { shape_post((Vec3){ 0, 0, -1 }, 0.025f, 2),
                           shape_wall((Vec3){ 0, 0, -0.5f }, (Vec2){ 1, 0.1f }, 1),
                           shape_ball((Vec3){ 0, 0, 0 }, 0.4f) };
        const Shape *shape = &shapes[i % 3];
        Vec3 from = { 6 * rng_unit(&rng) - 3, 6 * rng_unit(&rng) - 3, 3 * rng_unit(&rng) - 1.5f };
        Vec3 past = { 0.4f * rng_unit(&rng) - 0.2f, 0.4f * rng_unit(&rng) - 0.2f, 0 };
        ShapePath path = { from, vec3_scale(vec3_sub(past, from), 2), 0.05f };
        if (shape_gap(shape, from).gap_m < path.radius_m) {
            continue;
        }
        Vec3 normal;
        float share = shape_sweep(shape, &path, &normal);
        float until = fminf(share, 1);
        for (int32_t k = 0; k <= 400; k++) {
            Vec3 at = vec3_add(from, vec3_scale(path.by, until * (float)k / 400));
            worst_before_m = fminf(worst_before_m, shape_gap(shape, at).gap_m - path.radius_m);
        }
        if (share <= 1) {
            Vec3 at = vec3_add(from, vec3_scale(path.by, share));
            worst_at_m = fmaxf(worst_at_m, fabsf(shape_gap(shape, at).gap_m - path.radius_m));
            hits++;
        }
    }
    CHECK(hits > 200);
    CHECK_NEAR(worst_before_m, -SHAPE_SINK_M, 1e-5);
    CHECK_NEAR(worst_at_m, SHAPE_SINK_M, 1e-5);
}

TEST_F(Field, a_removed_collider_is_gone_at_once_and_its_id_is_used_again) {
    Shape wall = shape_wall((Vec3){ 20, 20, 0 }, (Vec2){ 5, 0.2f }, 2);
    ColliderId first = colliders_add(&fixture->colliders, &wall, &WOOD);
    ColliderId second = colliders_add(&fixture->colliders, &wall, &WOOD);
    ColliderId found[4];
    CHECK_INT(colliders_query_circle(&fixture->colliders, (Vec2){ 24, 20 }, 1, found, 4), 2);
    colliders_remove(&fixture->colliders, first);
    CHECK_INT(colliders_query_circle(&fixture->colliders, (Vec2){ 24, 20 }, 1, found, 4), 1);
    CHECK_INT(found[0], second);
    CHECK_INT(colliders_add(&fixture->colliders, &wall, &WOOD), first);
    CHECK_INT(fixture->colliders.count, 2);
}

TEST_F(Field, what_is_no_shape_or_no_surface_is_refused) {
    Colliders *c = &fixture->colliders;
    const Shape bad[] = { shape_post((Vec3){ 1, 1, 0 }, 0, 1),
                          shape_post((Vec3){ 1, 1, 0 }, 0.1f, 0),
                          shape_post((Vec3){ NAN, 1, 0 }, 0.1f, 1),
                          shape_post((Vec3){ 1, 1, 0 }, INFINITY, 1),
                          shape_post((Vec3){ 1, 2e6f, 0 }, 0.1f, 1),
                          shape_wall((Vec3){ 1, 1, 0 }, (Vec2){ 0, 1 }, 1),
                          shape_wall((Vec3){ 1, 1, 0 }, (Vec2){ 1, -1 }, 1),
                          shape_ball((Vec3){ 1, 1, NAN }, 1) };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK_INT(colliders_add(c, &bad[i], &WOOD), COLLIDER_NONE);
    }
    Shape post = shape_post((Vec3){ 1, 1, 0 }, 0.1f, 1);
    SurfaceProps springs = WOOD, no_number = WOOD;
    springs.restitution = 1.1f;
    no_number.friction = NAN;
    CHECK_INT(colliders_add(c, &post, &springs), COLLIDER_NONE);
    CHECK_INT(colliders_add(c, &post, &no_number), COLLIDER_NONE);
    CHECK_INT(c->count, 0);
    CHECK_INT(c->dropped_adds, 0);
}

TEST_F(Field, a_full_pool_refuses_and_counts_and_stays_whole) {
    Colliders *c = &fixture->colliders;
    Shape post = shape_post((Vec3){ 1, 1, 0 }, 0.1f, 1);
    Shape hall = shape_wall((Vec3){ 200, 200, 0 }, (Vec2){ 150, 150 }, 1); /* 22 500 cells */
    CHECK_INT(colliders_add(c, &hall, &WOOD), COLLIDER_NONE);
    CHECK_INT(c->dropped_adds, 1);
    for (int32_t i = 0; i < CAPACITY; i++) {
        REQUIRE(colliders_add(c, &post, &WOOD) == i);
    }
    CHECK_INT(colliders_add(c, &post, &WOOD), COLLIDER_NONE);
    CHECK_INT(c->dropped_adds, 2);
    colliders_remove(c, 7);
    CHECK_INT(colliders_add(c, &post, &WOOD), 7);
}

TEST_F(Field, hash_sees_every_part_of_a_collider_and_the_next_id) {
    Colliders *c = &fixture->colliders;
    Shape post = shape_post((Vec3){ 1, 2, 0 }, 0.1f, 1);
    colliders_add(c, &post, &WOOD);
    colliders_add(c, &post, &WOOD);
    uint32_t before = colliders_hash(c);
    float *parts[] = { &c->items[1].shape.at.x,
                       &c->items[1].shape.at.y,
                       &c->items[1].shape.half_m.x,
                       &c->items[1].shape.half_m.y,
                       &c->items[1].shape.radius_m,
                       &c->items[1].shape.z0,
                       &c->items[1].shape.z1,
                       &c->items[1].surface.friction,
                       &c->items[1].surface.restitution,
                       &c->items[1].surface.rolling_resistance };
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        float was = *parts[i];
        *parts[i] += 0.125f;
        CHECK(colliders_hash(c) != before);
        *parts[i] = was;
    }
    c->items[1].shape.round_ends = true;
    CHECK(colliders_hash(c) != before);
    c->items[1].shape.round_ends = false;
    CHECK(colliders_hash(c) == before);
    colliders_remove(c, 0);
    colliders_remove(c, 1);
    uint32_t next_is_1 = colliders_hash(c);
    c->free_ids[0] = 1;
    c->free_ids[1] = 0;
    CHECK(colliders_hash(c) != next_is_1);
}

/* two places 128 m apart share a slot of the table; so do places left and right of the origin */
TEST_F(Field, places_that_share_a_slot_are_told_apart) {
    Shape here = shape_post((Vec3){ 5, 5, 0 }, 0.1f, 1);
    Shape far = shape_post((Vec3){ 5 + 128, 5 - 128, 0 }, 0.1f, 1);
    ColliderId near_id = colliders_add(&fixture->colliders, &here, &WOOD);
    ColliderId far_id = colliders_add(&fixture->colliders, &far, &WOOD);
    ColliderId found[4];
    CHECK_INT(colliders_query_circle(&fixture->colliders, (Vec2){ 5, 5 }, 3, found, 4), 1);
    CHECK_INT(found[0], near_id);
    CHECK_INT(colliders_query_circle(&fixture->colliders, (Vec2){ 133, -123 }, 3, found, 4), 1);
    CHECK_INT(found[0], far_id);
    /* 150 m round: every slot is looked at more than once, each post is still found once */
    CHECK_INT(colliders_query_circle(&fixture->colliders, (Vec2){ 60, -60 }, 150, found, 4), 2);
}

/* the search itself: item 1 lies 64 cells east of item 0, in the same slot */
TEST(a_walk_gives_only_items_of_the_cells_asked_for) {
    CellGrid grid;
    REQUIRE(cell_grid_init(&grid, 2, 8));
    CHECK(cell_grid_move(&grid, 0, (CellSpan){ 3, 4, 3, 4 }));
    CHECK(cell_grid_move(&grid, 1, (CellSpan){ 3 + CELL_GRID_SIDE, 4, 3 + CELL_GRID_SIDE, 4 }));
    CellWalk walk = cell_walk(&grid, (CellSpan){ 3, 4, 3, 4 });
    CHECK_INT(cell_walk_next(&walk), 0);
    CHECK_INT(cell_walk_next(&walk), CELL_GRID_NONE);
    cell_grid_shutdown(&grid);
}

static bool field_setup(Field *fixture) {
    return colliders_init(&fixture->colliders, CAPACITY);
}

static void field_teardown(Field *fixture) {
    colliders_shutdown(&fixture->colliders);
}

static void plant(Field *field, int32_t count, Rng *rng) {
    for (int32_t i = 0; i < count; i++) {
        Vec3 at = random_point(rng);
        float size = 0.01f + rng_unit(rng);
        Shape shapes[] = { shape_post(at, 0.3f * size, 3 * size),
                           shape_wall(at, (Vec2){ 3 * size, 0.2f * size }, 2 * size),
                           shape_ball(at, size) };
        REQUIRE(colliders_add(&field->colliders, &shapes[i % 3], &WOOD) != COLLIDER_NONE);
    }
}

static Vec3 random_point(Rng *rng) {
    float x = FIELD_M * rng_unit(rng), y = FIELD_M * rng_unit(rng);
    return (Vec3){ x, y, 2 * rng_unit(rng) };
}

static int32_t brute_circle(const Colliders *c, Vec2 at, float radius_m, ColliderId *out) {
    int32_t found = 0;
    for (ColliderId id = 0; id < c->id_end; id++) {
        const Shape *s = &c->items[id].shape;
        if (c->items[id].alive && shape_footprint_gap(s, at).gap_m <= radius_m) {
            out[found++] = id;
        }
    }
    return found;
}

static ColliderHit brute_sweep(const Colliders *c, const ShapePath *path, float shaft_m) {
    ColliderHit first = { COLLIDER_NONE, SHAPE_MISSED, { 0, 0, 0 } };
    for (ColliderId id = 0; id < c->id_end; id++) {
        Shape shape = shape_lowered(c->items[id].shape, shaft_m);
        Vec3 normal;
        float share = shape_sweep(&shape, path, &normal);
        bool starts_inside = share == 0 && shape_gap(&shape, path->from).gap_m < 0;
        if (c->items[id].alive && share < first.share && !starts_inside) {
            first = (ColliderHit){ id, share, normal };
        }
    }
    return first;
}
