#include "test_math.h"

#include "selftest.h"

int32_t test_math_run(void) {
    return test_hash_run() + test_vec_run() + test_rng_run() + test_noise_run() +
           test_physics_constants_run() + test_noise_scene_run();
}
