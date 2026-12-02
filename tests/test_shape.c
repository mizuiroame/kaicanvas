// SPDX-License-Identifier: AGPL-3.0-or-later
// The Shapes tool (shape.c, app_draw.c): each shape's points, within limits
// whatever is dragged, and drawn on the page as an ordinary pen stroke that
// keeps the notebook at format 1.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "cutdisk.h"
#include "helpers.h"
#include "library.h"
#include "shape.h"
#include "store.h"

#define FOLDER TMP_ROOT "/shape"

static void points(void)
{
    InkPoint out[SHAPE_POINTS_MAX];
    int n = shapePoints(SHAPE_LINE, 10, 20, 300, 400, 64, out);
    CHECK(n == 2 && out[0].x == 10 && out[1].y == 400 && out[1].r == 64);
    n = shapePoints(SHAPE_RECTANGLE, 300, 400, 10, 20, 64, out);
    CHECK(n == 5 && out[0].x == 300 && out[1].x == 10 && out[2].y == 20 && out[3].x == 300 && out[4].x == out[0].x &&
          out[4].y == out[0].y);
    n = shapePoints(SHAPE_ELLIPSE, 0, 0, 2000, 1000, 32, out);
    CHECK(n == SHAPE_POINTS_MAX && out[0].x == 2000 && out[0].y == 500 && out[n - 1].x == out[0].x);
    bool inside = true;
    for (int i = 0; i < n; i++) {
        float ex = (out[i].x - 1000) / 1000.0f, ey = (out[i].y - 500) / 500.0f;
        inside = inside && fabsf(ex * ex + ey * ey - 1) < 0.01f;
    }
    CHECK(inside);
    n = shapePoints(SHAPE_ARROW, 0, 0, INK_PT(100), 0, 64, out);
    CHECK(n == 5 && out[1].x == INK_PT(100) && out[3].x == out[1].x && out[2].x < out[1].x && out[2].y < 0 &&
          out[4].y > 0 && out[2].x == out[4].x && abs(out[2].y + out[4].y) <= 1);
    CHECK(shapePoints(SHAPE_ARROW, 5, 5, 5, 5, 64, out) == 2);  // No length: no head.
    // Dragged far off, or with a radius out of bounds: still within the limits.
    n = shapePoints(SHAPE_ELLIPSE, -1e9f, -1e9f, 1e9f, 1e9f, 999999, out);
    for (int i = 0; i < n; i++)
        CHECK(abs(out[i].x) < INK_COORD_MAX && abs(out[i].y) < INK_COORD_MAX && out[i].r <= INK_RADIUS_MAX);
    CHECK(shapePoints(SHAPE_LINE, 0, 0, 1, 1, 0, out) == 2 && out[0].r >= 1);
    for (int k = -1; k <= SHAPE_COUNT; k++)
        CHECK(shapeName((ShapeKind)k)[0]);
}

static App g_app;
static uint64_t g_now = 1000000000ull;

static void frames(int count)
{
    for (int i = 0; i < count; i++) {
        struct timespec t = {0, 2000000};  // The saver's thread works meanwhile.
        nanosleep(&t, NULL);
        g_now += 16666667;
        PadInput none = {.seconds = 1.0f / 60};
        appHandlePad(&g_app, &none, g_now);
        appUpdate(&g_app, g_now);
    }
}

static bool settled(void)
{
    for (int i = 0; i < 3000 && (saverState() != SAVER_ALL_SAVED || !canvasReady(&g_app)); i++)
        frames(1);
    return saverState() == SAVER_ALL_SAVED && canvasReady(&g_app);
}

// Drawn with the tool: one pen stroke each, in the pen's color and width, and undone as one.
static void drawn(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled());
    Canvas *c = &g_app.canvas;
    canvasSetTool(&g_app, TOOL_SHAPE);
    for (int k = 0; k < SHAPE_COUNT; k++) {
        g_app.prefs.shape = k;
        drawBegin(&g_app, 300, 200 + k * 100, DRAW_BY_FINGER);
        for (int i = 1; i <= 20; i++)
            drawMove(&g_app, 300 + i * 20, 200 + k * 100 + i * 3);
        drawEnd(&g_app);
        const InkItem *s = &c->page.items[c->page.item_count - 1];
        InkPoint want[SHAPE_POINTS_MAX];
        int n = shapePoints((ShapeKind)k, 0, 0, 1, 1, 1, want);
        CHECK(pageShown(&c->page) == k + 1 && s->kind == INK_PEN && s->count == n);
        CHECK(s->color == toolColor(TOOL_PEN, g_app.prefs.pen_color) && s->width == toolWidth(TOOL_PEN, g_app.prefs.pen_width));
    }
    drawBegin(&g_app, 300, 600, DRAW_BY_FINGER);
    drawMove(&g_app, 500, 650);
    drawCancel(&g_app);
    CHECK(pageShown(&c->page) == SHAPE_COUNT);
    canvasUndo(&g_app);
    CHECK(pageShown(&c->page) == SHAPE_COUNT - 1);
    CHECK(settled());
    char path[512];
    CHECK(libraryPath(g_app.notebooks, c->name, path, sizeof(path)));
    CHECK(appFree(&g_app));
    StoreError error;
    Store *s = storeOpen(path, false, &error);
    CHECK(s && storeFormat(s) == 1);  // Shapes are strokes: 0.2.0 opens the notebook.
    storeClose(s);
}

void testShape(void)
{
    points();
    drawn();
}
