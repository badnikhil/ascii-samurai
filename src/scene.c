#include "scene.h"
#include "sim_fireworks.h"
#include "sim_grass_fire.h"
#include "archery_view.h"
#include "whet_view.h"

#define FALL_SEEN_FROM_M 31.0f
#define FALL_UP_SHARE \
    0.42f /* of the height of the picture, straight up: she stands in its lower third */
#define RIDES_FAST_MPS 9.0f
#define RIDE_SEEN_FROM_M 29.0f
#define RIDE_AHEAD_S 0.42f
#define THROW_SEEN_FROM_M 42.0f
#define THROW_PAST_HER 0.34f /* metres for each that it steps back */
#define TIME_SCALE_COUNT 3
#define PACE_OF_SKY_WATCHING 0.06f /* of the usual one */

#define LIGHTS_BEFORE_HER_M 1.2f

static const float ZOOM_FACTOR[ZOOM_STEPS] = { 1.0f, 0.5f, 2.0f }; /* default, wide, close */
/* what the time scale key cycles through: real time, the default, a game day in 2.4 minutes */
static const float TIME_SCALES[TIME_SCALE_COUNT] = { 1.0f, CLOCK_TIME_SCALE_DEFAULT, 600.0f };

/* what the rain key goes through: light, steady, a downpour */
#define RAIN_RATE_COUNT 3
static const float RAIN_RATES_MM_H[RAIN_RATE_COUNT] = { 1, 4, 20 };

/* where she is on the map: a block that is always there, and a frame round it that blinks */
#define MARK_BLINKS_PER_S 1
#define MARK_FLAGS (CELL_SOLID | CELL_EMISSIVE)
static const Rgb MARK_COLOUR = { 255, 84, 64 };
#define MARK_COLS 5
#define MARK_ROWS 3
#define FRAME_EDGE GLYPH_BOX_H, GLYPH_BOX_H, GLYPH_BOX_H
static const uint8_t MARK[MARK_ROWS][MARK_COLS] = {
    { GLYPH_BOX_TL, FRAME_EDGE, GLYPH_BOX_TR },
    { GLYPH_BOX_V, GLYPH_NONE, GLYPH_BLOCK_8, GLYPH_NONE, GLYPH_BOX_V },
    { GLYPH_BOX_BL, FRAME_EDGE, GLYPH_BOX_BR },
};

static CameraShot shot_of(const Scene *s, float alpha, const Grid *world_grid);
static Camera map_camera(const Terrain *t, int32_t screen_rows);
static GlrGrade map_grade(NightMode night);
static void mark_her_on_map(const ViewScene *scene, ViewOut *out);
static void go_to_place(Scene *s, int32_t place);
static void stand_her_at(Scene *s, Vec2 at_m);
static ViewKind shown_view(const Scene *s, ViewKind view);
static void apply_view_keys(Scene *s, const Input *in);
static void apply_debug_keys(Scene *s, const Input *in);
static void light_before_her(Scene *s);
static Input seen_from_camera(Scene *s, const Input *in);
static Vec3 look_at_the_fall(Scene *s);
static Vec3 look_along_the_throw(Scene *s, Vec3 seen);
static void orbit_her(Scene *s, const Input *in);
static void choose_distance(Scene *s, const Input *in);
static void slow_the_clock(Scene *s);
static void apply_clock_keys(Scene *s, const Input *in);
static void next_rain(Scene *s);
static float next_time_scale(float time_scale);

bool scene_init(Scene *s, const SceneConfig *config) {
    s->def = config->def ? config->def : scene_at(0);
    SimConfig sim_config = config->sim;
    sim_config.ground = s->def->ground;
    if (!sim_init(&s->sim, &sim_config)) {
        return false;
    }
    s->marker = world_add_entity(&s->sim.world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M);
    sim_set_hero(&s->sim, s->marker);
    if (!s->def->has_weather) {
        sim_hold_weather(&s->sim, REGIME_CLEAR);
    }
    s->def->setup(&s->sim);
    s->camera = (CameraRig){ .cells_per_metre = config->cells_per_metre };
    s->base_cells_per_metre = config->cells_per_metre;
    s->view = config->view;
    s->eye = eye_used_to(sim_sky(&s->sim));
    s->zoom = 0;
    s->map = false;
    s->lacks_world_view = false;
    s->orbit = orbit_start(s->sim.world.ents[s->marker].pos);
    s->breath = (CameraBreath){ 0 };
    s->slowed_time_scale = -1; /* none yet */
    s->blow = (Blow){ 0 };
    s->leaves = leaves_make();
    if (!s->leaves) {
        sim_shutdown(&s->sim);
        return false;
    }
    s->debug_layers = s->def->debug_layers;
    s->chose_distance = s->def->seen_from.z > 0;
    if (s->chose_distance) {
        const Vec3 from = s->def->seen_from;
        s->orbit.yaw_rad = from.x * PI_F / 180;
        s->orbit.held_pitch = from.y * PI_F / 180;
        s->orbit.distance_m = s->orbit.prev_distance_m = s->orbit.wanted_m = from.z;
    }
    s->is_at_work = false;
    go_to_place(s, 0);
    if (s->def->placed) {
        s->def->placed(&s->sim);
        orbit_come_to(&s->orbit, s->sim.world.ents[s->marker].pos);
    }
    return true;
}

void scene_shutdown(Scene *s) {
    leaves_free(s->leaves);
    s->leaves = NULL;
    sim_shutdown(&s->sim);
}

void scene_step(Scene *s, const Input *in) {
    apply_view_keys(s, in);
    apply_debug_keys(s, in);
    const Input turned = seen_from_camera(s, in);
    sim_step(&s->sim, &turned);
    blow_step(&s->blow, &s->sim);
    if (scene_is_world_view(s)) {
        leaves_step(s->leaves, &s->sim);
    }
    orbit_her(s, in);
    slow_the_clock(s);
    const Entity *m = &s->sim.world.ents[s->marker];
    camera_step(&s->camera, s->view, &s->sim.terrain, m);
    eye_step(&s->eye, sim_sky(&s->sim), SIM_DT_S);
}

void scene_give_up_world_view(Scene *s) {
    s->lacks_world_view = true;
    s->view = shown_view(s, s->view);
}

static ViewKind shown_view(const Scene *s, ViewKind view) {
    return view == VIEW_WORLD && s->lacks_world_view ? VIEW_TOPDOWN : view;
}

void scene_set_display(Scene *s, ViewKind view, float cells_per_metre) {
    view = shown_view(s, view);
    if (s->camera.cells_per_metre != cells_per_metre) {
        s->zoom = 0;
        s->base_cells_per_metre = cells_per_metre;
        camera_cut_to(&s->camera, view, cells_per_metre);
    } else if (s->view != view) {
        camera_cut_to(&s->camera, view, s->camera.cells_per_metre);
    }
    s->view = view;
}

void scene_set_look_ahead(Scene *s, int32_t percent_of_screen) {
    s->camera.look_ahead = (float)percent_of_screen / 100;
}

void scene_set_camera_breath(Scene *s, CameraBreathWish wish) {
    s->breath.wish = wish;
}

void scene_run_steps(Scene *s, InputState *input, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        Input in;
        input_take_step(input, SIM_DT_S, &in);
        scene_step(s, &in);
    }
}

void scene_start_at(Scene *s, int32_t day_of_year, double day_s) {
    sim_set_calendar(&s->sim, day_of_year, day_s);
    s->eye = eye_used_to(sim_sky(&s->sim));
}

bool scene_go_to(Scene *s, PlaceKind place, Vec2 off_m) {
    if (s->def->ground != SIM_GROUND_ISLAND) {
        return false;
    }
    stand_her_at(s, vec2_add(sim_land(&s->sim).biomes->places[place].at_m, off_m));
    return true;
}

bool scene_go_to_fall(Scene *s, Vec2 off_m) {
    if (!s->sim.waterfall.is_there) {
        return false;
    }
    stand_her_at(s, vec2_add(waterfall_shore(&s->sim.waterfall), off_m));
    return true;
}

void scene_hold_snow(Scene *s, float rate_mm_h, float temp_c) {
    sim_hold_snow(&s->sim, rate_mm_h, temp_c);
    s->eye = eye_used_to(sim_sky(&s->sim));
}

void scene_hold_rain(Scene *s, float rate_mm_h) {
    sim_hold_rain(&s->sim, rate_mm_h);
    s->eye = eye_used_to(sim_sky(&s->sim));
}

void scene_hold_storm(Scene *s) {
    sim_hold_weather(&s->sim, REGIME_STORM);
    s->eye = eye_used_to(sim_sky(&s->sim));
}

GlrGrade scene_grade(const Scene *s, NightMode night) {
    return s->map ? map_grade(night) : eye_grade(&s->eye, sim_sky(&s->sim), night, s->view);
}

bool scene_is_world_view(const Scene *s) {
    return s->view == VIEW_WORLD && !s->map;
}

Vec2 scene_screen_right(const Scene *s) {
    const Vec2 right = { 1, 0 }; /* both flat views show east there */
    return scene_is_world_view(s) ? orbit_to_ground(&s->orbit, right) : right;
}

void scene_draw(const Scene *s, float alpha, ViewOut *out) {
    if (scene_is_world_view(s)) {
        return;
    }
    CameraShot shot = shot_of(s, alpha, &out->world);
    Camera camera = camera_view(&s->camera, &shot);
    Camera after_zoom = camera_view_after_zoom(&s->camera, &shot);
    if (s->map) {
        camera = after_zoom = map_camera(&s->sim.terrain, out->world.rows);
    }
    ViewScene scene = { .sim = &s->sim,
                        .camera = &camera,
                        .alpha = alpha,
                        .focus = shot.hero,
                        .debug_layers = s->map ? 0 : s->debug_layers };
    view_draw_gliding(s->map ? VIEW_TOPDOWN : s->view, &scene, &after_zoom, out);
    if (s->map) {
        mark_her_on_map(&scene, out);
        out->shadows.on = false; /* a hill's evening shadow looks like water or rock there */
    }
}

Vec2 scene_map_point(const Scene *s, const ViewOut *out, Vec2 at_m) {
    const Camera camera = map_camera(&s->sim.terrain, out->world.rows);
    const ViewScene scene = { .sim = &s->sim, .camera = &camera, .alpha = 1 };
    const ViewFrame frame = view_frame_make(VIEW_TOPDOWN, &scene, &out->world);
    const float height_m = terrain_height(&s->sim.terrain, at_m.x, at_m.y);
    const ScreenPos at = view_project(&frame, (Vec3){ at_m.x, at_m.y, height_m });
    return (Vec2){ at.col / (float)(out->world.cols - 1), at.row / (float)(out->world.rows - 1) };
}

/* the grid has a spare column and row that are not on the screen */
static CameraShot shot_of(const Scene *s, float alpha, const Grid *world_grid) {
    return (CameraShot){ s->view, alpha, entity_at(&s->sim.world.ents[s->marker], alpha),
                         (float)(world_grid->cols - 1),
                         (float)(world_grid->rows - 1) * CELL_ASPECT };
}

/* over the middle of the ground, so far out that its whole north-south length fits */
static Camera map_camera(const Terrain *t, int32_t screen_rows) {
    Vec3 middle = { t->last_x_m / 2, t->last_y_m / 2, 0 };
    return (Camera){ middle, middle, (float)(screen_rows * CELL_ASPECT) / t->last_y_m };
}

/* a map is read by the same light at any hour: the sun overhead */
static GlrGrade map_grade(NightMode night) {
    const SkyLight noon = sky_light_from((Vec3){ 0, 0, 1 }, (Vec3){ 0, 0, -1 }, 0);
    const Eye eye = eye_used_to(&noon);
    return eye_grade(&eye, &noon, night, VIEW_TOPDOWN);
}

static void mark_her_on_map(const ViewScene *scene, ViewOut *out) {
    grid_clear(&out->hero); /* a speck of her over her own mark */
    const ViewFrame frame = view_frame_make(VIEW_TOPDOWN, scene, &out->world);
    const ScreenPos her = view_project(&frame, scene->focus);
    const uint32_t half_blink = SIM_HZ / (2 * MARK_BLINKS_PER_S);
    const bool has_frame = scene->sim->clock.step / half_blink % 2 == 0;
    for (int32_t i = 0; i < MARK_ROWS * MARK_COLS; i++) {
        const uint8_t glyph = MARK[i / MARK_COLS][i % MARK_COLS];
        const CellPos at = { floor_to_i32(her.col) + i % MARK_COLS - MARK_COLS / 2,
                             floor_to_i32(her.row) + i / MARK_COLS - MARK_ROWS / 2 };
        if ((glyph == GLYPH_BLOCK_8 || has_frame) && grid_contains(&out->world, at)) {
            grid_put(&out->world, at, cell_glyph(glyph, MARK_COLOUR));
            out->world.flags[at.col + at.row * out->world.cols] = MARK_FLAGS;
        }
    }
}

void scene_script(const Scene *s, Input *in) {
    *in = input_neutral();
    if (s->def->script) {
        s->def->script(in, sim_step_count(&s->sim));
    }
}

static void go_to_place(Scene *s, int32_t place) {
    const Sim *sim = &s->sim;
    const bool is_fall = place == 0 && s->def->starts_at_fall && sim->waterfall.is_there;
    const Vec2 at_m = is_fall ? waterfall_shore(&sim->waterfall) : s->def->places[place].at_m;
    stand_her_at(s, place == 0 ? biomes_start(&sim->biomes, &sim->terrain, at_m) : at_m);
}

/* the camera jumps along, instead of travelling there */
static void stand_her_at(Scene *s, Vec2 at_m) {
    sim_place_hero(&s->sim, at_m);
    camera_come_to_rest(&s->camera, s->view, s->sim.world.ents[s->marker].pos.z);
    (void)look_at_the_fall(s); /* it says how far off the camera stands there, */
    orbit_come_to(&s->orbit, s->sim.world.ents[s->marker].pos);
    orbit_come_to(&s->orbit, look_at_the_fall(s)); /* and from there how high it looks */
}

static void apply_view_keys(Scene *s, const Input *in) {
    if (in->pressed[ACT_VIEW]) {
        s->view = shown_view(s, (ViewKind)((s->view + 1) % VIEW_KIND_COUNT));
    }
    if (in->pressed[ACT_MAP]) {
        s->map = !s->map;
    }
    if (in->pressed[ACT_ZOOM] && scene_is_world_view(s)) {
        orbit_next_stage(&s->orbit);
    } else if (in->pressed[ACT_ZOOM]) {
        s->zoom = (s->zoom + 1) % ZOOM_STEPS;
        camera_glide_to_zoom(&s->camera, s->base_cells_per_metre * ZOOM_FACTOR[s->zoom]);
    }
}

/* In the world view W is up on the screen. The sim only ever gets world directions. */
static Input seen_from_camera(Scene *s, const Input *in) {
    Input out = *in;
    if (scene_is_world_view(s)) {
        out.move = orbit_to_ground(&s->orbit, in->move);
        /* turned once: the camera may swing round her, but she still aims where she did */
        const bool is_new = in->aim.x != s->aim_given.x || in->aim.y != s->aim_given.y;
        if (is_new || vec2_len(in->move) > 0) {
            s->aim_given = in->aim;
            s->aim_ground = orbit_to_ground(&s->orbit, in->aim);
        }
        out.aim = s->aim_ground;
    }
    if (aboard_carries(&s->sim.aboard)) { /* W: where the bow points */
        out.move = vec2_rot(in->move, s->sim.boat.pose.heading_rad - PI_F / 2);
    }
    if (whetstone_runs(&s->sim.whetstone)) { /* a key goes along the stone or across it */
        const float quarter = PI_F / 2, heading = s->sim.whetstone.heading_rad;
        const float turned = scene_is_world_view(s) ? s->orbit.yaw_rad - quarter : 0;
        const float off = roundf((heading - turned) / quarter) * quarter;
        out.move = vec2_rot(in->move, heading - off);
    }
    return out;
}

/* What the camera follows: her feet. Before the waterfall it looks at a point over her, so that she
 * stands low in the picture, and steps back: from there pool and fall are in it, but for the edge
 * at its top, which wants 40 m. Whoever has turned the wheel keeps his own distance. */
static Vec3 look_at_the_fall(Scene *s) {
    Vec3 seen = s->sim.world.ents[s->marker].pos;
    const float share = waterfall_draws_the_eye(&s->sim.waterfall, (Vec2){ seen.x, seen.y });
    s->orbit.least_m = s->chose_distance ? 0
                                         : lerpf(fminf(s->orbit.wanted_m, FALL_SEEN_FROM_M),
                                                 FALL_SEEN_FROM_M, share);
    s->orbit.least_m = share > 0 ? s->orbit.least_m : 0;
    seen.z += FALL_UP_SHARE * 2 * ORBIT_HALF_VIEW * s->orbit.distance_m * share;
    return seen;
}

/* While she throws a flat stone the camera steps back and looks past her over the water: the whole
 * way of the stone is in the picture, and she stands at its edge. */
static Vec3 look_along_the_throw(Scene *s, Vec3 seen) {
    Vec2 way;
    if (!skim_is_watched(&s->sim.skim, &way)) {
        return seen;
    }
    s->orbit.least_m = s->chose_distance ? 0 : THROW_SEEN_FROM_M;
    const float past_m = THROW_PAST_HER * fmaxf(s->orbit.distance_m - s->orbit.wanted_m, 0);
    return (Vec3){ seen.x + past_m * way.x, seen.y + past_m * way.y, seen.z };
}

/* When she rides fast the camera steps back and looks ahead of her, where she will be. */
static Vec3 look_ahead_of_the_ride(Scene *s, Vec3 seen) {
    const Vec3 goes = s->sim.horse.body.vel;
    const float fast = clampf(hypotf(goes.x, goes.y) / RIDES_FAST_MPS, 0, 1);
    if (!ride_carries(&s->sim.ride)) {
        return seen;
    }
    s->orbit.least_m = s->chose_distance
                           ? 0
                           : lerpf(s->orbit.wanted_m, fmaxf(s->orbit.wanted_m, RIDE_SEEN_FROM_M), fast);
    return (Vec3){ seen.x + RIDE_AHEAD_S * goes.x, seen.y + RIDE_AHEAD_S * goes.y, seen.z };
}

static void orbit_her(Scene *s, const Input *in) {
    if (whet_view_step(s) || archery_view_step(s)) {
        return;
    }
    choose_distance(s, in);
    if (s->sim.duel.runs || s->sim.exchange.runs) {
        camera_breath_stop(&s->breath);
        const DuelView view = s->sim.duel.runs ? duel_view(&s->sim.duel, &s->sim.terrain)
                                               : exchange_view(&s->sim.exchange);
        const Orbit to = { .yaw_rad = view.yaw_rad,
                           .held_pitch = view.pitch_rad,
                           .wanted_m = view.distance_m,
                           .follow = view.at };
        orbit_watch(&s->orbit, &to, view.per_s, SIM_DT_S);
        return;
    }
    if (!s->chose_distance) {
        camera_breath_step(&s->breath, &s->sim);
    }
    s->orbit.nearer = s->breath.nearer;
    s->orbit.prev_kick = s->orbit.kick;
    s->orbit.kick = camera_breath_kick(&s->breath, s->blow.breath_steps);
    s->orbit.looks_up = in->held[ACT_LOOK_UP] && scene_is_world_view(s);
    const Vec3 her = s->sim.world.ents[s->marker].pos;
    const Vec2 to_show = vec2_sub(sim_fireworks_seen_at(&s->sim), (Vec2){ her.x, her.y });
    s->orbit.sees_show = sim_festival(&s->sim).is_in_sky;
    s->orbit.show_yaw_rad = atan2f(to_show.y, to_show.x);
    s->orbit.show_far_m = vec2_len(to_show);
    orbit_keep_clear(&s->orbit, &s->sim.terrain, &s->sim.colliders);
    orbit_step(&s->orbit, look_ahead_of_the_ride(s, look_along_the_throw(s, look_at_the_fall(s))),
               SIM_DT_S);
}

/* Our days last 24 minutes: the sun would set in seconds before the eyes of whoever looks up at it.
 * While he does, the hours nearly stand; the wind and all that moves go on. */
static void slow_the_clock(Scene *s) {
    SimClock *clock = &s->sim.clock;
    if (clock->time_scale != s->slowed_time_scale) { /* somebody else has set it */
        s->usual_time_scale = clock->time_scale;
    }
    const float up = s->orbit.up > 0.001f ? fminf(s->orbit.up, 1) : 0;
    s->slowed_time_scale = s->usual_time_scale * (1 - (1 - PACE_OF_SKY_WATCHING) * up);
    clock_set_time_scale(clock, s->slowed_time_scale);
}

/* What he chooses stays; only back at the usual distance may the camera move by itself again. */
static void choose_distance(Scene *s, const Input *in) {
    if (!scene_is_world_view(s) || (in->wheel == 0 && !in->pressed[ACT_ZOOM])) {
        return;
    }
    camera_breath_stop(&s->breath);
    if (in->wheel == 0) {
        s->chose_distance = s->orbit.stage != 0;
        return;
    }
    if (!s->chose_distance) {
        s->orbit.wanted_m = s->orbit.distance_m; /* a click goes from what he sees */
    }
    s->chose_distance = true;
    orbit_move_in(&s->orbit, in->wheel);
}

/* The debug keys that change the world. They come with a step's Input like any other key, so a
 * recorded run replays them. Without --debug no key is bound to them. */
static void apply_debug_keys(Scene *s, const Input *in) {
    apply_clock_keys(s, in);
    if (in->pressed[ACT_DEBUG_RAIN]) {
        next_rain(s);
    }
    if (in->pressed[ACT_DEBUG_FIRE]) {
        light_before_her(s);
    }
    for (int32_t place = 0; place < SCENE_PLACES; place++) {
        if (in->pressed[ACT_DEBUG_PLACE_1 + place] && s->def->places[place].name) {
            go_to_place(s, place);
        }
    }
    for (int32_t key = 0; key < SCENE_KEYS; key++) {
        if (in->pressed[ACT_DEBUG_SCENE_1 + key] && s->def->key_names[key]) {
            const double day_before = clock_calendar_day(&s->sim.clock);
            s->def->on_key(&s->sim, key);
            if (clock_calendar_day(&s->sim.clock) != day_before) { /* it chose another hour */
                s->eye = eye_used_to(sim_sky(&s->sim));
            }
        }
    }
}

static void apply_clock_keys(Scene *s, const Input *in) {
    SimClock *clock = &s->sim.clock;
    int32_t hours = in->pressed[ACT_DEBUG_HOUR_FORWARD] - in->pressed[ACT_DEBUG_HOUR_BACK];
    int32_t days = in->pressed[ACT_DEBUG_DAY_FORWARD] - in->pressed[ACT_DEBUG_DAY_BACK];
    if (hours != 0 || days != 0) {
        scene_start_at(s, clock->day_of_year + days, clock->day_s + hours * CLOCK_HOUR_S);
    }
    if (in->pressed[ACT_DEBUG_TIME_SCALE]) {
        clock_set_time_scale(clock, next_time_scale(clock->time_scale));
    }
}

static void light_before_her(Scene *s) {
    const Vec3 her = s->sim.world.ents[s->marker].pos;
    const Vec2 ahead = vec2_rot((Vec2){ LIGHTS_BEFORE_HER_M, 0 }, s->sim.hero.facing_rad);
    (void)sim_light_grass(&s->sim, vec2_add((Vec2){ her.x, her.y }, ahead), false);
}

/* It comes in 20 s, as every weather that is held. After the hardest the scene has its own again.
 */
static void next_rain(Scene *s) {
    Atmosphere *air = &s->sim.atmosphere;
    for (int32_t i = 0; i < RAIN_RATE_COUNT; i++) {
        if (RAIN_RATES_MM_H[i] > air->held_rain_mm_h) {
            atmosphere_hold_rain(air, RAIN_RATES_MM_H[i]);
            return;
        }
    }
    if (s->def->has_weather) {
        atmosphere_release(air);
    } else {
        atmosphere_hold(air, REGIME_CLEAR);
    }
}

/* the next faster one, from the fastest back to the slowest */
static float next_time_scale(float time_scale) {
    for (int32_t i = 0; i < TIME_SCALE_COUNT; i++) {
        if (TIME_SCALES[i] > time_scale) {
            return TIME_SCALES[i];
        }
    }
    return TIME_SCALES[0];
}
