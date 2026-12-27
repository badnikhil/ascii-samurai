#include "glr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr_gl.h"
#include "glr_glyph_source.h"
#include "glr_look.h"
#include "glr_shadow.h"

#define RGB_BYTES 3
/* Timer queries. More than there are pictures under way (two or three): with only two the answer was
 * never there yet when the card was the slower one, and the governor went on with an old time. */
#define QUERY_FRAMES 5
#define NAME_CHARS 128
#define SHORT_NAME_CHARS 24
#define NS_PER_MS 1e-6f
#define UNITS_PER_LAYER 3 /* cells, atlas, flags */
/* light, patches and far_land of a SkyAir, one below the other */
#define AIR_TEXTURE_ROWS (SKY_AIR_ROWS + SKY_PATCH_ROWS + 1)
typedef char sky_air_begins_with_its_texture
    [offsetof(SkyAir, patch_at) == sizeof(Rgbf) * AIR_TEXTURE_ROWS * SKY_AIR_COLS ? 1 : -1];

typedef struct {
    GLuint state_tex, atlas_tex, flags_tex;
    GLint u_scroll;
    int32_t cols, rows, cw, ch;
} LayerSlot;

typedef struct {
    GLuint program;
    GLint u_viewport, u_light, u_air, u_matter, u_shade, u_sky, u_patch_at;
} Pass;

typedef struct {
    float x, y, w, h;
} Viewport;

/* one GL context per process, so the renderer state is a single hidden instance behind this API */
static struct {
    GlrConfig cfg;
    int32_t win_w, win_h, layer_count;
    LayerSlot layer[GLR_MAX_LAYERS];
    GLuint vao, fbo, fbo_tex, air_tex, query[QUERY_FRAMES];
    int32_t query_index;
    bool query_ready[QUERY_FRAMES];
    float gpu_ms;
    Pass glyph_pass;
    bool has_look;
    char renderer_short[SHORT_NAME_CHARS], version[SHORT_NAME_CHARS];
} R;

static void read_names(void);
static bool layer_init(LayerSlot *slot, const GlrFrame *layout, int32_t index);
static bool passes_init(const GlrFrame *layout);
static int32_t samplers_needed(const GlrFrame *layout);
static int32_t air_unit(void);
static bool air_init(void);
static void air_upload(const SkyAir *air);
static bool atlas_upload(GLuint tex, int32_t unit, const Atlas *a);
static bool glyph_pass_init(Pass *p, const GlrFrame *layout);
static void glyph_pass_bind_layer(const Pass *p, LayerSlot *slot, int32_t i);
static void glyph_pass_set_light(const Pass *p, const GlrFrame *frame, bool has_shadows);
static bool fbo_init(void);
static Viewport letterbox(void);
static void draw_look(const GlrFrame *frame);
static LookDetail detail_for_card(LookDetail wanted);
static void timer_begin(void);
static void timer_end(void);
static void layer_upload(const LayerSlot *slot, const GlrLayer *layer, int32_t index);

bool glr_init(GlrProcLoader load, GlrConfig config, const GlrFrame *layout) {
    memset(&R, 0, sizeof R);
    R.cfg = config;
    R.win_w = config.fb_w;
    R.win_h = config.fb_h;
    R.layer_count = layout->count;
    if (layout->count < 1 || layout->count > GLR_MAX_LAYERS) {
        fprintf(stderr, "GL: %d layers, want 1..%d\n", layout->count, GLR_MAX_LAYERS);
        return false;
    }
    if (!glr_gl_load(load)) {
        return false;
    }
    GLint samplers = 0; /* OpenGL promises 16; the game's five layers take 15 */
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &samplers);
    if (samplers_needed(layout) > samplers) {
        fprintf(stderr, "GL: %d layers need %d textures, this card has %d\n", layout->count,
                samplers_needed(layout), samplers);
        return false;
    }
    read_names();
    glGenVertexArrays(1, &R.vao);
    glBindVertexArray(R.vao);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGenQueries(QUERY_FRAMES, R.query);
    glClearColor(0, 0, 0, 1);
    const Grid *text = layout->layers[layout->count - 1].grid;
    if (!passes_init(layout) || (config.offscreen && !fbo_init()) || !glr_gl_ok("init")) {
        glr_shutdown();
        return false;
    }
    R.has_look = glr_look_init(&(GlrLookConfig){ config.fb_w, config.fb_h, text->cols, text->rows,
                                                 detail_for_card(config.detail) });
    if (!R.has_look) {
        fprintf(stderr, "GL: going on without the 3D view\n");
    }
    glBindVertexArray(R.vao);
    return true;
}

bool glr_has_look(void) {
    return R.has_look;
}

void glr_set_window(int32_t win_w, int32_t win_h) {
    R.win_w = win_w;
    R.win_h = win_h;
}

void glr_draw(const GlrFrame *frame) {
    timer_begin();
    if (frame->look) {
        draw_look(frame);
        timer_end();
        return;
    }
    for (int32_t i = 0; i < R.layer_count; i++) {
        layer_upload(&R.layer[i], &frame->layers[i], i);
    }
    const bool has_shadows = frame->lit && frame->shadows && frame->shadows->on;
    if (has_shadows) {
        glr_shadow_draw(frame->shadows, frame->layers[0].grid, frame->layers[1].grid);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, R.cfg.offscreen ? R.fbo : 0);
    glViewport(0, 0, R.cfg.offscreen ? R.cfg.fb_w : R.win_w,
               R.cfg.offscreen ? R.cfg.fb_h : R.win_h);
    glClear(GL_COLOR_BUFFER_BIT);
    Viewport v = letterbox();
    glViewport((GLint)v.x, (GLint)v.y, (GLsizei)v.w, (GLsizei)v.h);
    glUseProgram(R.glyph_pass.program);
    glUniform4f(R.glyph_pass.u_viewport, v.x, v.y, v.w, v.h);
    glyph_pass_set_light(&R.glyph_pass, frame, has_shadows);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    timer_end();
}

bool glr_read_ppm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "glr: cannot write %s\n", path);
        return false;
    }
    const bool ok = glr_write_ppm(f);
    return fclose(f) == 0 && ok;
}

bool glr_read_pixels(uint8_t *out_rgb) {
    if (!R.cfg.offscreen) {
        fprintf(stderr, "glr: stills need the offscreen renderer\n");
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, R.cfg.fb_w, R.cfg.fb_h, GL_RGB, GL_UNSIGNED_BYTE, out_rgb);
    return true;
}

bool glr_write_ppm(FILE *f) {
    const size_t w = (size_t)R.cfg.fb_w, h = (size_t)R.cfg.fb_h;
    uint8_t *px = malloc(w * h * RGB_BYTES);
    if (!px) {
        fprintf(stderr, "glr: no memory for a still\n");
        return false;
    }
    bool ok = glr_read_pixels(px) && fprintf(f, "P6\n%d %d\n255\n", R.cfg.fb_w, R.cfg.fb_h) > 0;
    for (size_t y = h; y-- > 0 && ok;) { /* GL rows are bottom-up */
        ok = fwrite(px + y * w * RGB_BYTES, RGB_BYTES, w, f) == w;
    }
    free(px);
    return ok;
}

const char *glr_renderer_short(void) {
    return R.renderer_short;
}

const char *glr_gl_version(void) {
    return R.version;
}

float glr_gpu_ms(void) {
    return R.gpu_ms;
}

void glr_finish(void) {
    glFinish();
}

void glr_stay_two_ahead(void) {
    static GLsync sent[2]; /* the last two pictures */
    static int32_t turn;
    if (sent[turn]) {
        glClientWaitSync(sent[turn], GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000u);
        glDeleteSync(sent[turn]);
    }
    sent[turn] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    turn = 1 - turn;
}

void glr_shutdown(void) {
    if (!glGetString) {
        return;
    }
    glFinish();
    glr_look_shutdown();
    glDeleteQueries(QUERY_FRAMES, R.query);
    glDeleteProgram(R.glyph_pass.program);
    if (R.fbo) {
        glDeleteFramebuffers(1, &R.fbo);
        glDeleteTextures(1, &R.fbo_tex);
    }
    for (int32_t i = 0; i < R.layer_count; i++) {
        glDeleteTextures(1, &R.layer[i].state_tex);
        glDeleteTextures(1, &R.layer[i].atlas_tex);
        glDeleteTextures(1, &R.layer[i].flags_tex);
    }
    glr_shadow_shutdown();
    glDeleteTextures(1, &R.air_tex);
    glDeleteVertexArrays(1, &R.vao);
    memset(&R, 0, sizeof R);
}

/* "AMD Radeon Graphics (radeonsi, ...)" -> "AMD Radeon Graphics"; "4.6 (Core Profile) Mesa ..." ->
 * "4.6" */
static void read_names(void) {
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    const char *version = (const char *)glGetString(GL_VERSION);
    renderer = renderer ? renderer : "unknown renderer";
    version = version ? version : "unknown";
    size_t name_len = strcspn(renderer, "(");
    while (name_len > 0 && renderer[name_len - 1] == ' ') {
        name_len--;
    }
    snprintf(R.renderer_short, sizeof R.renderer_short, "%.*s", (int)name_len, renderer);
    snprintf(R.version, sizeof R.version, "%.*s", (int)strcspn(version, " "), version);
}

static bool layer_init(LayerSlot *slot, const GlrFrame *layout, int32_t index) {
    const GlrLayer *layer = &layout->layers[index];
    int32_t unit = index * UNITS_PER_LAYER;
    slot->cols = layer->grid->cols;
    slot->rows = layer->grid->rows;
    slot->cw = layer->atlas->cw;
    slot->ch = layer->atlas->ch;
    if (!glr_texture_create(&slot->state_tex, unit)) {
        return false;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, slot->cols, slot->rows, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 NULL);
    if (glr_atlas_layer(layout, index) == index &&
        (!glr_texture_create(&slot->atlas_tex, unit + 1) ||
         !atlas_upload(slot->atlas_tex, unit + 1, layer->atlas))) {
        return false;
    }
    if (layer->grid->flags) {
        if (!glr_texture_create(&slot->flags_tex, unit + 2)) {
            return false;
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, slot->cols, slot->rows, 0, GL_RED, GL_UNSIGNED_BYTE,
                     layer->grid->flags);
    }
    return glr_gl_ok("layer textures");
}

static bool passes_init(const GlrFrame *layout) {
    for (int32_t i = 0; i < layout->count; i++) {
        if (!layer_init(&R.layer[i], layout, i)) {
            return false;
        }
    }
    return air_init() && glyph_pass_init(&R.glyph_pass, layout) &&
           (!layout->shadows || glr_shadow_init(layout->layers[0].grid, layout->layers[1].grid));
}

/* by the glyph pass: each layer's, the air and what the shadow pass has drawn */
static int32_t samplers_needed(const GlrFrame *layout) {
    int32_t samplers = 2;
    for (int32_t i = 0; i < layout->count; i++) {
        samplers += 1 + (glr_atlas_layer(layout, i) == i) + (layout->layers[i].grid->flags != NULL);
    }
    return samplers;
}

/* after those of the layers */
static int32_t air_unit(void) {
    return R.layer_count * UNITS_PER_LAYER;
}

static bool air_init(void) {
    if (!glr_texture_create(&R.air_tex, air_unit())) {
        return false;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, SKY_AIR_COLS, AIR_TEXTURE_ROWS, 0, GL_RGB, GL_FLOAT,
                 NULL);
    return glr_gl_ok("air texture");
}

static void air_upload(const SkyAir *air) {
    glActiveTexture(GL_TEXTURE0 + (GLenum)air_unit());
    glBindTexture(GL_TEXTURE_2D, R.air_tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SKY_AIR_COLS, AIR_TEXTURE_ROWS, GL_RGB, GL_FLOAT,
                    air); /* its first rows, see AIR_TEXTURE_ROWS */
}

/* the file is glyph-major (glyph, row, col); the texture is one strip, row-major: repack once */
static bool atlas_upload(GLuint tex, int32_t unit, const Atlas *a) {
    int32_t strip_w = a->cw * GLYPH_COUNT;
    uint8_t *strip = malloc((size_t)strip_w * (size_t)a->ch);
    if (!strip) {
        fprintf(stderr, "GL: cannot allocate the atlas strip\n");
        return false;
    }
    for (int32_t g = 0; g < GLYPH_COUNT; g++) {
        for (int32_t y = 0; y < a->ch; y++) {
            const uint8_t *src = a->bits + ((size_t)g * (size_t)a->ch + (size_t)y) * (size_t)a->cw;
            memcpy(strip + y * strip_w + g * a->cw, src, (size_t)a->cw);
        }
    }
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, strip_w, a->ch, 0, GL_RED, GL_UNSIGNED_BYTE, strip);
    free(strip);
    return true;
}

static bool glyph_pass_init(Pass *p, const GlrFrame *layout) {
    char src[GLYPH_SOURCE_CHARS];
    if (!glr_glyph_source(src, sizeof src, layout)) {
        return false;
    }
    p->program = glr_program_create(src);
    if (!p->program) {
        return false;
    }
    glUseProgram(p->program);
    p->u_viewport = glGetUniformLocation(p->program, "uViewport");
    p->u_light = glGetUniformLocation(p->program, "uLight");
    p->u_air = glGetUniformLocation(p->program, "uAir");
    p->u_matter = glGetUniformLocation(p->program, "uMatter");
    p->u_shade = glGetUniformLocation(p->program, "uShade");
    p->u_sky = glGetUniformLocation(p->program, "uSky");
    p->u_patch_at = glGetUniformLocation(p->program, "uPatchAt");
    glUniform1i(glGetUniformLocation(p->program, "uAirNet"), air_unit());
    glUniform1i(glGetUniformLocation(p->program, "uSunlit"), GLR_SUNLIT_UNIT);
    glUniform2f(glGetUniformLocation(p->program, "uFb"), (float)R.cfg.fb_w, (float)R.cfg.fb_h);
    glUniform1f(glGetUniformLocation(p->program, "uGlyphs"), (float)GLYPH_COUNT);
    for (int32_t i = 0; i < layout->count; i++) {
        glyph_pass_bind_layer(p, &R.layer[i], i);
    }
    return glr_gl_ok("glyph pass");
}

/* the per-layer uniforms: texture units, grid and cell size; the scroll location is kept for
 * glr_draw */
static void glyph_pass_bind_layer(const Pass *p, LayerSlot *slot, int32_t i) {
    char name[NAME_CHARS];
    snprintf(name, sizeof name, "uState%d", i);
    glUniform1i(glGetUniformLocation(p->program, name), i * UNITS_PER_LAYER);
    snprintf(name, sizeof name, "uAtlas%d", i);
    glUniform1i(glGetUniformLocation(p->program, name), i * UNITS_PER_LAYER + 1);
    snprintf(name, sizeof name, "uFlags%d", i);
    glUniform1i(glGetUniformLocation(p->program, name), i * UNITS_PER_LAYER + 2);
    snprintf(name, sizeof name, "uGrid%d", i);
    glUniform2f(glGetUniformLocation(p->program, name), (float)slot->cols, (float)slot->rows);
    snprintf(name, sizeof name, "uCell%d", i);
    glUniform2f(glGetUniformLocation(p->program, name), (float)slot->cw, (float)slot->ch);
    snprintf(name, sizeof name, "uScroll%d", i);
    slot->u_scroll = glGetUniformLocation(p->program, name);
}

/* what the layers are lit by, and the sky behind them */
static void glyph_pass_set_light(const Pass *p, const GlrFrame *frame, bool has_shadows) {
    const GlrGrade *grade = &frame->grade;
    glUniform4f(p->u_light, grade->light.r, grade->light.g, grade->light.b, grade->colour);
    glUniform4f(p->u_air, grade->air.r, grade->air.g, grade->air.b, frame->lit ? 1.0f : 0.0f);
    const SkyAir *air = frame->air;
    if (air && air->horizon > 0) {
        air_upload(air);
        glUniform3f(p->u_sky, air->horizon * (float)R.cfg.fb_h, air->grain, air->sea);
        glUniform2fv(p->u_patch_at, SKY_PATCHES, &air->patch_at[0].x);
    } else {
        glUniform3f(p->u_sky, 0, 0, 0);
    }
    glUniform4f(p->u_matter, grade->matter.r, grade->matter.g, grade->matter.b, 0);
    glUniform4f(p->u_shade, grade->shade.r, grade->shade.g, grade->shade.b,
                has_shadows ? 1.0f : 0.0f);
}

static bool fbo_init(void) {
    glGenFramebuffers(1, &R.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    if (!glr_texture_create(&R.fbo_tex, air_unit() + 1)) {
        return false;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, R.cfg.fb_w, R.cfg.fb_h, 0, GL_RGB, GL_UNSIGNED_BYTE,
                 NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.fbo_tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "GL: offscreen framebuffer incomplete\n");
        return false;
    }
    return true;
}

static Viewport letterbox(void) {
    if (R.cfg.offscreen) {
        return (Viewport){ 0, 0, (float)R.cfg.fb_w, (float)R.cfg.fb_h };
    }
    float scale = (float)R.win_w / (float)R.cfg.fb_w;
    if ((float)R.cfg.fb_h * scale > (float)R.win_h) {
        scale = (float)R.win_h / (float)R.cfg.fb_h;
    }
    float w = (float)R.cfg.fb_w * scale, h = (float)R.cfg.fb_h * scale;
    return (Viewport){ ((float)R.win_w - w) * 0.5f, ((float)R.win_h - h) * 0.5f, w, h };
}

/* The graphics part of a processor is called by its family alone ("AMD Radeon Graphics", "Mesa
 * Intel(R) UHD Graphics"), a card by its number. */
static LookDetail detail_for_card(LookDetail wanted) {
    if (wanted != DETAIL_AUTO) {
        return wanted;
    }
    const char *name = (const char *)glGetString(GL_RENDERER);
    const bool is_slow = strstr(name, "Radeon Graphics") || strstr(name, "Intel");
    return is_slow ? DETAIL_LIGHT : DETAIL_FULL;
}

static void draw_look(const GlrFrame *frame) {
    const Viewport v = letterbox();
    const GlrTarget target = { R.cfg.offscreen ? R.fbo : 0, v.x, v.y, v.w, v.h };
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glClear(GL_COLOR_BUFFER_BIT);
    glr_look_draw(frame->look, &frame->layers[frame->count - 1], target);
    glBindVertexArray(R.vao);
}

/* reads the older query only if its result is in, so a slow GPU never stalls the CPU here */
static void timer_begin(void) {
    int32_t q = R.query_index;
    if (R.query_ready[q]) {
        GLuint64 available = 0;
        glGetQueryObjectui64v(R.query[q], GL_QUERY_RESULT_AVAILABLE, &available);
        if (available) {
            GLuint64 ns;
            glGetQueryObjectui64v(R.query[q], GL_QUERY_RESULT, &ns);
            R.gpu_ms = (float)ns * NS_PER_MS;
        }
    }
    glBeginQuery(GL_TIME_ELAPSED, R.query[q]);
}

static void timer_end(void) {
    glEndQuery(GL_TIME_ELAPSED);
    R.query_ready[R.query_index] = true;
    R.query_index = (R.query_index + 1) % QUERY_FRAMES;
}

static void layer_upload(const LayerSlot *slot, const GlrLayer *layer, int32_t index) {
    glActiveTexture(GL_TEXTURE0 + (GLenum)(index * UNITS_PER_LAYER));
    glBindTexture(GL_TEXTURE_2D, slot->state_tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, slot->cols, slot->rows, GL_RGBA, GL_UNSIGNED_BYTE,
                    layer->grid->cells);
    if (layer->grid->flags) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)(index * UNITS_PER_LAYER + 2));
        glBindTexture(GL_TEXTURE_2D, slot->flags_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, slot->cols, slot->rows, GL_RED, GL_UNSIGNED_BYTE,
                        layer->grid->flags);
    }
    glUseProgram(R.glyph_pass.program);
    glUniform2f(slot->u_scroll, layer->scroll_cells.x * (float)slot->cw,
                layer->scroll_cells.y * (float)slot->ch);
    char name[NAME_CHARS];
    snprintf(name, sizeof name, "uOverlay%d", index);
    glUniform1i(glGetUniformLocation(R.glyph_pass.program, name), layer->overlay);
    snprintf(name, sizeof name, "uKeep%d", index);
    glUniform1f(glGetUniformLocation(R.glyph_pass.program, name), 1 - layer->dim_below);
}
