/* terrain_side: what the two files that draw the land in the side view share: terrain_draw_side.c
 * the cut and the sea in it, terrain_behind.c the land that rises behind it. Nobody else includes
 * it. */
#ifndef TERRAIN_SIDE_H
#define TERRAIN_SIDE_H
#include "ground_look.h"
#include "ground_sheet.h"
#include "terrain_draw.h"

#define NO_EDGE INT32_MIN

typedef struct {
    const Terrain *terrain;
    const Biomes *biomes;
    const ViewFrame *frame;
    Grid *grid, *fine;
    const GroundPalette *palette;
    const BehindPalette *behind;
    const GroundSheet *sheet; /* covers the rows of the cut */
    LookLattice lattice;
    float wave_s;
} SidePass;

/* Some columns side by side, worked on together. An edge is where land ends upwards, as the number
 * of the first row of the figure grid that lies under it: so it is at most half a figure row, 3
 * pixels, beside the true height. The world's rows are filled up to it, and where it runs through
 * the middle of one, figure cells fill the lower half. */
typedef struct {
    int32_t col, count; /* on the grid */
    /* the cut */
    float x[GROUND_LOOK_COLS], surface_m[GROUND_LOOK_COLS];
    float surface_row[GROUND_LOOK_COLS]; /* exact, of the ground, also under water */
    int32_t material[GROUND_LOOK_COLS];
    float soil_m[GROUND_LOOK_COLS];
    int32_t cut_edge[FINE_SCALE * GROUND_LOOK_COLS + 2]; /* with one more on each side */
    /* the land behind it, from near to far */
    float highest_m[GROUND_LOOK_COLS]; /* the highest thing so far */
    int32_t top_row[GROUND_LOOK_COLS]; /* the first row that is full of it */
    int32_t edge[GROUND_LOOK_COLS];  /* its edge; NO_EDGE: water, or the cut, whose line is drawn */
    float last_y[GROUND_LOOK_COLS];  /* how far north the land there is */
    int32_t paper[GROUND_LOOK_COLS]; /* what it is made of */
} SideColumns;

/* The land that rises above the cut further back, near to far, so a hill hides who stands behind
 * it: after the cut, on the same columns. */
void terrain_draw_behind(const SidePass *pass, SideColumns *c);

/* On the figure grid; what lies behind it shows round it. Like the world's cells it hides only what
 * is farther off by more than DEPTH_EPSILON_M, or it would cut off the feet that stand on it. */
static inline void side_put_line(const SidePass *pass, CellPos at, float depth_m, Cell line) {
    grid_put_depth(pass->fine, at, depth_m + DEPTH_EPSILON_M, line);
}

/* figure cells from `from` down to the first full row, in the colour of what that row shows */
void side_fill_half_row(const SidePass *pass, CellPos from, int32_t top_row, float depth_m);

/* exact, in rows of the world grid */
static inline float side_row_of(const ViewFrame *f, float height_m) {
    return view_project(f, (Vec3){ 0, f->focus.y, height_m }).row;
}

static inline int32_t side_edge_of(const ViewFrame *f, float height_m) {
    return floor_to_i32((f->origin.z - height_m) * f->row_per_z_m * FINE_SCALE + 0.5f);
}

static inline int32_t side_full_row_under(int32_t edge) {
    return floor_to_i32((float)(edge + 1) / FINE_SCALE);
}

/* from the side grass covers the earth, and what grows under the trees their litter */
static inline int32_t side_far_paper(GroundMaterial material) {
    const bool is_green = material == GROUND_EARTH || material == GROUND_LITTER;
    return is_green ? GROUND_TURF : (int32_t)material;
}

static inline FlaggedCell side_look_behind(const SidePass *pass, float behind_m, int32_t paper,
                                           int32_t mark) {
    return pass->behind->cells[(int32_t)clampf(behind_m, 0, BEHIND_MAX_M)][paper][mark];
}
#endif
