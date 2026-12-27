#include "look_things.h"

#include "look_scene.h"
#include "look_wood.h"
#include "sim.h"

#define THING_REACH_M 120.0f /* solid things farther from her than this are not drawn */
#define THING_LETTER_M 0.075f
#define STONE_LETTER_M 0.022f
#define BALL_COLS 18
#define BALL_RINGS 10

static void add_shape(LookScene *look, const Shape *shape);
static void add_wall(LookScene *look, const Shape *shape);
static void add_ball(LookScene *look, Vec3 centre, float radius_m, uint8_t stuff);

void look_things_collect(LookScene *look, const LookFrom *from) {
    look_wood_collect(&look->village, &from->sim->wood, from->alpha);
    if (from->dress) { /* its colliders are the things of the set */
        return;
    }
    const Colliders *colliders = &from->sim->colliders;
    /* the columns of the waterfall are the first ones, and have a picture of their own */
    for (int32_t id = from->sim->fall_rock.collider_count; id < colliders->id_end; id++) {
        const Collider *thing = colliders_get(colliders, id);
        if (thing->alive && thing->is_prop && !village_owns(&from->sim->village, id) &&
            vec2_len(vec2_sub(thing->shape.at, (Vec2){ look->her.x, look->her.y })) <
                THING_REACH_M) {
            add_shape(look, &thing->shape);
        }
    }
}

void look_stones_collect(LookScene *look, const LookFrom *from) {
    const Stones *stones = &from->sim->stones;
    const int32_t count = stones->thrown < STONES_MAX ? stones->thrown : STONES_MAX;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 at = bodies_pos_at(&from->sim->bodies, stones->ids[i], from->alpha);
        if (koi_covers(&from->sim->koi.pond, at)) {
            continue;
        }
        add_ball(look, at, STONE_RADIUS_M, THING_STONE);
        look_add_sphere(look, at, STONE_RADIUS_M);
    }
}

void look_add_sphere(LookScene *look, Vec3 at, float radius_m) {
    if (look->sphere_count < LOOK_SPHERES) {
        look->spheres[look->sphere_count++] =
            (Vec4){ at.x - look->origin.x, at.y - look->origin.y, at.z - look->origin.z, radius_m };
    }
}

static void add_shape(LookScene *look, const Shape *shape) {
    if (shape->round_ends) {
        add_ball(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 }, shape->radius_m, THING_STONE);
        look_add_sphere(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 }, shape->radius_m);
        return;
    }
    if (shape->half_m.x > 0 || shape->half_m.y > 0) {
        add_wall(look, shape);
        return;
    }
    const Vec3 middle = vec3_sub((Vec3){ shape->at.x, shape->at.y, 0 }, look->origin);
    const float r = shape->radius_m, heights[4] = { shape->z1, shape->z1, shape->z0, shape->z0 };
    MeshRing rings[4];
    for (int32_t i = 0; i < 4; i++) {
        const float wide_m = i == 0 || i == 3 ? 0.001f : r;
        rings[i] = (MeshRing){ { middle.x, middle.y, middle.z + heights[i] },
                               { wide_m, 0, 0 },
                               { 0, wide_m, 0 } };
    }
    Vec3 points[4 * BALL_COLS];
    mesh_net_round(rings, 4, BALL_COLS, points);
    /* the lids apart from the wall: a normal has no middle way between them */
    for (int32_t part = 0; part < 3; part++) {
        const MeshNet net = { points + part * BALL_COLS, BALL_COLS, 2, true, THING_PROP,
                              MESH_KEPT + (uint32_t)part };
        mesh_add_net(&look->things, &net);
        mesh_add_letters(&look->things, &net, (Vec2){ THING_LETTER_M * 0.6f, THING_LETTER_M });
    }
    look_add_sphere(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 + r }, r);
}

/* four sides and a top */
static void add_wall(LookScene *look, const Shape *shape) {
    static const Vec2 CORNERS[5] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
    const Vec2 middle = { shape->at.x - look->origin.x, shape->at.y - look->origin.y };
    const Vec2 half = { shape->half_m.x + shape->radius_m, shape->half_m.y + shape->radius_m };
    const float top = shape->z1 - look->origin.z, foot = shape->z0 - look->origin.z;
    const Vec2 letter = { THING_LETTER_M * 0.6f, THING_LETTER_M };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 a = { middle.x + CORNERS[i].x * half.x, middle.y + CORNERS[i].y * half.y };
        const Vec2 b = { middle.x + CORNERS[i + 1].x * half.x,
                         middle.y + CORNERS[i + 1].y * half.y };
        const Vec3 side[4] = {
            { a.x, a.y, top }, { b.x, b.y, top }, { a.x, a.y, foot }, { b.x, b.y, foot }
        };
        const MeshNet net = { side, 2, 2, false, THING_PROP, MESH_KEPT + (uint32_t)i };
        mesh_add_net(&look->things, &net);
        mesh_add_letters(&look->things, &net, letter);
    }
    const Vec3 lid[4] = { { middle.x - half.x, middle.y + half.y, top },
                          { middle.x + half.x, middle.y + half.y, top },
                          { middle.x - half.x, middle.y - half.y, top },
                          { middle.x + half.x, middle.y - half.y, top } };
    const MeshNet net = { lid, 2, 2, false, THING_PROP, MESH_KEPT + 9 };
    mesh_add_net(&look->things, &net);
    mesh_add_letters(&look->things, &net, letter);
}

static void add_ball(LookScene *look, Vec3 centre, float radius_m, uint8_t stuff) {
    centre = vec3_sub(centre, look->origin);
    MeshRing rings[BALL_RINGS];
    Vec3 points[BALL_RINGS * BALL_COLS];
    for (int32_t i = 0; i < BALL_RINGS; i++) {
        const float turn = PI_F * (float)i / (BALL_RINGS - 1);
        const float wide_m = radius_m * fmaxf(sinf(turn), 1e-3f);
        rings[i] = (MeshRing){ { centre.x, centre.y, centre.z + radius_m * cosf(turn) },
                               { wide_m, 0, 0 },
                               { 0, wide_m, 0 } };
    }
    mesh_net_round(rings, BALL_RINGS, BALL_COLS, points);
    const MeshNet net = { points, BALL_COLS, BALL_RINGS, true, stuff, MESH_KEPT + 3 };
    const float letter_m = clampf(radius_m * 0.25f, STONE_LETTER_M, THING_LETTER_M);
    mesh_add_net(&look->things, &net);
    mesh_add_letters(&look->things, &net, (Vec2){ letter_m * 0.6f, letter_m });
}
