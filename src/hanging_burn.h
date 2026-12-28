/* hanging_burn: fire on cloth that hangs (hanging.h). A thread whose lower end flames touch catches
 * there and burns up from it, fast where it hangs and slowly where it lies. What has burnt is gone
 * from the cloth as if it had been cut off; a black rag stays where the cloth is held. Wet cloth
 * does not catch, and rain puts it out. Only hanging.c calls this. */
#ifndef HANGING_BURN_H
#define HANGING_BURN_H
#include "hanging.h"

void hanging_burn(HungCloth *hung, const HangingAir *air);
#endif
