/* replace_file: writes a file beside the old one and puts it in its place only when all of it is
 * on disk, so a full disk or a crash never costs the player the file he had. */
#ifndef REPLACE_FILE_H
#define REPLACE_FILE_H
#include <stdbool.h>
#include <stdio.h>

#include "must_check.h"

#define REPLACE_PATH_CHARS 512
#define REPLACE_TEMP_SUFFIX ".tmp"

typedef struct {
    FILE *out; /* write here between begin and end */
    const char *path;
    char temp_path[REPLACE_PATH_CHARS];
} ReplaceFile;

/* Both return NULL when all is well, or the reason in words; the file at `path` is then as it was
 * and nothing else is left behind. After a failed begin there is no end. `path` is borrowed until
 * the end. A link at `path` is replaced by a file. */
MUST_CHECK const char *replace_file_begin(ReplaceFile *file, const char *path);
/* `written`: whether the caller's writes went well; false gives up on the new file */
MUST_CHECK const char *replace_file_end(ReplaceFile *file, bool written);
#endif
