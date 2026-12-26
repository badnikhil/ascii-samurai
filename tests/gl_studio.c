#include "gl_studio.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "hidden_gl.h"

#define STEPS 60
#define MORNING_H 9.0
#define CELL_W 8
#define CELL_H 16
#define HUD_COLS (FB_W / CELL_W)
#define HUD_ROWS (FB_H / CELL_H)

static void change_lamps(Studio *studio, const Change *change);

uint8_t whole[FB_W * FB_H * 3], other[FB_W * FB_H * 3];

bool studio_setup(Studio *fixture, const char *scene) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    const SceneConfig config = {
        .def = scene_find(scene), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look) ||
        !atlas_init(&fixture->atlas, CELL_W, CELL_H) ||
        !grid_init(&fixture->hud, HUD_COLS, HUD_ROWS)) {
        return false;
    }
    scene_start_at(&fixture->scene, SOLSTICE_DAY, MORNING_H * 3600);
    const Input still = input_neutral();
    for (int32_t i = 0; i < STEPS; i++) {
        scene_step(&fixture->scene, &still);
    }
    glr_frame_push(&fixture->picture, &fixture->hud, &fixture->atlas, (Vec2){ 0, 0 }, true);
    fixture->picture.look = &fixture->look;
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->picture);
    return fixture->gl_open && glr_has_look(); /* else the shaders do not work */
}

void studio_teardown(Studio *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    grid_free(&fixture->hud);
    atlas_free(&fixture->atlas);
    look_scene_shutdown(&fixture->look);
    scene_shutdown(&fixture->scene);
}

bool take(Studio *studio, Change change, uint8_t *out_px) {
    const LookFrom from = { &studio->scene.sim,      &studio->scene.orbit,
                            &studio->scene.eye,      NIGHT_DARK,
                            1 - change.back,         (float)FB_W / FB_H,
                            studio->scene.def->dress };
    look_scene_collect(&studio->look, &from);
    look_blow_collect(&studio->look, &studio->scene.blow, &studio->scene.sim, !change.no_dim);
    studio->look.tricks_off = change.tricks_off | (change.no_image ? LOOK_RAYS : 0);
    if (change.all_dark) {
        studio->look.blow.dim = 1;
    }
    if (change.letter) {
        studio->look.blow.letters[studio->look.blow.letter_count++] = *change.letter;
    }
    if (change.eyes_open) {
        studio->look.eyes_open = *change.eyes_open;
    }
    if (change.clouds) {
        studio->look.clouds = *change.clouds;
    }
    if (change.wave_at_m) {
        studio->look.wave.at_her_m = *change.wave_at_m;
    }
    LookLife *life = &studio->look.life;
    life->koi_count = change.no_koi ? 0 : life->koi_count;
    if (change.a_firefly) { /* beside her head */
        life->flies[0] = (Vec4){ 0.8f, 0, 1.6f, 1 };
        life->fly_count = 1;
    }
    const Vec4 pond = studio->look.set.pond;
    if (change.no_pond) {
        studio->look.set.pond.z = 0;
    }
    if (change.edit) {
        change.edit(&studio->look);
    }
    change_lamps(studio, &change);
    studio->look.has_mirror &= !change.no_image;
    studio->look.has_fresh &= !change.no_image;
    studio->look.mirror_m -= change.fresh_down_m;
    studio->look.fresh_m -= change.fresh_down_m;
    LookWater *water = studio->look.land.water;
    studio->look.land.water = change.no_land ? NULL : water;
    /* A Radeon keeps the depth of its first picture packed until somebody reads it, a few
     * millimetres off on large flat ground: a ray in the pond then ends elsewhere. */
    for (int32_t i = 0; i < 2 && !studio->is_warm; i++) { /* two: the far shadows have every other */
        glr_draw(&studio->picture);
    }
    studio->is_warm = true;
    glr_draw(&studio->picture);
    studio->look.land.water = water;
    studio->look.set.pond = pond;
    return read_picture(out_px);
}

static void change_lamps(Studio *studio, const Change *change) {
    LookScene *look = &studio->look;
    if (change->later_s > 0) {
        const Sim *sim = &studio->scene.sim;
        const LampMoment moment = { .sky = sim_sky(sim),
                                    .wind = &sim->wind,
                                    .calendar_day = clock_calendar_day(sim_clock(sim)),
                                    .time_s = look->time_s + change->later_s,
                                    .seed = 7,
                                    .dusk = look->light.lamps,
                                    .origin = look->origin,
                                    .her = look->her };
        look_lamps_collect(&look->lamps, &look->set, &moment);
    }
    look->has_her &= !change->no_her;
    int32_t only = -1;
    float least_m = INFINITY;
    for (int32_t i = 0; change->only_lamp && i < look->set.lamp_count; i++) {
        const Vec2 way = { look->set.lamps[i].x - change->only_lamp->x,
                           look->set.lamps[i].y - change->only_lamp->y };
        if (vec2_len(way) < least_m) {
            least_m = vec2_len(way);
            only = i;
        }
    }
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        LampLight *light = &look->lamps.lights[i];
        light->now *= !change->no_lamps && (only < 0 || light->lamp == only);
        light->shadow *= !change->no_lamp_shadows;
    }
}

bool read_picture(uint8_t *out_px) {
    FILE *file = tmpfile();
    if (!file) {
        return false;
    }
    char header[32];
    const size_t size = (size_t)FB_W * FB_H * 3;
    bool is_read = glr_write_ppm(file);
    rewind(file);
    for (int32_t line = 0; is_read && line < 3; line++) { /* P6, the size, 255 */
        is_read = fgets(header, sizeof header, file) != NULL;
    }
    is_read = is_read && fread(out_px, 1, size, file) == size;
    fclose(file);
    return is_read;
}

int32_t pixels_apart(const uint8_t *a, const uint8_t *b) {
    int32_t apart = 0;
    for (int32_t i = 0; i < FB_W * FB_H; i++) {
        apart += memcmp(a + (size_t)i * 3, b + (size_t)i * 3, 3) != 0;
    }
    return apart;
}
