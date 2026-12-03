// SPDX-License-Identifier: AGPL-3.0-or-later
// The CPU's ink: coverage, composition, paper, tiles; and traces played onto
// a page, against the reference checksums below (the golden pictures).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "fileio.h"
#include "gesture.h"
#include "inkcpu.h"
#include "ktrace.h"
#include "stroke.h"
#include "tiles.h"
#include "viewport.h"

#define W 320
#define H 180

static uint32_t g_pixels[W * H];
static uint8_t g_mask[W * H];
static const InkTarget TARGET = {g_pixels, W, H, W, g_mask};
static const InkView ONE = {0, 0, 1.0f / 64};  // A pixel per point.

static uint32_t at(int x, int y)
{
    return g_pixels[y * W + x] & 0xFFFFFF;
}

static Page plainPage(Paper paper)
{
    Page p;
    pageInit(&p);
    p.w = W * 64, p.h = H * 64, p.paper = paper;
    return p;
}

static void capsuleCoverage(void)
{
    Page page = plainPage(PAPER_PLAIN);
    inkCpuPaper(&TARGET, ONE, &page);
    CHECK(at(0, 0) == PAPER_COLOR);
    InkPoint line[2] = {{20 * 64, 50 * 64, 5 * 64}, {100 * 64, 50 * 64, 5 * 64}};
    inkCpuStroke(&TARGET, ONE, INK_PEN, 0xFF0000, line, 2);  // Red: 0x0000FF in memory's order.
    CHECK(at(60, 49) == 0x0000FF && at(60, 50) == 0x0000FF && at(60, 45) == 0x0000FF);
    CHECK(at(60, 44) == PAPER_COLOR && at(60, 55) == PAPER_COLOR);  // Its edge is exactly at 45 and 55.
    CHECK(at(13, 50) == PAPER_COLOR && at(16, 50) == 0x0000FF);     // Its round end.
    InkPoint cone[2] = {{20 * 64, 120 * 64, 2 * 64}, {120 * 64, 120 * 64, 20 * 64}};
    inkCpuStroke(&TARGET, ONE, INK_PEN, 0x000000, cone, 2);
    CHECK(at(22, 110) == PAPER_COLOR && at(118, 104) == 0 && at(70, 111) == 0 && at(70, 107) == PAPER_COLOR);
    for (int i = 0; i < W * H; i++)
        if (g_mask[i]) {
            CHECK(g_mask[i] == 0);  // Left clean for the next one.
            break;
        }
    InkPoint off[2] = {{-5000000, -5000000, 64}, {-4000000, 4000000, 64}};
    inkCpuStroke(&TARGET, ONE, INK_PEN, 0, off, 2);  // Off the picture: nothing, and no harm.
    InkPoint dot[1] = {{200 * 64, 20 * 64, 10 * 64}};
    inkCpuStroke(&TARGET, ONE, INK_PEN, 0x00FF00, dot, 1);
    CHECK(at(200, 20) == 0x00FF00 && at(212, 20) == PAPER_COLOR);
}

// A highlighter that crosses itself isn't darker there; two strokes of it are.
static void highlighter(void)
{
    Page page = plainPage(PAPER_PLAIN);
    inkCpuPaper(&TARGET, ONE, &page);
    InkPoint cross[4] = {{10 * 64, 90 * 64, 320}, {200 * 64, 90 * 64, 320}, {100 * 64, 10 * 64, 320}, {100 * 64, 160 * 64, 320}};
    inkCpuStroke(&TARGET, ONE, INK_HIGHLIGHTER, 0xFFE040, cross, 4);
    CHECK(at(50, 90) == 0x40E0FF && at(100, 90) == 0x40E0FF);
    InkPoint over[2] = {{10 * 64, 90 * 64, 320}, {200 * 64, 90 * 64, 320}};
    inkCpuStroke(&TARGET, ONE, INK_HIGHLIGHTER, 0xFFE040, over, 2);
    CHECK(at(50, 90) == 0x10C5FF);  // 0x40 * 0x40 / 255, 0xE0 * 0xE0 / 255.
    inkCpuStroke(&TARGET, ONE, INK_PEN, 0x000000, over, 2);
    inkCpuStroke(&TARGET, ONE, INK_HIGHLIGHTER, 0xFFE040, over, 2);
    CHECK(at(50, 90) == 0);  // Black ink shows through.
}

static void papers(void)
{
    for (int i = 0; i < PAPER_COUNT; i++) {
        Page page = plainPage((Paper)i);
        inkCpuPaper(&TARGET, ONE, &page);
        int inked = 0;
        for (int k = 0; k < W * H; k++)
            inked += (g_pixels[k] & 0xFFFFFF) != PAPER_COLOR;
        int most = i >= PAPER_PIXEL8 ? W * H * 9 / 10 : W * H / 2;  // 64 cells across: a line every 5 pixels here.
        CHECK(i == PAPER_PLAIN ? inked == 0 : inked > 100 && inked < most);
        CHECK(paperName((Paper)i) && paperName((Paper)i)[0]);
    }
    // Where a part begins doesn't change the lines: the same pixels from another origin.
    Page page = plainPage(PAPER_GRID);
    inkCpuPaper(&TARGET, ONE, &page);
    uint32_t whole = at(100, 90), line = at(5, 14);
    inkCpuPaper(&TARGET, (InkView){50 * 64, 40 * 64, 1.0f / 64}, &page);
    CHECK(at(50, 50) == whole && line != PAPER_COLOR);
    Page tiny = plainPage(PAPER_DOTS);
    tiny.w = PAGE_SIZE_MAX, tiny.h = PAGE_SIZE_MAX;
    InkPoint out[64];
    uint32_t color;
    CHECK(paperPoints(&tiny, (InkBox){0, 0, tiny.w, tiny.h}, out, 64, &color) == 64);  // Never more than asked.
}

void testRender(void)
{
    capsuleCoverage();
    highlighter();
    papers();
}

// --- Traces ---

// Draws a trace's touches on a page as the app does: the gestures, the view, the builder. per_frame: samples per frame.
static void playTrace(const KTrace *t, Page *page, int per_frame)
{
    Gesture g;
    GestureOptions options = {0};
    StrokeBuilder s;
    Viewport v;
    StrokeStyle style = {INK_PT(3), 50, true};
    gestureReset(&g);
    strokeInit(&s);
    viewportSet(&v, 0, 0, 1280, 720, (float)page->w, (float)page->h);
    InkPoint tail[STROKE_TAIL_MAX];
    for (int i = 0; i < t->count; i++) {
        const KTraceEvent *e = &t->events[i];
        GestureSample sample = {.time_ns = e->us * 1000, .count = e->count};
        for (int k = 0; k < e->count; k++)
            sample.touches[k] = (GestureTouch){e->touches[k].id, e->touches[k].x, e->touches[k].y};
        GestureEvent ge = gestureFeed(&g, &options, &sample);
        float x, y;
        viewportToPage(&v, ge.x, ge.y, &x, &y);
        if (ge.kind == GESTURE_BEGIN)
            strokeBegin(&s, &style, x, y);
        else if (ge.kind == GESTURE_MOVE)
            strokeAdd(&s, x, y);
        else if (ge.kind == GESTURE_CANCEL)
            strokeCancel(&s);
        if (ge.kind == GESTURE_END) {
            strokeEnd(&s);
            InkItem item = {.id = page->item_count + 1, .kind = page->item_count % 3 ? INK_PEN : INK_HIGHLIGHTER,
                            .color = page->item_count % 3 ? 0x1A2B7Cu : 0xFFE97Au, .width = (uint16_t)style.width,
                            .points = s.points, .count = s.count, .box = inkBoxOf(s.points, s.count)};
            InkItem copy;
            if (inkItemCopy(&copy, &item))
                CHECK(pageAdd(page, copy, copy.id));
        }
        if (i % per_frame == 0)
            strokeTail(&s, tail);
    }
    strokeFree(&s);
}

static uint32_t checksum(const uint32_t *pixels, int count)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < count; i++)
        h = (h ^ (pixels[i] & 0xFFFFFF)) * 16777619u;
    return h;
}

static void writePpm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        unsigned char rgb[3] = {g_pixels[i] & 0xFF, g_pixels[i] >> 8 & 0xFF, g_pixels[i] >> 16 & 0xFF};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

// The picture's mean difference with its golden, 0 to 255: the compiler's rounding may move an edge a little.
static double goldenDifference(const char *path)
{
    size_t size = 0, want = (size_t)W * H * 3;
    char *data = fileRead(path, want + 64, &size);
    double sum = 1e9;
    if (data && size > want) {
        const unsigned char *rgb = (const unsigned char *)data + size - want;
        sum = 0;
        for (int i = 0; i < W * H * 3; i++)
            sum += abs((int)rgb[i] - (int)(g_pixels[i / 3] >> (8 * (i % 3)) & 0xFF));
    }
    free(data);
    return sum / (double)want;
}

static void goldenTrace(const char *name, int strokes)
{
    static const int PER_FRAME[3] = {8, 4, 2};
    char path[128], golden[128], made[128];
    snprintf(path, sizeof(path), "traces/%s.ktrace", name);
    snprintf(golden, sizeof(golden), "traces/%s.ppm", name);
    snprintf(made, sizeof(made), "build/%s.ppm", name);
    size_t size = 0;
    char *text = fileRead(path, 4 << 20, &size);
    KTrace t = {0};
    CHECK(text && ktraceParse(text, size, &t));
    free(text);
    uint32_t sums[3] = {0};
    for (int f = 0; f < 3; f++) {
        Page page;
        pageInit(&page);
        page.paper = PAPER_RULED;
        pageDimensions(SIZE_SCREEN, &page.w, &page.h);
        playTrace(&t, &page, PER_FRAME[f]);
        CHECK(page.item_count == strokes);
        inkCpuPage(&TARGET, (InkView){0, 0, (float)W / (float)page.w}, &page);
        sums[f] = checksum(g_pixels, W * H);
        pageFree(&page);
    }
    CHECK(sums[0] == sums[1] && sums[1] == sums[2]);  // 30, 60 and 120 frames per second: the same picture.
    writePpm(made);
    double difference = goldenDifference(golden);
    if (difference >= 0.02)
        printf("%s: differs %.3f from its golden (%s)\n", name, difference, made);
    CHECK(difference < 0.02);
    ktraceFree(&t);
}

// --- Tiles ---

static uint64_t g_clock;

static uint64_t tick(void)
{
    return g_clock += 1000000;
}

static void addScribble(Page *page, int64_t id, int x, int y)
{
    InkItem item = {.id = id, .kind = id % 2 ? INK_PEN : INK_HIGHLIGHTER, .color = 0x204080, .width = 200, .count = 30};
    item.points = malloc(30 * sizeof(InkPoint));
    for (int i = 0; i < 30; i++)
        item.points[i] = (InkPoint){x + i * 60, y + (i % 7) * 90, (uint16_t)(60 + i)};
    item.box = inkBoxOf(item.points, 30);
    CHECK(pageAdd(page, item, id));
}

static void tilesKeepUp(void)
{
    static TileCache c;
    static const float AREA[4] = {0, 0, 1920, 1080};
    Page page;
    pageInit(&page);
    pageDimensions(SIZE_SCREEN, &page.w, &page.h);
    for (int i = 1; i <= 50; i++)
        addScribble(&page, i, i * 1000, i * 500);
    tilesInit(&c);
    InkView view = {0, 0, 1920.0f / (float)page.w};
    tilesShow(&c, &page, view, 1, AREA, true, tick, 2000000);
    CHECK(c.rendered >= 1 && c.missing > 0);  // Only what fits in the time,
    int frames = 1;
    while (c.missing > 0 && frames++ < 100)
        tilesShow(&c, &page, view, 1, AREA, true, tick, 2000000);
    CHECK(c.missing == 0);  // and in the end all of it: 4 x 3 tiles.
    tilesShow(&c, &page, view, 1, AREA, true, tick, 2000000);
    CHECK(c.rendered == 0);
    addScribble(&page, 51, 2000, 2000);
    tilesAdd(&c, &page, pageFind(&page, 51));
    tilesShow(&c, &page, view, 1, AREA, true, tick, 2000000);
    CHECK(c.rendered == 0);  // Drawn onto the tiles it had, not made again.
    // The tile with the stroke added equals one made whole.
    static uint32_t added[TILE_PIXELS * TILE_PIXELS], whole[TILE_PIXELS * TILE_PIXELS];
    const TileSlot *first = NULL;
    for (int i = 0; i < TILES_MAX; i++)
        if (c.slots[i].valid && c.slots[i].tx == 0 && c.slots[i].ty == 0)
            first = &c.slots[i];
    InkTile *fresh = inkTileNew();
    CHECK(first && fresh && inkTileRead(first->tile, added));
    CHECK(inkTileRender(fresh, (InkView){0, 0, view.scale}, &page, 0) && inkTileRead(fresh, whole));
    CHECK(!memcmp(added, whole, sizeof(added)));
    inkTileFree(fresh);
    InkBox box;
    pageUndo(&page, &box);
    tilesStale(&c, box);
    tilesShow(&c, &page, view, 1, AREA, true, tick, 1000000000);
    CHECK(c.rendered >= 1 && c.rendered <= 2 && c.missing == 0);
    // While zooming nothing is made; when it settles, what's shown is.
    InkView closer = {10000, 10000, view.scale * 2.3f};
    tilesShow(&c, &page, closer, 1, AREA, false, tick, 1000000000);
    CHECK(c.rendered == 0);
    tilesShow(&c, &page, closer, 1, AREA, true, tick, 1000000000);
    CHECK(c.rendered > 0 && c.missing == 0);
    addScribble(&page, 60, 12000, 12000);
    tilesAdd(&c, &page, pageFind(&page, 60));
    // Every place of a big zoom: more tiles than there are slots.
    for (int i = 0; i < 80; i++) {
        InkView far = {(float)(i % 10) * 6000, (float)(i / 10) * 4000, view.scale * 10};
        tilesShow(&c, &page, far, 2, AREA, true, tick, 1000000000000ull);
        CHECK(c.missing == 0);
    }
    tilesForget(&c);
    tilesShow(&c, &page, (InkView){1e7f, 1e7f, view.scale}, 1, AREA, true, tick, 1000000);
    CHECK(c.rendered == 0);  // Nowhere near the page.
    tilesFree(&c);
    inkDrawExit();
    pageFree(&page);
}

void testTiles(void)
{
    goldenTrace("handwriting", 11);
    goldenTrace("pinch-and-palm", 3);
    tilesKeepUp();
}
