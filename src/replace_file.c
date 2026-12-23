#include "replace_file.h"

#include <errno.h>
#include <string.h>

const char *replace_file_begin(ReplaceFile *file, const char *path) {
    file->path = path;
    int chars = snprintf(file->temp_path, sizeof file->temp_path, "%s" REPLACE_TEMP_SUFFIX, path);
    if (chars < 0 || (size_t)chars >= sizeof file->temp_path) {
        return "the path is too long";
    }
    file->out = fopen(file->temp_path, "w");
    return file->out ? NULL : strerror(errno);
}

/* ponytail: no fsync before the rename; add one if a power cut ever leaves an empty file. */
const char *replace_file_end(ReplaceFile *file, bool written) {
    written = fflush(file->out) == 0 && !ferror(file->out) && written;
    const char *reason = written ? NULL : strerror(errno);
    if (fclose(file->out) != 0 && !reason) {
        reason = strerror(errno);
    }
    if (!reason && rename(file->temp_path, file->path) != 0) {
        reason = strerror(errno);
    }
    if (reason) {
        remove(file->temp_path);
    }
    return reason;
}
