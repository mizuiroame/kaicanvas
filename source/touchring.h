// SPDX-License-Identifier: AGPL-3.0-or-later
// The touch panel and the Joy-Con mouse give their last samples newest first,
// each with a number that grows by one. Reading only the newest once per frame
// loses the rest (fast curves turn into polygons); this says which samples of
// a read are new, so every one is used once. Pure: tested on the PC.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    bool started;
    uint64_t last;  // The newest sample's number already used.
    uint64_t lost;  // Samples that came and went between two reads.
} SampleRing;

void sampleRingReset(SampleRing *r);
// numbers: the read samples' numbers, newest first. Returns how many of the first ones are new:
// use them from that index - 1 down to 0 (oldest to newest). The first read ever only gives the newest one.
size_t sampleRingNew(SampleRing *r, const uint64_t *numbers, size_t count);
