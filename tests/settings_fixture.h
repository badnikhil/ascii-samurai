/* settings_fixture: what both settings test files share. Settings are parsed
 * from memory and written into memory; nothing here touches the disk. */
#ifndef SETTINGS_FIXTURE_H
#define SETTINGS_FIXTURE_H
#include <stdio.h>
#include <string.h>

#include "settings.h"

#define CAPTURE_CHARS 16384  /* the whole written file, with room for many more rows */
#define TEST_NAME "test.cfg" /* the file name the captured warnings carry */

typedef struct { /* what a function wrote to a FILE, as a string */
    char text[CAPTURE_CHARS];
    FILE *sink;
} Capture;

/* The FILE to hand to the function under test; NULL if the stream cannot be made. */
static inline FILE *capture_open(Capture *capture) {
    memset(capture->text, 0, sizeof capture->text);
    capture->sink = fmemopen(capture->text, sizeof capture->text - 1, "w");
    return capture->sink;
}

static inline void capture_close(Capture *capture) {
    if (capture->sink) {
        fclose(capture->sink);
        capture->sink = NULL;
    }
}

static inline Settings default_settings(void) {
    Settings s;
    settings_defaults(&s);
    return s;
}

/* The index of the row with this key; the count if there is none, which settings_view rejects. */
static inline int32_t row_of(const char *key) {
    Settings s = default_settings();
    int32_t row = 0;
    while (row < settings_row_count() && strcmp(settings_view(&s, row).key, key) != 0) {
        row++;
    }
    return row;
}

static inline SettingRows every_row(void) {
    SettingRows rows = { 0 };
    for (int32_t row = 0; row < settings_row_count(); row++) {
        rows.has[row] = true;
    }
    return rows;
}

static inline SettingRows only_row(const char *key) {
    SettingRows rows = { 0 };
    rows.has[row_of(key)] = true;
    return rows;
}

/* Parses quietly; returns the number of warnings. */
static inline int32_t apply(Settings *s, const char *text) {
    return settings_parse(s, (SettingsText){ text, strlen(text), TEST_NAME }, NULL);
}

static inline int32_t apply_capturing(Settings *s, SettingsText text, Capture *warnings) {
    int32_t count = settings_parse(s, text, capture_open(warnings));
    capture_close(warnings);
    return count;
}

static inline bool write_settings(const Settings *s, Capture *written) {
    FILE *sink = capture_open(written);
    bool ok = sink && settings_write(s, sink);
    capture_close(written);
    return ok;
}

/* Compared through the written file, so a row added later is compared too. */
static inline bool same_settings(const Settings *a, const Settings *b) {
    Capture file_a, file_b;
    return write_settings(a, &file_a) && write_settings(b, &file_b) &&
           strcmp(file_a.text, file_b.text) == 0;
}
#endif
