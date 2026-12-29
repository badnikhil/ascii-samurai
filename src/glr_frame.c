#include "glr_frame.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "glr_gl.h"
#include "glr_programs.h"
#include "glr_rings.h"
#include "glr_sky_shade.h"
#include "glr_textures.h"
#include "hero_hat.h"

#define SHADOW_FAR_M 80.0f /* half the breadth of the far map at most, and at least */
#define SHADOW_FAR_LEAST_M 16.0f
#define PICTURE_ASPECT 1.8f /* or a little more than it has */
#define SNOW_ON_HER_FULL_MM 2.0f

/* when time is short shadows no stronger than this are left out, */
#define FAINT_GONE 0.16f
#define FAINT_WHOLE 0.32f /* and from here on none is; by eye */
#define FAR_JUMP_M 1.0f /* she was put somewhere else */
#define FAR_TURN 0.002f /* and another hour: rad; the sun needs half a minute for it */

typedef struct { /* common.glsl: Frame; vec4s and mat4s only, so C lays it out as std140 does */
    Mat4 to_screen, to_shadow[2];
    Vec4 eye, right, up, fwd, origin, her, to_light, direct, sky, horizon, zenith, glow, to_sun;
    Vec4 awake, map, wind, screen;
    Vec4 spheres[LOOK_SPHERES];
    int32_t counts[4];
    Vec4 gusts;
    float over_mean[LOOK_GUST_BINS];
    Vec4 wave, pond, lit, shade, eyes[SIDE_COUNT], air, fresh, flood, fly_light, clouds, hat,
        hat_up, cracks[CRACKS_MAX];
    float quality[QUALITY_GROUPS];
    Vec4 snow_lies, snow, shelter;
    Vec4 sky_box;
    Vec4 on_rings;
    Vec4 swimmer;
    Vec4 dims, brights;
    Vec4 moon;
    Vec4 yards;
    Vec4 flash_from, flash_to;
    Vec4 wetness;
    Vec4 strike;
    Mat4 to_last;
    Vec4 horse;
    Vec4 burns;
} FrameBlock;

static GLuint buffer;
/* the maps are drawn into: the last one changes places with the far one when it is whole */
enum { MAP_NEAR, MAP_FAR, MAP_FAR_NEXT, MAPS };
static GLuint map_fbo[MAPS];
static struct { /* the far shadow map as it was begun last */
    Mat4 to, to_read; /* of the one that is read, which is the one before in the first half */
    Vec3 origin, her, to_light;
    float half_m;
    void (*dressed_by)(LookSet *set);
    FarShadowPart part;
} far;
static Mat4 near_shadow; /* of the block that was sent last */
static struct {          /* and so are these */
    Mat4 to_screen;
    Vec3 origin;
} last;

static Vec4 vec4_of(Vec3 v, float w);
static Vec4 vec4_of_light(Rgbf c, float w);
static Mat4 to_last_picture(const LookScene *look);
static void add_wind(FrameBlock *block, const LookScene *look);
static float contact_reach_m(const LookScene *look);
static void add_set(FrameBlock *block, const LookScene *look);
static void add_snow(FrameBlock *block, const LookScene *look);
static Mat4 shadow_matrix(const LookScene *look, float half_m, float texels);
static float far_half_m(const OrbitView *camera);
static Mat4 far_shadow_of(const LookScene *look);
static bool is_far_shadow_wrong(const LookScene *look, float half_m);
static void send_shadow_matrix(int32_t map, const Mat4 *to);

void glr_frame_init(void) {
    glGenBuffers(1, &buffer);
}

bool glr_frame_shadows_init(void) {
    const GLuint maps[MAPS] = { glr_texture_of(UNIT_SHADOW_NEAR), glr_texture_of(UNIT_SHADOW_FAR),
                                glr_far_shadow_spare() };
    glGenFramebuffers(MAPS, map_fbo);
    for (int32_t i = 0; i < MAPS; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, map_fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, maps[i], 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        if (!glr_fbo_is_whole("shadow")) {
            return false;
        }
    }
    return true;
}

void glr_frame_shutdown(void) {
    glDeleteBuffers(1, &buffer);
    glDeleteFramebuffers(MAPS, map_fbo);
    memset(&far, 0, sizeof far);
    buffer = 0;
}

size_t glr_frame_bytes(void) {
    return sizeof(FrameBlock);
}

void glr_frame_upload(const LookScene *look, int32_t width, int32_t height) {
    const Terrain *land = look->terrain;
    const OrbitView *camera = &look->camera;
    const LookLight *light = &look->light;
    const Vec3 o = look->origin;
    FrameBlock block = {
        .to_screen = look->to_screen,
        .to_shadow = { shadow_matrix(look, LOOK_SHADOW_NEAR_M, SHADOW_NEAR_TEXELS), far_shadow_of(look) },
        .eye = vec4_of(vec3_sub(camera->eye, o), vec3_len(vec3_sub(camera->eye, look->about))),
        .right = vec4_of(camera->right, 0),
        .up = vec4_of(camera->up, 0),
        .fwd = vec4_of(camera->fwd, camera->far_m),
        .origin = vec4_of(o, fmaxf(land->sea_level_m, -1000) - o.z),
        .her = vec4_of(vec3_sub(look->her, o), look->has_her),
        .to_light = vec4_of(light->to_light, light->shaded),
        .direct = vec4_of_light(light->direct, light->day),
        .sky = vec4_of_light(light->sky, light->least),
        .horizon = vec4_of_light(light->horizon, light->of_noon),
        .zenith = vec4_of_light(light->zenith, 0),
        .glow = vec4_of_light(light->glow, 0),
        .to_sun = vec4_of(light->to_sun, 0),
        .awake = { (float)look->grass.awake.ix0 * GROUND_CELL_M - o.x,
                   (float)look->grass.awake.iy0 * GROUND_CELL_M - o.y,
                   GROUND_ACTIVE_COLS * GROUND_CELL_M, GROUND_ACTIVE_ROWS * GROUND_CELL_M },
        .map = { -o.x, -o.y, (float)look->grass.cols, (float)look->grass.rows },
        .wind = { look->wind_first_m.x - o.x, look->wind_first_m.y - o.y, look->wind_mean_mps.x,
                  look->wind_mean_mps.y },
        .screen = { (float)width, (float)height, (float)height / (2 * look->camera.half_view),
                    look->time_s },
        .counts = { look->sphere_count, (int32_t)look->tricks_off,
                    (int32_t)(look->tricks_off >> 32),
                    look->dressed_by && !look->set.is_in_the_wild },
        .lit = vec4_of_light(light->lit, light->day),
        .shade = vec4_of_light(light->shade, light->lamps),
        .air = { look->air_m.x, look->air_m.y, (look->tricks_off & LOOK_MIST) ? 0 : look->mist,
                 (look->tricks_off & LOOK_BLOW) ? 0 : look->blow.dim },
        .fresh = { look->fresh_m - o.z, look->has_fresh, look->land.pond_level_m - o.z,
                   look->steel },
        .flood = { look->mirror_m - o.z, look->has_puddles, look->is_wet,
                   look->her.z + look->wetness.top_m - o.z },
        .fly_light = { look->life.light_first_m.x, look->life.light_first_m.y,
                       1 / (LOOK_FLY_LIGHT_COLS * LOOK_FLY_LIGHT_CELL_M),
                       look->life.fly_count > 0 },
        .clouds = { fmodf(look->clouds.corner_m.x + o.x, CLOUD_ROUND_M),
                    fmodf(look->clouds.corner_m.y + o.y, CLOUD_ROUND_M), look->clouds.share,
                    look->clouds.parted_m },
        .hat = look->hat,
        .flash_from = look->flash.from,
        .flash_to = look->flash.to,
        .swimmer = look->swimmer,
        .hat_up = vec4_of(look->hat_up, HAT_DEEP_M),
        .sky_box = glr_sky_shade_follow(look),
        .on_rings = glr_rings_place(look),
        .dims = vec4_of_light(light->dims, light->colourful),
        .brights = vec4_of_light(light->brights, look->lamp_eye.blind + look->storm.blind),
        .moon = { look->moon_hangs.x, look->moon_hangs.y, look->rings.centre.x - o.x,
                  look->rings.centre.y - o.y },
        .yards = { look->yards.low_m.x - o.x, look->yards.low_m.y - o.y,
                   look->yards.cells ? 1 / (LOOK_YARDS_CELLS * LOOK_YARDS_CELL_M) : 0, 0 },
        .to_last = to_last_picture(look),
        .wetness = { look->wetness.hers.soft, look->wetness.hers.hard, look->wetness.open.soft,
                     look->wetness.open.hard },
        .horse = vec4_of(look->horse.at, look->horse.shows_legs),
        .strike = vec4_of(look->storm.cloud, look->storm.in_cloud),
        .burns = { look->is_burnt, look->fireworks_light, glr_frame_shadows_drawn(look), 0 },
    };
    add_snow(&block, look);
    memcpy(block.spheres, look->spheres, sizeof block.spheres);
    memcpy(block.cracks, look->cracks, sizeof block.cracks);
    memcpy(block.quality, look->quality.of, sizeof block.quality);
    add_wind(&block, look);
    add_set(&block, look);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        block.eyes[side] = vec4_of(vec3_sub(look->eyes[side], o), look->eyes_open);
    }
    glBindBuffer(GL_UNIFORM_BUFFER, buffer);
    glBufferData(GL_UNIFORM_BUFFER, sizeof block, &block, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, FRAME_BINDING, buffer);
    near_shadow = block.to_shadow[0];
    last.to_screen = look->to_screen;
    last.origin = look->origin;
}

/* where a place of this picture was in the one before */
static Mat4 to_last_picture(const LookScene *look) {
    const Vec3 moved = vec3_sub(look->origin, last.origin);
    const Mat4 shift = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, moved.x, moved.y, moved.z, 1 } };
    return mat4_mul(&last.to_screen, &shift);
}

void glr_frame_lend_shadow(const Mat4 *other) {
    send_shadow_matrix(0, other ? other : &near_shadow);
}

/* PERF: the last light of a bolt or of the day throws shadows that are hardly seen and cost as much
 * as those of noon. */
float glr_frame_shadows_drawn(const LookScene *look) {
    const float strong = look->light.shaded;
    const float kept = smoothf(FAINT_GONE, FAINT_WHOLE, strong);
    return strong * lerpf(kept, 1, look->quality.of[QUALITY_TRACED]);
}

void glr_frame_begin_near_shadow(void) {
    glBindFramebuffer(GL_FRAMEBUFFER, map_fbo[MAP_NEAR]);
    glViewport(0, 0, SHADOW_NEAR_TEXELS, SHADOW_NEAR_TEXELS);
    glClear(GL_DEPTH_BUFFER_BIT);
}

FarShadowPart glr_frame_begin_far_shadow(void) {
    send_shadow_matrix(1, &far.to);
    glBindFramebuffer(GL_FRAMEBUFFER, map_fbo[MAP_FAR_NEXT]);
    glViewport(0, 0, SHADOW_FAR_TEXELS, SHADOW_FAR_TEXELS);
    if (far.part != FAR_SECOND_HALF) {
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    return far.part;
}

void glr_frame_end_far_shadow(void) {
    send_shadow_matrix(1, &far.to_read);
    if (far.part != FAR_FIRST_HALF) {
        const GLuint whole = map_fbo[MAP_FAR_NEXT];
        map_fbo[MAP_FAR_NEXT] = map_fbo[MAP_FAR];
        map_fbo[MAP_FAR] = whole;
        glr_textures_swap_far_shadow();
    }
}

static void send_shadow_matrix(int32_t map, const Mat4 *to) {
    glBindBuffer(GL_UNIFORM_BUFFER, buffer);
    glBufferSubData(GL_UNIFORM_BUFFER,
                    (GLintptr)(offsetof(FrameBlock, to_shadow) + (size_t)map * sizeof *to),
                    sizeof *to, to);
}

static Vec4 vec4_of(Vec3 v, float w) {
    return (Vec4){ v.x, v.y, v.z, w };
}

static Vec4 vec4_of_light(Rgbf c, float w) {
    return (Vec4){ c.r, c.g, c.b, w };
}

static void add_wind(FrameBlock *block, const LookScene *look) {
    const LookGusts *gusts = &look->gusts;
    const Vec2 o = { look->origin.x, look->origin.y };
    block->gusts = (Vec4){ gusts->heading.x, gusts->heading.y,
                           gusts->first_m - vec2_dot(o, gusts->heading), 1 / LOOK_GUST_BIN_M };
    memcpy(block->over_mean, gusts->over_mean, sizeof block->over_mean);
    const float ahead_m = vec2_dot((Vec2){ look->her.x - o.x, look->her.y - o.y }, gusts->heading);
    block->wave =
        (Vec4){ look->wave.at_her_m - ahead_m, contact_reach_m(look), look->wave.lean_rad, 0 };
}

/* How far from her any of the spheres still darkens the ground: farther than that the picture does
 * not ask them. At 20 radii one takes 1/400 of the light. */
static float contact_reach_m(const LookScene *look) {
    float reach_m = 0;
    for (int32_t i = 0; i < look->sphere_count; i++) {
        const Vec4 ball = look->spheres[i]; /* from the origin */
        const Vec2 from_her = { ball.x + look->origin.x - look->her.x,
                                ball.y + look->origin.y - look->her.y };
        reach_m = fmaxf(reach_m, vec2_len(from_her) + 20 * ball.w);
    }
    return reach_m;
}

static void add_set(FrameBlock *block, const LookScene *look) {
    const Vec3 at = vec3_sub(look->set.at, look->origin);
    const Vec4 pond = look->set.pond;
    block->pond = (Vec4){ at.x + pond.x, at.y + pond.y, pond.z, pond.w };
}

static void add_snow(FrameBlock *block, const LookScene *look) {
    const Snow *snow = look->snow;
    if (look->tricks_off & LOOK_SNOW) {
        return;
    }
    if (snow_lies(snow)) {
        block->snow_lies = (Vec4){ snow_open_depth_m(snow, 0), snow_open_depth_m(snow, 0.5f),
                                   snow_open_depth_m(snow, 1), snow_open_depth_m(snow, 1.5f) };
    }
    block->snow = (Vec4){ snow->rate_mm_h, snow->wetness, snow->drifted,
                          fminf(snow->on_her_mm / SNOW_ON_HER_FULL_MM, 1) };
    const float side_m = SNOW_SHELTER_CELLS * SNOW_SHELTER_CELL_M;
    block->shelter =
        (Vec4){ snow->shelter_from_m.x - look->origin.x, snow->shelter_from_m.y - look->origin.y,
                snow->shelter_key ? 1 / side_m : 0, 0 };
}

/* The far map is no wider than what can be seen of the ground, so its shadows are sharper. It goes
 * by doubling, or every edge would crawl while the camera moves in. */
/* The matrix that the shaders read the far map by; also settles what of it is drawn now. */
static Mat4 far_shadow_of(const LookScene *look) {
    const float half_m = far_half_m(&look->camera);
    const bool is_wrong = is_far_shadow_wrong(look, half_m);
    far.part = is_wrong                      ? FAR_WHOLE
               : far.part == FAR_FIRST_HALF ? FAR_SECOND_HALF
                                             : FAR_FIRST_HALF;
    if (far.part != FAR_SECOND_HALF) {
        far.to = shadow_matrix(look, half_m, SHADOW_FAR_TEXELS);
        far.half_m = half_m;
        far.origin = look->origin;
        far.her = look->her;
        far.to_light = look->light.to_light;
        far.dressed_by = look->dressed_by;
    }
    if (far.part != FAR_FIRST_HALF) {
        far.to_read = far.to;
    }
    return far.to_read;
}

static bool is_far_shadow_wrong(const LookScene *look, float half_m) {
    return half_m != far.half_m || look->dressed_by != far.dressed_by ||
           vec3_len(vec3_sub(look->origin, far.origin)) > 0 ||
           vec3_len(vec3_sub(look->her, far.her)) > FAR_JUMP_M ||
           vec3_len(vec3_sub(look->light.to_light, far.to_light)) > FAR_TURN;
}

static float far_half_m(const OrbitView *camera) {
    const float down = asinf(clampf(-camera->fwd.z, 0, 1));
    const float top = down - atanf(camera->half_view); /* the upper edge of the picture */
    float half_m = SHADOW_FAR_LEAST_M;
    if (top <= 0.05f) {
        return SHADOW_FAR_M;
    }
    const float high_m = camera->far_m * sinf(down);
    const float ahead_m = high_m / tanf(top) - high_m / tanf(down);
    const float aside_m = high_m / sinf(top) * camera->half_view * PICTURE_ASPECT;
    while (half_m < SHADOW_FAR_M && half_m < hypotf(ahead_m, aside_m)) {
        half_m *= 2;
    }
    return fminf(half_m, SHADOW_FAR_M);
}

/* A box round her as the sun sees it. It moves in whole texels, or the edges of the shadows would
 * crawl as she walks. */
static Mat4 shadow_matrix(const LookScene *look, float half_m, float texels) {
    const Vec3 to_light = look->light.to_light;
    const Vec3 hint = fabsf(to_light.z) > 0.95f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 fwd = vec3_scale(to_light, -1), right = vec3_norm(vec3_cross(fwd, hint));
    const Vec3 up = vec3_cross(right, fwd);
    Vec3 middle = vec3_add(look->her, (Vec3){ 0, 0, 0.8f });
    const float texel_m = 2 * half_m / texels;
    const float x = remainderf(vec3_dot(middle, right), texel_m);
    const float y = remainderf(vec3_dot(middle, up), texel_m);
    middle = vec3_sub(middle, vec3_add(vec3_scale(right, x), vec3_scale(up, y)));
    const Mat4 view = mat4_look(vec3_sub(middle, look->origin), fwd, hint);
    const Mat4 box = mat4_box(half_m, SHADOW_DEEP_M);
    return mat4_mul(&box, &view);
}
