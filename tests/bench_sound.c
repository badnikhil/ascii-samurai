/* What the sound costs. Two threads: the hearing is part of the game's own, the mixing is the sound
 * card's. A frame here is a step of the simulation: 800 samples at 48 kHz. */
#include "bench.h"

#include "nature.h"
#include "scene.h"

#define STEP_FRAMES (SOUND_HZ / SIM_HZ)
#define HEARING_BUDGET_US 50.0
#define NATURE_BUDGET_US 20.0
#define MIXING_BUDGET_US (0.03 * 1e6 / SIM_HZ) /* 3 % of a core */

static bool meadow_init(Scene *scene) {
    const SceneConfig config = { .def = scene_find("meadow"),
                                 .sim = { .seed = 7u },
                                 .cells_per_metre = 16 };
    return scene_init(scene, &config);
}

static void walk_on(Scene *scene, uint32_t step) {
    Input in;
    scene_core_walk(&in, step);
    scene_step(scene, &in);
}

BENCH(hearing_step, "hearing (a walk in the meadow)", BENCH_PART, HEARING_BUDGET_US) {
    static Scene scene;
    Hearing hearing;
    if (!meadow_init(&scene)) {
        return; /* timed nothing: the run fails */
    }
    hearing_init(&hearing, &scene.sim);
    while (bench_next_frame(bench)) {
        const HearingFrom from = { &scene.sim, { 1, 0 }, NULL, NULL };
        SoundStep heard;
        walk_on(&scene, (uint32_t)bench->frame);
        bench_begin(bench);
        hearing_step(&hearing, &from, &heard);
        bench_keep(&heard);
        bench_end(bench);
    }
    scene_shutdown(&scene);
}

/* the worst there is: both beds and every voice */
BENCH(sound_mix, "1/60 s of sound, all voices (its own thread)", BENCH_OFF_FRAME,
      MIXING_BUDGET_US) {
    static Sound sound;
    SoundStep step = { .loudness = 1 };
    for (int32_t kind = 0; kind < SOUND_BEDS; kind++) {
        step.bed[kind] = (SoundBed){
            .pa = { 0.01f, 0.01f }, .noise = { 100, 5000, SOUND_HZ }, .unrest = 0.3f, .unrest_hz = 3
        };
    }
    SoundStrike *strike;
    while ((strike = sound_step_add(&step))) {
        *strike = (SoundStrike){ .tone_pa = 0.01f,
                                 .tone_hz = 200,
                                 .tone_fade_s = 0.2f,
                                 .noise_pa = 0.01f,
                                 .noise_fade_s = 0.2f,
                                 .noise = { 100, 5000, SOUND_HZ },
                                 .gain = { 1, 1 },
                                 .is_choir = step.strike_count % 3 == 0 };
    }
    sound_init(&sound, 1);
    while (bench_next_frame(bench)) {
        float stereo[STEP_FRAMES * SOUND_CHANNELS];
        const bool posted = sound_post(&sound, &step);
        bench_begin(bench);
        sound_mix(&sound, stereo, STEP_FRAMES);
        bench_keep(stereo);
        bench_end(bench);
        if (!posted) {
            return;
        }
    }
}

/* a summer night at the lane, in the rain that just begins: all parts have something to do */
BENCH(nature_hear, "nature (lane, a light rain by night)", BENCH_PART, NATURE_BUDGET_US) {
    static Scene scene;
    static Nature nature;
    const SceneConfig config = { .def = scene_find("lane"),
                                 .sim = { .seed = 7u },
                                 .cells_per_metre = 16 };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    nature_init(&nature, &scene.sim);
    while (bench_next_frame(bench)) {
        const HearingFrom from = { &scene.sim, { 1, 0 }, scene.def->paved_at, NULL };
        SoundStep heard = { 0 };
        walk_on(&scene, (uint32_t)bench->frame);
        scene.sim.atmosphere.rain_rate_mm_h = 0.1f;
        bench_begin(bench);
        nature_hear(&nature, &from, &heard);
        bench_keep(&heard);
        bench_end(bench);
    }
    scene_shutdown(&scene);
}
