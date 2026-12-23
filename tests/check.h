/* check: the one test macro. Each test function starts with `int32_t failures =
 * 0;`, CHECKs, and returns `failures`; a failing CHECK reports file:line and
 * the test goes on, so its fixture is still freed. */
#ifndef CHECK_H
#define CHECK_H
#include <stdint.h>
#include <stdio.h>

#define CHECK(cond, msg)                                                       \
  do {                                                                         \
    if (!(cond)) {                                                             \
      printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__);                   \
      failures++;                                                              \
    }                                                                          \
  } while (0)
#endif
