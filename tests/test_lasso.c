// SPDX-License-Identifier: AGPL-3.0-or-later
// The lasso (lasso.c, app_lasso.c): what it goes around, the view of what's
// dragged, cells kept on the grid; and in the app choosing on the active layer,
// moving, scaling, nudging and deleting as one operation each, undone as one,
// with brushes, texts, symmetry on and pixel paper, saved as shown.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "brush.h"
#include "buttons.h"
#include "cutdisk.h"
#include "helpers.h"
#include "inktext.h"
#include "lasso.h"
#include "pixel.h"
#include "store.h"
#include "symmetry.h"

#define FOLDER TMP_ROOT "/lasso"

static App g_app;
static uint64_t g_now = 1000000000ull;

static void geometry(void)
{
    InkPoint square[4] = {{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}, {0, 1000, 0}};
    InkItem in = strokeItem(1, 10), out = strokeItem(2, 10);
    for (int i = 0; i < 10; i++) {
        in.points[i] = (InkPoint){100 + i * 50, 500, 32};
        out.points[i] = (InkPoint){800 + i * 50, 500, 32};  // Six of ten outside.
    }
    CHECK(lassoHolds(square, 4, &in) && !lassoHolds(square, 4, &out) && !lassoHolds(square, 2, &in));
    InkItem text = {.kind = INK_TEXT, .count = 1, .box = {900, 900, 1300, 1000}};
    CHECK(!lassoHolds(square, 4, &text));
    text.box = (InkBox){800, 800, 1100, 1000};
    CHECK(lassoHolds(square, 4, &text));
    inkItemFree(&in);
    inkItemFree(&out);
    // The view: a unit drawn where the transformed one would be.
    InkView v = {100, 50, 0.5f}, w = lassoView(v, 300, 400, 2.0f, 70, -20);
    float u = 450, moved = 300 + (u - 300) * 2.0f + 70;
    CHECK(fabsf((u - w.ox) * w.scale - (moved - v.ox) * v.scale) < 0.01f);
    float y = 10, moved_y = 400 + (y - 400) * 2.0f - 20;
    CHECK(fabsf((y - w.oy) * w.scale - (moved_y - v.oy) * v.scale) < 0.01f);
    // Cells: whole ones, inside the grid (0..1000 x 0..600, cells of 100).
    float dx = 149, dy = -51;
    lassoSnap((InkBox){200, 200, 400, 300}, 100, 1000, 600, &dx, &dy);
    CHECK(dx == 100 && dy == -100);
    dx = 5000, dy = -5000;
    lassoSnap((InkBox){200, 200, 400, 300}, 100, 1000, 600, &dx, &dy);
    CHECK(dx == 600 && dy == -200);
    dx = 33, dy = 0;
    lassoSnap((InkBox){200, 200, 400, 300}, 0, 1000, 600, &dx, &dy);
    CHECK(dx == 33 && dy == 0);
}

static bool settled(void)
{
    for (int i = 0; i < 3000 && (saverState() != SAVER_ALL_SAVED || !canvasReady(&g_app)); i++) {
        struct timespec t = {0, 2000000};  // The saver's thread works meanwhile.
        nanosleep(&t, NULL);
        g_now += 16666667;
        PadInput none = {.seconds = 1.0f / 60};
        appHandlePad(&g_app, &none, g_now);
        appUpdate(&g_app, g_now);
    }
    return saverState() == SAVER_ALL_SAVED && canvasReady(&g_app);
}

// A drag in page units, by finger.
static void drag(float x0, float y0, float x1, float y1)
{
    float sx, sy;
    viewportToScreen(&g_app.canvas.view, x0, y0, &sx, &sy);
    drawBegin(&g_app, sx, sy, DRAW_BY_FINGER);
    for (int i = 1; i <= 8; i++) {
        viewportToScreen(&g_app.canvas.view, x0 + (x1 - x0) * (float)i / 8, y0 + (y1 - y0) * (float)i / 8, &sx, &sy);
        drawMove(&g_app, sx, sy);
    }
    drawEnd(&g_app);
}

static void around(float x0, float y0, float x1, float y1)
{
    float sx, sy;
    const float corners[5][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0 + 1}};
    for (int i = 0; i < 5; i++) {
        viewportToScreen(&g_app.canvas.view, corners[i][0], corners[i][1], &sx, &sy);
        if (i == 0)
            drawBegin(&g_app, sx, sy, DRAW_BY_FINGER);
        else
            drawMove(&g_app, sx, sy);
    }
    drawEnd(&g_app);
}

static void press(uint64_t button)
{
    PadInput pad = {.pressed = button, .held = button, .seconds = 1.0f / 60};
    g_now += 16666667;
    appHandlePad(&g_app, &pad, g_now);
}

static int shown(void)
{
    return pageShown(&g_app.canvas.page);
}

static const InkItem *chosenItem(int i)
{
    return pageFind(&g_app.canvas.page, g_app.canvas.chosen[i]);
}

// What the page has in memory now, to find in its file once it's closed (savedAsShown).
static struct {
    char path[600];
    int64_t page;
    uint64_t digest;
} g_kept[8];
static int g_kept_count;

static void keep(void)
{
    CHECK(settled());
    snprintf(g_kept[g_kept_count].path, sizeof(g_kept[0].path), "%s/%s.kcv", g_app.notebooks, g_app.canvas.name);
    g_kept[g_kept_count].page = g_app.canvas.page.id;
    g_kept[g_kept_count++].digest = pageDigest(&g_app.canvas.page);
}

static void savedAsShown(void)
{
    for (int i = 0; i < g_kept_count; i++) {
        StoreError error;
        Store *s = storeOpen(g_kept[i].path, false, &error);
        Page p;
        bool loaded = s && storeLoadPage(s, g_kept[i].page, &p);
        CHECK(loaded && pageDigest(&p) == g_kept[i].digest);
        if (loaded)
            pageFree(&p);
        if (s)
            storeClose(s);
    }
}

static void newNotebook(Paper paper)
{
    appOpenPanel(&g_app, PANEL_NEW);
    g_app.prefs.new_paper = paper;
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled());
}

// Strokes of the pen's brushes, a text: chosen, moved, scaled, nudged, deleted, each undone whole.
static void strokes(void)
{
    Canvas *c = &g_app.canvas;
    newNotebook(PAPER_PLAIN);
    g_app.prefs.symmetry = SYMMETRY_VERTICAL;  // Moving never mirrors.
    canvasSetTool(&g_app, TOOL_PEN);
    g_app.prefs.brush = BRUSH_PENCIL;
    drag(10000, 10000, 16000, 10500);
    g_app.prefs.brush = BRUSH_PEN;
    g_app.prefs.symmetry = SYMMETRY_OFF;
    drag(10000, 14000, 16000, 14500);
    drag(40000, 25000, 46000, 26000);  // Left out.
    CHECK(shown() == 4);  // The pencil's stroke and its mirror, two pens.
    canvasSetTool(&g_app, TOOL_LASSO);
    CHECK(c->page.ops[c->page.op_count - 1].kind == OP_ADD);
    around(8000, 8000, 18000, 17000);
    CHECK(lassoChosen(&g_app) == 2 && lassoCanScale(&g_app));
    InkBox was = lassoBox(&g_app);
    int ops = c->page.op_count;
    drag(12000, 12000, 15000, 16000);  // From inside what's chosen: moved.
    InkBox now = lassoBox(&g_app);
    CHECK(shown() == 4 && lassoChosen(&g_app) == 2 && c->page.op_count == ops + 1);
    CHECK(abs(now.x0 - was.x0 - 3000) < 40 && abs(now.y0 - was.y0 - 4000) < 40);
    CHECK(chosenItem(0)->kind == INK_PENCIL || chosenItem(1)->kind == INK_PENCIL);
    // The handle at the bottom right corner: twice as big, from the top left.
    drag((float)now.x1, (float)now.y1, (float)now.x1 + (float)(now.x1 - now.x0), (float)now.y1 + (float)(now.y1 - now.y0));
    InkBox bigger = lassoBox(&g_app);
    CHECK(abs((bigger.x1 - bigger.x0) - 2 * (now.x1 - now.x0)) < 200 && abs(bigger.x0 - now.x0) < 200);
    CHECK(c->page.op_count == ops + 2 && c->page.ops[ops + 1].kind == OP_REPLACE);
    // The d-pad nudges it, a step each.
    InkBox before = lassoBox(&g_app);
    press(HidNpadButton_Right);
    CHECK(lassoBox(&g_app).x0 > before.x0 && lassoBox(&g_app).y0 == before.y0 && c->page.op_count == ops + 3);
    canvasUndo(&g_app);
    canvasUndo(&g_app);
    canvasUndo(&g_app);
    CHECK(shown() == 4 && lassoChosen(&g_app) == 0);
    around(8000, 8000, 18000, 17000);
    CHECK(lassoChosen(&g_app) == 2 && lassoBox(&g_app).x0 == was.x0);
    lassoDelete(&g_app);
    CHECK(shown() == 2 && lassoChosen(&g_app) == 0 && c->page.op_count == ops + 1);
    canvasUndo(&g_app);
    CHECK(shown() == 4);
    drag(55000, 30000, 55001, 30000);  // A tap away from anything: nothing chosen.
    CHECK(lassoChosen(&g_app) == 0);
    // Everything of the layer, from the panel; and nothing when there's nothing.
    lassoChooseAll(&g_app);
    CHECK(lassoChosen(&g_app) == 4);
    canvasSetTool(&g_app, TOOL_PEN);
    CHECK(lassoChosen(&g_app) == 0);
}

// A text grows with the handle: its size, kept within its limits.
static void texts(void)
{
    Canvas *c = &g_app.canvas;
    InkItem text = {.kind = INK_TEXT, .color = 0x112233, .width = INK_PT(20), .count = 1};
    text.points = malloc(sizeof(InkPoint));
    text.points[0] = (InkPoint){30000, 30000, 0};
    text.text = strdup("Lazo");
    CHECK(canvasAddItem(&g_app, &text));
    canvasSetTool(&g_app, TOOL_LASSO);
    const InkItem *t = pageFind(&c->page, c->info.next_item - 1);
    InkBox b = t->box;
    around((float)b.x0 - 500, (float)b.y0 - 500, (float)b.x1 + 500, (float)b.y1 + 500);
    CHECK(lassoChosen(&g_app) == 1 && chosenItem(0)->kind == INK_TEXT);
    drag((float)b.x1, (float)b.y1, (float)b.x1 + (float)(b.x1 - b.x0) * 2, (float)b.y1 + (float)(b.y1 - b.y0) * 2);
    CHECK(lassoChosen(&g_app) == 1 && chosenItem(0)->width == INK_PT(60) && !strcmp(chosenItem(0)->text, "Lazo"));
    CHECK(chosenItem(0)->box.x1 - chosenItem(0)->box.x0 > 2 * (b.x1 - b.x0));
}

// Only the active layer's: a stroke on another stays where it is.
static void layers(void)
{
    Canvas *c = &g_app.canvas;
    canvasLayerNew(&g_app);
    int32_t top = c->page.active_layer;
    canvasSetTool(&g_app, TOOL_PEN);
    drag(12000, 20000, 15000, 20000);
    canvasSetTool(&g_app, TOOL_LASSO);
    around(5000, 5000, 20000, 25000);
    CHECK(lassoChosen(&g_app) == 1 && chosenItem(0)->layer == top);
    drag(13000, 20000, 13000, 24000);
    CHECK(lassoChosen(&g_app) == 1 && chosenItem(0)->layer == top && chosenItem(0)->box.y0 > 22000);
    canvasLayerChoose(&g_app, -1);  // The one under: what was chosen is let go.
    CHECK(lassoChosen(&g_app) == 0);
    keep();
}

// On pixel paper cells go whole cells, stay on the grid, and don't scale.
// On both kinds of pixel paper: cells by a count across, and cells of a size in pixels (format 6).
static void cells(Paper paper)
{
    Canvas *c = &g_app.canvas;
    newNotebook(paper);
    int side = pixelSide(&c->page);
    canvasSetTool(&g_app, TOOL_PEN);
    drag((float)side * 2.5f, (float)side * 2.5f, (float)side * 4.5f, (float)side * 2.5f);  // 3 cells of row 2.
    canvasSetTool(&g_app, TOOL_LASSO);
    around((float)side * 1.5f, (float)side * 1.5f, (float)side * 6, (float)side * 3.5f);
    CHECK(lassoChosen(&g_app) == 1 && !lassoCanScale(&g_app));
    InkBox was = lassoBox(&g_app);
    drag((float)side * 3, (float)side * 2.5f, (float)side * 3 + (float)side * 1.3f, (float)side * 2.5f);
    InkBox now = lassoBox(&g_app);
    CHECK(now.x0 == was.x0 + side && now.y0 == was.y0);
    CHECK(chosenItem(0)->points[0].x % side == side / 2 && chosenItem(0)->points[0].r == side / 2);
    // Dragged far off: stopped at the grid's edge.
    drag((float)now.x0 + 10, (float)now.y0 + 10, (float)now.x0 - (float)side * 50, (float)now.y0 - (float)side * 50);
    CHECK(lassoBox(&g_app).x0 == 0 && lassoBox(&g_app).y0 == 0);
    // A handle drag only moves (there's no handle): the size stays.
    now = lassoBox(&g_app);
    drag((float)now.x1, (float)now.y1, (float)now.x1 + (float)side * 3, (float)now.y1);
    CHECK(lassoBox(&g_app).x1 - lassoBox(&g_app).x0 == now.x1 - now.x0);
    // The d-pad: a cell.
    now = lassoBox(&g_app);
    press(HidNpadButton_Down);
    CHECK(lassoBox(&g_app).y0 == now.y0 + side);
    press(HidNpadButton_Up);
    press(HidNpadButton_Up);  // Already at the top: nothing.
    CHECK(lassoBox(&g_app).y0 == 0);
}

static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    strokes();
    texts();
    layers();
    cells(PAPER_PIXEL16);
    cells(PAPER_PX12);
    // The panel's rows: everything, and delete what's chosen.
    appOpenPanel(&g_app, PANEL_TOOLS);
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows), del = -1, all = -1;
    for (int i = 0; i < n; i++) {
        del = !strcmp(rows[i].label, "Delete what's chosen") ? i : del;
        all = !strcmp(rows[i].label, "Choose everything on this layer") ? i : all;
    }
    CHECK(del >= 0 && all >= 0);
    int before = shown();
    appPanelActivate(&g_app, del, 0);
    CHECK(g_app.panel == PANEL_NONE && shown() == before - 1);
    canvasUndo(&g_app);
    appOpenPanel(&g_app, PANEL_TOOLS);
    appPanelActivate(&g_app, all, 0);
    CHECK(lassoChosen(&g_app) == 1);
    keep();
    CHECK(settled() && appFree(&g_app));
    savedAsShown();
}

void testLasso(void)
{
    geometry();
    inApp();
}
