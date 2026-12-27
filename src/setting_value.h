/* setting_value: one value of the settings table between its field and its text: what a row allows,
 * reading, writing and stepping it. Which rows there are is settings.c's. */
#ifndef SETTING_VALUE_H
#define SETTING_VALUE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "settings.h"

#define SETTING_ALLOWED_CHARS 96 /* "a whole number from A to B", "one of a|b|c" */

/* A kind fixes the C type of the row's field. */
typedef enum {
    SETTING_BOOL,  /* bool */
    SETTING_INT,   /* int32_t, or uint32_t for a range that starts at 0 or above */
    SETTING_FLOAT, /* float */
    SETTING_ENUM   /* an int-sized enum that counts from 0 */
} SettingKind;

/* A row gives the first four fields in order and names the rest: every row its
 * label, a kind its own limits. */
typedef struct {
    const char *key;
    SettingKind kind;
    size_t offset;          /* of the field inside Settings */
    const char *fallback;   /* the default, written as it would be in the file */
    const char *label;      /* its name in the menu and in the saved file's comment */
    double min, max;        /* INT, FLOAT: inclusive; INT stays inside int32_t */
    int32_t step;           /* INT: the value is a multiple of it; 0 = any */
    const char *words;      /* ENUM: "first|second", the value is the word's position */
    const char *menu_words; /* ENUM: the same in the menu's words; left out = `words` */
    SettingMenu menu;       /* left out = SETTING_FILE_ONLY */
    double menu_step;       /* INT, FLOAT: what one press left or right moves the value by */
} SettingRow;

/* `field` is the row's field inside a Settings. False: the row does not allow it, nothing is
 * stored. */
MUST_CHECK bool setting_value_parse(const SettingRow *row, const char *text, void *field);

/* `out` holds SETTING_VALUE_CHARS. */
void setting_value_format(const SettingRow *row, const void *field, char *out);
/* the word at the field's position in "first|second|third" */
void setting_value_format_words(const char *words, const void *field, char *out);
/* the row's value one press to the left (direction < 0) or right, as text for the parser to check
 */
void setting_value_step(const SettingRow *row, const void *field, int32_t direction, char *out);

/* what the row allows, for a warning; `out` holds SETTING_ALLOWED_CHARS */
void setting_value_describe(const SettingRow *row, char *out);
#endif
