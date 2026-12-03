// SPDX-License-Identifier: AGPL-3.0-or-later
// Colors as hue, saturation and value, for the color panel: whole steps, so
// that going there and back gives the same color.
#pragma once

#include <stdint.h>

#define HSV_HUE_STEPS 24    // 15 degrees each.
#define HSV_LEVEL_STEPS 10  // 10 % each (and 0).

typedef struct {
    int hue;         // 0 to HSV_HUE_STEPS - 1.
    int saturation;  // 0 to HSV_LEVEL_STEPS.
    int value;       // 0 to HSV_LEVEL_STEPS.
} Hsv;

uint32_t hsvToRgb(Hsv c);  // 0xRRGGBB.
Hsv hsvFromRgb(uint32_t rgb);  // The nearest in steps.
