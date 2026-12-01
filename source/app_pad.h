// SPDX-License-Identifier: AGPL-3.0-or-later
// The buttons and sticks of a frame.
#pragma once

#include <stdint.h>

typedef struct {
    uint64_t pressed, held;
    int lx, ly, rx, ry;  // Sticks, -STICK_MAX to STICK_MAX, up positive.
    float seconds;       // Since the last frame.
} PadInput;
