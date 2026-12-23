#include "grass_bodies.h"

#include "fnv.h"
#include "grass_contact.h"
#include "grass_trail.h"
#include "hash.h"
#include "physics_constants.h"

/* the shoots that lie: 1/64 of a factor e per tick, 256 ticks a day, so 6 hours to 1 / e */
#define RISE_TICKS_PER_DAY 256.0
/* the cover grows back from nothing in 40 days, as much on average as exponentially in 20 */
#define REGROW_TICKS_PER_DAY (UINT8_MAX / 40.0)

/* leaves on cloth and on stone, not measured */
#define BLADE_FRICTION 0.4f
/* how deep a ball sinks into a mat of flat shoots, a few layers of blades 0.2 to 0.3 mm thick: the
 * cap that it carries its weight on */
#define MAT_DEPTH_M 1e-3f
#define ON_THE_GROUND_M 0.01f /* a ball lower than this over the ground lies on it */
#define STANDS_MPS 0.05f      /* a tread slower than this has no way of its own */
/* Shoots lean about by themselves, 0.21 rad on the average (grass_blade.h), and cross over their
 * neighbours: one that stands this share of its length beside a tread is caught under it. */
#define CAUGHT_PER_LENGTH 0.2f
/* A tuft is the shoots of a whole cell, no rod in its middle: it gives way to what comes this near
 * to its middle, by this part of the way per step, as the thing meets one shoot after the other.
 * What meets the middle itself pushes it all the way. */
#define TUFT_HALF_WIDTH_M (0.35f * GROUND_CELL_M)
#define GIVES_WAY_PER_STEP 0.25f
/* the drag of the air on a tip lets nothing fling a tuft faster than this */
#define FLUNG_RAD_S 8.0f
#define WEAR_SALT 0x77656172u

typedef struct {         /* the surface of a thing that pushes a tuft, as a rate of its lean */
    Vec2 surface_rad_s;  /* at the tip: along the surface */
    float fastest_rad_s; /* straight out */
} Push;

static bool obstacle_of(const BodyProxy *body, const Terrain *terrain, GrassObstacle *out);
static void keep_for_the_picture(Grass *grass, const GrassObstacle *o);
static void part_tufts(Grass *grass, const GrassObstacle *o, float dt_s);
static void part_tuft(Grass *grass, GroundCell cell, const GrassObstacle *o, float dt_s);
static Vec2 lean_out_of_the_way(GrassRod rod, const GrassObstacle *o, float dt_s);
static float turned_by(const GrassObstacle *o);
static GrassSway pushed_sway(GrassSway sway, Vec2 lean, Push push, float dt_s);
static bool lies_on_grass(const BodyProxy *body, const GrassObstacle *o);
static GrassTread tread_of_ball(const BodyProxy *ball);
static void tread_on(Grass *grass, const GrassTread *tread);
static void tread_cell(Grass *grass, GroundCell cell, const GrassTread *tread, float covered);
static GrassTrodden *tread_going_on(Grass *grass, GroundCell cell);
static int32_t worn_by(GrassTrodden *tread, GroundCell cell, float covered);
static void rise(Grass *grass, GroundRect rect, double from_day, double to_day);
static void count_down(uint8_t *restrict levels, int32_t cols, int32_t ticks);

void grass_step_bodies(Grass *grass, const GrassTouch *touch, float dt_s) {
    grass->obstacle_count = 0;
    if (!grass->is_sown) {
        return;
    }
    grass->step++;
    grass->path_count[grass->step % GRASS_PATH_STEPS] = 0;
    for (int32_t i = 0; i < touch->body_count; i++) {
        const BodyProxy *body = &touch->bodies[i];
        GrassObstacle o;
        if (!obstacle_of(body, touch->terrain, &o)) {
            continue;
        }
        if (lies_on_grass(body, &o)) {
            const GrassTread tread = tread_of_ball(body);
            tread_on(grass, &tread);
        }
        /* ponytail: the ones past GRASS_MAX_OBSTACLES pass through the grass; sort them by their
         * distance from the hero once a scene has that many bodies near her */
        if (grass->obstacle_count < GRASS_MAX_OBSTACLES) {
            keep_for_the_picture(grass, &o);
            part_tufts(grass, &o, dt_s);
        }
    }
    for (int32_t i = 0; i < touch->tread_count; i++) {
        tread_on(grass, &touch->treads[i]);
    }
}

void grass_step_trail(Grass *grass, const SimClock *clock) {
    if (grass->is_sown) {
        const double to_day = clock_calendar_day(clock);
        const double from_day = to_day - (double)clock_calendar_dt_s(clock) / CLOCK_DAY_S;
        rise(grass, grass->grid->active, from_day, to_day);
    }
}

void grass_trail_catch_up(void *state, GroundRect tile, float elapsed_calendar_s) {
    Grass *grass = state;
    if (grass->is_sown) {
        const double to_day = grass->grid->calendar_day;
        rise(grass, tile, to_day - (double)elapsed_calendar_s / CLOCK_DAY_S, to_day);
    }
}

/* false for one that is too high over the ground to meet a blade */
static bool obstacle_of(const BodyProxy *body, const Terrain *terrain, GrassObstacle *out) {
    const TerrainSample ground = terrain_sample(terrain, body->foot.x, body->foot.y);
    const float r = body->radius_m, foot_up_m = (float)((double)body->foot.z - ground.height_m);
    *out = (GrassObstacle){ .at_m = { body->foot.x, body->foot.y },
                            .vel_mps = body->vel_mps,
                            .centre_up_m = foot_up_m + r,
                            .slope = { ground.slope_x, ground.slope_y },
                            .radius_m = r,
                            .is_post = body->height_m > 2 * r };
    return foot_up_m < GRASS_TALLEST_M;
}

static void keep_for_the_picture(Grass *grass, const GrassObstacle *o) {
    const int32_t nth = grass->obstacle_count++, now = grass->step % GRASS_PATH_STEPS;
    grass->obstacles[nth] = *o;
    grass->path[now][nth] = (GrassPlace){ o->at_m, o->centre_up_m };
    grass->path_count[now] = grass->obstacle_count;
}

static void part_tufts(Grass *grass, const GrassObstacle *o, float dt_s) {
    const float reach_m = o->radius_m + TUFT_HALF_WIDTH_M + GRASS_TALLEST_M;
    const GroundRect near =
        ground_rect_covering((Vec2){ o->at_m.x - reach_m, o->at_m.y - reach_m },
                             (Vec2){ o->at_m.x + reach_m, o->at_m.y + reach_m });
    const GroundRect rect = ground_clip(grass->grid, ground_rect_intersect(near, grass->sway_rect));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            part_tuft(grass, (GroundCell){ ix, iy }, o, dt_s);
        }
    }
}

static void part_tuft(Grass *grass, GroundCell cell, const GrassObstacle *o, float dt_s) {
    const float length_m =
        (float)grass->length_cm[ground_index(grass->grid, cell.ix, cell.iy)] * GRASS_M_PER_CM;
    const Vec2 foot = ground_cell_centre(cell), to = vec2_sub(o->at_m, foot);
    const float reach_m = o->radius_m + TUFT_HALF_WIDTH_M + length_m;
    if (length_m <= 0 || vec2_dot(to, to) >= reach_m * reach_m) {
        return;
    }
    const int32_t i = grass_sway_index(grass, cell);
    const GrassSway sway = { { grass->lean_x[i], grass->lean_y[i] },
                             { grass->rate_x[i], grass->rate_y[i] } };
    const Vec2 from = vec2_sub(sway.lean_rad, vec2_scale(sway.rate_rad_s, dt_s));
    const GrassRod rod = { foot, length_m, sway.lean_rad, from };
    const Vec2 lean = lean_out_of_the_way(rod, o, dt_s);
    if (lean.x == sway.lean_rad.x && lean.y == sway.lean_rad.y) {
        return;
    }
    const Push push = { { o->vel_mps.x / length_m, o->vel_mps.y / length_m },
                        fminf(turned_by(o), FLUNG_RAD_S) };
    const GrassSway pushed = pushed_sway(sway, lean, push, dt_s);
    grass->lean_x[i] = pushed.lean_rad.x;
    grass->lean_y[i] = pushed.lean_rad.y;
    grass->rate_x[i] = pushed.rate_rad_s.x;
    grass->rate_y[i] = pushed.rate_rad_s.y;
}

/* The outer shoots give way to what comes nearer, no faster than it does. What stands there or goes
 * away again leaves them to their own swing. */
static Vec2 lean_out_of_the_way(GrassRod rod, const GrassObstacle *o, float dt_s) {
    const Vec2 to = vec2_sub(o->at_m, rod.foot_m), vel = { o->vel_mps.x, o->vel_mps.y };
    if (vec2_dot(to, vel) < 0) {
        GrassObstacle wide = *o;
        wide.radius_m += TUFT_HALF_WIDTH_M;
        const Vec2 way = vec2_sub(grass_lean_beside(&rod, &wide), rod.lean_rad);
        if (way.x == 0 && way.y == 0) {
            return rod.lean_rad; /* clear of the wide one is clear of the other */
        }
        const float give_rad = fminf(GIVES_WAY_PER_STEP * vec2_len(way), turned_by(&wide) * dt_s);
        rod.lean_rad = vec2_add(rod.lean_rad, vec2_scale(vec2_norm(way), give_rad));
    }
    return grass_lean_beside(&rod, o);
}

/* rad/s: the tangent from a foot to a ball turns no faster than this, and a rod on a post slower */
static float turned_by(const GrassObstacle *o) {
    return 2 * vec3_len(o->vel_mps) / o->radius_m;
}

/* What the push out of the way to `lean` does to the tuft's rate: against the push it goes no
 * slower than the thing's surface, which is none for a thing at rest, so nothing bounces off it.
 * The friction of the push drags the tuft along with the surface, no faster than that goes itself.
 */
static GrassSway pushed_sway(GrassSway sway, Vec2 lean, Push push, float dt_s) {
    const Vec2 out = vec2_norm(vec2_sub(lean, sway.lean_rad)), along = { -out.y, out.x };
    const float way = vec2_len(vec2_sub(lean, sway.lean_rad));
    const float free = vec2_dot(sway.rate_rad_s, out);
    const float carried = fmaxf(free, fminf(free + way / dt_s, push.fastest_rad_s));
    const float grip = BLADE_FRICTION * (carried - free);
    const float slip = vec2_dot(vec2_sub(push.surface_rad_s, sway.rate_rad_s), along);
    const float dragged = clampf(slip, -grip, grip);
    const Vec2 change = vec2_add(vec2_scale(out, carried - free), vec2_scale(along, dragged));
    return (GrassSway){ lean, vec2_add(sway.rate_rad_s, change) };
}

static bool lies_on_grass(const BodyProxy *body, const GrassObstacle *o) {
    return !o->is_post && o->centre_up_m < body->radius_m + ON_THE_GROUND_M;
}

/* a ball bends every shoot in its way to the ground, but carries its weight on the small cap that
 * is sunk into the mat */
static GrassTread tread_of_ball(const BodyProxy *ball) {
    const float cap_m2 = TAU_F * ball->radius_m * MAT_DEPTH_M;
    return (GrassTread){ .at_m = { ball->foot.x, ball->foot.y },
                         .way_mps = { ball->vel_mps.x, ball->vel_mps.y },
                         .half_width_m = ball->radius_m,
                         .pressure_pa = ball->mass_kg * GRAVITY_MPS2 / cap_m2 };
}

/* anywhere on the ground, also where it sleeps */
static void tread_on(Grass *grass, const GrassTread *tread) {
    const float reach_m =
        tread->half_width_m + CAUGHT_PER_LENGTH * GRASS_TALLEST_M + GROUND_CELL_M / 2;
    const Vec2 at = tread->at_m;
    const GroundRect rect = ground_prepare_write(
        grass->grid, ground_rect_covering((Vec2){ at.x - reach_m, at.y - reach_m },
                                          (Vec2){ at.x + reach_m, at.y + reach_m }));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const GroundCell cell = { ix, iy };
            const float distance_m = vec2_len(vec2_sub(ground_cell_centre(cell), at));
            const float length_m =
                (float)grass->length_cm[ground_index(grass->grid, ix, iy)] * GRASS_M_PER_CM;
            const float covered =
                grass_strip_share(distance_m, tread->half_width_m + CAUGHT_PER_LENGTH * length_m);
            if (covered > 0) {
                tread_cell(grass, cell, tread, covered);
            }
        }
    }
}

/* What goes over the shoots lays them along its way, what stands on them the way they lean. They
 * stay as the last tread laid them that was at least as strong as what is left of
 * the ones before. */
static void tread_cell(Grass *grass, GroundCell cell, const GrassTread *tread, float covered) {
    const int32_t i = ground_index(grass->grid, cell.ix, cell.iy);
    if (grass->cover[i] == 0) {
        return;
    }
    const float flat = 1 - expf(-tread->pressure_pa / GRASS_LAY_FLAT_PA);
    const uint8_t level = grass_lying_level(flat * covered);
    GrassTrodden *going_on = tread_going_on(grass, cell);
    const bool is_new = going_on->from_step == grass->step;
    if (level > grass->lying[i] || (is_new && level == grass->lying[i])) {
        going_on->down_before = grass_share_down(grass->lying[i], going_on, grass->step, 0);
        going_on->falls_from_step = grass->step;
        const Vec2 lean = grass_sway_at(grass, cell).lean_rad;
        const bool goes = vec2_len(tread->way_mps) > STANDS_MPS;
        grass->lying_way[i] = grass_way_code(goes ? tread->way_mps : lean);
        grass->lying[i] = level;
    }
    const int32_t worn = grass->wear[i] + worn_by(going_on, cell, covered);
    grass->wear[i] = (uint8_t)(worn < UINT8_MAX ? worn : UINT8_MAX);
    const uint8_t left[] = { grass->lying[i], grass->lying_way[i], grass->wear[i] };
    grass->trail_hash = fnv1a_bytes(grass->trail_hash, &cell, sizeof cell);
    grass->trail_hash = fnv1a_bytes(grass->trail_hash, left, sizeof left);
}

/* whoever stands on a cell, or goes over it, treads on it once */
static GrassTrodden *tread_going_on(Grass *grass, GroundCell cell) {
    GrassTrodden *t = &grass->trodden[grass_mark_index(cell)];
    if (t->step == 0 || grass->step - t->step > 1) {
        t->from_step = grass->step;
        t->covered = 0;
    }
    t->step = grass->step;
    return t;
}

/* A foot that comes over a cell covers a sliver of it first: it wears by the most that it covers
 * in the whole tread. Rounded by chance, once for the tread. */
static int32_t worn_by(GrassTrodden *tread, GroundCell cell, float covered) {
    const float rounding = hash_unit(cell.ix, cell.iy, tread->from_step ^ WEAR_SALT);
    const int32_t before = (int32_t)(GRASS_WEAR_PER_TREAD * tread->covered + rounding);
    tread->covered = fmaxf(tread->covered, covered);
    return (int32_t)(GRASS_WEAR_PER_TREAD * tread->covered + rounding) - before;
}

static void rise(Grass *grass, GroundRect awake, double from_day, double to_day) {
    const int32_t risen = grass_ticks_between(from_day, to_day, RISE_TICKS_PER_DAY);
    const int32_t regrown = grass_ticks_between(from_day, to_day, REGROW_TICKS_PER_DAY);
    if (risen == 0 && regrown == 0) {
        return;
    }
    const GroundRect rect = ground_clip(grass->grid, awake);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        const int32_t west = ground_index(grass->grid, rect.ix0, iy);
        count_down(grass->lying + west, rect.ix1 - rect.ix0, risen);
        count_down(grass->wear + west, rect.ix1 - rect.ix0, regrown);
    }
}

static void count_down(uint8_t *restrict levels, int32_t cols, int32_t ticks) {
    const uint8_t fewer = (uint8_t)(ticks < UINT8_MAX ? ticks : UINT8_MAX);
    for (int32_t col = 0; col < cols; col++) {
        levels[col] = (uint8_t)(levels[col] > fewer ? levels[col] - fewer : 0);
    }
}
