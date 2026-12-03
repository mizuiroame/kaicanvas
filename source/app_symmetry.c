// SPDX-License-Identifier: AGPL-3.0-or-later
// Symmetry on the canvas: where the axes are (the page's middle when it
// opens; on a pixel paper always on cells' edges), and what's drawn kept
// with its mirrors as one operation, so one undo takes all of them.
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "lang.h"
#include "pixel.h"
#include "symmetry.h"

#define AXIS_STEPS 32  // Of the page, where it has no cells.

// An axis' position on cells' edges (pixel papers), within the page.
static int32_t snapped(const Page *page, int32_t v, int32_t limit)
{
    int side = pixelSide(page);
    if (side)
        v = (v + side / 2) / side * side;
    return v < 0 ? 0 : v > limit ? limit : v;
}

void symmetryReset(App *app)
{
    Canvas *c = &app->canvas;
    int side = pixelSide(&c->page);
    int32_t w = side ? side * pixelAcross(c->page.paper) : c->page.w, h = side ? side * pixelRows(&c->page) : c->page.h;
    c->axis_x = snapped(&c->page, w / 2, w);
    c->axis_y = snapped(&c->page, h / 2, h);
}

void symmetryStep(App *app, bool vertical, int step)
{
    Canvas *c = &app->canvas;
    int side = pixelSide(&c->page);
    int32_t limit = vertical ? c->page.w : c->page.h, by = side ? side : limit / AXIS_STEPS;
    int32_t *axis = vertical ? &c->axis_x : &c->axis_y;
    *axis = snapped(&c->page, *axis + step * by, limit);
}

bool canvasMirror(const App *app, int k, const InkPoint *in, int count, InkPoint *out)
{
    int mirrors[SYMMETRY_COPIES_MAX];
    if (k >= symmetryMirrors((Symmetry)app->prefs.symmetry, mirrors))
        return false;
    symmetryMirror(in, count, mirrors[k], app->canvas.axis_x, app->canvas.axis_y, out);
    return true;
}

// A copy of item across mirror k (cells off the page's cells are left out); false if nothing is left or no memory.
static bool mirrored(const App *app, const InkItem *item, int k, InkItem *out)
{
    if (!inkItemCopy(out, item))
        return false;
    canvasMirror(app, k, item->points, item->count, out->points);
    if (item->kind == INK_PIXELS) {
        int n = 0;
        for (int i = 0; i < out->count; i++) {
            InkPoint cell;
            if (pixelCellAt(&app->canvas.page, (float)out->points[i].x, (float)out->points[i].y, &cell) &&
                cell.x == out->points[i].x && cell.y == out->points[i].y)
                out->points[n++] = cell;
        }
        out->count = n;
    }
    if (out->count > 0)
        return true;
    inkItemFree(out);
    return false;
}

bool symmetryKeep(App *app, InkItem *item)
{
    int mirrors[SYMMETRY_COPIES_MAX];
    int count = symmetryMirrors((Symmetry)app->prefs.symmetry, mirrors);
    if (count == 0 || item->kind == INK_TEXT)
        return false;
    InkItem all[1 + SYMMETRY_COPIES_MAX];
    int n = 0;
    all[n++] = *item;  // Owned from here on.
    for (int k = 0; k < count; k++)
        n += mirrored(app, item, k, &all[n]);
    if (!canvasReplace(app, NULL, 0, all, n))
        appNotice(app, NOTICE_ERROR, T("This page is full: go on in another."));
    return true;
}
