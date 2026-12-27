#include "view_topdown.h"

#include <float.h>
#include <math.h>

#include "sim.h"

/* A system that draws itself here includes its header under its slot, the same slots as in the
 * layer list below. */
/*  0 terrain */
#include "terrain_draw.h"
/*  1 clock and calendar */
/*  2 sky */
/*  3 atmosphere, clouds */
/*  4 wind field */
#include "wind_draw.h"
/*  5 agents decide */
/*  6 bodies */
#include "colliders_draw.h"
#include "villager_draw.h"
/*  7 hero body */
/*  8 vegetation */
#include "grass_draw.h"
#include "trees_draw.h"
/*  9 precipitation */
#include "rain_draw.h"
/* 10 water */
/* 11 ground */
/* 12 fire */
/* 13 objects */
/* 14 particles */
#include "clippings_draw.h"
/* 15 light sources */

static void draw_entities(const Sim *sim, const ViewFrame *f, ViewOut *out);

void view_topdown_frame(ViewFrame *f, Vec3 look_at) {
    GridSnap row = grid_snap(-(look_at.y + look_at.z * OBLIQUE_Z) * f->rpm);
    f->origin_row = row.cell - f->rows / 2;
    f->scroll.y = row.scroll;
    f->origin.y = -(float)f->origin_row / f->rpm;
    f->origin.z = 0;
    f->row_per_y_m = f->rpm;
    f->row_per_z_m = f->rpm * OBLIQUE_Z;
    f->depth_per_z_m = -1 / OBLIQUE_Z;
    f->slab_near_y_m = -FLT_MAX;
    f->slab_far_y_m = FLT_MAX;
}

/* The layer list: one line per system that draws in this view, under the comment of its slot in
 * the simulation's step order, so that two systems added side by side merge without touching
 * each other. The comments stay, also when a slot is filled. The order does not decide who hides
 * whom: depth does. */
void view_topdown_draw(const ViewScene *scene, const ViewFrame *frame, ViewOut *out) {
    /*  0 terrain */
    terrain_draw_topdown(sim_land(scene->sim), &scene->sim->clock, frame, out);
    grass_shade_ground(&scene->sim->grass, frame, &out->world);
    /*  1 clock and calendar */
    /*  2 sky */
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    if (scene->debug_layers & DEBUG_LAYER_WIND) {
        wind_draw_topdown(&scene->sim->wind, &scene->sim->terrain, frame, out);
    }
    /*  5 agents decide */
    /*  6 bodies */
    draw_entities(scene->sim, frame, out);
    villagers_draw_topdown(&scene->sim->villagers, frame, out);
    stones_draw_topdown(&scene->sim->stones, &scene->sim->bodies, frame, out);
    colliders_draw_topdown(&scene->sim->colliders, &scene->sim->terrain, frame, out);
    /*  7 hero body */
    view_draw_hero(scene, frame, out);
    /*  8 vegetation */
    grass_draw_topdown(&scene->sim->grass, &scene->sim->terrain, frame, out);
    trees_draw_topdown(&scene->sim->trees, &scene->sim->terrain, frame, out);
    /*  9 precipitation */
    rain_draw_topdown(&scene->sim->rain, frame, out);
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    clippings_draw_topdown(&scene->sim->clippings, scene->sim->ground.calendar_day, frame, out);
    /* 15 light sources */
}

static void draw_entities(const Sim *sim, const ViewFrame *f, ViewOut *out) {
    const World *w = &sim->world;
    for (int32_t i = 0; i < w->nents; i++) {
        const Entity *e = &w->ents[i];
        if (i == sim->hero_entity) {
            continue; /* she has a body of her own */
        }
        FigureBox box = { entity_at(e, f->alpha), e->radius_m, e->height_m, 1, 0, FIGURE_PERSON };
        draw_figure_box(&out->fine, f, box);
    }
    if (sim->horse.is_there) {
        const Entity *e = &sim->horse.body;
        FigureBox box = { entity_at(e, f->alpha), e->radius_m, e->height_m, 1, 0, FIGURE_WOOD };
        draw_figure_box(&out->fine, f, box);
    }
    for (int32_t i = 0; i < sim->deer.count; i++) {
        const Entity *e = &sim->deer.deer[i].body;
        FigureBox box = { entity_at(e, f->alpha), e->radius_m, e->height_m, 1, 0, FIGURE_WOOD };
        draw_figure_box(&out->fine, f, box);
    }
}
