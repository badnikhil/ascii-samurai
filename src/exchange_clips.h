/* exchange_clips: the movements of the exchange, made of recorded ones when it begins. */
#ifndef EXCHANGE_CLIPS_H
#define EXCHANGE_CLIPS_H
#include "clip.h"

#define EXCHANGE_MEETS_S 1.5f /* by the clock of all of them: the blades touch */
#define EXCHANGE_LONG_S 2.6f

/* He comes on and cuts from above. false: a file is not there, and it said so */
MUST_CHECK bool exchange_make_cut(Clip *out);
/* She waits, then takes it high on her blade, one step back. */
MUST_CHECK bool exchange_make_parry(Clip *out);
#endif
