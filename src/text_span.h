/* text_span: a piece of a larger text, as a parser walks over it: any bytes, no NUL at its end. */
#ifndef TEXT_SPAN_H
#define TEXT_SPAN_H
#include <stdbool.h>
#include <stddef.h>

#include "must_check.h"

#define QUOTE_SHOWN_CHARS 40 /* of the offending text, in a warning */
#define QUOTE_CUT_MARK "..."
#define TEXT_QUOTE_CHARS (QUOTE_SHOWN_CHARS + sizeof QUOTE_CUT_MARK)

typedef struct {
    const char *at;
    size_t len;
} TextSpan;

/* takes the first line off `rest` */
TextSpan text_span_take_line(TextSpan *rest);
/* without the white space round it */
TextSpan text_span_trimmed(TextSpan span);
/* as a NUL-terminated string of at most `size` bytes with it */
MUST_CHECK bool text_span_copy(TextSpan span, char *out, size_t size);
/* for a message; `out` holds TEXT_QUOTE_CHARS and is returned */
const char *text_span_quote(TextSpan span, char *out);
#endif
