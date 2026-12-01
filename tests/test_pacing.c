// SPDX-License-Identifier: AGPL-3.0-or-later
// pacing.c: how long is waited before the input is read.
#include "../source/pacing.h"
#include "check.h"

#define MS 1000000ull

static Pacing settled(uint64_t work_ns)
{
    Pacing p;
    pacingInit(&p);
    for (int i = 0; i < 3000; i++)
        pacingFrame(&p, 16667 * 1000ull, work_ns);
    return p;
}

void testPacing(void)
{
    Pacing p;
    pacingInit(&p);
    CHECK(pacingWait(&p) == 0);  // Nothing is known yet.
    p = settled(1 * MS);
    CHECK(pacingWait(&p) > 9 * MS && pacingWait(&p) < 10 * MS);
    pacingFrame(&p, 16 * MS, 5 * MS);  // A long one is heeded at once.
    CHECK(pacingWait(&p) < 6 * MS);
    for (int i = 0; i < 200; i++)
        pacingFrame(&p, 16 * MS, 1 * MS);
    CHECK(pacingWait(&p) > 9 * MS);
    pacingFrame(&p, 33 * MS, 1 * MS);  // A missed frame.
    CHECK(pacingWait(&p) < 6 * MS);
    pacingFrame(&p, 33 * MS, 1 * MS);
    pacingFrame(&p, 33 * MS, 1 * MS);
    CHECK(pacingWait(&p) == 0);
    p = settled(1 * MS);
    pacingFrame(&p, 30000 * MS, 1 * MS);  // HOME.
    CHECK(pacingWait(&p) == 0);
    p = settled(14 * MS);
    CHECK(pacingWait(&p) == 0);
    p = settled(40 * MS);
    CHECK(pacingWait(&p) == 0);
}
