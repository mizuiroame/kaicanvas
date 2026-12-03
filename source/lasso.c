// SPDX-License-Identifier: AGPL-3.0-or-later
#include "lasso.h"

#include <math.h>

// Even-odd: a ray from (x, y) to the right crosses the closed path an odd number of times.
static bool inside(const InkPoint *lasso, int count, float x, float y)
{
    bool in = false;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        float xi = (float)lasso[i].x, yi = (float)lasso[i].y, xj = (float)lasso[j].x, yj = (float)lasso[j].y;
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi)
            in = !in;
    }
    return in;
}

bool lassoHolds(const InkPoint *lasso, int count, const InkItem *item)
{
    if (count < 3 || item->count < 1)
        return false;
    if (item->kind == INK_TEXT)
        return inside(lasso, count, ((float)item->box.x0 + (float)item->box.x1) / 2,
                      ((float)item->box.y0 + (float)item->box.y1) / 2);
    int in = 0;
    for (int i = 0; i < item->count; i++)
        in += inside(lasso, count, (float)item->points[i].x, (float)item->points[i].y);
    return in * 2 > item->count;
}

InkView lassoView(InkView view, float ox, float oy, float scale, float dx, float dy)
{
    // A unit u goes to ox + (u - ox) * scale + dx; on the screen that's (u - origin') * view.scale * scale.
    return (InkView){(view.ox - ox * (1 - scale) - dx) / scale, (view.oy - oy * (1 - scale) - dy) / scale,
                     view.scale * scale};
}

// d made whole cells, and kept so that lo + d >= 0 and hi + d <= most (when it fits at all).
static float snapAxis(float d, int side, int32_t lo, int32_t hi, int most)
{
    float cells = roundf(d / (float)side) * (float)side;
    if (hi - lo > most)
        return cells;
    if ((float)lo + cells < 0)
        cells = ceilf(-(float)lo / (float)side) * (float)side;
    if ((float)hi + cells > (float)most)
        cells = floorf(((float)most - (float)hi) / (float)side) * (float)side;
    return cells;
}

void lassoSnap(InkBox box, int side, int w, int h, float *dx, float *dy)
{
    if (side <= 0 || box.x1 < box.x0)
        return;
    *dx = snapAxis(*dx, side, box.x0, box.x1, w);
    *dy = snapAxis(*dy, side, box.y0, box.y1, h);
}
