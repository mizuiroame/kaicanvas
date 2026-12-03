// SPDX-License-Identifier: AGPL-3.0-or-later
// The eraser that cuts (inkcut.c): a stroke cut where the path goes and
// nowhere else, long straight lines too; pieces short of memory or too many.
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "cutdisk.h"
#include "helpers.h"
#include "inkcut.h"
#include "library.h"
#include "store.h"

#define FOLDER TMP_ROOT "/cut"

#define PIECES 64

// A straight line of two points from (0, 0) to (length, 0).
static InkItem line(int length, int r)
{
    InkItem item = {.id = 1, .kind = INK_PEN, .color = 0x123456, .width = (uint16_t)(r * 2), .count = 2};
    item.points = malloc(2 * sizeof(InkPoint));
    item.points[0] = (InkPoint){0, 0, (uint16_t)r};
    item.points[1] = (InkPoint){length, 0, (uint16_t)r};
    item.box = inkBoxOf(item.points, 2);
    return item;
}

static void freeAll(InkItem *out, int n)
{
    for (int i = 0; i < n; i++)
        inkItemFree(&out[i]);
}

static void cuts(void)
{
    InkItem out[PIECES];
    InkItem l = line(INK_PT(400), 64);
    // Across the middle: two pieces, each ending short of the eraser by its own radius.
    InkPoint across[2] = {{INK_PT(200), -INK_PT(50), 0}, {INK_PT(200), INK_PT(50), 0}};
    int n = inkCut(&l, across, 2, INK_PT(10), out, PIECES);
    CHECK(n == 2 && out[0].points[0].x == 0 && out[1].points[out[1].count - 1].x == INK_PT(400));
    CHECK(n == 2 && out[0].points[out[0].count - 1].x + 64 <= INK_PT(190) &&
          out[0].points[out[0].count - 1].x + 64 > INK_PT(188));
    CHECK(n == 2 && out[1].points[0].x - 64 >= INK_PT(210) && out[1].points[0].x - 64 < INK_PT(212));
    CHECK(n == 2 && out[0].kind == INK_PEN && out[0].color == 0x123456 && out[0].width == 128 && out[0].id == 0);
    CHECK(n == 2 && out[0].box.x0 == -64 && out[1].box.x1 == INK_PT(400) + 64);
    // Far from the stroke's middle points the line stays as it was: few points.
    CHECK(n == 2 && out[0].count < 200 && out[0].points[1].x - out[0].points[0].x <= 64);
    freeAll(out, n);
    // Missing it; over all of it; at one end.
    InkPoint away[2] = {{0, INK_PT(100), 0}, {INK_PT(400), INK_PT(100), 0}};
    CHECK(inkCut(&l, away, 2, INK_PT(10), out, PIECES) == INK_CUT_UNTOUCHED);
    InkPoint along[2] = {{-INK_PT(10), 0, 0}, {INK_PT(410), 0, 0}};
    CHECK(inkCut(&l, along, 2, INK_PT(5), out, PIECES) == 0);
    InkPoint end[1] = {{INK_PT(400), 0, 0}};
    n = inkCut(&l, end, 1, INK_PT(20), out, PIECES);
    CHECK(n == 1 && out[0].points[0].x == 0 && out[0].points[out[0].count - 1].x < INK_PT(380));
    freeAll(out, n);
    // A zigzag over it: as many pieces as gaps, up to max.
    InkPoint zig[40];
    for (int i = 0; i < 40; i++)
        zig[i] = (InkPoint){INK_PT(10) * i, (i % 2) ? INK_PT(20) : -INK_PT(20), 0};
    n = inkCut(&l, zig, 40, INK_PT(1), out, PIECES);
    CHECK(n >= 30 && n <= 41);
    freeAll(out, n);
    CHECK(inkCut(&l, zig, 40, INK_PT(1), out, 3) == 3);
    freeAll(out, 3);
    // A closed stroke (a rectangle) cut once across: its ends meet, so two pieces, not three.
    InkItem box = {.id = 2, .kind = INK_PEN, .color = 1, .width = 128, .count = 5};
    box.points = malloc(5 * sizeof(InkPoint));
    const int32_t corners[5][2] = {{0, 0}, {INK_PT(100), 0}, {INK_PT(100), INK_PT(50)}, {0, INK_PT(50)}, {0, 0}};
    for (int i = 0; i < 5; i++)
        box.points[i] = (InkPoint){corners[i][0], corners[i][1], 64};
    box.box = inkBoxOf(box.points, 5);
    InkPoint down[2] = {{INK_PT(30), -INK_PT(20), 0}, {INK_PT(30), INK_PT(70), 0}};
    n = inkCut(&box, down, 2, INK_PT(2), out, PIECES);
    CHECK(n == 2 && out[0].points[0].x < INK_PT(30) && out[0].points[out[0].count - 1].x < INK_PT(30));
    CHECK(n == 2 && out[1].points[0].x > INK_PT(30) && out[1].count > 3);  // Round the right side.
    freeAll(out, n);
    inkItemFree(&box);
    // Texts aren't cut, and nothing to cut with does nothing.
    InkItem text = l;
    text.kind = INK_TEXT;
    CHECK(inkCut(&text, across, 2, INK_PT(10), out, PIECES) == INK_CUT_UNTOUCHED);
    CHECK(inkCut(&l, across, 0, INK_PT(10), out, PIECES) == INK_CUT_UNTOUCHED);
    inkItemFree(&l);
}

// A stroke as long as one can be, cut once: the pieces stay within INK_POINTS_MAX.
static void longOnes(void)
{
    InkItem item = {.id = 1, .kind = INK_HIGHLIGHTER, .color = 0xFFE040, .width = 256, .count = INK_POINTS_MAX};
    item.points = malloc(INK_POINTS_MAX * sizeof(InkPoint));
    for (int i = 0; i < INK_POINTS_MAX; i++)
        item.points[i] = (InkPoint){i * 40, (i % 7) * 10, 128};
    item.box = inkBoxOf(item.points, item.count);
    InkPoint at[1] = {{40 * 100, 0, 0}};
    InkItem out[PIECES];
    int n = inkCut(&item, at, 1, INK_PT(2), out, PIECES);
    int total = 0;
    for (int i = 0; i < n; i++) {
        CHECK(out[i].count >= 1 && out[i].count <= INK_POINTS_MAX && out[i].kind == INK_HIGHLIGHTER);
        total += out[i].count;
    }
    CHECK(n == 2 && total > INK_POINTS_MAX - 20);
    freeAll(out, n);
    inkItemFree(&item);
}

static App g_app;
static uint64_t g_now = 1000000000ull;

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

static void drawLine(float x0, float y, float x1)
{
    drawBegin(&g_app, x0, y, DRAW_BY_FINGER);
    for (int i = 1; i <= 20; i++)
        drawMove(&g_app, x0 + (x1 - x0) * (float)i / 20, y);
    drawEnd(&g_app);
}

static int piecesShown(void)
{
    return pageShown(&g_app.canvas.page);
}

static void countPieces(void *context, const InkItem *piece)
{
    (void)piece;
    (*(int *)context)++;
}

// In the app: the line cut in two by one pass, shown while it goes, undone as one; with nothing left, the
// notebook stays at format 1; the eraser of whole strokes as before when it's off.
static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled());
    Canvas *c = &g_app.canvas;
    canvasSetTool(&g_app, TOOL_PEN);
    drawLine(300, 300, 700);
    drawLine(300, 500, 700);
    canvasSetTool(&g_app, TOOL_ERASER);
    g_app.prefs.eraser_cuts = true;
    drawBegin(&g_app, 600, 450, DRAW_BY_FINGER);
    drawMove(&g_app, 600, 550);  // Across the second line.
    int live = 0;
    canvasCutPieces(&g_app, countPieces, &live);
    CHECK(live == 2);
    drawEnd(&g_app);
    CHECK(piecesShown() == 3);
    canvasUndo(&g_app);
    CHECK(piecesShown() == 2);
    canvasRedo(&g_app);
    CHECK(piecesShown() == 3);
    g_app.prefs.eraser_cuts = false;
    drawBegin(&g_app, 500, 250, DRAW_BY_FINGER);
    drawMove(&g_app, 500, 350);
    drawEnd(&g_app);
    CHECK(piecesShown() == 2);  // The first line, whole.
    CHECK(settled());
    char path[512];
    CHECK(libraryPath(g_app.notebooks, c->name, path, sizeof(path)));
    CHECK(appFree(&g_app));
    StoreError error;
    Store *s = storeOpen(path, false, &error);
    CHECK(s && storeFormat(s) == 2);  // Cut: pieces replace a stroke.
    storeClose(s);
}

void testCut(void)
{
    cuts();
    longOnes();
    inApp();
}
