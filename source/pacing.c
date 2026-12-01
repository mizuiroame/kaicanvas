// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pacing.h"

#define FRAME_NS 16666667ull
#define LATE_NS 20000000ull      // Between frames: one was missed.
#define AWAY_NS 100000000ull     // HOME or sleep, not a late frame.
#define MARGIN_LEAST_NS 6000000ull
#define MARGIN_STEP_NS 4000000ull  // More, each late frame.
#define MARGIN_EASE_NS 10000ull    // Less, each good one: 4 ms take some seconds.
#define WORK_EASE 32               // Each frame forgets this part of the longest work.

void pacingInit(Pacing *p)
{
    *p = (Pacing){0, FRAME_NS};
}

void pacingFrame(Pacing *p, uint64_t between_ns, uint64_t work_ns)
{
    if (between_ns > AWAY_NS) {
        pacingInit(p);
        return;
    }
    uint64_t eased = p->work_ns - p->work_ns / WORK_EASE;
    p->work_ns = work_ns > eased ? work_ns : eased;
    if (between_ns > LATE_NS)
        p->margin_ns = p->margin_ns + MARGIN_STEP_NS < FRAME_NS ? p->margin_ns + MARGIN_STEP_NS : FRAME_NS;
    else if (p->margin_ns > MARGIN_LEAST_NS + MARGIN_EASE_NS)
        p->margin_ns -= MARGIN_EASE_NS;
    else
        p->margin_ns = MARGIN_LEAST_NS;
}

uint64_t pacingWait(const Pacing *p)
{
    uint64_t needed = p->work_ns + p->margin_ns;
    return needed < FRAME_NS ? FRAME_NS - needed : 0;
}
