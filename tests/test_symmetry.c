// SPDX-License-Identifier: AGPL-3.0-or-later
// Symmetry (symmetry.c, app_symmetry.c): mirrors across movable axes, a
// stroke and its mirrors as one operation that undo takes back together and
// 0.2.0 still reads (format 1), cells mirrored onto cells, and the axes
// left out of pictures.
#include <string.h>
#include <time.h>

#include "app.h"
#include "cutdisk.h"
#include "helpers.h"
#include "pixel.h"
#include "store.h"
#include "symmetry.h"

#define FOLDER TMP_ROOT "/symmetry"

static App g_app;
static uint64_t g_now = 1000000000ull;

static void mirrors(void)
{
    int m[SYMMETRY_COPIES_MAX];
    CHECK(symmetryMirrors(SYMMETRY_OFF, m) == 0);
    CHECK(symmetryMirrors(SYMMETRY_VERTICAL, m) == 1 && m[0] == 1);
    CHECK(symmetryMirrors(SYMMETRY_HORIZONTAL, m) == 1 && m[0] == 2);
    CHECK(symmetryMirrors(SYMMETRY_BOTH, m) == 3 && m[0] == 1 && m[1] == 2 && m[2] == 3);
    InkPoint in[2] = {{100, 200, 5}, {300, 50, 7}}, out[2];
    symmetryMirror(in, 2, 1, 1000, 0, out);
    CHECK(out[0].x == 1900 && out[0].y == 200 && out[0].r == 5 && out[1].x == 1700);
    symmetryMirror(in, 2, 3, 1000, 100, out);
    CHECK(out[0].x == 1900 && out[0].y == 0 && out[1].y == 150);
    InkPoint far = {-INK_COORD_MAX, 0, 1};
    symmetryMirror(&far, 1, 1, INK_COORD_MAX, 0, out);
    CHECK(out[0].x == INK_COORD_MAX);  // Kept within the coordinates' limits.
    CHECK(!strcmp(symmetryName(SYMMETRY_BOTH), "Both") && !strcmp(symmetryName((Symmetry)99), "Off"));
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

static int shown(void)
{
    const Page *p = &g_app.canvas.page;
    int n = 0;
    for (int i = 0; i < p->item_count; i++)
        n += pageShows(&p->items[i]);
    return n;
}

static int rowOf(const char *label)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (!strcmp(rows[i].label, label))
            return i;
    return -1;
}

static void openNew(Paper paper)
{
    appOpenPanel(&g_app, PANEL_NEW);
    g_app.prefs.new_paper = paper;
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled());
}

static void panel(void)
{
    appOpenMenu(&g_app);
    appMenuChosen(&g_app, MENU_SYMMETRY);
    CHECK(g_app.panel == PANEL_TOOLS && g_app.tools_symmetry && rowOf("Symmetry") == 0 && rowOf("Vertical axis") < 0);
    appPanelActivate(&g_app, 0, 1);
    CHECK(g_app.prefs.symmetry == SYMMETRY_VERTICAL && rowOf("Vertical axis") == 1 && rowOf("Horizontal axis") < 0);
    int32_t middle = g_app.canvas.axis_x;
    CHECK(middle == g_app.canvas.page.w / 2);
    appPanelActivate(&g_app, 1, 1);
    CHECK(g_app.canvas.axis_x == middle + g_app.canvas.page.w / 32);
    appPanelActivate(&g_app, rowOf("Axes to the middle"), 0);
    CHECK(g_app.canvas.axis_x == middle);
    g_app.panel = PANEL_NONE;
    appOpenPanel(&g_app, PANEL_TOOLS);  // The tools again: their own page, with Symmetry's row.
    CHECK(!g_app.tools_symmetry && rowOf("Symmetry") > 0);
    appPanelActivate(&g_app, rowOf("Symmetry"), 0);
    CHECK(g_app.tools_symmetry);
    g_app.panel = PANEL_NONE;
}

static void strokes(void)
{
    g_app.prefs.tool = TOOL_PEN;
    int before = shown();
    int64_t ops = g_app.canvas.info.next_op;
    drag(INK_PT(100), INK_PT(100), INK_PT(300), INK_PT(200));
    CHECK(shown() == before + 2 && g_app.canvas.info.next_op == ops + 1);  // One operation.
    const Page *p = &g_app.canvas.page;
    const InkItem *a = &p->items[p->item_count - 2], *b = &p->items[p->item_count - 1];
    CHECK(a->count == b->count && b->points[0].x == 2 * g_app.canvas.axis_x - a->points[0].x &&
          b->points[0].y == a->points[0].y);
    g_app.prefs.symmetry = SYMMETRY_BOTH;
    g_app.prefs.tool = TOOL_SHAPE;
    drag(INK_PT(120), INK_PT(300), INK_PT(200), INK_PT(400));
    CHECK(shown() == before + 6);
    canvasUndo(&g_app);
    CHECK(shown() == before + 2);  // The shape and its 3 mirrors together.
    canvasRedo(&g_app);
    CHECK(shown() == before + 6 && settled());
}

static void cells(void)
{
    openNew(PAPER_PIXEL16);
    g_app.prefs.symmetry = SYMMETRY_VERTICAL;
    symmetryReset(&g_app);
    int side = pixelSide(&g_app.canvas.page);
    CHECK(g_app.canvas.axis_x == 8 * side && g_app.canvas.axis_y == 5 * side);  // 9 rows: on the edge below the middle.
    symmetryStep(&g_app, true, 1);
    CHECK(g_app.canvas.axis_x == 9 * side);
    symmetryStep(&g_app, true, -1);
    g_app.prefs.tool = TOOL_PEN;
    int before = shown();
    drag(side * 0.5f, side * 0.5f, side * 2.5f, side * 0.5f);  // Cells 0-2 of the first row,
    const Page *p = &g_app.canvas.page;
    CHECK(shown() == before + 2);
    const InkItem *b = &p->items[p->item_count - 1];
    CHECK(b->kind == INK_PIXELS && b->count == 3 && b->points[0].x == 15 * side + side / 2);  // and 15-13.
    // Near the edge with the axis moved: the mirrors off the cells are left out.
    symmetryStep(&g_app, true, 6);
    drag(side * 0.5f, side * 3.5f, side * 0.5f, side * 3.5f);
    CHECK(shown() == before + 3);  // Cell 0 mirrors across 14 to 28: off the page, so only the cell.
    CHECK(settled());
}

static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    CHECK(g_app.prefs.symmetry == SYMMETRY_OFF);
    openNew(PAPER_PLAIN);
    panel();
    strokes();
    // Kept as format 1: an add with a list of items, as 0.2.0 reads them.
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.kcv", g_app.notebooks, g_app.canvas.name);
    CHECK(settled() && appFree(&g_app));
    StoreError error;
    Store *s = storeOpen(path, true, &error);
    NotebookInfo info;
    Page page;
    CHECK(s && storeFormat(s) == 1 && storeLoadInfo(s, &info) && storeLoadPage(s, info.pages[0].id, &page));
    int kept = 0;
    for (int i = 0; s && i < page.item_count; i++)
        kept += pageShows(&page.items[i]);
    CHECK(kept == 6 && page.op_count == 2 && page.ops[1].kind == OP_ADD && page.ops[1].count == 4);  // Saved as drawn.
    if (s) {
        pageFree(&page);
        notebookInfoFree(&info);
        storeClose(s);
    }
    CHECK(appInit(&g_app, FOLDER) && g_app.prefs.symmetry == SYMMETRY_BOTH);  // Kept in the settings.
    cells();
    g_app.prefs.symmetry = SYMMETRY_OFF;
    CHECK(settled() && appFree(&g_app));
}

void testSymmetry(void)
{
    mirrors();
    inApp();
}
