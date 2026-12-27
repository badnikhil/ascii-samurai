/* sim_flash: a part of sim.c: the flash step (flash_step.h) in the simulation. */
#ifndef SIM_FLASH_H
#define SIM_FLASH_H
#include "sim.h"

/* once a step, before the keys move her */
void sim_flash_step(Sim *sim, const Input *in);
uint32_t sim_flash_hash(const Sim *sim); /* 0 until the first one */
#endif
