// SPDX-License-Identifier: AGPL-3.0-or-later
// Writes what a test copy on the console begins with: the settings in
// Spanish, the switch that turns the measurements on, and two made-up notebooks
// (one with pages of 500, 1500 and 3000 strokes), through the app's own saver.
// With "en": the settings in English and no measurements (the 1.0 copy). With "brushes": in English, measured,
// and a notebook of brush strokes on four layers, for the GPU's speed (1500 and 3000 strokes a page). With "v11": in
// English, and notebooks for the lasso (strokes on two of four layers) and for both kinds of pixel paper.
//   make_test_copy <the copy's config folder> [en|brushes|v11]
#include <math.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "fileio.h"
#include "helpers.h"
#include "inktools.h"
#include "brush.h"
#include "layers.h"
#include "measure.h"
#include "pixel.h"
#include "prefs.h"
#include "saver.h"

#define POINTS 60
#define COLUMNS 20
#define NOW 1796083200  // 2026-12-01: the notebooks' date.

int g_failures, g_checks;

static bool waitFor(SaverResultKind kind, SaverResult *out)
{
    for (int i = 0; i < 20000; i++) {
        while (saverPoll(out)) {
            if (out->kind == kind)
                return true;
            saverResultFree(out);
        }
        struct timespec t = {0, 2000000};
        nanosleep(&t, NULL);
    }
    return false;
}

// A loop of handwriting in its place of a grid of count places on a 16:9 page.
static InkItem handwriting(int64_t id, int index, int count)
{
    int rows = (count + COLUMNS - 1) / COLUMNS, w, h;
    pageDimensions(SIZE_SCREEN, &w, &h);
    float cell_w = (float)w / COLUMNS, cell_h = (float)h / (float)rows;
    float x0 = (float)(index % COLUMNS) * cell_w + cell_w * 0.15f, y0 = ((float)(index / COLUMNS) + 0.5f) * cell_h;
    bool marker = index % 40 == 39;
    InkItem item = {.id = id, .kind = marker ? INK_HIGHLIGHTER : INK_PEN, .count = POINTS,
                    .color = toolColor(marker ? TOOL_MARKER : TOOL_PEN, index / 7 % TOOL_COLORS), .width = marker ? 768 : 96};
    item.points = malloc(POINTS * sizeof(InkPoint));
    for (int i = 0; i < POINTS; i++) {
        float t = (float)i / (POINTS - 1), a = t * 4 * 6.2832f;
        float x = x0 + t * cell_w * 0.7f + (marker ? 0 : cosf(a) * cell_w * 0.06f);
        float y = y0 + (marker ? 0 : sinf(a) * cell_h * 0.3f);
        item.points[i] = (InkPoint){(int32_t)x, (int32_t)y, (uint16_t)(marker ? 384 : 40 + 14 * sinf(a / 2))};
    }
    item.box = inkBoxOf(item.points, POINTS);
    return item;
}

static void fill(int64_t page, int count, int64_t *next)
{
    for (int i = 0; i < count; i++, (*next)++) {
        InkItem item = handwriting(*next, i, count);
        CHECK(saverAdd(page, &item, *next, NOW));
        inkItemFree(&item);
    }
}

static void create(const char *title, Paper paper)
{
    SaverResult r;
    saverCreate(title, SIZE_SCREEN, paper, NOW);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK);
    saverResultFree(&r);
}

static void closeNotebook(void)
{
    SaverResult r;
    saverClose();
    CHECK(waitFor(SAVER_CLOSED, &r));
}

static void smoothness(void)
{
    static const int COUNTS[3] = {500, 1500, 3000};
    int w, h;
    int64_t next = 1;
    pageDimensions(SIZE_SCREEN, &w, &h);
    create("Prueba de fluidez", PAPER_RULED);
    for (int i = 1; i < 3; i++)
        CHECK(saverAddPage(i + 1, i, w, h, PAPER_RULED, NOW));
    for (int i = 0; i < 3; i++)
        fill(i + 1, COUNTS[i], &next);
    CHECK(saverSetLastPage(1));
    for (int i = 0; i < 3; i++) {
        SaverResult r;
        saverLoadPage(i + 1);
        CHECK(waitFor(SAVER_PAGE, &r) && r.error == STORE_OK && pageShown(&r.page) == COUNTS[i]);
        printf("page %d: %d strokes, %zu points\n", i + 1, pageShown(&r.page), r.page.point_count);
        saverResultFree(&r);
    }
    closeNotebook();
}

// Four layers, the top one at 60 %: each a texture of its own on the GPU.
static void fourLayers(int64_t page, int64_t *next)
{
    Layers before, after;
    layersDefault(&before);
    after = before;
    for (int i = 0; i < 3; i++)
        CHECK(layersInsertAbove(&after, i, i + 1));
    after.at[3].opacity = 60;
    CHECK(saverSetLayers(page, &before, &after, (*next)++, NOW));
}

// Handwriting with each brush in turn (the nib's radii as the app makes them), spread over the four layers.
static void fillBrushes(int64_t page, int count, int64_t *next)
{
    static const InkKind KINDS[4] = {INK_PENCIL, INK_MARKER, INK_SOFT, INK_PEN};
    for (int i = 0; i < count; i++, (*next)++) {
        InkItem item = handwriting(*next, i, count);
        if (item.kind == INK_PEN) {
            item.kind = KINDS[i % 4];
            bool wide = item.kind == INK_MARKER || item.kind == INK_SOFT;  // More for the GPU to fill.
            for (int k = 0; wide && k < item.count; k++)
                item.points[k].r *= 3;
            item.width = wide ? item.width * 3 : item.width;
            if (i % 4 == 3)
                brushNib(item.points, item.count);
            item.box = inkBoxOf(item.points, item.count);
        }
        item.layer = i / 3 % 4;
        CHECK(saverAdd(page, &item, *next, NOW));
        inkItemFree(&item);
    }
}

static void brushes(void)
{
    static const int COUNTS[2] = {1500, 3000};
    int w, h;
    int64_t next = 1;
    pageDimensions(SIZE_SCREEN, &w, &h);
    create("Brushes, speed", PAPER_RULED);
    CHECK(saverAddPage(2, 1, w, h, PAPER_RULED, NOW));
    for (int i = 0; i < 2; i++) {
        fourLayers(i + 1, &next);
        fillBrushes(i + 1, COUNTS[i], &next);
    }
    CHECK(saverSetLastPage(1));
    for (int i = 0; i < 2; i++) {
        SaverResult r;
        saverLoadPage(i + 1);
        CHECK(waitFor(SAVER_PAGE, &r) && r.error == STORE_OK && pageShown(&r.page) == COUNTS[i] &&
              r.page.layers.count == 4);
        printf("brushes page %d: %d strokes on %d layers\n", i + 1, pageShown(&r.page), r.page.layers.count);
        saverResultFree(&r);
    }
    closeNotebook();
}

// For the 1.1 copy: shapes to choose with the lasso, on two layers.
static InkItem loop(int64_t id, float cx, float cy, float radius, InkKind kind, uint32_t color)
{
    InkItem item = {.id = id, .kind = kind, .count = POINTS, .color = color, .width = 160};
    item.points = malloc(POINTS * sizeof(InkPoint));
    for (int i = 0; i < POINTS; i++) {
        float a = (float)i / (POINTS - 1) * 6.2832f;
        item.points[i] = (InkPoint){(int32_t)(cx + cosf(a) * radius), (int32_t)(cy + sinf(a) * radius * 0.8f), 80};
    }
    item.box = inkBoxOf(item.points, POINTS);
    return item;
}

static void lassoPractice(void)
{
    static const InkKind KINDS[4] = {INK_PEN, INK_PENCIL, INK_MARKER, INK_SOFT};
    int64_t next = 1;
    create("Lasso practice", PAPER_GRID);
    fourLayers(1, &next);
    for (int i = 0; i < 8; i++) {
        InkItem item = loop(next, INK_PT(120 + 100 * (i % 4)), INK_PT(i < 4 ? 160 : 360), INK_PT(40), KINDS[i % 4],
                            toolColor(TOOL_PEN, i % TOOL_COLORS));
        item.layer = i < 4 ? 0 : 1;  // The top row on the bottom layer, the other on the next one.
        CHECK(saverAdd(1, &item, next++, NOW));
        inkItemFree(&item);
    }
    closeNotebook();
}

// A heart of cells on each kind of pixel paper: 16 across, and cells of 16 px (120 across).
static void pixelHearts(void)
{
    static const char *HEART[6] = {".XX.XX.", "XXXXXXX", "XXXXXXX", ".XXXXX.", "..XXX..", "...X..."};
    static const Paper PAPERS[2] = {PAPER_PIXEL16, PAPER_PX16};
    int w, h;
    int64_t next = 1;
    pageDimensions(SIZE_SCREEN, &w, &h);
    create("Pixel cells", PAPER_PIXEL16);
    CHECK(saverAddPage(2, 1, w, h, PAPER_PX16, NOW));
    for (int p = 0; p < 2; p++) {
        Page page = {.id = p + 1, .w = w, .h = h, .paper = PAPERS[p]};
        int side = pixelSide(&page);
        InkItem item = {.id = next, .kind = INK_PIXELS, .color = 0xD02040, .width = 1};
        item.points = malloc(6 * 7 * sizeof(InkPoint));
        for (int y = 0; y < 6; y++)
            for (int x = 0; x < 7; x++)
                if (HEART[y][x] == 'X')
                    CHECK(pixelCellAt(&page, (float)(side * (x + 2) + 1), (float)(side * (y + 2) + 1),
                                      &item.points[item.count++]));
        item.box = inkBoxOf(item.points, item.count);
        CHECK(saverAdd(p + 1, &item, next++, NOW));
        inkItemFree(&item);
    }
    closeNotebook();
}

static void settings(const char *folder, bool english, bool measured)
{
    char path[512];
    Prefs p;
    prefsDefaults(&p);
    snprintf(p.language, sizeof(p.language), english ? "en" : "es");
    snprintf(path, sizeof(path), "%s/settings.txt", folder);
    CHECK(prefsSave(&p, path));
    if (!measured)
        return;
    snprintf(path, sizeof(path), "%s/" MEASURE_SWITCH, folder);
    CHECK(fileReplace(path, "1\n", 2));
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 1;
    char notebooks[512];
    snprintf(notebooks, sizeof(notebooks), "%s/notebooks", argv[1]);
    mkdir(argv[1], 0777);
    srand((unsigned)time(NULL));
    bool with_brushes = argc > 2 && !strcmp(argv[2], "brushes");
    bool v11 = argc > 2 && !strcmp(argv[2], "v11");
    bool english = argc > 2 && (!strcmp(argv[2], "en") || with_brushes || v11);
    settings(argv[1], english, !english || with_brushes);
    CHECK(saverStart(notebooks));
    smoothness();
    create("Prueba de escritura", PAPER_GRID);
    closeNotebook();
    if (with_brushes)
        brushes();
    if (v11) {
        lassoPractice();
        pixelHearts();
    }
    SaverResult r;
    saverScan(false);
    CHECK(waitFor(SAVER_LIST, &r) && r.list.count == (with_brushes ? 3 : v11 ? 4 : 2));
    for (int i = 0; i < r.list.count; i++)
        printf("%s: \"%s\", %d pages, error %d\n", r.list.entries[i].name, r.list.entries[i].title,
               r.list.entries[i].page_count, (int)r.list.entries[i].error);
    saverResultFree(&r);
    CHECK(saverStop());
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
