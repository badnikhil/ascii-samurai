/* crew: a few threads that share out one piece of work of a picture and are done with it before
 * crew_share returns. The only place with threads besides SDL's sound. The parts must not write
 * what another part reads or writes. The simulation does not use it. */
#ifndef CREW_H
#define CREW_H
#include <stdint.h>

#define CREW_MOST 8

typedef struct Crew Crew;
typedef void (*CrewWork)(void *about, int32_t part);

/* `hands` threads besides the caller's, 0 to CREW_MOST; NULL if there are none or it fails. NULL is
 * a crew too: the caller does all the work. */
Crew *crew_start(int32_t hands);
void crew_end(Crew *crew);
/* work(about, 0) .. work(about, parts - 1), each once, in any order and side by side */
void crew_share(Crew *crew, CrewWork work, void *about, int32_t parts);
#endif
