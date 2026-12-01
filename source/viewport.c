// SPDX-License-Identifier: AGPL-3.0-or-later
#include "viewport.h"

#include <math.h>

#define FIT_MARGIN 16.0f
#define KEEP_SHOWN 96.0f  // At least this much of the page stays in the area.

float viewportFitScale(const Viewport *v)
{
    float sx = (v->area_w - 2 * FIT_MARGIN) / v->page_w, sy = (v->area_h - 2 * FIT_MARGIN) / v->page_h;
    return sx < sy ? sx : sy;
}

// A page smaller than the area is centered; a larger one can't be pushed out of it.
static float clampAxis(float at, float size, float area_at, float area_size)
{
    if (size <= area_size)
        return area_at + (area_size - size) / 2;
    float low = area_at + KEEP_SHOWN - size, high = area_at + area_size - KEEP_SHOWN;
    return at < low ? low : at > high ? high : at;
}

static void clampPosition(Viewport *v)
{
    v->x = clampAxis(v->x, v->page_w * v->scale, v->area_x, v->area_w);
    v->y = clampAxis(v->y, v->page_h * v->scale, v->area_y, v->area_h);
}

void viewportFit(Viewport *v)
{
    v->scale = viewportFitScale(v);
    v->x = v->y = 0;
    clampPosition(v);
}

void viewportSet(Viewport *v, float area_x, float area_y, float area_w, float area_h, float page_w, float page_h)
{
    *v = (Viewport){area_x, area_y, area_w, area_h, page_w < 1 ? 1 : page_w, page_h < 1 ? 1 : page_h, 1, 0, 0};
    viewportFit(v);
}

int viewportPercent(const Viewport *v)
{
    return (int)lroundf(100.0f * v->scale / viewportFitScale(v));
}

void viewportToPage(const Viewport *v, float sx, float sy, float *px, float *py)
{
    *px = (sx - v->x) / v->scale;
    *py = (sy - v->y) / v->scale;
}

void viewportToScreen(const Viewport *v, float px, float py, float *sx, float *sy)
{
    *sx = v->x + px * v->scale;
    *sy = v->y + py * v->scale;
}

void viewportPan(Viewport *v, float dx, float dy)
{
    v->x += dx;
    v->y += dy;
    clampPosition(v);
}

void viewportZoom(Viewport *v, float factor, float cx, float cy)
{
    if (!(factor > 0))
        return;
    float px, py, fit = viewportFitScale(v);
    viewportToPage(v, cx, cy, &px, &py);
    float scale = v->scale * factor;
    v->scale = scale < fit * VIEW_ZOOM_MIN ? fit * VIEW_ZOOM_MIN : scale > fit * VIEW_ZOOM_MAX ? fit * VIEW_ZOOM_MAX : scale;
    v->x = cx - px * v->scale;
    v->y = cy - py * v->scale;
    clampPosition(v);
}

bool viewportInArea(const Viewport *v, float sx, float sy)
{
    return sx >= v->area_x && sx < v->area_x + v->area_w && sy >= v->area_y && sy < v->area_y + v->area_h;
}
