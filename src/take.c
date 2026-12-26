#include "take.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "clock.h"

#define TAKE_PATH "assets/takes/%s.take"
#define PATH_CHARS 96
#define LINE_CHARS 160
#define WORDS_MAX 8
#define SEPARATORS " \t\r\n"
#define REMARK "#"
#define BY "by:"

#define LONGEST_S 600
#define PICTURE_LEAST 64
#define LENS_DEG 18.2f /* ORBIT_HALF_VIEW */
#define LENS_LEAST_DEG 5
#define LENS_MOST_DEG 90
#define LARGEST 4096.0f /* of any number of a take */

/* Who walks looks a pace ahead and so rounds a corner. */
#define STEERS_AHEAD_M 0.7f
#define THROUGH_M 0.05f
/* Coming to rest: v^2 = 2 a s, as gently as people slow down before a door. */
#define ARRIVES_MPS2 0.55f
#define ARRIVES_LEAST_MPS 0.45f /* below it no stride would carry her on */
#define FELT_M 2.6f /* so far before it is lit a lamp begins to glow: two seconds of her way */
#define ARRIVED_M 0.10f

typedef struct {
    const char *word[WORDS_MAX];
    int32_t count;
} Words;

typedef struct { /* so many numbers, each from the word after the last, into these places */
    float *to[6];
    int32_t count;
} Numbers;

static bool read_lines(Take *take, FILE *file, const char *path);
static bool is_whole(const Take *take, const char *path);
static bool parse_header(Take *take, const Words *words);
static bool parse_place(Take *take, const Words *words);
static bool parse_way(Take *take, const Words *words);
static bool parse_cue(Take *take, const Words *words);
static bool parse_eye(Take *take, const Words *words);
static bool parse_numbers(const Words *words, int32_t first, Numbers numbers);
static bool parse_number(const char *word, float *out);
static bool parse_whole(const Words *words, int32_t most, int32_t *out);
static void walk(const Take *take, TakeRun *run, const Scene *scene, Input *out_in);
static Vec2 begin_of_way(const Take *take, int32_t way);
static Vec2 point_ahead(const Take *take, int32_t way, float along_m);
static float speed_on(const TakeWay *way, float left_m);
static void give_cues(const Take *take, TakeRun *run, Scene *scene, float at_s);
static void warm_lamp(const TakeRun *run, LampOrders *lamps, const TakeCue *cue, Vec2 her_m);
static bool is_due(const TakeCue *cue, Vec2 her_m, float at_s);
static void turn_her_head(const TakeRun *run, Sim *sim);
static void begin_to_fill(TakeRun *run, const Snow *snow, float in_s);
static void fill_prints(TakeRun *run, Snow *snow);
static OrbitTripod tripod_at(const Take *take, const TakeRun *run, const Sim *sim, float at_s);
static Vec2 her_place(const TakeRun *run, const Sim *sim);

/* ---- the file ---- */

bool take_load(Take *take, const char *name) {
    char path[PATH_CHARS];
    snprintf(path, sizeof path, TAKE_PATH, name);
    FILE *file = fopen(path, "r");
    if (!file) {
        fprintf(stderr, "take: cannot read %s\n", path);
        return false;
    }
    *take = (Take){ .scene = "lane",
                    .picture_w = 1080,
                    .picture_h = 1920,
                    .seed = 7,
                    .day = 200,
                    .hour = 20,
                    .lead_s = 4,
                    .lens_deg = LENS_DEG };
    const bool ok = read_lines(take, file, path) && is_whole(take, path);
    fclose(file);
    return ok;
}

static bool read_lines(Take *take, FILE *file, const char *path) {
    char line[LINE_CHARS];
    for (int32_t number = 1; fgets(line, sizeof line, file); number++) {
        if ((!strchr(line, '\n') && !feof(file)) || !take_parse_line(take, line)) {
            fprintf(stderr, "%s:%d: not understood: %s\n", path, number, line);
            return false;
        }
    }
    return !ferror(file);
}

static bool is_whole(const Take *take, const char *path) {
    const bool ok = take->length_s > 0 && take->eye_count > 0 && scene_find(take->scene);
    if (!ok) {
        fprintf(stderr, "%s: it needs a length, an eye and a scene that there is\n", path);
    }
    return ok;
}

bool take_parse_line(Take *take, const char *line) {
    char text[LINE_CHARS];
    snprintf(text, sizeof text, "%s", line);
    text[strcspn(text, REMARK)] = '\0';
    Words words = { .count = 0 };
    for (char *word = strtok(text, SEPARATORS); word; word = strtok(NULL, SEPARATORS)) {
        if (words.count == WORDS_MAX) {
            return false;
        }
        words.word[words.count++] = word;
    }
    return words.count == 0 || parse_header(take, &words) || parse_way(take, &words) ||
           parse_cue(take, &words) || parse_eye(take, &words);
}

static bool is(const Words *words, const char *order) {
    return !strcmp(words->word[0], order);
}

static bool parse_header(Take *take, const Words *words) {
    if (is(words, "scene")) {
        const bool fits = words->count == 2 && strlen(words->word[1]) < sizeof take->scene;
        if (fits) {
            strcpy(take->scene, words->word[1]);
        }
        return fits;
    }
    if (is(words, "picture")) {
        float w = 0, h = 0;
        const bool ok = parse_numbers(words, 1, (Numbers){ { &w, &h }, 2 }) && w >= PICTURE_LEAST &&
                        h >= PICTURE_LEAST;
        take->picture_w = (int32_t)w;
        take->picture_h = (int32_t)h;
        return ok;
    }
    if (is(words, "seed")) {
        return parse_whole(words, INT32_MAX, &take->seed);
    }
    if (is(words, "time")) {
        float day = 0;
        const bool ok = parse_numbers(words, 1, (Numbers){ { &day, &take->hour }, 2 }) &&
                        day >= 1 && day <= CLOCK_DAYS_PER_YEAR && take->hour >= 0 &&
                        take->hour < 24;
        take->day = ok ? (int32_t)day : 1;
        return ok;
    }
    if (is(words, "place")) {
        return parse_place(take, words);
    }
    if (is(words, "dry")) {
        take->is_dry = true;
        return words->count == 1;
    }
    if (is(words, "snow")) {
        take->has_snow = true;
        return parse_numbers(words, 1, (Numbers){ { &take->snow_mm_h, &take->snow_c }, 2 }) &&
               take->snow_mm_h >= 0 && take->snow_mm_h <= SNOW_MOST_MM_H &&
               take->snow_c >= SNOW_COLDEST_C && take->snow_c <= ATMOSPHERE_SNOW_BELOW_C;
    }
    if (is(words, "rain")) {
        return parse_numbers(words, 1, (Numbers){ { &take->rain_mm_h }, 1 }) &&
               take->rain_mm_h >= 0 && take->rain_mm_h <= 200;
    }
    if (is(words, "wind")) {
        return parse_numbers(words, 1, (Numbers){ { &take->wind_mps.x, &take->wind_mps.y }, 2 }) &&
               vec2_len(take->wind_mps) <= 40;
    }
    if (is(words, "lens")) {
        return parse_numbers(words, 1, (Numbers){ { &take->lens_deg }, 1 }) &&
               take->lens_deg >= LENS_LEAST_DEG && take->lens_deg <= LENS_MOST_DEG;
    }
    if (is(words, "through")) {
        take->shows_through = true;
        return words->count == 1;
    }
    if (is(words, "length") || is(words, "lead")) {
        float *to = is(words, "lead") ? &take->lead_s : &take->length_s;
        return parse_numbers(words, 1, (Numbers){ { to }, 1 }) && *to >= 0 && *to <= LONGEST_S;
    }
    return is(words, "start") &&
           parse_numbers(words, 1, (Numbers){ { &take->start_m.x, &take->start_m.y }, 2 });
}

static bool parse_place(Take *take, const Words *words) {
    for (int32_t i = 0; i < PLACE_COUNT; i++) {
        if (words->count == 4 && !strcmp(words->word[1], PLACE_NAMES[i])) {
            take->place = (PlaceKind)i;
            take->has_place = true;
            return parse_numbers(words, 2, (Numbers){ { &take->off_place_m.x,
                                                        &take->off_place_m.y }, 2 });
        }
    }
    return false;
}

/* `pace` is kept in the way after the last one until that is given */
static bool parse_way(Take *take, const Words *words) {
    const bool stops = is(words, "stop");
    if (take->way_count == TAKE_WAYS_MAX) {
        return false;
    }
    TakeWay *way = &take->ways[take->way_count];
    if (is(words, "pace")) {
        return parse_numbers(words, 1, (Numbers){ { &way->pace_mps }, 1 }) &&
               way->pace_mps >= ARRIVES_LEAST_MPS && way->pace_mps <= HERO_RUN_MPS;
    }
    if (!stops && !is(words, "go")) {
        return false;
    }
    const Numbers numbers = { { &way->to_m.x, &way->to_m.y, &way->stands_s }, stops ? 3 : 2 };
    if (!parse_numbers(words, 1, numbers) || way->stands_s < 0 || (stops && way->stands_s == 0)) {
        return false;
    }
    if (way->pace_mps == 0) {
        way->pace_mps = take->way_count > 0 ? way[-1].pace_mps : HERO_WALK_MPS;
    }
    take->way_count++;
    return true;
}

static bool parse_cue(Take *take, const Words *words) {
    static const struct {
        const char *order;
        int32_t numbers;
    } ORDERS[] = { [TAKE_LIGHT] = { "light", 2 },
                   [TAKE_OUT] = { "out", 2 },
                   [TAKE_LOOK] = { "look", 3 },
                   [TAKE_AHEAD] = { "ahead", 0 },
                   [TAKE_FILL] = { "fill", 1 },
                   [TAKE_GONE] = { "gone", 1 } };
    for (size_t i = 0; i < sizeof ORDERS / sizeof ORDERS[0]; i++) {
        if (!is(words, ORDERS[i].order)) {
            continue;
        }
        if (take->cue_count == TAKE_CUES_MAX || words->count < 2) {
            return false;
        }
        TakeCue *cue = &take->cues[take->cue_count++];
        *cue = (TakeCue){ .what = (TakeDo)i };
        const char *when = words->word[1];
        cue->by_distance = !strncmp(when, BY, strlen(BY));
        return parse_number(when + (cue->by_distance ? strlen(BY) : 0), &cue->when) &&
               !(cue->by_distance && cue->what >= TAKE_AHEAD) &&
               parse_numbers(words, 2,
                             (Numbers){ { &cue->at_m.x, &cue->at_m.y, &cue->at_m.z },
                                        ORDERS[i].numbers });
    }
    return false;
}

static bool parse_eye(Take *take, const Words *words) {
    if (!is(words, "eye") || take->eye_count == TAKE_EYES_MAX) {
        return false;
    }
    TakeEye *eye = &take->eyes[take->eye_count];
    const Numbers places = { { &eye->eye_m.x, &eye->eye_m.y, &eye->eye_m.z, &eye->to_m.x,
                               &eye->to_m.y, &eye->to_m.z },
                             6 };
    if (words->count != 8 || !parse_number(words->word[1], &eye->at_s) ||
        !parse_numbers(words, 2, places) || vec3_len(vec3_sub(eye->to_m, eye->eye_m)) < 0.1f) {
        return false;
    }
    return take->eye_count++ == 0 || eye->at_s > eye[-1].at_s;
}

static bool parse_numbers(const Words *words, int32_t first, Numbers numbers) {
    bool ok = words->count == first + numbers.count;
    for (int32_t i = 0; i < numbers.count && ok; i++) {
        ok = parse_number(words->word[first + i], numbers.to[i]);
    }
    return ok;
}

static bool parse_number(const char *word, float *out) {
    int end = 0;
    return sscanf(word, "%f%n", out, &end) == 1 && word[end] == '\0' && isfinite(*out) &&
           fabsf(*out) <= LARGEST;
}

static bool parse_whole(const Words *words, int32_t most, int32_t *out) {
    int end = 0;
    return words->count == 2 && sscanf(words->word[1], "%d%n", out, &end) == 1 &&
           words->word[1][end] == '\0' && *out >= 0 && *out <= most;
}

/* ---- the shot ---- */

void take_begin(const Take *take, TakeRun *run, Scene *scene) {
    Sim *sim = &scene->sim;
    if (take->has_place && !scene_go_to(scene, take->place, take->off_place_m)) {
        fprintf(stderr, "take: the scene %s has no such place\n", take->scene);
    }
    *run = (TakeRun){ .from_m = { sim->world.ents[scene->marker].pos.x,
                                  sim->world.ents[scene->marker].pos.y } };
    sim_place_hero(sim, vec2_add(run->from_m, take->start_m));
    if (take->way_count > 0) { /* she has been on her way before the picture begins */
        const Vec2 way = vec2_sub(take->ways[0].to_m, take->start_m);
        sim->hero.facing_rad = sim->hero.heading_rad = atan2f(way.y, way.x);
        sim_place_hero(sim, vec2_add(run->from_m, take->start_m));
    }
    wind_set_mean(&sim->wind, take->wind_mps);
    scene_start_at(scene, take->day, (double)take->hour * CLOCK_HOUR_S);
    if (take->has_snow) {
        scene_hold_snow(scene, take->snow_mm_h, take->snow_c);
    } else {
        scene_hold_rain(scene, take->rain_mm_h);
    }
    clock_set_time_scale(&sim->clock, 0);
    scene->orbit.tripod = scene->orbit.tripod_prev = tripod_at(take, run, sim, -take->lead_s);
}

void take_step(const Take *take, TakeRun *run, Scene *scene, float at_s, Input *out_in) {
    give_cues(take, run, scene, at_s);
    turn_her_head(run, &scene->sim);
    fill_prints(run, &scene->sim.snow);
    if (run->goes_s > 0) {
        scene->sim.hero_gone = fminf(scene->sim.hero_gone + SIM_DT_S / run->goes_s, 1);
    }
    scene->orbit.tripod_prev = scene->orbit.tripod;
    scene->orbit.tripod = tripod_at(take, run, &scene->sim, at_s);
    *out_in = input_neutral();
    walk(take, run, scene, out_in);
}

static Vec2 her_place(const TakeRun *run, const Sim *sim) {
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    return vec2_sub((Vec2){ at.x, at.y }, run->from_m);
}

/* ---- her way ---- */

static void walk(const Take *take, TakeRun *run, const Scene *scene, Input *out_in) {
    const Vec2 her = her_place(run, &scene->sim);
    if (run->way == take->way_count) {
        return;
    }
    const TakeWay *way = &take->ways[run->way];
    const Vec2 from = begin_of_way(take, run->way), whole = vec2_sub(way->to_m, from);
    const float along_m = vec2_dot(vec2_sub(her, from), vec2_norm(whole));
    const float left_m = vec2_len(whole) - along_m;
    if (way->stands_s > 0 && (run->stood_s > 0 || left_m < ARRIVED_M)) {
        run->stood_s += SIM_DT_S;
        run->way += run->stood_s >= way->stands_s;
        run->stood_s = run->stood_s >= way->stands_s ? 0 : run->stood_s;
        return;
    }
    if (left_m < THROUGH_M) {
        run->way++;
        walk(take, run, scene, out_in);
        return;
    }
    const Vec2 to = vec2_sub(point_ahead(take, run->way, along_m + STEERS_AHEAD_M), her);
    const float share = speed_on(way, left_m) / scene->sim.hero.pace.walk_mps;
    const Vec2 move = vec2_scale(vec2_norm(to), fminf(share, 1));
    out_in->held[ACT_RUN] = share > 1;
    out_in->move = scene_is_world_view(scene) ? orbit_from_ground(&scene->orbit, move) : move;
}

static Vec2 begin_of_way(const Take *take, int32_t way) {
    return way > 0 ? take->ways[way - 1].to_m : take->start_m;
}

/* so far along the way, and on along the next ones unless she stands before them */
static Vec2 point_ahead(const Take *take, int32_t way, float along_m) {
    for (;; way++) {
        const Vec2 from = begin_of_way(take, way), to = take->ways[way].to_m;
        const float long_m = vec2_len(vec2_sub(to, from));
        const bool is_last = way + 1 == take->way_count || take->ways[way].stands_s > 0;
        if (along_m < long_m || is_last) {
            /* past its end the line goes on: she keeps her course on the last centimetres */
            return vec2_add(from, vec2_scale(vec2_norm(vec2_sub(to, from)), along_m));
        }
        along_m -= long_m;
    }
}

static float speed_on(const TakeWay *way, float left_m) {
    if (way->stands_s == 0) {
        return way->pace_mps;
    }
    const float slows_mps = sqrtf(2 * ARRIVES_MPS2 * left_m);
    return fminf(way->pace_mps, fmaxf(slows_mps, ARRIVES_LEAST_MPS));
}

/* ---- cues ---- */

static void give_cues(const Take *take, TakeRun *run, Scene *scene, float at_s) {
    LampOrders *lamps = &scene->sim.lamp_orders;
    const Vec2 her = her_place(run, &scene->sim);
    const double now_s = sim_time_s(&scene->sim);
    for (int32_t i = 0; i < take->cue_count; i++) {
        const TakeCue *cue = &take->cues[i];
        if (cue->what == TAKE_LIGHT && cue->by_distance) {
            warm_lamp(run, lamps, cue, her);
        }
        if (run->done[i] || !is_due(cue, her, at_s)) {
            continue;
        }
        run->done[i] = true;
        const Vec2 at = vec2_add(run->from_m, (Vec2){ cue->at_m.x, cue->at_m.y });
        switch (cue->what) {
        case TAKE_LIGHT: (void)lamp_orders_light(lamps, at, now_s); break;
        case TAKE_OUT: (void)lamp_orders_put_out(lamps, at, now_s); break;
        case TAKE_LOOK:
            run->looks = true;
            run->looks_at_m = (Vec3){
                at.x, at.y, cue->at_m.z + terrain_height(&scene->sim.terrain, at.x, at.y)
            };
            break;
        case TAKE_AHEAD: run->looks = false; break;
        case TAKE_GONE: run->goes_s = fmaxf(cue->at_m.x, SIM_DT_S); break;
        case TAKE_FILL: begin_to_fill(run, &scene->sim.snow, cue->at_m.x); break;
        }
    }
}

/* It feels her come from some steps away, and grows cold behind her. */
static void warm_lamp(const TakeRun *run, LampOrders *lamps, const TakeCue *cue, Vec2 her_m) {
    const Vec2 place = { cue->at_m.x, cue->at_m.y };
    const float left_m = vec2_len(vec2_sub(place, her_m)) - cue->when;
    lamp_orders_warm(lamps, vec2_add(run->from_m, place), 1 - left_m / FELT_M);
}

static bool is_due(const TakeCue *cue, Vec2 her_m, float at_s) {
    const Vec2 place = { cue->at_m.x, cue->at_m.y };
    return cue->by_distance ? vec2_len(vec2_sub(place, her_m)) <= cue->when : at_s >= cue->when;
}

static void turn_her_head(const TakeRun *run, Sim *sim) {
    HeroGaze *gaze = &sim->gait.gaze;
    *gaze = (HeroGaze){ .is_led = true };
    if (run->looks) {
        const Vec3 way = vec3_sub(run->looks_at_m, sim->gait.body.joint[JOINT_HEAD]);
        gaze->left_rad = remainderf(atan2f(way.y, way.x) - sim->gait.heading_rad, TAU_F);
        gaze->up_rad = atan2f(way.z, vec2_len((Vec2){ way.x, way.y }));
    }
}

/* The clock of a take stands, and with it the snowfall: here the hour it would need is played in
 * seconds. The deepest print is level at the end of them. */
static void begin_to_fill(TakeRun *run, const Snow *snow, float in_s) {
    const uint32_t kept = snow->trodden < SNOW_PRINTS ? snow->trodden : SNOW_PRINTS;
    float deepest_m = 0;
    for (uint32_t i = 0; i < kept; i++) {
        deepest_m = fmaxf(deepest_m, snow_print_deep_m(snow, &snow->prints[i]));
    }
    run->fills_s = fmaxf(in_s, SIM_DT_S);
    run->fills_m = deepest_m / run->fills_s;
}

static void fill_prints(TakeRun *run, Snow *snow) {
    if (run->fills_s > 0) {
        snow->filled_m += (double)(run->fills_m * SIM_DT_S);
        run->fills_s -= SIM_DT_S;
    }
}

/* ---- the camera ---- */

static OrbitTripod tripod_at(const Take *take, const TakeRun *run, const Sim *sim, float at_s) {
    int32_t next = 0;
    while (next < take->eye_count && take->eyes[next].at_s <= at_s) {
        next++;
    }
    const TakeEye *to = &take->eyes[next < take->eye_count ? next : take->eye_count - 1];
    const TakeEye *from = &take->eyes[next > 0 ? next - 1 : 0];
    const float share = to == from ? 0 : smoothf(from->at_s, to->at_s, at_s);
    const float ground_m = terrain_height(&sim->terrain, run->from_m.x, run->from_m.y);
    const Vec3 origin = { run->from_m.x, run->from_m.y, ground_m };
    return (OrbitTripod){ .stands = true,
                          .half_view = tanf(take->lens_deg * PI_F / 360),
                          .eye = vec3_add(origin, vec3_lerp(from->eye_m, to->eye_m, share)),
                          .to = vec3_add(origin, vec3_lerp(from->to_m, to->to_m, share)) };
}
