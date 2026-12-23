#include "check.h"

#include <math.h>

#include "camera.h"
#include "scene.h"
#include "timestep.h"
#include "view_grounds.h"

#define RUN_MPS HERO_RUN_MPS
#define FAR_BELOW_M (-1000.0f)
#define FOLLOW_PER_S 6.0f /* the follow spring; 1 % of the way is left after 1.1 s */
#define GROUND_PER_S 4.0f
#define CPM 16.0f
#define SCREEN_W_C 320.0f /* columns: 20 m */
#define SCREEN_H_C 180.0f /* 90 rows, two columns high each: 11.25 m */
#define SCREEN_W_M (SCREEN_W_C / CPM)
#define SCREEN_H_M (SCREEN_H_C / CPM)
#define LOOK_AHEAD 0.1f
#define LONG_STEPS (3 * SIM_HZ)
#define STEADY_STEPS (8 * SIM_HZ) /* until she runs at her full speed, to a millimetre a second */
#define EPS_M 1e-3f
#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define EPS_CELLS 0.02f
#define DISPLAY_HZ 144
#define CELL_PX 6
#define MAX_JERK_PX 3.0f

typedef struct { /* a rig that follows a body moved by hand */
    CameraRig rig;
    Entity hero;
    const Terrain *terrain;
    ViewKind view;
} Walk;

typedef struct { /* the game's scene, driven by keys */
    Scene scene;
    ViewOut out;
    Input input;
} Play;

typedef struct {        /* what a run of display frames showed */
    float jerk_px;      /* the most the picture's move changed from one frame to the next */
    float zoom_ratio;   /* the most the zoom changed in one frame, as a ratio above 1 */
    int32_t zoom_moves; /* frames in which it changed */
} Shown;

typedef struct { /* cells from the screen's top-left corner, with the scroll taken off */
    float left, bottom;
} OnScreen;

static Walk walk_on(const Terrain *terrain, ViewKind view, Vec2 at_m);
static void go(Walk *w, Vec2 vel_mps, int32_t steps);
static Vec3 ahead_of_her(const Walk *w);
static Camera seen_by(const Walk *w);
static bool play_setup(Play *fixture);
static void play_teardown(Play *fixture);
static void play(Play *p, int32_t steps);
static void press(Play *p, Action action);
static OnScreen hero_on_screen(Play *p, float alpha);
static void check_stands_still_on_the_screen(Play *p, Vec2 direction);
static Shown show(Play *p, float seconds);
static Camera seen_in_play(const Play *p, float alpha);

FIXTURE(Play, play_setup, play_teardown)

TEST(camera_at_rest_looks_at_her_feet) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 60, 50 });
    go(&w, (Vec2){ 0, 0 }, 10);
    CHECK_NEAR(seen_by(&w).look_at.x, 60, 0.0);
    CHECK_NEAR(seen_by(&w).look_at.y, 50, 0.0);
}

TEST(running_shows_a_tenth_of_the_screen_more_of_what_lies_ahead) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 60, 20 });
    go(&w, (Vec2){ -RUN_MPS, 0 }, LONG_STEPS);
    CHECK_NEAR(ahead_of_her(&w).x, -LOOK_AHEAD * SCREEN_W_M, EPS_M);
    CHECK_NEAR(ahead_of_her(&w).y, 0, EPS_M);
    go(&w, (Vec2){ 0, RUN_MPS }, LONG_STEPS);
    CHECK_NEAR(ahead_of_her(&w).x, 0, EPS_M);
    CHECK_NEAR(ahead_of_her(&w).y, LOOK_AHEAD * SCREEN_H_M, EPS_M);
}

TEST(walking_looks_ahead_in_proportion_and_a_sprint_no_farther_than_a_run) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 20, 20 });
    go(&w, (Vec2){ RUN_MPS / 4, 0 }, LONG_STEPS);
    CHECK_NEAR(ahead_of_her(&w).x, LOOK_AHEAD * SCREEN_W_M / 4, EPS_M);
    go(&w, (Vec2){ RUN_MPS * 2, 0 }, LONG_STEPS);
    CHECK_NEAR(ahead_of_her(&w).x, LOOK_AHEAD * SCREEN_W_M, EPS_M);
}

/* Both springs have the closed form of critical damping. From a run of speed v with the full
 * look-ahead L, t after the stop: L (1 + w t) e^(-w t) of the look-ahead, and v t e^(-w t) that
 * the camera runs on because it cannot stop at once. */
TEST(after_a_stop_the_camera_eases_back_as_the_formula_says) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 20, 20 });
    go(&w, (Vec2){ RUN_MPS, 0 }, LONG_STEPS);
    int32_t swung_past = 0;
    for (int32_t step = 1; step <= LONG_STEPS; step++) {
        go(&w, (Vec2){ 0, 0 }, 1);
        float wt = FOLLOW_PER_S * (float)step * SIM_DT_S;
        float expected_m =
            (LOOK_AHEAD * SCREEN_W_M * (1 + wt) + RUN_MPS * (float)step * SIM_DT_S) * expf(-wt);
        CHECK_NEAR(ahead_of_her(&w).x, expected_m, EPS_M);
        swung_past += ahead_of_her(&w).x < -EPS_M;
    }
    CHECK_INT(swung_past, 0);
}

/* the ground must not start or stop with a jerk: its speed changes a little per step */
TEST(camera_speed_never_jumps_when_she_starts_turns_or_stops) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 40, 20 });
    static const float SPEEDS_MPS[] = { RUN_MPS, -RUN_MPS, 0 };
    float speed_mps = 0, biggest_change_mps = 0;
    for (int32_t leg = 0; leg < 3; leg++) {
        for (int32_t step = 0; step < SIM_HZ; step++) {
            float before_m = seen_by(&w).look_at.x;
            go(&w, (Vec2){ SPEEDS_MPS[leg], 0 }, 1);
            float now_mps = (seen_by(&w).look_at.x - before_m) * SIM_HZ;
            biggest_change_mps = fmaxf(biggest_change_mps, fabsf(now_mps - speed_mps));
            speed_mps = now_mps;
        }
    }
    CHECK(biggest_change_mps < RUN_MPS); /* a camera nailed to her: 2 x RUN_MPS on the turn */
}

TEST(running_against_the_edge_of_the_world_is_standing_still) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 0, 20 });
    for (int32_t i = 0; i < SIM_HZ; i++) {
        w.hero.vel.x = -RUN_MPS; /* she wants to, but her place does not change */
        w.hero.prev = w.hero.pos;
        camera_step(&w.rig, w.view, w.terrain, &w.hero);
    }
    CHECK_NEAR(ahead_of_her(&w).x, 0, 0.0);
}

TEST(jump_on_level_ground_does_not_move_the_picture) {
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        Walk w = walk_on(&level_ground()->terrain, (ViewKind)view, (Vec2){ 60, 50 });
        w.hero.pos.z = 0.8f;
        go(&w, (Vec2){ 0, 0 }, 10);
        CHECK_NEAR(seen_by(&w).look_at.y, 50, 0.0);
        CHECK_NEAR(seen_by(&w).look_at.z, 0, 0.0);
    }
}

/* she climbs 3 m a second; a spring that only trailed her would be 1.5 m behind */
TEST(steady_climb_keeps_her_on_her_row) {
    static Sim plane;
    ground_plane(&plane, 0.5f, 0, 0);
    Walk w = walk_on(&plane.terrain, VIEW_SIDE, (Vec2){ 20, 50 });
    go(&w, (Vec2){ RUN_MPS, 0 }, LONG_STEPS);
    CHECK_NEAR(ahead_of_her(&w).z, 0, 0.05f);
}

/* Ground that rises and falls 0.4 m every 4 m. A run meets it f = 1.1 times a second; a critically
 * damped spring passes 1 / (1 + (2 pi f / w)^2) of the wave in the zigzag, which is 8 / pi^2 of it.
 */
TEST(bumps_pass_under_a_level_camera) {
    static Sim bumps;
    ground_level(&bumps, 0);
    for (int32_t i = 0; i < bumps.terrain.posts_x * bumps.terrain.posts_y; i++) {
        static const float HEIGHT_M[4] = { 0, 0.4f, 0, -0.4f };
        bumps.terrain.height[i] = HEIGHT_M[i % bumps.terrain.posts_x % 4];
    }
    Walk w = walk_on(&bumps.terrain, VIEW_SIDE, (Vec2){ 20, 50 });
    go(&w, (Vec2){ RUN_MPS, 0 }, LONG_STEPS);
    float highest_m = 0;
    for (int32_t step = 0; step < SIM_HZ; step++) {
        go(&w, (Vec2){ RUN_MPS, 0 }, 1);
        highest_m = fmaxf(highest_m, seen_by(&w).look_at.z);
    }
    float ratio = TAU_F * RUN_MPS / 4 / GROUND_PER_S;
    CHECK_NEAR(highest_m, 0.4f * 8 / (PI_F * PI_F) / (1 + ratio * ratio), 0.005f);
}

/* over a 100 m cliff and back: a fifth of the picture off her row at most */
TEST(cliff_and_fall_leave_her_in_the_picture) {
    static Sim cliff;
    ground_cliff(&cliff, 60, 25);
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        Walk w = walk_on(&cliff.terrain, (ViewKind)view, (Vec2){ 50, 55 });
        for (int32_t step = 0; step < LONG_STEPS; step++) {
            go(&w, (Vec2){ 0, step < LONG_STEPS / 2 ? RUN_MPS : -RUN_MPS }, 1);
            CHECK(fabsf(seen_by(&w).look_at.z - w.hero.pos.z) <= 0.2f * SCREEN_H_M + EPS_M);
        }
    }
}

/* equal ratios in equal times: from 16 to 4 is half way at 8 */
TEST(zoom_glides_and_arrives_exactly) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 60, 50 });
    camera_glide_to_zoom(&w.rig, CPM / 4);
    int32_t steps = (int32_t)(CAMERA_ZOOM_GLIDE_S * SIM_HZ), not_wider = 0;
    for (int32_t i = 1; i <= steps; i++) {
        float before = seen_by(&w).cells_per_metre;
        go(&w, (Vec2){ 0, 0 }, 1);
        not_wider += !(seen_by(&w).cells_per_metre < before);
        if (i == steps / 2) {
            CHECK_NEAR(seen_by(&w).cells_per_metre, CPM / 2, 1e-4f);
        }
    }
    CHECK_INT(not_wider, 0);
    CHECK_NEAR(seen_by(&w).cells_per_metre, CPM / 4, 0.0);
    go(&w, (Vec2){ 0, 0 }, 5);
    CHECK_NEAR(seen_by(&w).cells_per_metre, CPM / 4, 0.0);
}

/* north is into the side view; from above the ground must not start with a jerk */
TEST(view_switch_while_she_runs_north_gives_the_camera_no_push) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_SIDE, (Vec2){ 60, 20 });
    go(&w, (Vec2){ 0, RUN_MPS }, LONG_STEPS);
    CHECK_NEAR(w.rig.now.lead.y, 0, 0.0);
    w.view = VIEW_TOPDOWN;
    go(&w, (Vec2){ 0, RUN_MPS }, 1);
    CHECK_NEAR(w.rig.now.slip_m.y, 0, 0.0);
}

/* the same when the settings changed the view: no step ran in between */
TEST(cut_to_a_view_while_she_runs_north_gives_the_camera_no_push) {
    static const ViewKind FROM_TO[2][2] = { { VIEW_SIDE, VIEW_TOPDOWN },
                                            { VIEW_TOPDOWN, VIEW_SIDE } };
    for (int32_t i = 0; i < 2; i++) {
        Walk w = walk_on(&level_ground()->terrain, FROM_TO[i][0], (Vec2){ 60, 20 });
        go(&w, (Vec2){ 0, RUN_MPS }, LONG_STEPS);
        float slip_m = w.rig.now.slip_m.y;
        w.view = FROM_TO[i][1];
        camera_cut_to(&w.rig, w.view, CPM);
        go(&w, (Vec2){ 0, RUN_MPS }, 1);
        CHECK_NEAR(w.rig.now.slip_m.y, slip_m, EPS_M);
    }
}

/* The menu stops the steps, so what it changes cannot glide. */
TEST(cut_shows_the_new_zoom_and_view_without_a_step) {
    Walk w = walk_on(&level_ground()->terrain, VIEW_TOPDOWN, (Vec2){ 60, 50 });
    camera_glide_to_zoom(&w.rig, CPM * 2);
    w.view = VIEW_SIDE;
    go(&w, (Vec2){ 0, 0 }, 1);
    camera_cut_to(&w.rig, VIEW_TOPDOWN, CPM / 2);
    w.view = VIEW_TOPDOWN;
    CHECK_NEAR(seen_by(&w).cells_per_metre, CPM / 2, 0.0);
    CHECK_NEAR(seen_by(&w).look_at.y, 50, 0.0);
    go(&w, (Vec2){ 0, 0 }, 1);
    CHECK_NEAR(seen_by(&w).cells_per_metre, CPM / 2, 0.0);
    CHECK_NEAR(seen_by(&w).look_at.y, 50, 0.0);
}

/* 144 frames a second fall anywhere between two steps; she used to hop by up to 2 cells */
TEST_F(Play, she_stands_still_on_the_screen_while_she_runs) {
    static const Vec2 DIRECTIONS[] = { { 1, 0 }, { 0, 1 }, { -0.6f, -0.8f } };
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        fixture->scene.view = (ViewKind)view;
        for (int32_t i = 0; i < 3; i++) {
            check_stands_still_on_the_screen(fixture, DIRECTIONS[i]);
        }
    }
}

/* What a display of 144 frames a second gets to see, most frames between two steps. A run is 4 px a
 * frame. A part of the rig that is not interpolated moves the picture at the steps only: then its
 * move changes by 4 to 10 px from frame to frame. */
TEST_F(Play, picture_moves_evenly_from_frame_to_frame) {
    static const Vec2 LEGS[] = { { 1, 0 }, { -1, 0 }, { 0, 0 }, { 0, 1 }, { 0, 0 } };
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        fixture->scene.view = (ViewKind)view;
        play(fixture, LONG_STEPS);
        for (int32_t leg = 0; leg < 5; leg++) {
            fixture->input.move = LEGS[leg];
            fixture->input.held[ACT_RUN] = true;
            CHECK(show(fixture, 1).jerk_px < MAX_JERK_PX);
        }
    }
}

/* up and down a slope of 0.25 in the side view: the ground's spring moves the picture */
TEST_F(Play, picture_moves_evenly_on_a_slope) {
    Terrain *t = &fixture->scene.sim.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = clampf(((float)(i % t->posts_x) - 50) / 4, 0, 2);
    }
    terrain_update_height_bounds(t);
    fixture->scene.view = VIEW_SIDE;
    play(fixture, 2 * LONG_STEPS);
    fixture->input.held[ACT_RUN] = true;
    fixture->input.move = (Vec2){ 1, 0 };
    CHECK(show(fixture, 5).jerk_px < MAX_JERK_PX);
    CHECK_NEAR(fixture->scene.sim.world.ents[fixture->scene.marker].pos.z, 2, 0.01);
    fixture->input.move = (Vec2){ -1, 0 };
    CHECK(show(fixture, 3).jerk_px < MAX_JERK_PX);
}

/* Z, and Z again 6 steps later: from 16 towards 8, then from there to 32. Eased over 0.3 s no
 * frame changes the zoom by 6 %, and nearly each of the display's frames changes it. */
TEST_F(Play, zoom_moves_a_little_in_every_frame_also_when_z_interrupts_it) {
    play(fixture, 10);
    float before = seen_in_play(fixture, 1).cells_per_metre;
    press(fixture, ACT_ZOOM);
    CHECK_NEAR(seen_in_play(fixture, 0).cells_per_metre, before, 0.0);
    Shown first = show(fixture, 0.1f);
    float between = seen_in_play(fixture, 0).cells_per_metre;
    CHECK(between < CPM && between > CPM / 2);
    press(fixture, ACT_ZOOM);
    CHECK_NEAR(seen_in_play(fixture, 0).cells_per_metre / between, 1, 0.06f);
    Shown second = show(fixture, 0.5f);
    CHECK(first.zoom_ratio < 1.06f && second.zoom_ratio < 1.06f);
    CHECK(first.zoom_moves >= 13);  /* of 14 frames */
    CHECK(second.zoom_moves >= 40); /* 0.3 s are 43 frames */
    CHECK_NEAR(seen_in_play(fixture, 1).cells_per_metre, 2 * CPM, 0.0);
}

/* V in the middle of a run: the first picture of the new view, and the end of the glide */
TEST_F(Play, view_switch_leaves_her_where_she_is_and_then_glides_to_her_row) {
    fixture->input.move = (Vec2){ 1, 0 };
    fixture->input.held[ACT_RUN] = true;
    play(fixture, STEADY_STEPS);
    OnScreen before = hero_on_screen(fixture, 1);
    press(fixture, ACT_VIEW);
    CHECK_INT(fixture->scene.view, VIEW_SIDE);
    OnScreen at_once = hero_on_screen(fixture, 0);
    CHECK_NEAR(at_once.left, before.left, 0.5f);
    CHECK_NEAR(at_once.bottom, before.bottom, 0.75f);
    play(fixture, LONG_STEPS);
    OnScreen after = hero_on_screen(fixture, 1);
    CHECK_NEAR(after.left, before.left, EPS_CELLS);
    /* from half way down to 0.72 of the way and that row, in whole rows, HERO_SCALE of her cells
     * each */
    CHECK_NEAR(after.bottom - before.bottom, HERO_SCALE * ((0.72f - 0.5f) * SCREEN_ROWS + 1),
               HERO_SCALE);
}

/* the cells of the ground stay where they are on the screen, only what they show changes */
TEST_F(Play, zoom_glide_does_not_shake_the_cells_of_the_ground) {
    play(fixture, 10);
    press(fixture, ACT_ZOOM);
    scene_draw(&fixture->scene, 0, &fixture->out);
    Vec2 scroll = fixture->out.scroll;
    for (int32_t step = 0; step < SIM_HZ / 2; step++) {
        scene_draw(&fixture->scene, 0.5f, &fixture->out);
        CHECK_NEAR(fixture->out.scroll.x, scroll.x, EPS_CELLS);
        CHECK_NEAR(fixture->out.scroll.y, scroll.y, EPS_CELLS);
        play(fixture, 1);
    }
    CHECK_NEAR(fixture->scene.camera.now.cells_per_metre, CPM / 2, 0.0);
}

/* the ground she stands on, seen through the gliding zoom, is the ground under her feet */
TEST_F(Play, zoom_glide_keeps_her_feet_on_their_spot_of_the_screen) {
    play(fixture, 10);
    OnScreen before = hero_on_screen(fixture, 1);
    press(fixture, ACT_ZOOM);
    for (int32_t step = 0; step < SIM_HZ / 2; step++) {
        CHECK_NEAR(hero_on_screen(fixture, 0.5f).bottom, before.bottom, EPS_CELLS);
        play(fixture, 1);
    }
}

static Walk walk_on(const Terrain *terrain, ViewKind view, Vec2 at_m) {
    Vec3 feet = { at_m.x, at_m.y, terrain_height(terrain, at_m.x, at_m.y) };
    Walk w = { .hero = { .pos = feet, .prev = feet }, .terrain = terrain, .view = view };
    w.rig.cells_per_metre = CPM;
    w.rig.look_ahead = LOOK_AHEAD;
    camera_come_to_rest(&w.rig, view, feet.z);
    return w;
}

static void go(Walk *w, Vec2 vel_mps, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        Entity *e = &w->hero;
        float above_ground_m = e->pos.z - terrain_height(w->terrain, e->pos.x, e->pos.y);
        e->prev = e->pos;
        e->pos.x += vel_mps.x * SIM_DT_S;
        e->pos.y += vel_mps.y * SIM_DT_S;
        e->pos.z = terrain_height(w->terrain, e->pos.x, e->pos.y) + above_ground_m;
        camera_step(&w->rig, w->view, w->terrain, e);
    }
}

/* metres from her feet to the point the camera looks at */
static Vec3 ahead_of_her(const Walk *w) {
    return vec3_sub(seen_by(w).look_at, w->hero.pos);
}

static Camera seen_by(const Walk *w) {
    return camera_view(&w->rig, &(CameraShot){ w->view, 1, w->hero.pos, SCREEN_W_C, SCREEN_H_C });
}

static bool play_setup(Play *fixture) {
    SceneConfig config = { scene_find("bones"), { .seed = 1 }, VIEW_TOPDOWN, CPM };
    if (!scene_init(&fixture->scene, &config)) {
        return false;
    }
    scene_set_look_ahead(&fixture->scene, 10);
    fixture->input = input_neutral();
    return view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS);
}

static void play_teardown(Play *fixture) {
    view_out_free(&fixture->out);
    scene_shutdown(&fixture->scene);
}

static void play(Play *p, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        scene_step(&p->scene, &p->input);
    }
}

static void press(Play *p, Action action) {
    p->input.pressed[action] = true;
    play(p, 1);
    p->input.pressed[action] = false;
}

/* Her limbs swing, so for the picture all of her bones are drawn in the one point that must not
 * shake: where she stands. Her sword is out of the picture. */
static OnScreen hero_on_screen(Play *p, float alpha) {
    const Grid *g = &p->out.hero;
    int32_t left = g->cols, bottom = -1;
    const Entity *hero = &p->scene.sim.world.ents[p->scene.marker];
    Skeleton *body = &p->scene.sim.gait.body, walking = *body;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        body->joint[i] = hero->pos;
        body->prev[i] = hero->prev;
    }
    HeroSword *sword = &p->scene.sim.sword;
    const HeroSword worn = *sword;
    sword->sweep.base.z = sword->sweep.prev_base.z = FAR_BELOW_M;
    sword->sheath.mouth.z = sword->prev_sheath.mouth.z = FAR_BELOW_M;
    scene_draw(&p->scene, alpha, &p->out);
    *body = walking;
    *sword = worn;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        if (g->cells[i].glyph != GLYPH_NONE) {
            left = i % g->cols < left ? i % g->cols : left;
            bottom = i / g->cols;
        }
    }
    CHECK(bottom >= 0);
    return (OnScreen){ (float)left - p->out.hero_scroll.x * HERO_SCALE,
                       (float)bottom - p->out.hero_scroll.y * HERO_SCALE };
}

static void check_stands_still_on_the_screen(Play *p, Vec2 direction) {
    p->input.move = direction;
    p->input.held[ACT_RUN] = true;
    play(p, STEADY_STEPS);
    OnScreen first = hero_on_screen(p, 0);
    for (int32_t frame = 0; frame < 48; frame++) {
        float at_step = (float)frame * SIM_HZ / 144;
        play(p, frame > 0 && fmodf(at_step, 1) < SIM_HZ / 144.0f);
        OnScreen now = hero_on_screen(p, fmodf(at_step, 1));
        CHECK_NEAR(now.left, first.left, EPS_CELLS);
        CHECK_NEAR(now.bottom, first.bottom, EPS_CELLS);
    }
}

/* plays on for a while and looks at each of the display's frames, as the frame loop does */
static Shown show(Play *p, float seconds) {
    Shown shown = { 0, 1, 0 };
    Timestep clock = { 0 };
    Camera last = seen_in_play(p, 0);
    Vec3 last_move = { 0 };
    for (int32_t frame = 0; frame < (int32_t)(seconds * DISPLAY_HZ); frame++) {
        play(p, timestep_advance(&clock, 1.0 / DISPLAY_HZ));
        Camera now = seen_in_play(p, timestep_alpha(&clock));
        Vec3 move = vec3_scale(vec3_sub(now.look_at, last.look_at), now.cells_per_metre * CELL_PX);
        if (frame > 0) {
            shown.jerk_px = fmaxf(shown.jerk_px, vec3_len(vec3_sub(move, last_move)));
        }
        float ratio = now.cells_per_metre / last.cells_per_metre;
        shown.zoom_ratio = fmaxf(shown.zoom_ratio, fmaxf(ratio, 1 / ratio));
        shown.zoom_moves += ratio < 1 || ratio > 1;
        last = now;
        last_move = move;
    }
    return shown;
}

static Camera seen_in_play(const Play *p, float alpha) {
    Vec3 feet = entity_at(&p->scene.sim.world.ents[p->scene.marker], alpha);
    return camera_view(&p->scene.camera,
                       &(CameraShot){ p->scene.view, alpha, feet, SCREEN_W_C, SCREEN_H_C });
}
