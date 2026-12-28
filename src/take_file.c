/* The file of a take, read line by line (take.h has the words). */
#include <stdio.h>
#include <string.h>

#include "look_tricks.h"
#include "take.h"

#define TAKE_PATH "assets/takes/%s.take"
#define PATH_CHARS 96
#define LINE_CHARS 400 /* `without` with every layer in it */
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
#define ARRIVES_LEAST_MPS 0.45f /* below it no stride would carry her on */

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
static bool parse_key(Take *take, const Words *words);
static bool parse_without(Take *take, const Words *words);
static bool parse_eye(Take *take, const Words *words);
static bool parse_focus(Take *take, const Words *words);
static bool parse_zoom(Take *take, const Words *words);
static bool parse_setting(const Words *words, TakeSetting *settings, int32_t *count, Vec2 range);
static bool parse_numbers(const Words *words, int32_t first, Numbers numbers);
static bool parse_number(const char *word, float *out);
static bool parse_whole(const Words *words, int32_t most, int32_t *out);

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
           parse_cue(take, &words) || parse_key(take, &words) || parse_without(take, &words) ||
           parse_eye(take, &words) || parse_focus(take, &words) || parse_zoom(take, &words);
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
    if (is(words, "sharp")) {
        take->is_sharp = true;
        return true;
    }
    if (is(words, "beside")) {
        take->goes_beside = true;
        return words->count == 1;
    }
    if (is(words, "clear")) {
        take->is_clear = true;
        return true;
    }
    if (is(words, "dry")) {
        take->is_dry = true;
        return words->count == 1;
    }
    if (is(words, "bareheaded")) {
        take->is_bareheaded = true;
        return words->count == 1;
    }
    if (is(words, "weather")) {
        take->has_own_weather = true;
        return words->count == 1;
    }
    if (is(words, "snow")) {
        take->has_snow = true;
        return parse_numbers(words, 1, (Numbers){ { &take->snow_mm_h, &take->snow_c }, 2 }) &&
               take->snow_mm_h >= 0 && take->snow_mm_h <= SNOW_MOST_MM_H &&
               take->snow_c >= SNOW_COLDEST_C && take->snow_c <= ATMOSPHERE_SNOW_BELOW_C;
    }
    if (is(words, "mist")) {
        take->has_mist = true;
        return parse_numbers(words, 1, (Numbers){ { &take->over_dew_c }, 1 }) &&
               take->over_dew_c >= 0;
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
                   [TAKE_BURN] = { "burn", 2 },
                   [TAKE_AHEAD] = { "ahead", 0 },
                   [TAKE_STRIKE] = { "strike", 2 },
                   [TAKE_GLOW] = { "glow", 2 },
                   [TAKE_FILL] = { "fill", 1 },
                   [TAKE_GONE] = { "gone", 1 },
                   [TAKE_HOUR] = { "hour", 1 },
                   [TAKE_GUST] = { "gust", 1 },
                   [TAKE_PETAL] = { "petal", 1 },
                   [TAKE_POUR] = { "pour", 1 },
                   [TAKE_SHELL] = { "shell", 3 } };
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

static bool parse_key(Take *take, const Words *words) {
    if (!is(words, "key") || words->count != 6 || take->cue_count == TAKE_CUES_MAX) {
        return false;
    }
    TakeCue *cue = &take->cues[take->cue_count++];
    *cue = (TakeCue){ .what = TAKE_KEY, .key = input_action_from_name(words->word[2]) };
    return cue->key != ACT_COUNT && parse_number(words->word[1], &cue->when) &&
           parse_numbers(words, 3, (Numbers){ { &cue->held_s, &cue->at_m.x, &cue->at_m.y }, 3 }) &&
           cue->held_s > 0;
}

static bool parse_without(Take *take, const Words *words) {
    if (!is(words, "without") || words->count != 3 || take->cue_count == TAKE_CUES_MAX) {
        return false;
    }
    TakeCue *cue = &take->cues[take->cue_count++];
    *cue = (TakeCue){ .what = TAKE_WITHOUT };
    return parse_number(words->word[1], &cue->when) &&
           (!strcmp(words->word[2], "none") || look_tricks_parse(words->word[2], &cue->tricks_off));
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

static bool parse_focus(Take *take, const Words *words) {
    return is(words, "focus") &&
           parse_setting(words, take->focus_m, &take->focus_count, (Vec2){ ORBIT_NEAR_M, INFINITY });
}

static bool parse_zoom(Take *take, const Words *words) {
    return is(words, "zoom") && parse_setting(words, take->zoom_deg, &take->zoom_count,
                                              (Vec2){ LENS_LEAST_DEG, LENS_MOST_DEG });
}

/* one more of them, later than the last; range: the least and the most it may be */
static bool parse_setting(const Words *words, TakeSetting *settings, int32_t *count, Vec2 range) {
    if (*count == TAKE_SETTINGS_MAX) {
        return false;
    }
    TakeSetting *setting = &settings[*count];
    if (!parse_numbers(words, 1, (Numbers){ { &setting->at_s, &setting->is }, 2 }) ||
        setting->is < range.x || setting->is > range.y) {
        return false;
    }
    return (*count)++ == 0 || setting->at_s > setting[-1].at_s;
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
