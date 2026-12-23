/* input_script: a run's input as a text file, one line per simulation step, so a
 * played session or a test scene can be run again exactly. Steps are kept in
 * memory while the game runs; the file is read before and written after. */
#ifndef INPUT_SCRIPT_H
#define INPUT_SCRIPT_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "input.h"

struct InputScript { /* the typedef is in input.h */
    Input *steps;
    uint32_t count, capacity;
    uint32_t dropped; /* appends refused because the script was full */
};

MUST_CHECK bool input_script_init(InputScript *script, uint32_t capacity_steps);
void input_script_shutdown(InputScript *script);
void input_script_append(InputScript *script, const Input *in);  /* when full: drops, counts */
Input input_script_at(const InputScript *script, uint32_t step); /* past the end: neutral */

/* One step line: "<move east> <move north> <aim east> <aim north> <throw charge s>", then
 * the actions by name: bare = held, +name = pressed, -name = released. False when the line
 * is not that, or holds a move longer than 1, an aim that is not unit, a negative charge. */
MUST_CHECK bool input_script_parse_line(const char *line, Input *out);
/* On failure says why on stderr and leaves an older recording at `path` as it was. */
MUST_CHECK bool input_script_save(const InputScript *script, const char *path);
/* Before a recording starts: creates `path` if it is not there and leaves an existing file
 * as it is. False, with the reason on stderr, when the file could not be written later. */
MUST_CHECK bool input_script_touch(const char *path);
/* replaces the steps; on failure (a file without steps is one) says why on stderr and
 * leaves the script empty */
MUST_CHECK bool input_script_load(InputScript *script, const char *path);
#endif
