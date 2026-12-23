#include "stones.h"

#include "fnv.h"
#include "physics_constants.h"

#define STONE_RADIUS_M 0.05f
#define STONE_MASS_KG 1.4f  /* granite, 2700 kg/m^3 */
#define HAND_HEIGHT_M 1.5f  /* above the thrower's feet */
#define THROW_MIN_MPS 4.0f  /* a tap: a toss of about 3 m */
#define THROW_MAX_MPS 12.0f /* a hard throw of a stone this heavy: about 16 m */
#define FULL_CHARGE_S 1.0f
#define SIN_45 0.70710678f

/* a smooth stone would roll 45 m on hard soil; short grass stops it in about 10 */
static const SurfaceProps SHORT_GRASS = { .friction = 0.65f,
                                          .restitution = 0.3f,
                                          .rolling_resistance = 0.08f };

static void add_stone(Stones *s, World *w, Vec3 from, Vec3 vel_mps);

bool stones_init(Stones *s) {
    *s = (Stones){ 0 };
    return bodies_init(&s->bodies, &(BodiesConfig){ STONES_MAX, AIR_DENSITY_KGM3 });
}

void stones_shutdown(Stones *s) {
    bodies_shutdown(&s->bodies);
}

void stones_throw(Stones *s, World *w, const Entity *thrower, Vec2 aim, float charge_s) {
    float charge = clampf(charge_s / FULL_CHARGE_S, 0, 1);
    float each_way_mps = lerpf(THROW_MIN_MPS, THROW_MAX_MPS, charge) * SIN_45;
    Vec3 hand = { thrower->pos.x, thrower->pos.y, thrower->pos.z + HAND_HEIGHT_M };
    Vec3 vel_mps = { thrower->vel.x + aim.x * each_way_mps, thrower->vel.y + aim.y * each_way_mps,
                     thrower->vel.z + each_way_mps };
    add_stone(s, w, hand, vel_mps);
}

void stones_step(Stones *s, World *w, float dt_s) {
    SurfaceQuery grass = surface_uniform(&SHORT_GRASS);
    bodies_step(&s->bodies, w->terrain, &grass, dt_s);
    for (BodyId id = 0; id < s->bodies.slot_end; id++) {
        if (s->entity_of[id] < 0) { /* the world had no room to show it */
            continue;
        }
        Entity *e = &w->ents[s->entity_of[id]];
        e->pos = bodies_pos_at(&s->bodies, id, 1);
        e->prev = bodies_pos_at(&s->bodies, id, 0);
        e->pos.z -= STONE_RADIUS_M; /* an entity stands on its lowest point */
        e->prev.z -= STONE_RADIUS_M;
        e->vel = (Vec3){ s->bodies.vel_x[id], s->bodies.vel_y[id], s->bodies.vel_z[id] };
        e->grounded = bodies_is_grounded(&s->bodies, id);
    }
}

uint32_t stones_hash(const Stones *s) {
    uint32_t hash = bodies_hash(&s->bodies);
    hash = fnv1a_bytes(hash, s->entity_of, sizeof s->entity_of);
    return fnv1a_bytes(hash, &s->thrown, sizeof s->thrown);
}

static void add_stone(Stones *s, World *w, Vec3 from, Vec3 vel_mps) {
    if (s->bodies.count == STONES_MAX) {
        bodies_remove(&s->bodies, s->thrown % STONES_MAX); /* the oldest: its slot is reused */
    }
    BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
    stone.vel_mps = vel_mps;
    BodyId id = bodies_add(&s->bodies, &stone);
    if (id == BODY_NONE) {
        return;
    }
    if (s->thrown < STONES_MAX) {
        s->entity_of[id] = world_add_entity(w, from, STONE_RADIUS_M, 2 * STONE_RADIUS_M);
    }
    s->thrown++;
}
