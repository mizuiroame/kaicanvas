// SPDX-License-Identifier: AGPL-3.0-or-later
#include "stickcursor.h"

#include <math.h>

#define DEAD_ZONE 0.18f
#define FULL 0.95f
#define SMOOTH_SECONDS 0.06f
#define DRAWING_SPEED 0.45f
#define STILL 0.5f         // Pixels per second: below this it has stopped.
#define MAX_STEP 0.05f     // A frame longer than this counts as this long.

void stickAxes(int sx, int sy, float *x, float *y)
{
    float fx = (float)sx / STICK_MAX, fy = -(float)sy / STICK_MAX, length = hypotf(fx, fy);
    *x = *y = 0;
    if (length <= DEAD_ZONE)
        return;
    float push = (length - DEAD_ZONE) / (FULL - DEAD_ZONE);
    push = push > 1 ? 1 : push;
    push *= push;  // Fine near the center, fast at the edge.
    *x = fx / length * push;
    *y = fy / length * push;
}

static float clampTo(float v, float low, float high)
{
    return v < low ? low : v > high ? high : v;
}

bool stickCursorMove(StickCursor *c, int sx, int sy, float seconds, float speed, bool drawing, const float area[4])
{
    float x, y;
    stickAxes(sx, sy, &x, &y);
    seconds = clampTo(seconds, 0, MAX_STEP);
    speed *= drawing ? DRAWING_SPEED : 1.0f;
    float follow = 1.0f - expf(-seconds / SMOOTH_SECONDS);
    c->vx += (x * speed - c->vx) * follow;
    c->vy += (y * speed - c->vy) * follow;
    if (x == 0 && y == 0 && hypotf(c->vx, c->vy) < STILL)
        c->vx = c->vy = 0;
    float old_x = c->x, old_y = c->y;
    c->x = clampTo(c->x + c->vx * seconds, area[0], area[2]);
    c->y = clampTo(c->y + c->vy * seconds, area[1], area[3]);
    return c->x != old_x || c->y != old_y;
}
