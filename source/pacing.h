// SPDX-License-Identifier: AGPL-3.0-or-later
// How long to wait after a frame was shown before reading the buttons, the panel and the mouse for the next one: what's
// drawn would otherwise be as old as the rest of the frame. Less is waited when frames take long, and nothing
// right after some came late. Pure.
#pragma once

#include <stdint.h>

typedef struct {
    uint64_t work_ns;    // The longest lately, going down slowly.
    uint64_t margin_ns;  // Left for the GPU and what isn't known.
} Pacing;

void pacingInit(Pacing *p);
// A frame: since the one before, and what the CPU took for it.
void pacingFrame(Pacing *p, uint64_t between_ns, uint64_t work_ns);
uint64_t pacingWait(const Pacing *p);
