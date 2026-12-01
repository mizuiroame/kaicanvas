// SPDX-License-Identifier: AGPL-3.0-or-later
#include "touchring.h"

void sampleRingReset(SampleRing *r)
{
    *r = (SampleRing){0};
}

size_t sampleRingNew(SampleRing *r, const uint64_t *numbers, size_t count)
{
    if (count == 0)
        return 0;
    size_t fresh = 0;
    if (!r->started || numbers[0] < r->last) {  // The first read, or the numbers began again (the panel restarted).
        r->started = true;
        fresh = 1;
    } else {
        // A sample overwritten while it was read can carry a number out of order: stop there.
        while (fresh < count && numbers[fresh] > r->last && (fresh == 0 || numbers[fresh] < numbers[fresh - 1]))
            fresh++;
        if (fresh > 0)
            r->lost += numbers[fresh - 1] - r->last - 1;
    }
    r->last = numbers[0];
    return fresh;
}
