// SPDX-License-Identifier: AGPL-3.0-or-later
// The cursor that the left stick moves over the canvas: a radial dead zone,
// more speed the further it's pushed, smoothed. Pure.
#pragma once

#include <stdbool.h>

#define STICK_MAX 32767

typedef struct {
    float x, y;    // Layout pixels.
    float vx, vy;  // Smoothed speed, pixels per second.
} StickCursor;

// A stick (each axis -STICK_MAX to STICK_MAX, up positive) as 0 to 1 per axis, down positive, its dead zone out.
void stickAxes(int sx, int sy, float *x, float *y);
// Moves the cursor over seconds, within x0..x1, y0..y1. speed: pixels per second at full push.
// drawing: slower, for a steady line. True if it moved.
bool stickCursorMove(StickCursor *c, int sx, int sy, float seconds, float speed, bool drawing, const float area[4]);
