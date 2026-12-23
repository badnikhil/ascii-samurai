/* ground_debug: the visible proof of the ground grid, drawn with the debug HUD. It holds a test
 * layer built the way every ground system is (one field, a step over the active rect, a
 * closed-form catch_up): a stain that fades with GROUND_STAIN_TAU_S. It draws the active tiles as
 * a lattice, the stain, and for a few seconds after a tile wakes how long that tile slept. */
#ifndef GROUND_DEBUG_H
#define GROUND_DEBUG_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "ground.h"
#include "vec.h"
#include "world.h"

#define GROUND_STAIN_TAU_S 20.0f   /* the stain falls to 1/e in this much calendar time */
#define GROUND_STAIN_RADIUS_M 0.5f /* of the disc that ground_debug_stain fills */
#define GROUND_STAIN_GONE 0.002f   /* below this a stain is set to 0: no denormals, ever */
#define GROUND_SLEEP_LABEL_S 8.0f  /* a woken tile shows its sleep time for this long */

typedef struct {
    double woke_at_s; /* the grid's calendar time of the tile's last catch-up */
    float slept_s;    /* the elapsed time that catch-up was given; 0 = never caught up */
} GroundTileNote;

typedef struct {
    const GroundGrid *grid; /* borrowed */
    float *stain;           /* owned ground field, 0..1 */
    GroundTileNote *notes;  /* owned, one per tile */
    int32_t wake_count;     /* catch-ups so far */
    float last_slept_s;     /* what the latest catch-up was given */
} GroundDebug;

/* The numbers a view projects with this frame, in world-grid cells:
 * top-down col = x * cpm - origin_col, row = -y * rpm - origin_row - z * rise_rpm. */
typedef struct {
    float cpm, rpm; /* columns per metre east, rows per metre north */
    float rise_rpm; /* rows that a metre of height lifts a point up the screen */
    float origin_col, origin_row;
} GroundTopdownFrame;

/* side: col = x * cpm - origin_col, row = horizon_row - z * rpm, cut at y = slice_y_m */
typedef struct {
    float cpm, rpm;
    float origin_col;
    float slice_y_m;
    int32_t horizon_row;
} GroundSideFrame;

/* registers the test layer on grid: shut debug down only after the last ground_step */
MUST_CHECK bool ground_debug_init(GroundDebug *debug, GroundGrid *grid);
void ground_debug_shutdown(GroundDebug *debug);
void ground_debug_stain(GroundDebug *debug, Vec2 centre);        /* a full stain in a disc */
void ground_debug_step(GroundDebug *debug, float calendar_dt_s); /* fades the active rect */
void ground_debug_draw_topdown(const GroundDebug *debug, const Terrain *terrain,
                               GroundTopdownFrame frame, Grid *out_cells);
void ground_debug_draw_side(const GroundDebug *debug, const Terrain *terrain, GroundSideFrame frame,
                            Grid *out_cells);
#endif
