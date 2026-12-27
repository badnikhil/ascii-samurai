#include "glr_glyph_source.h"

#include <stdio.h>

#include "glr_gl.h"
#include "glr_shadow.h"

#define PLATE_KEEP "0.3" /* how much of the layers below shows through an overlay's plate */
#define PLATE_TINT "vec3(6.0, 8.0, 12.0) / 255.0" /* and what the plate adds to it */
#define FAR_LAND_TINT "vec3(0.8, 1.25, 0.75)"     /* of bare matter: it is overgrown */
#define FAR_LAND_HAZE "0.25" /* so much of the horizon's light lies before the far land */
#define FAR_LAND_GRAIN "0.5"
#define FAR_LAND_GRAIN_GLYPHS "(14, 26, 14, 12, 26)" /* . : . , : */
#define SEA_TINT "vec3(0.42, 0.55, 0.62)" /* of the sky it mirrors; the water takes the rest */
#define SEA_GRAIN "1.1"                   /* how much brighter its waves are than the water */
#define GRAIN_ONE_IN "16u"                /* so many of this many cells have a glyph: */
#define GRAIN_GLYPHS "5"
#define SKY_GRAIN_GLYPHS "(14, 7, 14, 64, 12)"  /* . ' . ` , */
#define SEA_GRAIN_GLYPHS "(62, 13, 62, 13, 63)" /* ~ - ~ - _ */

/* clang-format off */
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

/* GLSL 3.30 cannot index sampler arrays dynamically, so the source names each layer's uniforms */
bool glr_glyph_source(char *out_src, size_t n, const GlrFrame *layout) {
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
        at += (size_t)snprintf(out_src + at, n - at, call, i, glr_atlas_layer(layout, i));
    }
    at += at < n ? (size_t)snprintf(out_src + at, n - at, "%s", GLYPH_MAIN_CLOSE) : 0;
    if (at >= n) {
        fprintf(stderr, "GL: glyph shader source does not fit\n");
        return false;
    }
    return true;
}

int32_t glr_atlas_layer(const GlrFrame *layout, int32_t index) {
    int32_t first = 0;
    while (layout->layers[first].atlas != layout->layers[index].atlas) {
        first++;
    }
    return first;
}
