// SPDX-License-Identifier: AGPL-3.0-or-later
// The pen's brushes (brush.c, inkcpu.c, store_data.c, pdf_content.c): the
// pencil's grain and the soft edge fixed to the page, the marker's ink letting
// what's under it through, the nib's width by direction, and their strokes
// saved as format 5 only when one is drawn; older notebooks open as they were.
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "brush.h"
#include "export.h"
#include "layers.h"
#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "inkcpu.h"
#include "pdf.h"
#include "pdf_private.h"
#include "store.h"

#define FOLDER TMP_ROOT "/brush"
#define W 64
#define H 32

static uint32_t g_pixels[W * H];
static uint8_t g_mask[W * H];

static void names(void)
{
    CHECK(!strcmp(brushName(BRUSH_PEN), "Pen") && !strcmp(brushName(BRUSH_CALLIGRAPHY), "Calligraphy"));
    CHECK(!strcmp(brushName((Brush)99), "Pen") && !strcmp(brushName((Brush)-1), "Pen"));
    CHECK(brushKind(BRUSH_PEN) == INK_PEN && brushKind(BRUSH_CALLIGRAPHY) == INK_PEN);
    CHECK(brushKind(BRUSH_PENCIL) == INK_PENCIL && brushKind(BRUSH_MARKER) == INK_MARKER && brushKind(BRUSH_SOFT) == INK_SOFT);
    CHECK(brushSpeedWidth(BRUSH_PENCIL, false) && !brushSpeedWidth(BRUSH_MARKER, true));
    CHECK(!brushSpeedWidth(BRUSH_CALLIGRAPHY, true) && brushSpeedWidth(BRUSH_PEN, true) && !brushSpeedWidth(BRUSH_SOFT, false));
}

static void shapes(void)
{
    // The nib: thin up to the right, full down to the right, never under 1.
    InkPoint along[2] = {{0, 1000, 100}, {1000, 0, 100}}, across[2] = {{0, 0, 100}, {1000, 1000, 100}};
    InkPoint level[2] = {{0, 0, 100}, {1000, 0, 100}}, dot[1] = {{5, 5, 100}}, tiny[2] = {{0, 0, 1}, {9, 9, 1}};
    brushNib(along, 2);
    brushNib(across, 2);
    brushNib(level, 2);
    brushNib(dot, 1);
    brushNib(tiny, 2);
    CHECK(along[0].r == 20 && along[1].r == 20 && across[0].r == 100 && across[1].r == 100);
    CHECK(level[0].r == 77 && dot[0].r == 68 && tiny[0].r == 1);
    // The grain: within 0.45..1, the same at the same place, changing over a few grains, smooth.
    float low = 1, high = 0, jump = 0;
    for (int y = 0; y < 400; y += 4)
        for (int x = -400; x < 400; x += 4) {
            float g = brushGrain((float)x, (float)y), next = brushGrain((float)x + 1, (float)y);
            low = g < low ? g : low;
            high = g > high ? g : high;
            jump = next - g > jump ? next - g : g - next > jump ? g - next : jump;
        }
    CHECK(low >= 0.45f && high <= 1.0f && high - low > 0.3f && jump < 0.05f);
    CHECK(brushGrain(123.5f, 77.25f) == brushGrain(123.5f, 77.25f));
    CHECK(brushSoft(0, 10) == 1 && brushSoft(10, 10) == 0 && brushSoft(12, 10) == 0 && brushSoft(0, 0) == 0);
    CHECK(brushSoft(2, 10) > brushSoft(5, 10) && brushSoft(5, 10) > brushSoft(8, 10));
}

static unsigned red(int x, int y)
{
    return g_pixels[y * W + x] & 0xFF;  // 0xAABBGGRR.
}

static void stroke(InkKind kind, const InkPoint *points, int count)
{
    InkTarget t = {g_pixels, W, H, W, g_mask};
    memset(g_pixels, 0xFF, sizeof(g_pixels));
    memset(g_mask, 0, sizeof(g_mask));
    inkCpuStroke(&t, (InkView){0, 0, 1.0f / 64}, kind, 0x000000, points, count);
}

// Black strokes on white: the red channel is how much of the paper is left.
static void drawn(void)
{
    InkPoint bar[2] = {{256, 1024, 512}, {3800, 1024, 512}};
    stroke(INK_PEN, bar, 2);
    CHECK(red(30, 16) == 0 && red(30, 4) == 255);
    stroke(INK_PENCIL, bar, 2);
    unsigned lightest = 0, darkest = 255;
    for (int x = 8; x < 56; x++) {
        lightest = red(x, 16) > lightest ? red(x, 16) : lightest;
        darkest = red(x, 16) < darkest ? red(x, 16) : darkest;
    }
    CHECK(darkest < 40 && lightest > darkest + 30 && lightest <= 141);  // Grain: never under 45 %.
    stroke(INK_SOFT, bar, 2);
    CHECK(red(30, 16) < 30 && red(30, 12) > red(30, 16) + 40 && red(30, 9) > red(30, 12) && red(30, 4) == 255);
    stroke(INK_MARKER, bar, 2);
    unsigned once = red(30, 16);
    CHECK(once > 40 && once < 90);  // 75 %.
    InkPoint cross[4] = {{256, 1024, 512}, {3800, 1024, 512}, {1920, 0, 512}, {1920, 2000, 512}};
    InkTarget t = {g_pixels, W, H, W, g_mask};
    inkCpuStroke(&t, (InkView){0, 0, 1.0f / 64}, INK_MARKER, 0x000000, cross + 2, 2);
    CHECK(red(30, 16) < once && red(30, 4) == once);  // Over itself: darker.
}

static void stored(void)
{
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    const char *path = FOLDER "/b.kcv";
    StoreError error;
    Store *s = storeCreate(path, "Brushes", SIZE_SCREEN, PAPER_PLAIN, 1, &error);
    NotebookInfo info;
    CHECK(s && storeLoadInfo(s, &info));
    int64_t page = info.pages[0].id;
    InkItem pen = strokeItem(1, 8), pencil = strokeItem(2, 8), soft = strokeItem(3, 8), marker = strokeItem(5, 8);
    pen.kind = INK_PEN, pencil.kind = INK_PENCIL, soft.kind = INK_SOFT, marker.kind = INK_MARKER;
    CHECK(storeBegin(s) && storeAdd(s, page, &pen, 1) && storeCommit(s) && storeFormat(s) == 1);
    CHECK(storeBegin(s) && storeAdd(s, page, &pencil, 2) && storeAdd(s, page, &soft, 3) && storeAdd(s, page, &marker, 4) &&
          storeCommit(s) && storeFormat(s) == 5);
    Page p;
    CHECK(storeLoadPage(s, page, &p) && p.item_count == 4);
    CHECK(p.items[1].kind == INK_PENCIL && p.items[2].kind == INK_SOFT && p.items[3].kind == INK_MARKER);
    CHECK(p.items[1].count == 8 && !memcmp(p.items[1].points, pencil.points, 8 * sizeof(InkPoint)));
    PdfDoc *pdf = pdfBegin(FOLDER "/b.pdf", "Brushes");
    CHECK(pdf && pdfAddPage(pdf, &p) && pdfEnd(pdf));
    size_t size = 0;
    char *bytes = fileRead(FOLDER "/b.pdf", 1 << 24, &size);
    CHECK(bytes && memmem(bytes, size, "/B1 << /ca 0.75 /CA 0.75 >> /B2 << /ca 0.72 /CA 0.72 >> /S1", 54));
    free(bytes);
    pageFree(&p);
    inkItemFree(&pen);
    inkItemFree(&pencil);
    inkItemFree(&soft);
    inkItemFree(&marker);
    notebookInfoFree(&info);
    storeClose(s);
    s = storeOpen(path, true, &error);
    CHECK(s && storeFormat(s) == 5);
    storeClose(s);
}

// A stroke of each brush, as PDF operators: the marker's and the pencil's inks, the soft brush's four rings.
static void exported(void)
{
    InkItem items[3] = {strokeItem(1, 6), strokeItem(2, 6), strokeItem(3, 6)};
    items[0].kind = INK_MARKER, items[1].kind = INK_PENCIL, items[2].kind = INK_SOFT;
    Page p = {.w = 38080, .h = 53888, .items = items, .item_count = 3};
    layersDefault(&p.layers);
    PdfGlyphs glyphs = {0};
    Buf b = {.ok = true};
    pdfPageContent(&b, &glyphs, &p);
    bufAdd(&b, "", 1);
    const char *text = (const char *)b.data;
    CHECK(b.ok && strstr(text, "q /B1 gs\n") && strstr(text, "q /B2 gs\n"));
    const char *one = text ? strstr(text, "q /S1 gs\n") : NULL, *four = one ? strstr(one, "q /S4 gs\n") : NULL;
    CHECK(one && four && strstr(one, "q /S2 gs\n") < strstr(one, "q /S3 gs\n") && strstr(one, " Q\n") < four);
    free(b.data);
    for (int i = 0; i < 3; i++)
        inkItemFree(&items[i]);
}

// A page with a stroke of each brush, left with its PNG for make pdfcheck (pdfcheck.sh draws it with poppler).
static InkItem brushWave(int64_t id, InkKind kind, uint32_t color, int y, int r, bool nib)
{
    InkItem item = {.id = id, .kind = kind, .color = color, .count = 40};
    item.points = malloc(40 * sizeof(InkPoint));
    for (int i = 0; i < 40; i++)
        item.points[i] = (InkPoint){INK_PT(60) + i * 1000, y + (i % 2) * 1500, (uint16_t)r};
    if (nib)
        brushNib(item.points, item.count);
    item.width = (uint16_t)(r * 2);
    item.box = inkBoxOf(item.points, item.count);
    return item;
}

static void forPdfCheck(void)
{
    Page p;
    pageInit(&p);
    p.w = INK_PT(595), p.h = INK_PT(842), p.paper = PAPER_RULED;
    pageAdd(&p, brushWave(1, INK_PENCIL, 0x202020, INK_PT(100), INK_PT(3), false), 1);
    pageAdd(&p, brushWave(2, INK_MARKER, 0x1F4FD8, INK_PT(200), INK_PT(6), false), 2);
    pageAdd(&p, brushWave(3, INK_MARKER, 0xD92D2D, INK_PT(215), INK_PT(6), false), 3);
    pageAdd(&p, brushWave(4, INK_SOFT, 0x1E8A3E, INK_PT(320), INK_PT(10), false), 4);
    pageAdd(&p, brushWave(5, INK_PEN, 0x1B1B1F, INK_PT(440), INK_PT(5), true), 5);
    mkdir(TMP_ROOT "/pdfcheck", 0777);
    PdfDoc *d = pdfBegin(TMP_ROOT "/pdfcheck/brushes.pdf", "Brushes");
    bool written = d && pdfAddPage(d, &p);
    written = pdfEnd(d) && written;
    CHECK(written && exportPage(&p, TMP_ROOT "/pdfcheck/brushes.png"));
    pageFree(&p);
}

static bool sameItem(const InkItem *a, const InkItem *b)
{
    return a->id == b->id && a->kind == b->kind && a->color == b->color && a->count == b->count &&
           a->layer == b->layer && a->deleted_op == b->deleted_op &&
           (a->kind == INK_TEXT ? !strcmp(a->text, b->text)
                                : !memcmp(a->points, b->points, (size_t)a->count * sizeof(InkPoint)));
}

// Notebooks of an older format: 0.1.1's (format 1) and one with layers (format 4) open as they were, and become
// format 5 only with the first brush stroke, in the same transaction; what was in them stays.
static void olderNotebooks(void)
{
    const char *old = FOLDER "/old.kcv", *layered = FOLDER "/layered.kcv";
    CHECK(fileCopy("fixtures/nb-456723C6.kcv", old));
    StoreError error;
    Store *s = storeCreate(layered, "Layers", SIZE_SCREEN, PAPER_PLAIN, 1, &error);
    NotebookInfo info;
    CHECK(s && storeLoadInfo(s, &info));
    Layers before, after;
    layersDefault(&before);
    after = before;
    InkItem pen = strokeItem(1, 5);
    CHECK(layersInsertAbove(&after, 0, 1) && storeBegin(s) && storeAdd(s, info.pages[0].id, &pen, 1) &&
          storeSetLayers(s, info.pages[0].id, &before, &after, 2) && storeCommit(s) && storeFormat(s) == 4);
    inkItemFree(&pen);
    notebookInfoFree(&info);
    storeClose(s);
    const char *paths[2] = {old, layered};
    const int formats[2] = {1, 4};
    for (int k = 0; k < 2; k++) {
        s = storeOpen(paths[k], true, &error);
        CHECK(s && error == STORE_OK && storeFormat(s) == formats[k] && storeLoadInfo(s, &info));
        int64_t page = info.pages[0].id;
        Page was, now;
        CHECK(storeLoadPage(s, page, &was));
        InkItem pencil = strokeItem(info.next_item, 7);
        pencil.kind = INK_PENCIL;
        CHECK(storeBegin(s) && storeAdd(s, page, &pencil, info.next_op) && storeCommit(s) && storeFormat(s) == 5);
        CHECK(storeLoadPage(s, page, &now) && now.item_count == was.item_count + 1);
        CHECK(now.items[now.item_count - 1].kind == INK_PENCIL && now.layers.count == was.layers.count);
        for (int i = 0; i < was.item_count && i < now.item_count; i++)  // The rest, as it was.
            CHECK(sameItem(&was.items[i], &now.items[i]));
        pageFree(&was);
        pageFree(&now);
        inkItemFree(&pencil);
        notebookInfoFree(&info);
        storeClose(s);
        s = storeOpen(paths[k], true, &error);
        CHECK(s && storeFormat(s) == 5);
        if (s)
            storeClose(s);
    }
}

void testBrush(void)
{
    names();
    shapes();
    drawn();
    stored();
    exported();
    forPdfCheck();
    olderNotebooks();
}
