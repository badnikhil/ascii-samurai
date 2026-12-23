/* selftest: `make test` (one check per concept per module, determinism, a GL picture check when a display
 * exists) and `make bench` (CPU ms per system and GPU ms per frame against the frame budget). */
#ifndef SELFTEST_H
#define SELFTEST_H
#include "settings.h"

int selftest_run(const Settings *s);    /* process exit code */
int bench_run(const Settings *s);
#endif
