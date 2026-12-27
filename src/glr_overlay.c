#include "glr_overlay.h"

#include <math.h>

#include "glr_gl.h"
#include "glr_programs.h"
#include "glr_textures.h"

typedef struct { /* the last one not included; none at all: both 0 */
    int32_t from, to;
} Rows;

static Rows rows_with_text(const Grid *grid);

/* PERF: only over the rows that have some: mostly there is none, or a line or two */
void glr_overlay_draw(const GlrLayer *text, GlrTarget target, int32_t width, int32_t height) {
    const Grid *grid = text->grid;
    const Rows rows = text->dim_below > 0 ? (Rows){ 0, grid->rows } : rows_with_text(grid);
    if (rows.to == 0) {
        return;
    }
    glr_unit_activate(UNIT_CELLS);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, grid->cols, grid->rows, GL_RGBA, GL_UNSIGNED_BYTE,
                    grid->cells);
    glr_program_use(PROGRAM_OVERLAY, PASS_PICTURE);
    glUniform4f(glr_program_place(PROGRAM_OVERLAY, "uView"), target.x, target.y, target.w,
                target.h);
    glUniform3f(glr_program_place(PROGRAM_OVERLAY, "uPlace"), (float)width, (float)height,
                1 - text->dim_below);
    const float row_px = target.h / (float)grid->rows, top = target.y + target.h;
    const float low = floorf(top - (float)rows.to * row_px);
    const float high = ceilf(top - (float)rows.from * row_px);
    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint)floorf(target.x), (GLint)low, (GLsizei)ceilf(target.w) + 1,
              (GLsizei)(high - low));
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
}

static Rows rows_with_text(const Grid *grid) {
    Rows rows = { 0, 0 };
    for (int32_t row = 0; row < grid->rows; row++) {
        const Cell *cells = grid->cells + (ptrdiff_t)row * grid->cols;
        bool has = false;
        for (int32_t col = 0; col < grid->cols; col++) {
            has |= cells[col].glyph != 0;
        }
        if (has) {
            rows = (Rows){ rows.to == 0 ? row : rows.from, row + 1 };
        }
    }
    return rows;
}
