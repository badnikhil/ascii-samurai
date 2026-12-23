#include "view_shadows.h"

#include <math.h>

#include "hero_shadow.h"
#include "sim.h"

/* below this part of all the light the sun or the moon draws no shadow that could be seen */
#define FAINTEST_SHADOW 0.01f

static void cast_land(const Terrain *t, Shadows *out);
static void lay_out_cells(const ViewFrame *f, Shadows *out);
static void cast_colliders(const Colliders *c, const WorldRect *seen, Shadows *out);
static void cast_stones(const Stones *stones, const Bodies *bodies, float alpha, Shadows *out);
static WorldRect ground_in_sight(const Terrain *t, const ViewFrame *f);

/* Everything of hers comes first. Below it one line per system whose things cast a shadow, under
 * the comment of its slot in the simulation's step order; the comments stay. */
void view_cast_shadows(const ViewScene *scene, const ViewFrame *frame, Shadows *out) {
    const Sim *sim = scene->sim;
    const SkyShade shade = sky_light_shade(&sim->sky);
    out->on = shade.direct > FAINTEST_SHADOW;
    if (!out->on) {
        return;
    }
    out->to_light = shade.to_light;
    out->count = 0;
    lay_out_cells(frame, out);
    const WorldRect seen = ground_in_sight(&sim->terrain, frame);
    /*  7 hero body */
    if (sim->hero_entity != SIM_NO_HERO) {
        hero_cast_shadow(&sim->gait.body, frame->alpha, out);
        hero_cast_sword_shadow(&sim->sword, frame->alpha, out);
    }
    shadow_end_hero(out);
    /*  0 terrain */
    cast_land(&sim->terrain, out);
    /*  6 bodies */
    cast_colliders(&sim->colliders, &seen, out);
    cast_stones(&sim->stones, &sim->bodies, frame->alpha, out);
    /*  8 vegetation */
    /* 12 fire */
    /* 13 objects */
}

static void cast_land(const Terrain *t, Shadows *out) {
    out->posts_m = t->height;
    out->posts_x = t->posts_x;
    out->posts_y = t->posts_y;
    out->posts_hash = t->posts_hash;
    out->highest_m = t->max_height_m;
}

/* view_unproject is linear in the column, the row and the depth */
static void lay_out_cells(const ViewFrame *f, Shadows *out) {
    const float cell = 1.0f / FINE_SCALE;
    out->corner = view_unproject(f, (ScreenPos){ 0, 0, 0 });
    out->per_col = vec3_sub(view_unproject(f, (ScreenPos){ cell, 0, 0 }), out->corner);
    out->per_row = vec3_sub(view_unproject(f, (ScreenPos){ 0, cell, 0 }), out->corner);
    out->per_depth = vec3_sub(view_unproject(f, (ScreenPos){ 0, 0, 1 }), out->corner);
    out->cell_m = f->m_per_col * cell;
    out->focus = f->focus;
    out->is_cut = f->row_per_y_m == 0;
}

/* ponytail: looks at every collider there is; ask the search grid when a scene has thousands and
 * this shows in the bench */
static void cast_colliders(const Colliders *c, const WorldRect *seen, Shadows *out) {
    const float per_height = 1 / fmaxf(out->to_light.z, 1e-3f);
    for (ColliderId id = 0; id < c->id_end; id++) {
        const Shape *s = &c->items[id].shape;
        if (!c->items[id].alive) {
            continue;
        }
        /* the shadow on level ground lies between the foot and `tip` */
        const float high_m = (s->z1 - s->z0 + 2 * s->radius_m) * per_height;
        const Vec2 tip = { s->at.x - out->to_light.x * high_m, s->at.y - out->to_light.y * high_m };
        const float x_m = s->half_m.x + s->radius_m, y_m = s->half_m.y + s->radius_m;
        if (fmaxf(s->at.x, tip.x) + x_m > seen->x0 && fminf(s->at.x, tip.x) - x_m < seen->x1 &&
            fmaxf(s->at.y, tip.y) + y_m > seen->y0 && fminf(s->at.y, tip.y) - y_m < seen->y1) {
            shadow_add_shape(out, s);
        }
    }
}

static void cast_stones(const Stones *stones, const Bodies *bodies, float alpha, Shadows *out) {
    for (int32_t i = 0; i < stones->thrown && i < STONES_MAX; i++) {
        const Vec3 at = bodies_pos_at(bodies, stones->ids[i], alpha);
        shadow_add_rod(out, at, STONE_RADIUS_M, at, STONE_RADIUS_M);
    }
}

static WorldRect ground_in_sight(const Terrain *t, const ViewFrame *f) {
    const HeightRange heights = view_heights_in_sight(t, f, 0);
    return view_world_rect(f, heights.lowest_m, heights.highest_m);
}
