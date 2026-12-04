// SPDX-License-Identifier: AGPL-3.0-or-later
// Pixel art (pixel.c, app_pixel.c): the cells of a pixel paper, the pen
// filling whole ones and the eraser taking whole ones, their sharp pixels,
// their saved form (format 3, which older versions refuse) and the picture
// at 1 pixel per cell.
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "cutdisk.h"
#include "export.h"
#include "fileio.h"
#include "helpers.h"
#include "inkcpu.h"
#include "pixel.h"
#include "stb_image.h"
#include "store.h"

#define FOLDER TMP_ROOT "/pixel"
#define PATH FOLDER "/p.kcv"
#define PICTURES FOLDER "/exports"
#define SCREEN_W INK_PT(960)
#define SCREEN_H INK_PT(540)

static App g_app;
static uint64_t g_now = 1000000000ull;

static Page pixelPage(Paper paper)
{
    return (Page){.id = 1, .w = SCREEN_W, .h = SCREEN_H, .paper = paper};
}

static void cells(void)
{
    Page page = pixelPage(PAPER_PIXEL16);
    CHECK(pixelAcross(PAPER_PIXEL8) == 8 && pixelAcross(PAPER_PIXEL64) == 64 && pixelAcross(PAPER_GRID) == 0);
    CHECK(pixelSide(&page) == SCREEN_W / 16 && pixelSide(&page) % 2 == 0 && pixelRows(&page) == 9);
    InkPoint cell;
    CHECK(pixelCellAt(&page, 10, 10, &cell) && cell.x == 1920 && cell.y == 1920 && cell.r == 1920);
    CHECK(pixelCellAt(&page, 3840 * 15 + 5, 3840 * 8 + 5, &cell) && cell.x == 3840 * 15 + 1920);
    CHECK(!pixelCellAt(&page, -1, 10, &cell) && !pixelCellAt(&page, SCREEN_W + 1, 10, &cell));
    CHECK(!pixelCellAt(&page, 10, 3840 * 9 + 1, &cell));  // Below the last whole row.
    Page ruled = pixelPage(PAPER_RULED);
    CHECK(pixelSide(&ruled) == 0 && !pixelCellAt(&ruled, 10, 10, &cell));
    for (int p = PAPER_PIXEL8; p <= PAPER_PIXEL64; p++) {
        Page a4 = {.w = INK_PT(595), .h = INK_PT(842), .paper = (Paper)p};
        CHECK(pixelSide(&a4) > 0 && pixelSide(&a4) % 2 == 0 && pixelRows(&a4) * pixelAcross(a4.paper) < PIXEL_CELLS_MAX);
    }
}

static void lines(void)
{
    Page page = pixelPage(PAPER_PIXEL16);
    InkPoint out[64];
    // A diagonal from the first cell to the 5th across, 5th down: each cell it crosses once, joined by sides or corners.
    int n = pixelLine(&page, 100, 100, 3840 * 4 + 100, 3840 * 4 + 100, out, 0, 64);
    CHECK(n >= 5 && n <= 13);
    for (int i = 0; i < n; i++)
        for (int k = i + 1; k < n; k++)
            CHECK(out[i].x != out[k].x || out[i].y != out[k].y);
    for (int i = 1; i < n; i++)
        CHECK(abs(out[i].x - out[i - 1].x) <= 3840 && abs(out[i].y - out[i - 1].y) <= 3840);
    CHECK(pixelLine(&page, 100, 100, 3840 * 4 + 100, 3840 * 4 + 100, out, n, 64) == n);  // Again: none new.
    CHECK(pixelLine(&page, 100, 100, SCREEN_W - 1, 100, out, 0, 4) == 4);                // No more than max.
}

static InkItem cellsItem(const InkPoint *points, int n, uint32_t color)
{
    InkItem item = {.id = 1, .kind = INK_PIXELS, .color = color, .width = 1, .count = n};
    item.points = malloc((size_t)n * sizeof(InkPoint));
    memcpy(item.points, points, (size_t)n * sizeof(InkPoint));
    item.box = inkBoxOf(points, n);
    return item;
}

// Sharp: every pixel of a cell is the ink's color, at any zoom, and cells side by side leave no gap.
static void sharp(void)
{
    Page page = pixelPage(PAPER_PIXEL16);
    InkPoint row[3];
    for (int i = 0; i < 3; i++)
        pixelCellAt(&page, 3840.0f * (float)i + 10, 10, &row[i]);
    InkItem item = cellsItem(row, 3, 0x204080);
    static const float SCALES[3] = {1.0f / 3840, 37.0f / 3840, 0.0137f};
    for (int s = 0; s < 3; s++) {
        int w = (int)(3 * 3840 * SCALES[s]) + 4, h = (int)(3840 * SCALES[s]) + 4;
        uint32_t *px = malloc((size_t)w * h * sizeof(*px));
        uint8_t *mask = calloc((size_t)w * h, 1);
        for (int i = 0; i < w * h; i++)
            px[i] = 0xFFFFFFFFu;
        InkTarget t = {px, w, h, w, mask};
        inkCpuItem(&t, (InkView){0, 0, SCALES[s]}, &item);
        int inked = 0, other = 0;
        for (int i = 0; i < w * h; i++) {
            inked += px[i] == 0xFF804020u;
            other += px[i] != 0xFF804020u && px[i] != 0xFFFFFFFFu;
        }
        int x1 = (int)floorf(3 * 3840 * SCALES[s] + 0.5f), y1 = (int)floorf(3840 * SCALES[s] + 0.5f);
        CHECK(other == 0 && inked == x1 * y1);
        free(px);
        free(mask);
    }
    inkItemFree(&item);
}

static void saved(void)
{
    StoreError error;
    cutClean(FOLDER);
    Store *s = storeCreate(PATH, "Pixels", SIZE_SCREEN, PAPER_PIXEL16, 1000, &error);
    CHECK(s && storeFormat(s) == 1);  // A pixel paper alone: 0.2.0 still opens it (as blank).
    Page page = pixelPage(PAPER_PIXEL16);
    InkPoint two[2];
    pixelCellAt(&page, 10, 10, &two[0]);
    pixelCellAt(&page, 4000, 10, &two[1]);
    InkItem item = cellsItem(two, 2, 0xFF0000);
    CHECK(storeAdd(s, 1, &item, 1) && storeFormat(s) == 3);
    storeClose(s);
    s = storeOpen(PATH, true, &error);
    Page back;
    CHECK(s && storeFormat(s) == 3 && storeLoadPage(s, 1, &back) && back.paper == PAPER_PIXEL16 && back.item_count == 1);
    CHECK(back.items[0].kind == INK_PIXELS && back.items[0].count == 2 && back.items[0].points[1].x == two[1].x &&
          back.items[0].points[1].r == two[1].r && back.items[0].box.x0 == 0);
    pageFree(&back);
    storeClose(s);
    inkItemFree(&item);
}

static void frame(void)
{
    struct timespec t = {0, 2000000};  // The saver's thread works meanwhile.
    nanosleep(&t, NULL);
    g_now += 16666667;
    PadInput none = {.seconds = 1.0f / 60};
    appHandlePad(&g_app, &none, g_now);
    appUpdate(&g_app, g_now);
}

static bool settled(void)
{
    for (int i = 0; i < 3000 && (saverState() != SAVER_ALL_SAVED || !canvasReady(&g_app)); i++)
        frame();
    return saverState() == SAVER_ALL_SAVED && canvasReady(&g_app);
}

static void screenOf(float px, float py, float *sx, float *sy)
{
    viewportToScreen(&g_app.canvas.view, px, py, sx, sy);
}

static void drag(float x0, float y0, float x1, float y1)
{
    float sx, sy;
    screenOf(x0, y0, &sx, &sy);
    drawBegin(&g_app, sx, sy, DRAW_BY_FINGER);
    for (int i = 1; i <= 10; i++) {
        screenOf(x0 + (x1 - x0) * (float)i / 10, y0 + (y1 - y0) * (float)i / 10, &sx, &sy);
        drawMove(&g_app, sx, sy);
    }
    drawEnd(&g_app);
}

static const InkItem *last(void)
{
    const Page *p = &g_app.canvas.page;
    for (int i = p->item_count - 1; i >= 0; i--)
        if (pageShows(&p->items[i]))
            return &p->items[i];
    return NULL;
}

static int shownCells(void)
{
    const Page *p = &g_app.canvas.page;
    int n = 0;
    for (int i = 0; i < p->item_count; i++)
        n += pageShows(&p->items[i]) && p->items[i].kind == INK_PIXELS ? p->items[i].count : 0;
    return n;
}

static bool exportedPixels(char *out, size_t size)
{
    for (int i = 0; i < 3000; i++) {
        DIR *d = opendir(PICTURES);
        bool found = false;
        struct dirent *e;
        while (d && !found && (e = readdir(d))) {
            snprintf(out, size, PICTURES "/%s", e->d_name);
            size_t n = strlen(e->d_name);  // Not the file being written next to it, before its rename.
            found = n > 11 && !strcmp(e->d_name + n - 11, " pixels.png");
        }
        if (d)
            closedir(d);
        if (found)
            return true;
        frame();
    }
    return false;
}

static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    g_app.prefs.new_paper = PAPER_PIXEL16;
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled() && g_app.canvas.page.paper == PAPER_PIXEL16);
    g_app.prefs.tool = TOOL_PEN;
    g_app.prefs.smoothing = 3;  // None of it on cells.
    drag(5000, 5000, 3840 * 6 + 5000, 5000);  // Across a row: 7 cells.
    const InkItem *item = last();
    CHECK(item && item->kind == INK_PIXELS && item->count == 7 && item->color == toolColor(TOOL_PEN, g_app.prefs.pen_color));
    CHECK(item && item->points[0].x == 3840 + 1920 && item->points[0].r == 1920);
    // A shape: its line as cells.
    g_app.prefs.tool = TOOL_SHAPE;
    g_app.prefs.shape = 0;
    drag(5000, 3840 * 3 + 5000, 3840 * 3 + 5000, 3840 * 3 + 5000);
    item = last();
    CHECK(item && item->kind == INK_PIXELS && item->count == 4);
    // The eraser takes the cells it goes through, whatever its setting.
    g_app.prefs.tool = TOOL_ERASER;
    g_app.prefs.eraser_cuts = false;
    drag(3840 * 3 + 1920, 100, 3840 * 3 + 1920, 3840 * 5 - 100);  // Rows 0 to 4: a pen cell and a shape cell.
    CHECK(settled() && shownCells() == 7 + 4 - 2);
    canvasUndo(&g_app);
    CHECK(shownCells() == 11);
    // The picture at 1 pixel per cell, besides the large one.
    canvasExport(&g_app, false);
    char path[300];
    CHECK(exportedPixels(path, sizeof(path)));
    int w = 0, h = 0, channels;
    size_t size = 0;
    char *png = fileRead(path, 1 << 20, &size);
    unsigned char *px = png ? stbi_load_from_memory((unsigned char *)png, (int)size, &w, &h, &channels, 3) : NULL;
    uint32_t pen = toolColor(TOOL_PEN, g_app.prefs.pen_color);
    CHECK(px && w == 16 && h == 9);
    // The pen's 7 cells are row 1's columns 1 to 7 (y 5000 is in row 1), the shape's row 4's 1 to 4.
    int inked = 0;
    for (int i = 0; px && i < w * h; i++)
        inked += px[i * 3] != 255 || px[i * 3 + 1] != 255 || px[i * 3 + 2] != 255;
    CHECK(px && px[(1 * 16 + 1) * 3] == (pen >> 16 & 0xFF) && px[(1 * 16 + 7) * 3 + 2] == (pen & 0xFF));
    CHECK(px && px[(4 * 16 + 4) * 3] == (pen >> 16 & 0xFF) && px[(4 * 16 + 5) * 3] == 255);
    CHECK(px && px[0] == 255 && px[(2 * 16 + 1) * 3] == 255 && inked == 11);  // No grid, nothing else.
    stbi_image_free(px);
    free(png);
    // The marker fills cells too, in its own color (it drew a normal stroke over the cells, seen on the console).
    g_app.prefs.tool = TOOL_MARKER;
    drag(5000, 3840 * 6 + 1920, 3840 * 2 + 5000, 3840 * 6 + 1920);  // Row 6: 3 cells.
    item = last();
    CHECK(item && item->kind == INK_PIXELS && item->count == 3 &&
          item->color == toolColor(TOOL_MARKER, g_app.prefs.marker_color));
    CHECK(settled() && appFree(&g_app));
}

// Cells of a size in pixels of the page's picture (2 a point): as many across as fit, format 6 once a page has
// such a paper (older versions would show it blank, so they're told it's newer); older notebooks stay as they were.
static void cellSizes(void)
{
    static const Paper PAPERS[4] = {PAPER_PX8, PAPER_PX12, PAPER_PX16, PAPER_PX24};
    static const int PIXELS[4] = {8, 12, 16, 24};
    for (int i = 0; i < 4; i++) {
        Page page = pixelPage(PAPERS[i]);
        int side = pixelSide(&page);
        CHECK(pixelCellPixels(PAPERS[i]) == PIXELS[i] && pixelAcross(PAPERS[i]) == 0);
        CHECK(side == PIXELS[i] * INK_PT(1) / 2 && side % 2 == 0);
        CHECK(pixelColumns(&page) == 1920 / PIXELS[i] && pixelRows(&page) == 1080 / PIXELS[i]);
        InkPoint cell;
        CHECK(pixelCellAt(&page, (float)side * 3 + 1, 1, &cell) && cell.x == side * 3 + side / 2 && cell.r == side / 2);
        size_t size = 0;
        unsigned char *png = exportPixelsPng(&page, &size);
        int w = 0, h = 0, channels = 0;
        CHECK(png && stbi_info_from_memory(png, (int)size, &w, &h, &channels) && w == 1920 / PIXELS[i] &&
              h == 1080 / PIXELS[i]);
        free(png);
    }
    CHECK(pixelCellPixels(PAPER_PIXEL16) == 0 && pixelCellPixels(PAPER_DOTS) == 0);
    Page tiny = {.w = INK_PT(5), .h = INK_PT(5), .paper = PAPER_PX24};  // Smaller than a cell: no cells.
    CHECK(pixelSide(&tiny) == 0 && pixelColumns(&tiny) == 0);
    StoreError error;
    cutClean(FOLDER);
    Store *s = storeCreate(PATH, "Cells", SIZE_SCREEN, PAPER_PX12, 1000, &error);
    CHECK(s && storeFormat(s) == 6);
    storeClose(s);
    s = storeOpen(PATH, true, &error);
    NotebookInfo info;
    CHECK(s && storeLoadInfo(s, &info) && info.pages[0].paper == PAPER_PX12);
    if (s)
        notebookInfoFree(&info);
    storeClose(s);
    remove(PATH);
    s = storeCreate(PATH, "Old", SIZE_SCREEN, PAPER_PIXEL16, 1000, &error);
    CHECK(s && storeFormat(s) == 1 && storeBegin(s) && storeSetPaper(s, 1, PAPER_GRID) && storeCommit(s) &&
          storeFormat(s) == 1);  // Not for the papers older versions have.
    CHECK(storeBegin(s) && storeSetPaper(s, 1, PAPER_PX24) && storeCommit(s) && storeFormat(s) == 6);
    storeClose(s);
}

void testPixel(void)
{
    cells();
    lines();
    sharp();
    saved();
    cellSizes();
    inApp();
}
