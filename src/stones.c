#include "stones.h"

#define STONE_RADIUS_M 0.05f
#define STONE_MASS_KG 1.4f /* granite, 2700 kg/m^3 */

/* a smooth stone would roll 45 m on hard soil; short grass stops it in about 10 */
static const SurfaceProps SHORT_GRASS = { .friction = 0.65f,
                                          .restitution = 0.3f,
                                          .rolling_resistance = 0.08f };

bool stones_init(Stones *s) {
    s->thrown = 0;
    return bodies_init(&s->bodies, &(BodiesConfig){ STONES_MAX, BODIES_AIR_DENSITY_KGM3 });
}

void stones_shutdown(Stones *s) {
    bodies_shutdown(&s->bodies);
}

void stones_throw(Stones *s, World *w, Vec3 from, Vec3 vel_mps) {
    BodyId slot = s->thrown % STONES_MAX;
    if (s->thrown >= STONES_MAX) {
        bodies_remove(&s->bodies, slot); /* the one free slot, so the new stone gets it */
    } else {
        s->entity_of[slot] = world_add_entity(w, from, STONE_RADIUS_M, 2 * STONE_RADIUS_M);
    }
    BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
    stone.vel_mps = vel_mps;
    bodies_add(&s->bodies, &stone);
    s->thrown++;
}

void stones_step(Stones *s, World *w, float dt_s) {
    SurfaceQuery grass = surface_uniform(&SHORT_GRASS);
    bodies_step(&s->bodies, &w->terrain, &grass, dt_s);
    for (BodyId id = 0; id < s->bodies.slot_end; id++) {
        if (s->entity_of[id] < 0) { /* the world had no room to show it */
            continue;
        }
        Entity *e = &w->ents[s->entity_of[id]]; /* an entity stands on its lowest point */
        e->pos = bodies_pos_at(&s->bodies, id, 1);
        e->prev = bodies_pos_at(&s->bodies, id, 0);
        e->pos.z -= STONE_RADIUS_M;
        e->prev.z -= STONE_RADIUS_M;
    }
}
