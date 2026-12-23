#include "selftest.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "input_script.h"
#include "rng.h"
#include "scene.h"

#define SCRIPT_PATH "build/test-input.script"
#define BROKEN_SCRIPT_PATH "build/test-input-broken.script"
#define MISSING_SCRIPT_PATH "build/test-input-missing.script"
#define VARIED_STEPS 200
#define SMALL_CAPACITY 4
#define REPLAY_STEPS 300
#define REPLAY_VIEW_STEP 100
#define REPLAY_ZOOM_STEP 200
#define REPLAY_TURN_STEP 150
#define REPLAY_JUMP_EVERY_STEPS 90
#define REPLAY_STEPS_PER_FRAME 2
#define MARKER_RAN_TO_X_M 60.0f /* from (48, 64): 2.5 s east at 6 m/s, then 2.5 s north */
#define MARKER_RAN_TO_Y_M 76.0f
#define VALID_HEADER "ascii-samurai input script 1\n"
#define UNWRITABLE_SCRIPT_PATH "build/no-such-directory/test-input.script"
#define READ_BUFFER_CHARS 4096 /* LINE_MAX_CHARS in input_script.c */
#define NEUTRAL_STEP "0 0 1 0 0"

static int32_t test_saved_script_loads_back_bit_for_bit(void);
static int32_t test_step_line_names_actions(void);
static int32_t test_bad_step_lines_are_rejected(void);
static int32_t test_past_the_end_is_neutral(void);
static int32_t test_full_script_drops_and_counts(void);
static int32_t test_broken_files_fail_to_load(void);
static int32_t test_line_longer_than_the_buffer_fails_the_file(void);
static int32_t test_touch_keeps_an_existing_recording(void);
static int32_t test_recorded_run_replays_exactly(void);
static Input varied_input(Rng *rng);
static bool inputs_equal(const Input *a, const Input *b);
static bool load_text(InputScript *script, const char *text);
static void press_keys_of_step(InputState *state, uint32_t step);
static void scene_run_recording(Scene *scene, InputScript *script);
static void scene_run_replaying(Scene *scene, const InputScript *script);

int32_t test_input_script_run(void) {
    return test_saved_script_loads_back_bit_for_bit() + test_step_line_names_actions() +
           test_bad_step_lines_are_rejected() + test_past_the_end_is_neutral() +
           test_full_script_drops_and_counts() + test_broken_files_fail_to_load() +
           test_line_longer_than_the_buffer_fails_the_file() +
           test_touch_keeps_an_existing_recording() + test_recorded_run_replays_exactly();
}

static int32_t test_saved_script_loads_back_bit_for_bit(void) {
    int32_t failures = 0;
    InputScript written, loaded;
    if (!input_script_init(&written, VARIED_STEPS) || !input_script_init(&loaded, VARIED_STEPS)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    Rng rng;
    rng_seed(&rng, 5);
    for (int32_t step = 0; step < VARIED_STEPS; step++) {
        Input in = varied_input(&rng);
        input_script_append(&written, &in);
    }
    CHECK(input_script_save(&written, SCRIPT_PATH), "save");
    CHECK(input_script_load(&loaded, SCRIPT_PATH), "load");
    bool same = loaded.count == written.count;
    for (uint32_t step = 0; same && step < written.count; step++) {
        same = inputs_equal(&written.steps[step], &loaded.steps[step]);
    }
    CHECK(same, "every step comes back with the same floats and the same actions");
    input_script_shutdown(&written);
    input_script_shutdown(&loaded);
    return failures;
}

static int32_t test_step_line_names_actions(void) {
    int32_t failures = 0;
    Input in;
    CHECK(input_script_parse_line("0.5 -0.5 0 1 0.25 run crouch +jump -throw", &in), "parses");
    CHECK(in.move.x == 0.5f && in.move.y == -0.5f && in.aim.y == 1.0f, "move and aim");
    CHECK(in.throw_charge_s == 0.25f, "throw charge");
    CHECK(in.held[ACT_RUN] && in.held[ACT_CROUCH] && !in.held[ACT_JUMP], "bare names are held");
    CHECK(in.pressed[ACT_JUMP] && !in.pressed[ACT_RUN], "+name is pressed");
    CHECK(in.released[ACT_THROW] && !in.released[ACT_JUMP], "-name is released");
    CHECK(input_script_parse_line("0 0 1 0 0\n", &in) && !in.held[ACT_RUN], "no actions is valid");
    return failures;
}

static int32_t test_bad_step_lines_are_rejected(void) {
    int32_t failures = 0;
    Input in;
    CHECK(!input_script_parse_line("0 0 1 0", &in), "too few numbers");
    CHECK(!input_script_parse_line("0 0 1 0 zero", &in), "a word where a number belongs");
    CHECK(!input_script_parse_line("0 0 1 0 0 fly", &in), "an unknown action");
    CHECK(!input_script_parse_line("0 0 1 0 0 +", &in), "a mark without a name");
    CHECK(!input_script_parse_line("nan 0 1 0 0", &in), "not a number");
    CHECK(!input_script_parse_line("0 inf 1 0 0", &in), "infinite");
    CHECK(!input_script_parse_line("1 1 1 0 0", &in), "a move longer than 1");
    CHECK(!input_script_parse_line("0 0 2 0 0", &in), "an aim that is not unit length");
    CHECK(!input_script_parse_line("0 0 0 0 0", &in), "a zero aim");
    CHECK(!input_script_parse_line("0 0 1 0 -1", &in), "a negative charge");
    CHECK(!input_script_parse_line("0 0 1 0 0run", &in), "a number run into a name");
    return failures;
}

static int32_t test_past_the_end_is_neutral(void) {
    int32_t failures = 0;
    InputScript script;
    if (!input_script_init(&script, SMALL_CAPACITY)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    Input walking = input_neutral(), neutral = input_neutral();
    walking.move.x = 1.0f;
    input_script_append(&script, &walking);
    Input first = input_script_at(&script, 0), beyond = input_script_at(&script, 1);
    CHECK(inputs_equal(&first, &walking), "a recorded step comes back");
    CHECK(inputs_equal(&beyond, &neutral), "past the end nothing is held and nothing moves");
    input_script_shutdown(&script);
    return failures;
}

static int32_t test_full_script_drops_and_counts(void) {
    int32_t failures = 0;
    InputScript script;
    if (!input_script_init(&script, SMALL_CAPACITY)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    Input in = input_neutral();
    for (int32_t step = 0; step < SMALL_CAPACITY + 3; step++) {
        input_script_append(&script, &in);
    }
    CHECK(script.count == SMALL_CAPACITY && script.dropped == 3, "the overflow is counted");
    input_script_shutdown(&script);
    return failures;
}

/* each failed load says why on stderr, naming build/test-input-*.script */
static int32_t test_broken_files_fail_to_load(void) {
    int32_t failures = 0;
    InputScript script;
    if (!input_script_init(&script, SMALL_CAPACITY)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    CHECK(load_text(&script, VALID_HEADER "# a comment\n\n0 0 1 0 0\n1 0 1 0 0 run\n") &&
              script.count == 2,
          "comments and blank lines are skipped");
    CHECK(!input_script_load(&script, MISSING_SCRIPT_PATH), "a missing file");
    CHECK(!load_text(&script, "0 0 1 0 0\n"), "a file without the header line");
    CHECK(!load_text(&script, VALID_HEADER "0 0 1 0 0\n0 0 1 0 0 fly\n") && script.count == 0,
          "one bad step fails the file and leaves the script empty");
    CHECK(!load_text(&script, VALID_HEADER "0 0 1 0 0\n0 0 1 0 0\n0 0 1 0 0\n0 0 1 0 0\n"
                                           "0 0 1 0 0\n"),
          "more steps than the script holds");
    CHECK(!load_text(&script, VALID_HEADER "# a recording that never got a step\n"),
          "a file with the header and no step");
    input_script_shutdown(&script);
    return failures;
}

/* The line is cut by the reader exactly where a step would end, and what follows the cut is
 * a step too: without the length check the file would load as two steps. */
static int32_t test_line_longer_than_the_buffer_fails_the_file(void) {
    int32_t failures = 0;
    InputScript script;
    if (!input_script_init(&script, SMALL_CAPACITY)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    static char text[sizeof VALID_HEADER + READ_BUFFER_CHARS + sizeof NEUTRAL_STEP + 1];
    char *line = text + sprintf(text, "%s%s", VALID_HEADER, NEUTRAL_STEP);
    size_t padding = READ_BUFFER_CHARS - 1 - strlen(NEUTRAL_STEP);
    memset(line, ' ', padding);
    sprintf(line + padding, "%s\n", NEUTRAL_STEP);
    CHECK(!load_text(&script, text) && script.count == 0, "an over-long line is not two steps");
    Input in;
    CHECK(!input_script_parse_line(line - strlen(NEUTRAL_STEP), &in), "nor one step by itself");
    input_script_shutdown(&script);
    return failures;
}

static int32_t test_touch_keeps_an_existing_recording(void) {
    int32_t failures = 0;
    InputScript script;
    if (!input_script_init(&script, SMALL_CAPACITY)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    CHECK(load_text(&script, VALID_HEADER NEUTRAL_STEP " run\n"), "a recording of one step");
    CHECK(input_script_touch(BROKEN_SCRIPT_PATH), "touching it succeeds");
    CHECK(input_script_load(&script, BROKEN_SCRIPT_PATH) && script.count == 1 &&
              script.steps[0].held[ACT_RUN],
          "and the step is still in the file");
    CHECK(!input_script_touch(UNWRITABLE_SCRIPT_PATH), "a path that cannot be written fails");
    input_script_shutdown(&script);
    return failures;
}

static int32_t test_recorded_run_replays_exactly(void) {
    int32_t failures = 0;
    InputScript recorded, loaded;
    if (!input_script_init(&recorded, REPLAY_STEPS) || !input_script_init(&loaded, REPLAY_STEPS)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    Scene first, replay;
    scene_run_recording(&first, &recorded);
    CHECK(input_script_save(&recorded, SCRIPT_PATH) && input_script_load(&loaded, SCRIPT_PATH),
          "the recording goes through a file");
    scene_run_replaying(&replay, &loaded);
    const Entity *a = &first.world.ents[first.marker], *b = &replay.world.ents[replay.marker];
    CHECK(!memcmp(&a->pos, &b->pos, sizeof a->pos) && !memcmp(&a->vel, &b->vel, sizeof a->vel),
          "the replayed marker ends at the same position and velocity, bit for bit");
    CHECK(recorded.count == REPLAY_STEPS && a->pos.x > MARKER_RAN_TO_X_M &&
              a->pos.y > MARKER_RAN_TO_Y_M,
          "the recorded run really walked east and then north");
    CHECK(first.view == replay.view && first.zoom == replay.zoom && first.zoom == 1 &&
              first.view == VIEW_SIDE,
          "the view and zoom presses replay too");
    input_script_shutdown(&recorded);
    input_script_shutdown(&loaded);
    return failures;
}

/* a legal Input with awkward floats and a random set of actions */
static Input varied_input(Rng *rng) {
    Input in = input_neutral();
    float heading = rng_unit(rng) * 6.2831853f, speed = rng_unit(rng);
    in.aim = (Vec2){ cosf(heading), sinf(heading) };
    in.move = (Vec2){ in.aim.x * speed, in.aim.y * speed };
    in.throw_charge_s = rng_unit(rng) * 3.0f;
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
           !memcmp(a->held, b->held, sizeof a->held) &&
           !memcmp(a->pressed, b->pressed, sizeof a->pressed) &&
           !memcmp(a->released, b->released, sizeof a->released);
}

static bool load_text(InputScript *script, const char *text) {
    FILE *file = fopen(BROKEN_SCRIPT_PATH, "w");
    if (!file) {
        return false;
    }
    fputs(text, file);
    fclose(file);
    return input_script_load(script, BROKEN_SCRIPT_PATH);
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
    scene_init(scene, 1, VIEW_TOPDOWN, 8.0f);
    if (!state) {
        return;
    }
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
    scene_init(scene, 1, VIEW_TOPDOWN, 8.0f);
    if (!state) {
        return;
    }
    input_play_from(state, script);
    for (uint32_t step = 0; step < REPLAY_STEPS; step += REPLAY_STEPS_PER_FRAME) {
        scene_run_steps(scene, state, REPLAY_STEPS_PER_FRAME);
    }
    input_destroy(state);
}
