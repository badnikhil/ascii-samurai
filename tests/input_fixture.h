/* input_fixture: what the tests of input share: test_input.c, test_input_keys.c,
 * test_input_stick.c. */
#ifndef INPUT_FIXTURE_H
#define INPUT_FIXTURE_H
#include <math.h>
#include <stdio.h>

#include "clock.h"
#include "input.h"

#define EPS 1e-5f

typedef struct {
    InputState *state; /* with the default keys */
} DefaultKeys;

static inline bool default_keys_setup(DefaultKeys *fixture);
static inline void default_keys_teardown(DefaultKeys *fixture);
static inline InputState *default_state(void);
static inline Input take_step(InputState *state);

static inline bool default_keys_setup(DefaultKeys *fixture) {
    fixture->state = default_state();
    return fixture->state != NULL;
}

static inline void default_keys_teardown(DefaultKeys *fixture) {
    input_destroy(fixture->state);
}

static inline InputState *default_state(void) {
    InputConfig config;
    input_config_defaults(&config);
    return input_create(&config);
}

static inline Input take_step(InputState *state) {
    Input in;
    input_take_step(state, SIM_DT_S, &in);
    return in;
}
#endif
