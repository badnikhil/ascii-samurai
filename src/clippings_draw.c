#include "clippings_draw.h"

#include "clock.h"
#include "vec.h"

#define MAP_CPM 2.0f      /* below this many cells per metre it is a map, which shows none */
#define UPRIGHT_FROM 2.4f /* rows over columns, in squares: 67 degrees */
#define LEVEL_FROM 0.42f  /* 23 degrees */
#define CURLS_FROM 0.5f   /* dryness */
#define CELL_HIGH 2       /* a cell of text is twice as high as wide */
static const Rgb FRESH = { 150, 200, 96 }, HAY = { 176, 150, 88 };

static void draw_piece(const Clipping *piece, float dryness, const ViewFrame *frame, Grid *fine);
static char sign_of(const ViewFrame *frame, Vec3 way, float dryness);

void clippings_draw_topdown(const Clippings *clippings, double calendar_day, const ViewFrame *frame,
                            ViewOut *out) {
    const uint32_t count = frame->cpm > MAP_CPM ? clippings_count(clippings) : 0;
    for (uint32_t i = 0; i < count; i++) {
        const Clipping *piece = &clippings->pieces[i];
        draw_piece(piece, clipping_dryness(piece, calendar_day), frame, &out->fine);
    }
}

void clippings_draw_side(const Clippings *clippings, double calendar_day, const ViewFrame *frame,
                         ViewOut *out) {
    for (uint32_t i = 0; i < clippings_count(clippings); i++) {
        const Clipping *piece = &clippings->pieces[i];
        if (view_slab_class(frame, piece->at, piece->length_m) != SLAB_OUT) {
            draw_piece(piece, clipping_dryness(piece, calendar_day), frame, &out->fine);
        }
    }
}

static void draw_piece(const Clipping *piece, float dryness, const ViewFrame *frame, Grid *fine) {
    const float before_s = (1 - frame->alpha) * SIM_DT_S;
    const ScreenPos at = view_project(frame, clipping_at(piece, before_s));
    const CellPos cell = { floor_to_i32(at.col * FINE_SCALE), floor_to_i32(at.row * FINE_SCALE) };
    const char sign = sign_of(frame, clipping_way(piece, before_s), dryness);
    const Rgb colour = { (uint8_t)lerpf(FRESH.r, HAY.r, dryness),
                         (uint8_t)lerpf(FRESH.g, HAY.g, dryness),
                         (uint8_t)lerpf(FRESH.b, HAY.b, dryness) };
    grid_put_flagged(fine, cell, at.depth_m, (FlaggedCell){ cell_glyph((uint8_t)sign, colour), 0 });
}

static char sign_of(const ViewFrame *frame, Vec3 way, float dryness) {
    const float cols = way.x * frame->cpm;
    const float rows = (way.y * frame->row_per_y_m + way.z * frame->row_per_z_m) * CELL_HIGH;
    if (fabsf(rows) > UPRIGHT_FROM * fabsf(cols)) {
        return '|';
    }
    if (fabsf(rows) < LEVEL_FROM * fabsf(cols)) {
        return dryness > CURLS_FROM ? '~' : '-';
    }
    return cols * rows > 0 ? '/' : '\\';
}
