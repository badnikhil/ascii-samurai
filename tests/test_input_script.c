#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "input_script.h"
#include "replace_file.h"
#include "rng.h"
#include "scene.h"

#define VARIED_STEPS 200
#define SMALL_CAPACITY 4
#define REPLAY_STEPS 300
#define REPLAY_VIEW_STEP 100
#define REPLAY_ZOOM_STEP 200
#define REPLAY_TURN_STEP 150
#define REPLAY_JUMP_EVERY_STEPS 90
#define REPLAY_STEPS_PER_FRAME 2
/* from (48, 64): 2.5 s east, the first 0.8 of them in a jump on the spot, then north */
#define MARKER_RAN_TO_X_M 53.0f
#define MARKER_RAN_TO_Y_M 69.0f
#define VALID_HEADER "ascii-samurai input script 1\n"
#define UNWRITABLE_SCRIPT_PATH "build/no-such-directory/test-input.script"
#define READ_BUFFER_CHARS 4096 /* LINE_MAX_CHARS in input_script.c */
#define NEUTRAL_STEP "0 0 1 0 0"

typedef struct {
    InputScript script; /* SMALL_CAPACITY steps */
    const char *path;
} SmallScript;

typedef struct {
    InputScript written, loaded; /* REPLAY_STEPS steps each */
    const char *path;
} ScriptPair;

static const SceneConfig TEST_SCENE = { .sim = { .seed = 1 }, .cells_per_metre = 8.0f };

static bool small_script_setup(SmallScript *fixture);
static void small_script_teardown(SmallScript *fixture);
static bool script_pair_setup(ScriptPair *fixture);
static void script_pair_teardown(ScriptPair *fixture);
static Input varied_input(Rng *rng);
static bool inputs_equal(const Input *a, const Input *b);
static bool load_text(SmallScript *fixture, const char *text);
static void press_keys_of_step(InputState *state, uint32_t step);
static void scene_run_recording(Scene *scene, InputScript *script);
static void scene_run_replaying(Scene *scene, const InputScript *script);

FIXTURE(SmallScript, small_script_setup, small_script_teardown)
FIXTURE(ScriptPair, script_pair_setup, script_pair_teardown)

TEST_F(ScriptPair, saved_script_loads_back_bit_for_bit) {
    InputScript *written = &fixture->written, *loaded = &fixture->loaded;
    Rng rng;
    rng_seed(&rng, 5);
    for (int32_t step = 0; step < VARIED_STEPS; step++) {
        Input in = varied_input(&rng);
        input_script_append(written, &in);
    }
    CHECK(input_script_save(written, fixture->path));
    CHECK(input_script_load(loaded, fixture->path));
    CHECK_INT(loaded->count, VARIED_STEPS);
    bool same = loaded->count == written->count;
    for (uint32_t step = 0; same && step < written->count; step++) {
        same = inputs_equal(&written->steps[step], &loaded->steps[step]);
    }
    CHECK(same);
}

TEST(step_line_names_actions) {
    Input in;
    CHECK(input_script_parse_line("0.5 -0.5 0 1 0.25 run crouch +jump -throw", &in));
    CHECK_NEAR(in.move.x, 0.5f, 0.0);
    CHECK_NEAR(in.move.y, -0.5f, 0.0);
    CHECK_NEAR(in.aim.y, 1.0f, 0.0);
    CHECK_NEAR(in.throw_charge_s, 0.25f, 0.0);
    CHECK(in.held[ACT_RUN]);
    CHECK(in.held[ACT_CROUCH]);
    CHECK(!in.held[ACT_JUMP]);
    CHECK(in.pressed[ACT_JUMP]);
    CHECK(!in.pressed[ACT_RUN]);
    CHECK(in.released[ACT_THROW]);
    CHECK(!in.released[ACT_JUMP]);
    CHECK(input_script_parse_line("0 0 1 0 0\n", &in));
    CHECK(!in.held[ACT_RUN]);
}

TEST(bad_step_lines_are_rejected) {
    Input in;
    CHECK(!input_script_parse_line("0 0 1 0", &in));
    CHECK(!input_script_parse_line("0 0 1 0 zero", &in));
    CHECK(!input_script_parse_line("0 0 1 0 0 fly", &in));
    CHECK(!input_script_parse_line("0 0 1 0 0 +", &in));
    CHECK(!input_script_parse_line("nan 0 1 0 0", &in));
    CHECK(!input_script_parse_line("0 inf 1 0 0", &in));
    CHECK(!input_script_parse_line("1 1 1 0 0", &in));
    CHECK(!input_script_parse_line("0 0 2 0 0", &in));
    CHECK(!input_script_parse_line("0 0 0 0 0", &in));
    CHECK(!input_script_parse_line("0 0 1 0 -1", &in));
    CHECK(!input_script_parse_line("0 0 1 0 0run", &in));
}

TEST_F(SmallScript, past_the_end_is_neutral) {
    InputScript *script = &fixture->script;
    Input walking = input_neutral(), neutral = input_neutral();
    walking.move.x = 1.0f;
    input_script_append(script, &walking);
    Input first = input_script_at(script, 0), beyond = input_script_at(script, 1);
    CHECK(inputs_equal(&first, &walking));
    CHECK(inputs_equal(&beyond, &neutral));
}

TEST_F(SmallScript, full_script_drops_and_counts) {
    InputScript *script = &fixture->script;
    Input in = input_neutral();
    for (int32_t step = 0; step < SMALL_CAPACITY + 3; step++) {
        input_script_append(script, &in);
    }
    CHECK_INT(script->count, SMALL_CAPACITY);
    CHECK_INT(script->dropped, 3);
}

/* each failed load says why on stderr, naming the scratch file */
TEST_F(SmallScript, broken_files_fail_to_load) {
    InputScript *script = &fixture->script;
    CHECK(load_text(fixture, VALID_HEADER "# a comment\n\n0 0 1 0 0\n1 0 1 0 0 run\n"));
    CHECK_INT(script->count, 2);
    CHECK(!input_script_load(script, test_tmp_path("missing.script")));
    CHECK(!load_text(fixture, "0 0 1 0 0\n"));
    CHECK(!load_text(fixture, VALID_HEADER "0 0 1 0 0\n0 0 1 0 0 fly\n"));
    CHECK_INT(script->count, 0);
    CHECK(!load_text(fixture, VALID_HEADER "0 0 1 0 0\n0 0 1 0 0\n0 0 1 0 0\n0 0 1 0 0\n"
                                           "0 0 1 0 0\n"));
    CHECK(!load_text(fixture, VALID_HEADER "# a recording that never got a step\n"));
}

/* The line is cut by the reader exactly where a step would end, and what follows the cut is
 * a step too: without the length check the file would load as two steps. */
TEST_F(SmallScript, line_longer_than_the_buffer_fails_the_file) {
    InputScript *script = &fixture->script;
    static char text[sizeof VALID_HEADER + READ_BUFFER_CHARS + sizeof NEUTRAL_STEP + 1];
    char *line = text + sprintf(text, "%s%s", VALID_HEADER, NEUTRAL_STEP);
    size_t padding = READ_BUFFER_CHARS - 1 - strlen(NEUTRAL_STEP);
    memset(line, ' ', padding);
    sprintf(line + padding, "%s\n", NEUTRAL_STEP);
    CHECK(!load_text(fixture, text));
    CHECK_INT(script->count, 0);
    Input in;
    CHECK(!input_script_parse_line(line - strlen(NEUTRAL_STEP), &in));
}

TEST_F(SmallScript, touch_keeps_an_existing_recording) {
    InputScript *script = &fixture->script;
    CHECK(load_text(fixture, VALID_HEADER NEUTRAL_STEP " run\n"));
    CHECK(input_script_touch(fixture->path));
    CHECK(input_script_load(script, fixture->path));
    CHECK_INT(script->count, 1);
    CHECK(script->steps[0].held[ACT_RUN]);
    CHECK(!input_script_touch(UNWRITABLE_SCRIPT_PATH));
}

/* every write to /dev/full fails with "no space left" */
TEST_F(SmallScript, a_full_disk_fails_the_save_and_keeps_the_old_recording) {
    char temp_path[REPLACE_PATH_CHARS];
    snprintf(temp_path, sizeof temp_path, "%s" REPLACE_TEMP_SUFFIX, fixture->path);
    CHECK(load_text(fixture, VALID_HEADER NEUTRAL_STEP " run\n"));
    REQUIRE(symlink("/dev/full", temp_path) == 0);
    Input in = input_neutral();
    input_script_append(&fixture->script, &in);
    CHECK(!input_script_save(&fixture->script, fixture->path));
    CHECK(access(temp_path, F_OK) != 0);
    CHECK(input_script_load(&fixture->script, fixture->path));
    CHECK_INT(fixture->script.count, 1);
    CHECK(fixture->script.steps[0].held[ACT_RUN]);
}

TEST_F(ScriptPair, recorded_run_replays_exactly) {
    InputScript *recorded = &fixture->written, *loaded = &fixture->loaded;
    Scene first = { 0 }, replay = { 0 };
    scene_run_recording(&first, recorded);
    CHECK(input_script_save(recorded, fixture->path));
    CHECK(input_script_load(loaded, fixture->path));
    scene_run_replaying(&replay, loaded);
    const Entity *a = &first.sim.world.ents[first.marker],
                 *b = &replay.sim.world.ents[replay.marker];
    CHECK(!memcmp(&a->pos, &b->pos, sizeof a->pos));
    CHECK(!memcmp(&a->vel, &b->vel, sizeof a->vel));
    CHECK_INT(recorded->count, REPLAY_STEPS);
    CHECK(a->pos.x > MARKER_RAN_TO_X_M);
    CHECK(a->pos.y > MARKER_RAN_TO_Y_M);
    CHECK_INT(first.view, replay.view);
    CHECK_INT(first.zoom, replay.zoom);
    CHECK_INT(first.zoom, 1);
    CHECK_INT(first.view, VIEW_SIDE);
    CHECK_INT(sim_hash(&replay.sim), sim_hash(&first.sim));
    scene_shutdown(&first);
    scene_shutdown(&replay);
}

static bool small_script_setup(SmallScript *fixture) {
    fixture->path = test_tmp_path("small.script");
    return input_script_init(&fixture->script, SMALL_CAPACITY);
}

static void small_script_teardown(SmallScript *fixture) {
    input_script_shutdown(&fixture->script);
}

static bool script_pair_setup(ScriptPair *fixture) {
    fixture->path = test_tmp_path("run.script");
    return input_script_init(&fixture->written, REPLAY_STEPS) &&
           input_script_init(&fixture->loaded, REPLAY_STEPS);
}

static void script_pair_teardown(ScriptPair *fixture) {
    input_script_shutdown(&fixture->written);
    input_script_shutdown(&fixture->loaded);
}

/* a legal Input with awkward floats and a random set of actions */
static Input varied_input(Rng *rng) {
    Input in = input_neutral();
    float heading = rng_unit(rng) * 6.2831853f, speed = rng_unit(rng);
    in.aim = (Vec2){ cosf(heading), sinf(heading) };
    in.move = (Vec2){ in.aim.x * speed, in.aim.y * speed };
    in.throw_charge_s = rng_unit(rng) * 3.0f;
    if (rng_unit(rng) < 0.5f) { /* the mouse, which is still in the other steps */
        in.look = (Vec2){ rng_unit(rng) - 0.5f, rng_unit(rng) - 0.5f };
        in.look_nearer = rng_unit(rng) * 4 - 2;
    }
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        uint32_t bits = rng_u32(rng);
        in.held[action] = bits & 1;
        in.pressed[action] = (bits >> 1) & 1;
        in.released[action] = (bits >> 2) & 1;
    }
    return in;
}

static bool inputs_equal(const Input *a, const Input *b) {
    return a->move.x == b->move.x && a->move.y == b->move.y && a->aim.x == b->aim.x &&
           a->aim.y == b->aim.y && a->throw_charge_s == b->throw_charge_s &&
           a->look.x == b->look.x && a->look.y == b->look.y && a->look_nearer == b->look_nearer &&
           !memcmp(a->held, b->held, sizeof a->held) &&
           !memcmp(a->pressed, b->pressed, sizeof a->pressed) &&
           !memcmp(a->released, b->released, sizeof a->released);
}

static bool load_text(SmallScript *fixture, const char *text) {
    FILE *file = fopen(fixture->path, "w");
    if (!file) {
        return false;
    }
    fputs(text, file);
    fclose(file);
    return input_script_load(&fixture->script, fixture->path);
}

/* a run with every kind of input the scene reads: walk, turn, run, jump, view, zoom */
static void press_keys_of_step(InputState *state, uint32_t step) {
    if (step == 0) {
        input_key_down(state, KEY_D);
        input_key_down(state, KEY_LSHIFT);
    }
    if (step == REPLAY_TURN_STEP) {
        input_key_up(state, KEY_D);
        input_key_down(state, KEY_W);
    }
    if (step % REPLAY_JUMP_EVERY_STEPS == 0) {
        input_key_down(state, KEY_SPACE);
        input_key_up(state, KEY_SPACE);
    }
    if (step == REPLAY_VIEW_STEP) {
        input_key_down(state, KEY_V);
        input_key_up(state, KEY_V);
    }
    if (step == REPLAY_ZOOM_STEP) {
        input_key_down(state, KEY_Z);
        input_key_up(state, KEY_Z);
    }
}

/* the keys drive the scene through the game's own step loop while the input is recorded */
static void scene_run_recording(Scene *scene, InputScript *script) {
    InputConfig config;
    input_config_defaults(&config);
    InputState *state = input_create(&config);
    REQUIRE(state != NULL);
    REQUIRE(scene_init(scene, &TEST_SCENE));
    input_record_to(state, script);
    for (uint32_t step = 0; step < REPLAY_STEPS; step++) {
        press_keys_of_step(state, step);
        scene_run_steps(scene, state, 1);
    }
    input_destroy(state);
}

/* the same loop, fed from the script, in batches as a slow display would run them */
static void scene_run_replaying(Scene *scene, const InputScript *script) {
    InputConfig config;
    input_config_defaults(&config);
    InputState *state = input_create(&config);
    REQUIRE(state != NULL);
    REQUIRE(scene_init(scene, &TEST_SCENE));
    input_play_from(state, script);
    for (uint32_t step = 0; step < REPLAY_STEPS; step += REPLAY_STEPS_PER_FRAME) {
        scene_run_steps(scene, state, REPLAY_STEPS_PER_FRAME);
    }
    input_destroy(state);
}
