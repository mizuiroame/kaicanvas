// SPDX-License-Identifier: AGPL-3.0-or-later
// The pixel pen: on a pixel paper the pen fills whole cells, with no
// smoothing; each cell it passes once. Shapes drawn there become cells too.
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "lang.h"
#include "pixel.h"

bool pixelBegin(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    if (!c->pixels && !(c->pixels = malloc(PIXEL_CELLS_MAX * sizeof(*c->pixels))))
        return false;
    c->pixel_count = 0;
    c->pixel_x = x, c->pixel_y = y;
    pixelMove(app, x, y);
    return true;
}

void pixelMove(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    int before = c->pixel_count;
    c->pixel_count = pixelLine(&c->page, c->pixel_x, c->pixel_y, x, y, c->pixels, c->pixel_count, PIXEL_CELLS_MAX);
    c->pixel_x = x, c->pixel_y = y;
    if (c->pixel_count == PIXEL_CELLS_MAX && before < PIXEL_CELLS_MAX) {  // As long as one can be: another.
        pixelEnd(app);
        c->pixel_count = 0;
    }
}

bool canvasPixelStroke(const App *app, InkItem *out)
{
    const Canvas *c = &app->canvas;
    int side = pixelSide(&c->page);
    // The pen and the marker fill cells, each in its own color.
    Tool tool = app->prefs.tool == TOOL_MARKER ? TOOL_MARKER : TOOL_PEN;
    int color = tool == TOOL_MARKER ? app->prefs.marker_color : app->prefs.pen_color;
    *out = (InkItem){.kind = INK_PIXELS, .color = toolColor(tool, color),
                     .width = (uint16_t)(side / 2 > 0 ? side / 2 : 1), .points = c->pixels, .count = c->pixel_count};
    out->box = inkBoxOf(out->points, out->count);
    return c->stroke == STROKE_PIXELS && c->pixel_count > 0;
}

// Cells as a new item of the page (copied).
static void keepCells(App *app, const InkPoint *cells, int count)
{
    InkItem item;
    canvasPixelStroke(app, &item);
    item.count = count;
    item.points = count > 0 ? malloc((size_t)count * sizeof(InkPoint)) : NULL;
    if (!item.points)
        return;
    memcpy(item.points, cells, (size_t)count * sizeof(InkPoint));
    canvasAddItem(app, &item);
}

void pixelEnd(App *app)
{
    Canvas *c = &app->canvas;
    keepCells(app, c->pixels, c->pixel_count);
    c->pixel_count = 0;
}

void pixelCancel(App *app)
{
    app->canvas.pixel_count = 0;
}

bool pixelShape(App *app, const InkPoint *points, int count)
{
    Canvas *c = &app->canvas;
    if (!pixelSide(&c->page) || (!c->pixels && !(c->pixels = malloc(PIXEL_CELLS_MAX * sizeof(*c->pixels)))))
        return false;
    int n = 0;
    for (int i = 0; i < count; i++) {
        const InkPoint *a = &points[i], *b = &points[i + 1 < count ? i + 1 : i];
        n = pixelLine(&c->page, (float)a->x, (float)a->y, (float)b->x, (float)b->y, c->pixels, n, PIXEL_CELLS_MAX);
    }
    keepCells(app, c->pixels, n);
    return true;
}
