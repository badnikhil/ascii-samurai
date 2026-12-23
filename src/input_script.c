#include "input_script.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "replace_file.h"

#define COMMENT_CHAR '#'
#define PRESSED_MARK '+'
#define RELEASED_MARK '-'
#define TOKEN_SEPARATORS " \t\r\n"
/* five numbers of up to 16 characters and every action named twice, with room to spare */
#define LINE_MAX_CHARS 4096
#define STEP_NUMBERS 5
#define LOOK_WORD "look=" /* the mouse: right, down, clicks nearer; left out when it was still */
#define UNIT_TOLERANCE 1e-4f
#define SHOWN_LINE_CHARS 60

static const char HEADER[] = "ascii-samurai input script 1";
static const char LEGEND[] = "# per step: move east, move north, aim east, aim north, throw "
                             "charge s; then actions: held, +pressed, -released";

static bool parse_numbers(char **cursor, float *out, int32_t count);
static bool parse_actions(char *names, Input *out);
static bool parse_look(const char *text, Input *out);
static bool step_is_sane(const Input *in);
static void write_step(FILE *file, const Input *in);
static bool read_header(FILE *file, const char *path);
static bool read_steps(InputScript *script, FILE *file, const char *path);
static bool read_line(char *line, FILE *file);

bool input_script_init(InputScript *script, uint32_t capacity_steps) {
    *script = (InputScript){ .capacity = capacity_steps };
    script->steps = malloc((size_t)capacity_steps * sizeof *script->steps);
    if (!script->steps) {
        fprintf(stderr, "input script: cannot allocate %u steps\n", capacity_steps);
        return false;
    }
    return true;
}

void input_script_shutdown(InputScript *script) {
    free(script->steps);
    *script = (InputScript){ 0 };
}

void input_script_append(InputScript *script, const Input *in) {
    if (script->count == script->capacity) {
        script->dropped++;
        return;
    }
    script->steps[script->count++] = *in;
}

Input input_script_at(const InputScript *script, uint32_t step) {
    return step < script->count ? script->steps[step] : input_neutral();
}

bool input_script_parse_line(const char *line, Input *out) {
    char buf[LINE_MAX_CHARS];
    if (strlen(line) >= sizeof buf) {
        return false;
    }
    strcpy(buf, line);
    char *cursor = buf;
    float numbers[STEP_NUMBERS];
    *out = input_neutral();
    if (!parse_numbers(&cursor, numbers, STEP_NUMBERS) || !parse_actions(cursor, out)) {
        return false;
    }
    out->move = (Vec2){ numbers[0], numbers[1] };
    out->aim = (Vec2){ numbers[2], numbers[3] };
    out->throw_charge_s = numbers[4];
    return step_is_sane(out);
}

bool input_script_save(const InputScript *script, const char *path) {
    ReplaceFile file;
    const char *error = replace_file_begin(&file, path);
    if (!error) {
        fprintf(file.out, "%s\n%s\n", HEADER, LEGEND);
        for (uint32_t step = 0; step < script->count; step++) {
            write_step(file.out, &script->steps[step]);
        }
        error = replace_file_end(&file, true);
    }
    if (error) {
        fprintf(stderr, "input script: cannot write %s (%s)\n", path, error);
    }
    return !error;
}

bool input_script_touch(const char *path) {
    ReplaceFile trial; /* the save needs a second file beside the path */
    const char *error = replace_file_begin(&trial, path);
    if (error) {
        fprintf(stderr, "input script: cannot write %s (%s)\n", path, error);
        return false;
    }
    fclose(trial.out);
    remove(trial.temp_path);
    FILE *file = fopen(path, "a");
    if (!file) {
        fprintf(stderr, "input script: cannot write %s (%s)\n", path, strerror(errno));
        return false;
    }
    fclose(file);
    return true;
}

bool input_script_load(InputScript *script, const char *path) {
    script->count = 0;
    script->dropped = 0;
    FILE *file = fopen(path, "r");
    if (!file) {
        fprintf(stderr, "input script: cannot open %s\n", path);
        return false;
    }
    bool ok = read_header(file, path) && read_steps(script, file, path);
    fclose(file);
    if (!ok) {
        script->count = 0;
    }
    return ok;
}

static bool parse_numbers(char **cursor, float *out, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        char *end;
        out[i] = strtof(*cursor, &end);
        bool ends_cleanly = !*end || strchr(TOKEN_SEPARATORS, *end);
        if (end == *cursor || !ends_cleanly || !isfinite(out[i])) {
            return false;
        }
        *cursor = end;
    }
    return true;
}

static bool parse_actions(char *names, Input *out) {
    char *rest;
    for (char *name = strtok_r(names, TOKEN_SEPARATORS, &rest); name;
         name = strtok_r(NULL, TOKEN_SEPARATORS, &rest)) {
        if (strncmp(name, LOOK_WORD, strlen(LOOK_WORD)) == 0) {
            if (!parse_look(name + strlen(LOOK_WORD), out)) {
                return false;
            }
            continue;
        }
        bool *flags = out->held;
        if (*name == PRESSED_MARK || *name == RELEASED_MARK) {
            flags = *name == PRESSED_MARK ? out->pressed : out->released;
            name++;
        }
        Action action = input_action_from_name(name);
        if (action == ACT_COUNT) {
            return false;
        }
        flags[action] = true;
    }
    return true;
}

static bool parse_look(const char *text, Input *out) {
    int32_t used = 0;
    return sscanf(text, "%f,%f,%f%n", &out->look.x, &out->look.y, &out->look_nearer, &used) == 3 &&
           !text[used] && isfinite(out->look.x) && isfinite(out->look.y) &&
           isfinite(out->look_nearer);
}

/* the file is outside our control: never hand the simulation a move it could not get from
 * a keyboard or a stick */
static bool step_is_sane(const Input *in) {
    float move_length = hypotf(in->move.x, in->move.y), aim_length = hypotf(in->aim.x, in->aim.y);
    return move_length <= 1.0f + UNIT_TOLERANCE && fabsf(aim_length - 1.0f) <= UNIT_TOLERANCE &&
           in->throw_charge_s >= 0.0f;
}

/* %.9g prints a float so that strtof reads back the same bits */
static void write_step(FILE *file, const Input *in) {
    fprintf(file, "%.9g %.9g %.9g %.9g %.9g", (double)in->move.x, (double)in->move.y,
            (double)in->aim.x, (double)in->aim.y, (double)in->throw_charge_s);
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        const char *name = input_action_name((Action)action);
        if (in->held[action]) {
            fprintf(file, " %s", name);
        }
        if (in->pressed[action]) {
            fprintf(file, " %c%s", PRESSED_MARK, name);
        }
        if (in->released[action]) {
            fprintf(file, " %c%s", RELEASED_MARK, name);
        }
    }
    if (in->look.x != 0 || in->look.y != 0 || in->look_nearer != 0) {
        fprintf(file, " " LOOK_WORD "%.9g,%.9g,%.9g", (double)in->look.x, (double)in->look.y,
                (double)in->look_nearer);
    }
    fputc('\n', file);
}

static bool read_header(FILE *file, const char *path) {
    char line[LINE_MAX_CHARS];
    if (!fgets(line, sizeof line, file) || !read_line(line, file) || strcmp(line, HEADER) != 0) {
        fprintf(stderr, "%s:1: not an input script (the first line must be \"%s\")\n", path,
                HEADER);
        return false;
    }
    return true;
}

static bool read_steps(InputScript *script, FILE *file, const char *path) {
    char line[LINE_MAX_CHARS];
    for (int32_t line_no = 2; fgets(line, sizeof line, file); line_no++) {
        bool whole = read_line(line, file);
        if (whole && (line[0] == COMMENT_CHAR || !line[strspn(line, TOKEN_SEPARATORS)])) {
            continue;
        }
        if (script->count == script->capacity) {
            fprintf(stderr, "%s:%d: more than %u steps\n", path, line_no, script->capacity);
            return false;
        }
        if (!whole || !input_script_parse_line(line, &script->steps[script->count])) {
            fprintf(stderr, "%s:%d: bad step: %.*s\n", path, line_no, SHOWN_LINE_CHARS, line);
            return false;
        }
        script->count++;
    }
    if (ferror(file)) {
        fprintf(stderr, "%s: read error\n", path);
        return false;
    }
    if (script->count == 0) { /* what a recording cut short at start-up leaves behind */
        fprintf(stderr, "%s: no steps in it\n", path);
        return false;
    }
    return true;
}

/* Strips the line ending. False when fgets cut the line because it is longer than the
 * buffer: the cut-off rest must not be read as the next step. */
static bool read_line(char *line, FILE *file) {
    size_t text_chars = strcspn(line, "\r\n");
    bool whole = line[text_chars] || feof(file);
    line[text_chars] = 0;
    return whole;
}
