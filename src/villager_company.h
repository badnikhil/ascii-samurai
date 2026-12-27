/* villager_company: what they are to each other: two who pass nod, and two who stand together on
 * the square talk in turns. */
#ifndef VILLAGER_COMPANY_H
#define VILLAGER_COMPANY_H
#include "villagers.h"

/* once a step for who is out of doors: whom he looks at, his nod, his word */
void villager_company_step(const Villagers *all, Villager *v, const VillagersAround *around);
float villager_nod_rad(const Villager *v); /* of the trunk */
#endif
