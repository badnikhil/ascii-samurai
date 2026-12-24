#include "glr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "glr_gl.h"
#include "glr_look.h"
#include "glr_shadow.h"

#define ATLAS_MAGIC "ATL1"
#define ATLAS_HEADER_WORDS 3
#define RGB_BYTES 3
#define QUERY_FRAMES 2 /* double-buffered timer queries */
#define SHADER_LOG_CHARS 1024
#define SHADER_SRC_CHARS 16384
#define NAME_CHARS 128
#define SHORT_NAME_CHARS 24
#define NS_PER_MS 1e-6f
#define ATLAS_PATH_CHARS 64
#define PLATE_KEEP "0.3" /* how much of the layers below shows through an overlay's plate */
#define PLATE_TINT "vec3(6.0, 8.0, 12.0) / 255.0" /* and what the plate adds to it */
#define UNITS_PER_LAYER 3                         /* cells, atlas, flags */
/* light, patches and far_land of a SkyAir, one below the other */
#define AIR_TEXTURE_ROWS (SKY_AIR_ROWS + SKY_PATCH_ROWS + 1)
typedef char sky_air_begins_with_its_texture
    [offsetof(SkyAir, patch_at) == sizeof(Rgbf) * AIR_TEXTURE_ROWS * SKY_AIR_COLS ? 1 : -1];
#define FAR_LAND_TINT "vec3(0.8, 1.25, 0.75)" /* of bare matter: it is overgrown */
#define FAR_LAND_HAZE "0.25" /* so much of the horizon's light lies before the far land */
#define FAR_LAND_GRAIN "0.5"
#define FAR_LAND_GRAIN_GLYPHS "(14, 26, 14, 12, 26)" /* . : . , : */
#define SEA_TINT "vec3(0.42, 0.55, 0.62)" /* of the sky it mirrors; the water takes the rest */
#define SEA_GRAIN "1.1"                   /* how much brighter its waves are than the water */
#define GRAIN_ONE_IN "16u"                /* so many of this many cells have a glyph: */
#define GRAIN_GLYPHS "5"
#define SKY_GRAIN_GLYPHS "(14, 7, 14, 64, 12)"  /* . ' . ` , */
#define SEA_GRAIN_GLYPHS "(62, 13, 62, 13, 63)" /* ~ - ~ - _ */

#define DEFINE_GL(type, name) GLR_HIDDEN type name;
GL_FUNCS(DEFINE_GL)

/* clang-format off */
static const char *VERTEX_SRC =
    "#version 330 core\n"
    "void main() {\n"
    "  vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);\n"
    "  gl_Position = vec4(p, 0, 1);\n"
    "}\n";

/* The rods' share of the three primaries (Larson, Rushmeier and Piatko 1997: scotopic luminance
 * from XYZ, for sRGB, scaled to 1): red goes dark, blue-green stays. ROD_HUE is the blue-grey they
 * are shown in, at luminance 1. WHITE is the light that comes out as full white. */
#define ROD_WEIGHTS "vec3(0.033, 0.765, 0.202)"
#define ROD_HUE "vec3(0.74, 1.0, 1.77)"
#define WHITE "8.0"

/* the glyph pass: p = framebuffer pixel (y down); each layer finds its cell, its glyph and the
 * atlas bit, and covers the colour so far where it has ink; in an overlay layer every cell that
 * is not empty first darkens what is below it, so text and GLYPH_PLATE cells make one even plate */
static const char *GLYPH_HEAD =
    "#version 330 core\n"
    "uniform vec2 uFb;\n"
    "uniform vec4 uViewport;\n"
    "uniform float uGlyphs;\n"
    "uniform vec4 uLight, uAir, uMatter;\n" /* uLight.a: GlrGrade.colour; uAir.a: GlrFrame.lit */
    "uniform sampler2D uSunlit;\n" /* glr_shadow.h; a texel is a cell of the figure grid */
    "uniform vec4 uShade;\n"       /* GlrGrade.shade; a = 1: there are shadows */
    "uniform sampler2D uAirNet;\n"
    "uniform vec3 uSky;\n" /* the horizon in pixels from the top, or 0; SkyAir.grain; is it sea */
    "uniform vec2 uPatchAt[" GLSL_INT(SKY_PATCHES) "];\n" /* in figure cells */
    "vec3 air = uAir.rgb;\n" /* behind this pixel */
    "bool isCovered = false;\n" /* by a patch, from what is farther away in the sky */
    /* set by the layers: is there anything solid here, does the ink on top shine by itself */
    "bool isSolid = false, isEmissive = false;\n"
    "vec4 sunlit = vec4(1.0);\n" /* how much of the direct light reaches each layer's things */
    "int inkLayer = 3;\n" /* whose ink is on top; 3: none */
    "vec3 light_at(float part) { return mix(uShade.rgb, vec3(1.0), part); }\n"
    "vec4 paper = vec4(0.0);\n" /* linear, before the light; a = 1: there is some */
    "out vec4 outColour;\n"
    /* The middle of the pixel that a place is in. When a layer is scrolled by half a pixel, all its
     * lookups lie on the border between two pixels, and rounding chose one of them, or a column of
     * the next glyph, anew for each: single frames flashed. The hair decides for all of them; it is
     * no multiple of 1/128, the steps in which the picture scrolls far from the world's corner. */
    "vec2 pixel_of(vec2 place) { return floor(place + 0.003) + 0.5; }\n"
    /* the noise of one step in 255 hides the steps of a slow change on large dark areas */
    "void shade(inout vec4 col) {\n"
    "  vec3 earth = paper.a > 0.0 ? paper.rgb * uLight.rgb : uMatter.rgb;\n"
    "  vec3 behind = isSolid ? earth : air;\n"
    "  vec3 ink = pow(col.rgb, vec3(2.2)) * uLight.rgb;\n"
    "  vec3 seen = mix(behind, ink, col.a);\n"
    "  seen = mix(dot(seen, " ROD_WEIGHTS ") * " ROD_HUE ", seen, uLight.a);\n"
    "  seen = min(seen * (1.0 + seen / (" WHITE " * " WHITE ")) / (1.0 + seen), 1.0);\n"
    /* The shadow comes after the roll-off, or it would hardly show on bright things. */
    "  vec3 below = isSolid ? light_at(sunlit[0]) : vec3(1.0);\n"
    "  vec3 part = mix(below, light_at(sunlit[inkLayer]), col.a);\n"
    "  seen *= mix(vec3(dot(part, " ROD_WEIGHTS ")), part, uLight.a);\n"
    "  float wave = dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715));\n"
    "  float noise = fract(52.9829189 * fract(wave));\n"
    "  col.rgb = pow(seen, vec3(1.0 / 2.2)) + (noise - 0.5) / 255.0;\n"
    "}\n"
    /* light on what the layers so far drew, once: before the first overlay or at the end */
    "bool isLit = false;\n"
    "vec3 glow = vec3(0.0);\n" /* what the sky layer adds to this pixel */
    "void light(inout vec4 col) {\n"
    "  if (isLit) return;\n"
    "  isLit = true;\n"
    "  if (uAir.a > 0.0 && !isEmissive) shade(col);\n"
    /* a patch shines through the air in front of it: the two add up as light, not as levels */
    "  if (!isCovered) col.rgb += glow;\n"
    "  else col.rgb = pow(min(pow(max(col.rgb, 0.0), vec3(2.2)) + glow, 1.0), vec3(1.0 / 2.2));\n"
    "}\n"
    /* The colour of the sky, and its own glyphs, one for good in some of the cells: only their
     * brightness changes, with the air's. The sea is the sky upside down, darker, with waves. The
     * far land hides both and everything else in the sky. */
    "void open_air(sampler2D atlas, vec2 cell, vec2 px) {\n"
    "  if (uSky.x == 0.0) return;\n"
    "  const vec2 NET = vec2(" GLSL_INT(SKY_AIR_COLS) ", " GLSL_INT(SKY_AIR_ROWS) ");\n"
    "  vec2 texel = 1.0 / vec2(textureSize(uAirNet, 0));\n"
    "  float right = px.x / uFb.x * (NET.x - 1.0) + 0.5;\n"
    "  vec2 land = texture(uAirNet, vec2(right, 1.0 / texel.y - 0.5) * texel).rg * uFb.y;\n"
    "  bool isLand = px.y >= land.x && px.y < land.y;\n"
    "  bool isBelow = px.y >= uSky.x, isSea = isBelow && uSky.z > 0.0;\n"
    "  float down = isLand || isBelow && !isSea ? uSky.x : isSea ? 2.0 * uSky.x - px.y : px.y;\n"
    "  air *= texture(uAirNet, vec2(right, down / uSky.x * (NET.y - 1.0) + 0.5) * texel).rgb;\n"
    "  float grain = isBelow ? 0.0 : uSky.y;\n"
    "  if (isLand) {\n"
    "    isCovered = true;\n"
    "    air = mix(uMatter.rgb * " FAR_LAND_TINT ", air, " FAR_LAND_HAZE ");\n"
    "    grain = " FAR_LAND_GRAIN ";\n"
    "  } else if (isSea) {\n"
    "    air *= " SEA_TINT ";\n"
    "    grain = " SEA_GRAIN ";\n"
    "  }\n"
    "  if (grain == 0.0) return;\n"
    "  vec2 c = floor(px / cell), q = px / cell - c;\n"
    "  uint n = uint(c.x) * 73856093u ^ uint(c.y) * 19349663u;\n"
    "  n = (n ^ (n >> 13)) * 1274126177u;\n"
    "  n ^= n >> 16;\n"
    "  int pick = int(n % " GRAIN_ONE_IN ");\n"
    "  if (pick >= " GRAIN_GLYPHS ") return;\n"
    "  int g = isLand  ? int[]" FAR_LAND_GRAIN_GLYPHS "[pick]\n"
    "          : isSea ? int[]" SEA_GRAIN_GLYPHS "[pick] : int[]" SKY_GRAIN_GLYPHS "[pick];\n"
    "  float ink = texture(atlas, vec2((float(g) + q.x) / uGlyphs, q.y)).r;\n"
    "  float strength = float((n >> 8) & 255u) / 255.0;\n"
    "  air *= 1.0 + grain * (0.4 + 0.6 * strength) * step(0.5, ink);\n"
    "}\n"
    "void patches(vec2 cell, vec2 px) {\n"
    "  const ivec2 SIZE = ivec2(" GLSL_INT(SKY_PATCH_COLS) ", " GLSL_INT(SKY_PATCH_ROWS) ");\n"
    "  if (px.y >= uSky.x) return;\n"
    "  for (int i = 0; i < " GLSL_INT(SKY_PATCHES) "; i++) {\n"
    "    ivec2 c = ivec2(floor(px * " GLSL_INT(SKY_PATCH_SCALE) ".0 / cell - uPatchAt[i]));\n"
    "    if (any(lessThan(c, ivec2(0))) || any(greaterThanEqual(c, SIZE))) continue;\n"
    "    c += ivec2(i * SIZE.x, " GLSL_INT(SKY_AIR_ROWS) ");\n"
    "    vec3 light = texelFetch(uAirNet, c, 0).rgb;\n"
    "    if (light.r < 0.0) continue;\n"
    "    isCovered = true;\n"
    "    glow = light;\n"
    "    return;\n"
    "  }\n"
    "}\n"
    /* a glyph of the sky lies up to two cells right of or below the cell that holds it, so a
     * pixel asks nine cells. Where glyphs overlap the brighter one shows */
    "void sky(sampler2D state, sampler2D atlas, sampler2D offsets, vec2 grid, vec2 cell,\n"
    "         vec2 px, vec4 col) {\n"
    "  if (isSolid || col.a > 0.0) return;\n"
    "  px = pixel_of(px);\n" /* it is on a border in a window of half the size */
    "  open_air(atlas, cell, px);\n"
    "  if (!isCovered) patches(cell, px);\n"
    "  if (isCovered) return;\n"
    "  vec2 home = floor(px / cell);\n"
    "  if (texture(state, (home + 0.5) / grid).r == 0.0) return;\n"
    "  for (int i = 0; i < 9; i++) {\n"
    "    vec2 c = home - vec2(i % 3, i / 3);\n"
    "    if (c.x < 0.0 || c.y < 0.0) continue;\n"
    "    vec4 s = texture(state, (c + 0.5) / grid);\n"
    "    float g = floor(s.r * 255.0 + 0.5);\n"
    "    if (g < 0.5 || g > 254.5) continue;\n"
    "    bool diagonal = g >= float(" GLSL_INT(SKY_DIAGONAL) ");\n"
    "    if (diagonal) g -= float(" GLSL_INT(SKY_DIAGONAL) ");\n"
    "    int o = int(texture(offsets, (c + 0.5) / grid).r * 255.0 + 0.5);\n"
    "    int place = o / " GLSL_INT(SKY_STEPS) ", at = o % " GLSL_INT(SKY_STEPS) ";\n"
    "    vec2 start = vec2(at % " GLSL_INT(SKY_STEPS_X) ", at / " GLSL_INT(SKY_STEPS_X) ");\n"
    "    start /= vec2(" GLSL_INT(SKY_STEPS_X) ", " GLSL_INT(SKY_STEPS_Y) ");\n"
    "    vec2 q = px / cell - c - start - vec2(place == 1 || diagonal, place == 2 || diagonal);\n"
    "    if (any(lessThan(q, vec2(0.0))) || any(greaterThanEqual(q, vec2(1.0)))) continue;\n"
    "    float ink = texture(atlas, vec2((g + q.x) / uGlyphs, q.y)).r;\n"
    "    glow = max(glow, s.gba * step(0.5, ink));\n"
    "  }\n"
    "}\n"
    "int flags_at(sampler2D flags, vec2 grid, vec2 cell, vec2 scroll, vec2 px) {\n"
    "  vec2 c = floor(pixel_of(px + scroll) / cell);\n"
    "  return int(texture(flags, (c + 0.5) / grid).r * 255.0 + 0.5);\n"
    "}\n"
    "void layer(int index, sampler2D state, sampler2D atlas, int f, vec2 grid, vec2 cell,\n"
    "           vec2 scroll, bool overlay, float keep, vec2 px, inout vec4 col) {\n"
    "  if (overlay) light(col);\n"
    "  col.rgb *= keep;\n"
    "  vec2 p = pixel_of(px + scroll);\n"
    "  vec2 c = floor(p / cell);\n"
    "  vec2 q = (p - c * cell) / cell;\n"
    "  vec4 s = texture(state, (c + 0.5) / grid);\n"
    "  float g = floor(s.r * 255.0 + 0.5);\n"
    "  if (overlay && g > 0.5) {\n"
    "    col.rgb = col.rgb * " PLATE_KEEP " + " PLATE_TINT ";\n"
    "  }\n"
    "  float ink = texture(atlas, vec2((g + q.x) / uGlyphs, q.y)).r;\n"
    "  float known = step(0.5, g) * step(g, uGlyphs - 1.0);\n"
    "  float hit = known * step(0.5, ink);\n"
    "  isSolid = isSolid || (f & " GLSL_INT(CELL_SOLID) ") != 0;\n"
    "  int paperStep = f >> " GLSL_INT(CELL_PAPER_SHIFT) ";\n"
    "  if (paperStep > 0) {\n"
    "    float part = float(paperStep) / " GLSL_INT(CELL_PAPER_STEPS) ".0;\n"
    "    paper = vec4(pow(s.gba, vec3(2.2)) * part * part, 1.0);\n"
    "  }\n"
    "  if (hit > 0.5) {\n"
    "    isEmissive = (f & " GLSL_INT(CELL_EMISSIVE) ") != 0;\n"
    "    inkLayer = min(index, 3);\n"
    "  }\n"
    "  col = mix(col, vec4(s.gba, 1.0), hit);\n"
    "}\n";
/* %1$d is the layer's index, as often as it is needed, and %2$d the one whose atlas it uses */
static const char *GLYPH_LAYER_UNIFORMS =
    "uniform sampler2D uState%1$d, uAtlas%1$d;\n"
    "uniform vec2 uGrid%1$d, uCell%1$d, uScroll%1$d;\n"
    "uniform bool uOverlay%1$d;\n"
    "uniform float uKeep%1$d;\n";
static const char *GLYPH_FLAGS_UNIFORM = "uniform sampler2D uFlags%1$d;\n";
static const char *GLYPH_MAIN_OPEN =
    "void main() {\n"
    "  vec2 px = vec2((gl_FragCoord.x - uViewport.x) * uFb.x / uViewport.z,\n"
    "                 (uViewport.y + uViewport.w - gl_FragCoord.y) * uFb.y / uViewport.w);\n"
    "  px = floor(px * 64.0 + 0.5) / 64.0;\n" /* the division is a hair off */
    "  vec4 col = vec4(0.0);\n"
    "  if (uShade.a > 0.0) {\n"
    "    vec2 at = pixel_of(px + uScroll0) / uCell0 * " GLSL_INT(GLR_SUNLIT_SCALE) ".0;\n"
    "    sunlit = vec4(texelFetch(uSunlit, ivec2(at), 0).rgb, 1.0);\n"
    "  }\n";
static const char *GLYPH_LAYER_CALL =
    "  layer(%1$d, uState%1$d, uAtlas%2$d,\n"
    "        flags_at(uFlags%1$d, uGrid%1$d, uCell%1$d, uScroll%1$d, px),\n"
    "        uGrid%1$d, uCell%1$d, uScroll%1$d, uOverlay%1$d, uKeep%1$d, px, col);\n";
static const char *GLYPH_BARE_LAYER_CALL = /* without flags */
    "  layer(%1$d, uState%1$d, uAtlas%2$d, 0,\n"
    "        uGrid%1$d, uCell%1$d, uScroll%1$d, uOverlay%1$d, uKeep%1$d, px, col);\n";
static const char *GLYPH_SKY_CALL =
    "  sky(uState%1$d, uAtlas%2$d, uFlags%1$d, uGrid%1$d, uCell%1$d, px, col);\n";
static const char *GLYPH_MAIN_CLOSE =
    "  light(col);\n"
    "  outColour = vec4(col.rgb, 1.0);\n"
    "}\n";
/* clang-format on */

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

static bool load_functions(GlrProcLoader load);
static bool read_header(FILE *f, Atlas *a);
static void read_names(void);
static bool layer_init(LayerSlot *slot, const GlrFrame *layout, int32_t index);
static int32_t atlas_layer(const GlrFrame *layout, int32_t index);
static bool passes_init(const GlrFrame *layout);
static int32_t samplers_needed(const GlrFrame *layout);
static int32_t air_unit(void);
static bool air_init(void);
static void air_upload(const SkyAir *air);
static bool atlas_upload(GLuint tex, int32_t unit, const Atlas *a);
static bool glyph_pass_init(Pass *p, const GlrFrame *layout);
static void glyph_pass_bind_layer(const Pass *p, LayerSlot *slot, int32_t i);
static bool build_glyph_source(char *out_src, size_t n, const GlrFrame *layout);
static GLuint compile(GLenum type, const char *src);
static bool fbo_init(void);
static Viewport letterbox(void);
static void draw_look(const GlrFrame *frame);
static LookDetail detail_for_card(LookDetail wanted);
static void timer_begin(void);
static void timer_end(void);
static void layer_upload(const LayerSlot *slot, const GlrLayer *layer, int32_t index);

bool atlas_init(Atlas *a, int32_t cw, int32_t ch) {
    a->cw = cw;
    a->ch = ch;
    a->bits = calloc((size_t)GLYPH_COUNT * (size_t)cw * (size_t)ch, 1);
    if (!a->bits) {
        fprintf(stderr, "atlas: cannot allocate %dx%d\n", cw, ch);
    }
    return a->bits != NULL;
}

bool atlas_load(Atlas *a, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "atlas: missing %s (run: make atlas)\n", path);
        return false;
    }
    bool ok = read_header(f, a) && atlas_init(a, a->cw, a->ch);
    if (ok) {
        size_t n = (size_t)GLYPH_COUNT * (size_t)a->cw * (size_t)a->ch;
        ok = fread(a->bits, 1, n, f) == n;
    }
    fclose(f);
    if (!ok) {
        fprintf(stderr, "atlas: bad file %s\n", path);
    }
    return ok;
}

void atlas_path(int32_t cw, int32_t ch, char *out_path, size_t n) {
    snprintf(out_path, n, "assets/atlas_%dx%d.raw", cw, ch);
}

bool atlas_is_baked(int32_t cw, int32_t ch) {
    char path[ATLAS_PATH_CHARS];
    atlas_path(cw, ch, path, sizeof path);
    return access(path, R_OK) == 0;
}

void atlas_free(Atlas *a) {
    free(a->bits);
    a->bits = NULL;
}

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
    if (!load_functions(load)) {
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
    const GlrGrade *grade = &frame->grade;
    glUniform4f(R.glyph_pass.u_light, grade->light.r, grade->light.g, grade->light.b,
                grade->colour);
    glUniform4f(R.glyph_pass.u_air, grade->air.r, grade->air.g, grade->air.b,
                frame->lit ? 1.0f : 0.0f);
    const SkyAir *air = frame->air;
    if (air && air->horizon > 0) {
        air_upload(air);
        glUniform3f(R.glyph_pass.u_sky, air->horizon * (float)R.cfg.fb_h, air->grain, air->sea);
        glUniform2fv(R.glyph_pass.u_patch_at, SKY_PATCHES, &air->patch_at[0].x);
    } else {
        glUniform3f(R.glyph_pass.u_sky, 0, 0, 0);
    }
    glUniform4f(R.glyph_pass.u_matter, grade->matter.r, grade->matter.g, grade->matter.b, 0);
    glUniform4f(R.glyph_pass.u_shade, grade->shade.r, grade->shade.g, grade->shade.b,
                has_shadows ? 1.0f : 0.0f);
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

bool glr_write_ppm(FILE *f) {
    if (!R.cfg.offscreen) {
        fprintf(stderr, "glr: stills need the offscreen renderer\n");
        return false;
    }
    const size_t w = (size_t)R.cfg.fb_w, h = (size_t)R.cfg.fb_h;
    uint8_t *px = malloc(w * h * RGB_BYTES);
    if (!px) {
        fprintf(stderr, "glr: no memory for a still\n");
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, R.cfg.fb_w, R.cfg.fb_h, GL_RGB, GL_UNSIGNED_BYTE, px);
    bool ok = fprintf(f, "P6\n%d %d\n255\n", R.cfg.fb_w, R.cfg.fb_h) > 0;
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

static bool load_functions(GlrProcLoader load) {
#define LOAD_GL(type, name)                                  \
    name = (type)load(#name);                                \
    if (!name) {                                             \
        fprintf(stderr, "GL: missing function %s\n", #name); \
        return false;                                        \
    }
    GL_FUNCS(LOAD_GL)
    return true;
}

static bool read_header(FILE *f, Atlas *a) {
    char magic[4];
    uint32_t header[ATLAS_HEADER_WORDS];
    bool ok = fread(magic, 1, sizeof magic, f) == sizeof magic &&
              memcmp(magic, ATLAS_MAGIC, sizeof magic) == 0;
    ok = ok && fread(header, sizeof header[0], ATLAS_HEADER_WORDS, f) == ATLAS_HEADER_WORDS;
    ok = ok && header[2] == GLYPH_COUNT && header[0] > 0 && header[1] > 0;
    if (ok) {
        a->cw = (int32_t)header[0];
        a->ch = (int32_t)header[1];
    }
    return ok;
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
    if (atlas_layer(layout, index) == index &&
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

/* the first layer with the same atlas: they share its texture, and a sampler of the few there are
 */
static int32_t atlas_layer(const GlrFrame *layout, int32_t index) {
    int32_t first = 0;
    while (layout->layers[first].atlas != layout->layers[index].atlas) {
        first++;
    }
    return first;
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
        samplers += 1 + (atlas_layer(layout, i) == i) + (layout->layers[i].grid->flags != NULL);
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

bool glr_texture_create(GLuint *out_tex, int32_t unit) {
    glGenTextures(1, out_tex);
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, *out_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return *out_tex != 0;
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
    char src[SHADER_SRC_CHARS];
    if (!build_glyph_source(src, sizeof src, layout)) {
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

/* GLSL 3.30 cannot index sampler arrays dynamically, so the source names each layer's uniforms */
static bool build_glyph_source(char *out_src, size_t n, const GlrFrame *layout) {
    size_t at = (size_t)snprintf(out_src, n, "%s", GLYPH_HEAD);
    for (int32_t i = 0; i < layout->count && at < n; i++) {
        at += (size_t)snprintf(out_src + at, n - at, GLYPH_LAYER_UNIFORMS, i);
        if (layout->layers[i].grid->flags && at < n) {
            at += (size_t)snprintf(out_src + at, n - at, GLYPH_FLAGS_UNIFORM, i);
        }
    }
    at += at < n ? (size_t)snprintf(out_src + at, n - at, "%s", GLYPH_MAIN_OPEN) : 0;
    for (int32_t i = 0; i < layout->count && at < n; i++) {
        const GlrLayer *layer = &layout->layers[i];
        const char *call = layer->sky           ? GLYPH_SKY_CALL
                           : layer->grid->flags ? GLYPH_LAYER_CALL
                                                : GLYPH_BARE_LAYER_CALL;
        at += (size_t)snprintf(out_src + at, n - at, call, i, atlas_layer(layout, i));
    }
    at += at < n ? (size_t)snprintf(out_src + at, n - at, "%s", GLYPH_MAIN_CLOSE) : 0;
    if (at >= n) {
        fprintf(stderr, "GL: glyph shader source does not fit\n");
        return false;
    }
    return true;
}

GLuint glr_program_create(const char *fragment_src) {
    return glr_program_link(VERTEX_SRC, fragment_src);
}

GLuint glr_program_link(const char *vertex_src, const char *fragment_src) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertex_src);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragment_src);
    if (!vs || !fs) {
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[SHADER_LOG_CHARS];
        glGetProgramInfoLog(program, sizeof log, NULL, log);
        fprintf(stderr, "GL link: %s\n", log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint compiled;
    glGetShaderiv(s, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char log[SHADER_LOG_CHARS];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "GL shader: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool glr_gl_ok(const char *stage) {
    bool ok = true;
    for (GLenum err = glGetError(); err != GL_NO_ERROR; err = glGetError()) {
        fprintf(stderr, "GL: error 0x%x during %s\n", err, stage);
        ok = false;
    }
    return ok;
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
