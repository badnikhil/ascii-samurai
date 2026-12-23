/* must_check: marks a function whose result the caller has to test. */
#ifndef MUST_CHECK_H
#define MUST_CHECK_H
#define MUST_CHECK __attribute__((warn_unused_result))
#endif
