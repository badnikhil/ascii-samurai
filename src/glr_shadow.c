#include "glr_shadow.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "glr_gl.h"

enum {
    LAND_UNIT = GLR_SUNLIT_UNIT + 1,
    WORLD_DEPTH_UNIT,
    FIGURE_DEPTH_UNIT,
    CASTERS_UNIT,
};
#define TEXELS_PER_CASTER 2
#define NO_SEA -1e30f /* a shader need not know infinity */

/* The disc of the sun, like the moon's, is 0.53 degrees wide: so much wider does the soft edge of a
 * shadow get with every metre from what casts it. */
#define DISC_WIDTH "0.0093"
/* A cell shows the mean over its own width and a little more, or edges would jump from cell to
 * cell when something moves. */
#define BLUR_CELLS "1.6"
/* The way over the land: from the first look each step is so much longer than the last, and looks
 * at heights averaged over a step. The last one is 1.6 km away, more than the island is wide. */
#define LAND_STEPS "96"
#define LAND_FIRST_M "0.5"
#define LAND_STRIDE "1.06"
#define LIFT_M "0.02" /* above the ground, or it would hide itself; and so deep a post stands */
#define SKIN_M "0.35" /* so deep a small shadow shows on the cut earth of the side view */
/* The line of the cut stands for the ground in front of it and behind: what falls so near is seen
 * in full, and what falls farther from it less and less, to nothing there. */
#define STRIP_FULL_M "0.5"
#define STRIP_END_M "5.0"
#define CUT_ABOVE_M "0.1"    /* a cell so little over the cut earth still shows its line ... */
#define CUT_BESIDE_M "0.2"   /* ... and so little before or behind it */
#define OWN_M "0.06"         /* a figure cell so near to a caster is a part of it */
#define HERS_BESIDE_M "2.2"  /* she and her blade are drawn within this of her feet ... */
#define HERS_ABOVE_M "2.8"   /* ... and up or down to here */
#define NOTHING_THERE "1e38" /* DEPTH_FAR_M is more */

/* clang-format off */
static const char *SHADOW_SRC =
    "#version 330 core\n"
    "uniform sampler2D uLand, uWorldDepth, uFigureDepth, uCasters;\n"
    "uniform vec3 uCorner, uPerCol, uPerRow, uPerDepth;\n"
    "uniform vec3 uToLight, uFocus;\n"
    "uniform vec4 uHeroBall;\n"
    "uniform vec2 uPosts;\n"
    "uniform float uHighest, uSeaLevel, uCell;\n"
    "uniform bool uIsCut;\n"
    "uniform int uCount, uHeroCount;\n"
    "out vec4 outSunlit;\n"
    /* the part of the blur, `width` wide round 0, that lies below x */
    "float below(float x, float width) { return smoothstep(-0.5, 0.5, x / width); }\n"
    "float blur_at(float way) { return uCell * " BLUR_CELLS " + " DISC_WIDTH " * way; }\n"
    /* a cell is twice as deep, north to south, as it is wide: `north` is that part of the way
     * across an edge */
    "float blur_across(float way, float north) {\n"
    "  return blur_at(way) + uCell * " BLUR_CELLS " * abs(north);\n"
    "}\n"
    "float land(vec2 at, float level) {\n"
    "  return textureLod(uLand, (at + 0.5) / uPosts, level).r;\n"
    "}\n"
    /* how far the line to the light passes above the land at `way` along the ground, in widths of
     * the soft edge there; the heights are averaged over about `span` */
    "float clearance(vec3 p, vec2 dir, float level_part, float way, float span) {\n"
    "  float height = p.z + way * uToLight.z / level_part;\n"
    "  float gap = height - land(p.xy + dir * way, log2(span) - 1.0);\n"
    "  return gap * level_part / blur_at(way / level_part);\n"
    "}\n"
    /* how low the line comes near a place `there` where it came low in steps of `span`: a step may
     * have missed the top of the ridge */
    "float closer(vec3 p, vec2 dir, float level_part, float there, float span, float least) {\n"
    "  for (int round = 0; round < 2; round++) {\n"
    "    float middle = there;\n"
    "    span /= 3.0;\n"
    "    for (int k = -2; k <= 2; k++) {\n"
    "      float at = middle + float(k) * span;\n"
    "      float now = clearance(p, dir, level_part, at, span);\n"
    "      if (now < least) { least = now; there = at; }\n"
    "    }\n"
    "  }\n"
    "  return least;\n"
    "}\n"
    /* The part of the disc that the land leaves free: walks to the light with growing steps and
     * looks closer at every ridge that the line passes near. At the lowest place alone is not
     * enough: another one becomes the lowest as the sun moves, and the cell jumps. */
    "float over_land(vec3 p) {\n"
    "  float level_part = length(uToLight.xy);\n"
    "  if (level_part < 0.001) return 1.0;\n"
    /* half a blur over the ground, or at wide zoom level ground would shade itself */
    "  p.z += max(" LIFT_M ", uCell * " BLUR_CELLS " / 2.0);\n"
    "  vec2 dir = uToLight.xy / level_part;\n"
    "  float last = (uHighest - p.z) * level_part / max(uToLight.z, 0.001);\n"
    "  float stride = max(" LAND_FIRST_M ", uCell), way = stride;\n"
    "  float least = 1e9, before = 1e9;\n"
    "  bool is_falling = false;\n"
    "  for (int i = 0; i < " LAND_STEPS " && way < last + stride && least > -0.5; i++) {\n"
    "    float now = clearance(p, dir, level_part, way, stride);\n"
    "    if (now > before && is_falling)\n"
    "      least = min(least, closer(p, dir, level_part, way - stride, stride, before));\n"
    "    if (now != before) is_falling = now < before;\n" /* a level floor is still the same dip */
    "    before = now;\n"
    "    stride *= " LAND_STRIDE ";\n"
    "    way += stride;\n"
    "  }\n"
    "  if (is_falling)\n"
    "    least = min(least, closer(p, dir, level_part, way - stride, stride, before));\n"
    "  return below(least, 1.0);\n"
    "}\n"
    /* On the line of the cut the ground is seen edge on, all of the strip at once: there `flat_y`
     * leaves the y out of everything, and `y` says how far from the line a shadow falls. */
    "float in_strip(float y) {\n"
    "  return 1.0 - smoothstep(" STRIP_FULL_M ", " STRIP_END_M ", abs(y));\n"
    "}\n"
    /* how much of the disc a rod covers, seen from p: where the line to the light comes nearest to
     * its middle line, it hides the width from -radius to +radius */
    "float rod(vec3 p, vec4 a, vec4 b, vec3 flat_y, bool own) {\n"
    "  vec3 light = uToLight * flat_y, rod = (b.xyz - a.xyz) * flat_y, to = (p - a.xyz) * flat_y;\n"
    "  float ll = dot(light, light), lr = dot(light, rod), rr = max(dot(rod, rod), 1e-9);\n"
    "  float lt = dot(light, to), rt = dot(rod, to), square = ll * rr - lr * lr;\n"
    "  if (own && length(to - rod * clamp(rt / rr, 0.0, 1.0)) < max(a.w, b.w) + " OWN_M ")\n"
    "    return 0.0;\n"
    "  float part = square > 1e-6 * rr ? clamp((ll * rt - lr * lt) / square, 0.0, 1.0) : 0.0;\n"
    "  float way = (lr * part - lt) / ll;\n"
    "  if (way < 0.0) {\n"
    "    way = 0.0;\n"
    "    part = clamp(rt / rr, 0.0, 1.0);\n"
    "  }\n"
    "  vec3 gap = to + light * way - rod * part;\n"
    "  float off = length(gap), radius = mix(a.w, b.w, part);\n"
    "  float width = blur_across(way, gap.y / max(off, 1e-6));\n"
    "  float hidden = below(off + radius, width) - below(off - radius, width);\n"
    "  if (flat_y.y == 0.0)\n"
    "    hidden *= in_strip(mix(a.y, b.y, part) - uToLight.y * way - p.y);\n"
    "  return hidden;\n"
    "}\n"
    /* the same for a Shape with flat ends: a post, or a rectangle, from z0 = a.z to z1 = a.w. From
     * above the line to the light passes `side` beside its middle and is over it from `first` to
     * `last` along the ground */
    "float upright(vec3 p, vec4 a, vec4 b, vec3 flat_y, bool own) {\n"
    "  vec2 to = (a.xy - p.xy) * flat_y.xy, reach = b.xy + b.z;\n"
    "  if (own && all(lessThan(abs(to), reach + " OWN_M ")) && p.z < a.w + " OWN_M ") return 0.0;\n"
    "  vec2 light = uToLight.xy * flat_y.xy;\n"
    "  float level_part = length(light);\n"
    "  vec2 dir = level_part > 0.001 ? light / level_part : vec2(1.0, 0.0);\n"
    "  level_part = max(level_part, 0.02);\n"
    "  float side = abs(dir.x * to.y - dir.y * to.x), middle = dot(dir, to);\n"
    "  float half_wide = abs(dir.y) * b.x + abs(dir.x) * b.y + b.z;\n"
    "  float half_deep = sqrt(max(b.z * b.z - side * side, 0.0));\n"
    "  float first = middle - half_deep, last = middle + half_deep;\n"
    "  if (b.z == 0.0) {\n"
    "    vec2 slope = 1.0 / (dir + vec2(1e-5));\n"
    "    vec2 one = (to - b.xy) * slope, other = (to + b.xy) * slope;\n"
    "    vec2 near = min(one, other), far = max(one, other);\n"
    "    first = max(near.x, near.y);\n"
    "    last = max(min(far.x, far.y), first);\n"
    "  }\n"
    "  if (last < 0.0) return 0.0;\n"
    "  first = max(first, 0.0);\n"
    "  float climb = uToLight.z / level_part, width = blur_at(first / level_part);\n"
    /* a place in its footprint is under it or on it, however steep the light */
    "  float above = first > 0.0 ? (p.z + first * climb - a.w) * level_part : p.z - a.w;\n"
    "  float under = (a.z - " LIFT_M " - p.z - last * climb) * level_part;\n"
    "  float across = blur_across(first / level_part, dir.x);\n"
    "  float hidden = below(side + half_wide, across) - below(side - half_wide, across);\n"
    "  hidden *= (1.0 - below(above, width)) * (1.0 - below(under, width));\n"
    "  if (flat_y.y == 0.0) hidden *= in_strip(a.y - uToLight.y / level_part * middle - p.y);\n"
    "  return hidden;\n"
    "}\n"
    "float cover(vec3 p, vec3 flat_y, int first, int last, bool own) {\n"
    "  float hidden = 0.0;\n"
    "  for (int i = first; i < last; i++) {\n"
    "    vec4 a = texelFetch(uCasters, ivec2(0, i), 0), b = texelFetch(uCasters, ivec2(1, i), 0);\n"
    "    float one = b.w < 0.0 ? upright(p, a, b, flat_y, own) : rod(p, a, b, flat_y, own);\n"
    "    hidden = max(hidden, one);\n"
    "  }\n"
    "  return hidden;\n"
    "}\n"
    /* does the light pass so near to her that it is worth asking her parts */
    "bool may_be_hers(vec3 p, vec3 flat_y) {\n"
    "  return rod(p, uHeroBall, uHeroBall, flat_y, false) > 0.0;\n"
    "}\n"
    "const vec3 SOLID = vec3(1.0), FLAT = vec3(1.0, 0.0, 1.0);\n"
    /* The cut through the sea is no wall: what stands in it throws no shadow on it. A shadow goes
     * through the water and falls on the bed. */
    "float sunlit(vec3 p, bool own) {\n"
    "  float deep = land(p.xy, 0.0) - p.z;\n"
    "  bool is_open_water = uIsCut && !own && p.z < uSeaLevel && deep < 0.0;\n"
    "  bool on_cut = uIsCut && deep > -" CUT_ABOVE_M " &&\n"
    "                abs(p.y - uFocus.y) < " CUT_BESIDE_M ";\n"
    "  vec3 flat_y = on_cut ? FLAT : SOLID;\n"
    /* the land behind the cut is drawn a row of posts at a time: go back south to where the slope
     * between two rows has the height of this cell, or shadows on it have steps of a metre */
    "  if (uIsCut && !on_cut && deep > 0.0) {\n"
    "    float rise = p.z + deep - land(p.xy - vec2(0.0, 1.0), 0.0);\n"
    "    p.y -= clamp(deep / max(rise, 1e-3), 0.0, 1.0);\n"
    "    deep = land(p.xy, 0.0) - p.z;\n"
    "  }\n"
    "  p.z += max(deep, 0.0);\n"
    "  float lit = over_land(p);\n"
    "  if (lit <= 0.0 || is_open_water) return lit;\n"
    "  float hidden = cover(p, flat_y, uHeroCount, uCount, own);\n"
    "  if (may_be_hers(p, flat_y)) hidden = max(hidden, cover(p, flat_y, 0, uHeroCount, false));\n"
    "  if (on_cut) hidden *= 1.0 - smoothstep(0.0, " SKIN_M ", deep);\n"
    "  return min(lit, 1.0 - hidden);\n"
    "}\n"
    /* she is as good as flat: on the upright plane through her feet */
    "float sunlit_hero(vec3 line) {\n"
    "  vec3 p = line + uPerDepth * ((uFocus.y - line.y) / uPerDepth.y);\n"
    "  vec2 from_feet = abs(p.xz - uFocus.xz);\n"
    "  if (from_feet.x > " HERS_BESIDE_M " || from_feet.y > " HERS_ABOVE_M ") return 1.0;\n"
    "  p.z = max(p.z, land(p.xy, 0.0));\n"
    "  return min(over_land(p), 1.0 - cover(p, SOLID, uHeroCount, uCount, false));\n"
    "}\n"
    "void main() {\n"
    "  ivec2 at = ivec2(gl_FragCoord.xy);\n" /* row 0 is the picture's top, as in the grids */
    "  vec3 line = uCorner + gl_FragCoord.x * uPerCol + gl_FragCoord.y * uPerRow;\n"
    "  float ground = texelFetch(uWorldDepth, at / " GLSL_INT(GLR_SUNLIT_SCALE) ", 0).r;\n"
    "  float figure = texelFetch(uFigureDepth, at, 0).r;\n"
    "  outSunlit = vec4(1.0);\n"
    "  if (ground < " NOTHING_THERE ") outSunlit.r = sunlit(line + ground * uPerDepth, false);\n"
    "  if (figure < " NOTHING_THERE ") outSunlit.g = sunlit(line + figure * uPerDepth, true);\n"
    "  outSunlit.b = sunlit_hero(line);\n"
    "}\n";
/* clang-format on */

static struct {
    GLuint program, fbo, sunlit_tex, land_tex, world_depth_tex, figure_depth_tex, casters_tex;
    GLint u_corner, u_per_col, u_per_row, u_per_depth, u_to_light, u_focus, u_hero_ball, u_posts,
        u_highest, u_sea_level, u_cell, u_is_cut, u_count, u_hero_count;
    int32_t cols, rows;     /* of the result */
    int32_t land_x, land_y; /* the size of the land texture; 0: there is none yet */
    uint32_t land_hash;     /* and what is in it */
} S;

static bool textures_init(const Grid *world, const Grid *figures);
static bool depth_texture_create(GLuint *out_tex, int32_t unit, const Grid *grid);
static void find_uniforms(void);
static void use_texture(GLuint tex, int32_t unit);
static void upload_depth(GLuint tex, int32_t unit, const Grid *grid);
static void upload_land(const Shadows *shadows);
static void set_uniforms(const Shadows *shadows);
static void set_vec3(GLint uniform, Vec3 v);

bool glr_shadow_init(const Grid *world, const Grid *figures) {
    assert(figures->cols == world->cols * GLR_SUNLIT_SCALE &&
           figures->rows == world->rows * GLR_SUNLIT_SCALE);
    memset(&S, 0, sizeof S);
    S.cols = figures->cols;
    S.rows = figures->rows;
    S.program = glr_program_create(SHADOW_SRC);
    if (!S.program || !textures_init(world, figures)) {
        return false;
    }
    find_uniforms();
    glGenFramebuffers(1, &S.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, S.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, S.sunlit_tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "GL: the shadows' framebuffer is incomplete\n");
        return false;
    }
    return glr_gl_ok("shadow pass");
}

void glr_shadow_draw(const Shadows *shadows, const Grid *world, const Grid *figures) {
    upload_land(shadows);
    upload_depth(S.world_depth_tex, WORLD_DEPTH_UNIT, world);
    upload_depth(S.figure_depth_tex, FIGURE_DEPTH_UNIT, figures);
    use_texture(S.casters_tex, CASTERS_UNIT);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, TEXELS_PER_CASTER, shadows->count, GL_RGBA, GL_FLOAT,
                    shadows->casters);
    glBindFramebuffer(GL_FRAMEBUFFER, S.fbo);
    glViewport(0, 0, S.cols, S.rows);
    glUseProgram(S.program);
    set_uniforms(shadows);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void glr_shadow_shutdown(void) {
    glDeleteProgram(S.program);
    glDeleteFramebuffers(1, &S.fbo);
    const GLuint textures[] = { S.sunlit_tex, S.land_tex, S.world_depth_tex, S.figure_depth_tex,
                                S.casters_tex };
    glDeleteTextures(sizeof textures / sizeof textures[0], textures); /* a 0 is ignored */
    memset(&S, 0, sizeof S);
}

static bool textures_init(const Grid *world, const Grid *figures) {
    if (!glr_texture_create(&S.sunlit_tex, GLR_SUNLIT_UNIT)) {
        return false;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S.cols, S.rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    if (!glr_texture_create(&S.casters_tex, CASTERS_UNIT)) {
        return false;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, TEXELS_PER_CASTER, SHADOW_CASTERS_MAX, 0, GL_RGBA,
                 GL_FLOAT, NULL);
    if (!glr_texture_create(&S.land_tex, LAND_UNIT)) {
        return false;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return depth_texture_create(&S.world_depth_tex, WORLD_DEPTH_UNIT, world) &&
           depth_texture_create(&S.figure_depth_tex, FIGURE_DEPTH_UNIT, figures);
}

static bool depth_texture_create(GLuint *out_tex, int32_t unit, const Grid *grid) {
    if (!glr_texture_create(out_tex, unit)) {
        return false;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, grid->cols, grid->rows, 0, GL_RED, GL_FLOAT, NULL);
    return true;
}

static void find_uniforms(void) {
    const struct {
        GLint *out;
        const char *name;
    } UNIFORMS[] = {
        { &S.u_corner, "uCorner" },      { &S.u_per_col, "uPerCol" },
        { &S.u_per_row, "uPerRow" },     { &S.u_per_depth, "uPerDepth" },
        { &S.u_to_light, "uToLight" },   { &S.u_focus, "uFocus" },
        { &S.u_hero_ball, "uHeroBall" }, { &S.u_posts, "uPosts" },
        { &S.u_highest, "uHighest" },    { &S.u_sea_level, "uSeaLevel" },
        { &S.u_cell, "uCell" },          { &S.u_is_cut, "uIsCut" },
        { &S.u_count, "uCount" },        { &S.u_hero_count, "uHeroCount" },
    };
    for (size_t i = 0; i < sizeof UNIFORMS / sizeof UNIFORMS[0]; i++) {
        *UNIFORMS[i].out = glGetUniformLocation(S.program, UNIFORMS[i].name);
    }
    glUseProgram(S.program);
    glUniform1i(glGetUniformLocation(S.program, "uLand"), LAND_UNIT);
    glUniform1i(glGetUniformLocation(S.program, "uWorldDepth"), WORLD_DEPTH_UNIT);
    glUniform1i(glGetUniformLocation(S.program, "uFigureDepth"), FIGURE_DEPTH_UNIT);
    glUniform1i(glGetUniformLocation(S.program, "uCasters"), CASTERS_UNIT);
}

static void use_texture(GLuint tex, int32_t unit) {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

static void upload_depth(GLuint tex, int32_t unit, const Grid *grid) {
    use_texture(tex, unit);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, grid->cols, grid->rows, GL_RED, GL_FLOAT,
                    grid->depth_m);
}

/* The heights hardly ever change. ponytail: any change sends all of them, 4 MB and 1 to 2 ms for
 * the island; send the changed rows when somebody digs every frame. */
static void upload_land(const Shadows *shadows) {
    use_texture(S.land_tex, LAND_UNIT);
    if (S.land_x == shadows->posts_x && S.land_y == shadows->posts_y &&
        S.land_hash == shadows->posts_hash) {
        return;
    }
    S.land_x = shadows->posts_x;
    S.land_y = shadows->posts_y;
    S.land_hash = shadows->posts_hash;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, S.land_x, S.land_y, 0, GL_RED, GL_FLOAT,
                 shadows->posts_m);
    glGenerateMipmap(GL_TEXTURE_2D);
}

static void set_uniforms(const Shadows *shadows) {
    set_vec3(S.u_corner, shadows->corner);
    set_vec3(S.u_per_col, shadows->per_col);
    set_vec3(S.u_per_row, shadows->per_row);
    set_vec3(S.u_per_depth, shadows->per_depth);
    set_vec3(S.u_to_light, shadows->to_light);
    set_vec3(S.u_focus, shadows->focus);
    const Vec3 middle = shadows->hero_middle;
    glUniform4f(S.u_hero_ball, middle.x, middle.y, middle.z, shadows->hero_radius_m);
    glUniform2f(S.u_posts, (float)shadows->posts_x, (float)shadows->posts_y);
    glUniform1f(S.u_highest, shadows->highest_m);
    glUniform1f(S.u_sea_level, fmaxf(shadows->sea_level_m, NO_SEA));
    glUniform1f(S.u_cell, shadows->cell_m);
    glUniform1i(S.u_is_cut, shadows->is_cut);
    glUniform1i(S.u_count, shadows->count);
    glUniform1i(S.u_hero_count, shadows->hero_count);
}

static void set_vec3(GLint uniform, Vec3 v) {
    glUniform3f(uniform, v.x, v.y, v.z);
}
