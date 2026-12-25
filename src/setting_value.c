#include "setting_value.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define WORD_SEPARATOR "|"
#define FLOAT_ROUND_TRIP_DIGITS 9 /* always enough to read a float back exactly */

static const char TRUE_WORDS[] = "1|true|yes|on";
static const char FALSE_WORDS[] = "0|false|no|off";

static bool parse_bool(const char *text, void *field);
static bool parse_int(const SettingRow *row, const char *text, void *field);
static bool parse_float(const SettingRow *row, const char *text, void *field);
static bool parse_enum(const char *words, const char *text, void *field);
static int32_t word_position(const char *words, const char *text);
static void format_int(const void *field, char *out);
static void format_float(const void *field, char *out);
static const char *word_at(const char *words, int32_t position);
static double stepped_number(const SettingRow *row, double value, int32_t direction);
static int32_t word_count(const char *words);

/* The four functions with a switch are the only places that know every kind; no default case, so
 * -Wswitch names a kind that one of them misses. */
bool setting_value_parse(const SettingRow *row, const char *text, void *field) {
    switch (row->kind) {
    case SETTING_BOOL: return parse_bool(text, field);
    case SETTING_INT: return parse_int(row, text, field);
    case SETTING_FLOAT: return parse_float(row, text, field);
    case SETTING_ENUM: return parse_enum(row->words, text, field);
    }
    return false;
}

void setting_value_format(const SettingRow *row, const void *field, char *out) {
    switch (row->kind) {
    case SETTING_BOOL: strcpy(out, *(const unsigned char *)field ? "1" : "0"); break;
    case SETTING_INT: format_int(field, out); break;
    case SETTING_FLOAT: format_float(field, out); break;
    case SETTING_ENUM: setting_value_format_words(row->words, field, out); break;
    }
}

void setting_value_describe(const SettingRow *row, char *out) {
    switch (row->kind) {
    case SETTING_BOOL:
        snprintf(out, SETTING_ALLOWED_CHARS, "1 or 0 (also true/false, yes/no, on/off)");
        break;
    case SETTING_INT:
        if (row->step > 1) {
            snprintf(out, SETTING_ALLOWED_CHARS, "a multiple of %d from %.0f to %.0f", row->step,
                     row->min, row->max);
        } else {
            snprintf(out, SETTING_ALLOWED_CHARS, "a whole number from %.0f to %.0f", row->min,
                     row->max);
        }
        break;
    case SETTING_FLOAT:
        snprintf(out, SETTING_ALLOWED_CHARS, "a number from %g to %g", row->min, row->max);
        break;
    case SETTING_ENUM: snprintf(out, SETTING_ALLOWED_CHARS, "one of %s", row->words); break;
    }
}

/* The row's value one press to the left or right, as text for the parser to check. */
void setting_value_step(const SettingRow *row, const void *field, int32_t direction, char *out) {
    int32_t whole;
    float number;
    switch (row->kind) {
    case SETTING_BOOL: strcpy(out, *(const unsigned char *)field ? "0" : "1"); break;
    case SETTING_INT:
        memcpy(&whole, field, sizeof whole);
        snprintf(out, SETTING_VALUE_CHARS, "%.0f", stepped_number(row, whole, direction));
        break;
    case SETTING_FLOAT:
        memcpy(&number, field, sizeof number);
        number = (float)stepped_number(row, (double)number, direction);
        format_float(&number, out);
        break;
    case SETTING_ENUM:
        memcpy(&whole, field, sizeof whole);
        whole =
            (whole + (direction < 0 ? -1 : 1) + word_count(row->words)) % word_count(row->words);
        setting_value_format_words(row->words, &whole, out);
        break;
    }
}

static bool parse_bool(const char *text, void *field) {
    bool on = word_position(TRUE_WORDS, text) >= 0;
    if (!on && word_position(FALSE_WORDS, text) < 0) {
        return false;
    }
    memcpy(field, &on, sizeof on);
    return true;
}

/* strtoll saturates on overflow, and a saturated value is outside every row's range. */
static bool parse_int(const SettingRow *row, const char *text, void *field) {
    char *end;
    long long value = strtoll(text, &end, 10);
    bool is_whole_number = end != text && *end == 0;
    bool in_range = (double)value >= row->min && (double)value <= row->max;
    bool on_step = row->step <= 1 || value % row->step == 0;
    if (!is_whole_number || !in_range || !on_step) {
        return false;
    }
    int32_t stored = (int32_t)value;
    memcpy(field, &stored, sizeof stored);
    return true;
}

static bool parse_float(const SettingRow *row, const char *text, void *field) {
    char *end;
    double value = strtod(text, &end);
    bool is_hex = strpbrk(text, "xX") != NULL; /* strtod takes it; the whole numbers do not */
    bool is_number = end != text && *end == 0 && isfinite(value) && !is_hex;
    if (!is_number || value < row->min || value > row->max) {
        return false;
    }
    float stored = (float)value;
    memcpy(field, &stored, sizeof stored);
    return true;
}

static bool parse_enum(const char *words, const char *text, void *field) {
    int32_t position = word_position(words, text);
    if (position < 0) {
        return false;
    }
    memcpy(field, &position, sizeof position);
    return true;
}

/* Where `text` stands in "first|second|third" (letter case ignored), or -1. */
static int32_t word_position(const char *words, const char *text) {
    size_t text_len = strlen(text);
    int32_t position = 0;
    for (const char *word = words;; position++) {
        size_t word_len = strcspn(word, WORD_SEPARATOR);
        if (word_len == text_len && strncasecmp(word, text, word_len) == 0) {
            return position;
        }
        if (!word[word_len]) {
            return -1;
        }
        word += word_len + 1;
    }
}

static void format_int(const void *field, char *out) {
    int32_t stored;
    memcpy(&stored, field, sizeof stored);
    snprintf(out, SETTING_VALUE_CHARS, "%d", stored);
}

/* The shortest text that reads back as the same float: 0.1, not 0.100000001. */
static void format_float(const void *field, char *out) {
    float value;
    memcpy(&value, field, sizeof value);
    snprintf(out, SETTING_VALUE_CHARS, "%.*g", FLT_DIG, (double)value);
    if (strtof(out, NULL) != value) {
        snprintf(out, SETTING_VALUE_CHARS, "%.*g", FLOAT_ROUND_TRIP_DIGITS, (double)value);
    }
}

/* A position past the last word is written as its number, which the parser rejects. */
void setting_value_format_words(const char *words, const void *field, char *out) {
    int32_t position;
    memcpy(&position, field, sizeof position);
    const char *word = position >= 0 ? word_at(words, position) : NULL;
    if (word) {
        snprintf(out, SETTING_VALUE_CHARS, "%.*s", (int)strcspn(word, WORD_SEPARATOR), word);
    } else {
        snprintf(out, SETTING_VALUE_CHARS, "%d", position);
    }
}

/* The word at `position` of "first|second|third", or NULL past the last one. */
static const char *word_at(const char *words, int32_t position) {
    const char *word = words;
    for (int32_t i = 0; i < position; i++) {
        word += strcspn(word, WORD_SEPARATOR);
        if (!*word) {
            return NULL;
        }
        word++;
    }
    return word;
}

/* The next multiple of the row's menu step on that side of `value`, kept inside the range. From
 * outside it (Z zooms past both ends) a press never moves the other way. */
static double stepped_number(const SettingRow *row, double value, int32_t direction) {
    double step = row->menu_step;
    if (step <= 0) {
        return value;
    }
    double next =
        direction < 0 ? ceil(value / step) * step - step : floor(value / step) * step + step;
    double kept = fmin(fmax(next, row->min), row->max);
    return (kept > value) == (direction > 0) ? kept : value;
}

static int32_t word_count(const char *words) {
    int32_t count = 1;
    for (const char *ch = words; *ch; ch++) {
        count += *ch == WORD_SEPARATOR[0];
    }
    return count;
}
