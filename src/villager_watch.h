/* villager_watch: somebody at his place in the street or on the shore while fireworks go up: his
 * head follows the shell and stays with its stars, he leans back a little, and a child points at
 * them. */
#ifndef VILLAGER_WATCH_H
#define VILLAGER_WATCH_H
#include "villagers.h"

void villager_watch_step(Villager *v, const Festival *festival, float dt_s); /* before his gait */
void villager_watch_stance(const Villager *v, HeroStance *stance);
void villager_watch_arms(Villager *v, const Festival *festival); /* after villager_load_step */
#endif
