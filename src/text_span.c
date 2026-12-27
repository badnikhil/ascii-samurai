#include "text_span.h"

#include <string.h>

static bool is_space(char ch);
static bool is_printable(char ch);

/* The line without its '\n'; a "\r\n" ending loses its '\r' when the line is trimmed. */
TextSpan text_span_take_line(TextSpan *rest) {
    const char *newline = memchr(rest->at, '\n', rest->len);
    size_t line_len = newline ? (size_t)(newline - rest->at) : rest->len;
    size_t taken = newline ? line_len + 1 : line_len;
    TextSpan line = { rest->at, line_len };
    *rest = (TextSpan){ rest->at + taken, rest->len - taken };
    return line;
}

TextSpan text_span_trimmed(TextSpan span) {
    while (span.len > 0 && is_space(span.at[0])) {
        span.at++;
        span.len--;
    }
    while (span.len > 0 && is_space(span.at[span.len - 1])) {
        span.len--;
    }
    return span;
}

/* Bounded and printable, so a warning stays one readable line whatever the file holds. */
const char *text_span_quote(TextSpan span, char *out) {
    size_t shown = span.len < QUOTE_SHOWN_CHARS ? span.len : QUOTE_SHOWN_CHARS;
    for (size_t i = 0; i < shown; i++) {
        out[i] = is_printable(span.at[i]) ? span.at[i] : '?';
    }
    strcpy(out + shown, span.len > shown ? QUOTE_CUT_MARK : "");
    return out;
}

/* False when the text does not fit or holds a byte that is not printable: never cut. */
bool text_span_copy(TextSpan span, char *out, size_t size) {
    if (span.len >= size) {
        return false;
    }
    for (size_t i = 0; i < span.len; i++) {
        if (!is_printable(span.at[i])) {
            return false;
        }
    }
    memcpy(out, span.at, span.len);
    out[span.len] = 0;
    return true;
}

static bool is_space(char ch) {
    return ch == ' ' || (ch >= '\t' && ch <= '\r'); /* tab, LF, VT, FF, CR */
}

static bool is_printable(char ch) {
    return ch >= ' ' && ch <= '~';
}
