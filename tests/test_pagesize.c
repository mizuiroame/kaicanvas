// SPDX-License-Identifier: AGPL-3.0-or-later
// Page sizes of one's own (pixels of the page's picture), the formats suggested, keeping the proportion, and
// cells of any size in pixels: what they make, what's saved, and that older notebooks and settings still open.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "check.h"
#include "cutdisk.h"
#include "export.h"
#include "helpers.h"
#include "pdf.h"
#include "inkview.h"
#include "pagesize.h"
#include "prefs.h"
#include "store.h"
#include "../third_party/stb_image.h"

#define FOLDER TMP_ROOT "/pagesize"
#define PATH FOLDER "/sized.kcv"

static void pixelsAndUnits(void)
{
    CHECK(pageUnits(1920) == INK_PT(960) && pagePx(INK_PT(960)) == 1920);
    CHECK(pagePx(INK_PT(595.28)) == 1191);  // A4's width, rounded.
    CHECK(pageClampPx(10) == PAGE_PX_MIN && pageClampPx(99999) == PAGE_PX_MAX && pageClampPx(777) == 777);
    CHECK(pageUnits(PAGE_PX_MIN) == PAGE_SIZE_MIN && pageUnits(PAGE_PX_MAX) <= PAGE_SIZE_MAX);
    CHECK(pageStepPx(1080, 1, 10) == 1090 && pageStepPx(1080, -1, 10) == 1070);
    CHECK(pageStepPx(1085, 1, 10) == 1090 && pageStepPx(1085, -1, 10) == 1080);  // To the next multiple.
    CHECK(pageStepPx(250, 1, 16) == 256 && pageStepPx(256, -1, 16) == 240);
    CHECK(pageStepPx(PAGE_PX_MIN, -1, 10) == PAGE_PX_MIN && pageStepPx(PAGE_PX_MAX, 1, 10) == PAGE_PX_MAX);
}

static void formats(void)
{
    int n = pageFormatCount();
    CHECK(n >= 10);
    int w, h;
    pageDimensions(SIZE_SCREEN, &w, &h);
    CHECK(pageFormatOf(w, h, PAPER_GRID) == 0);  // The screen first, whatever the paper.
    pageDimensions(SIZE_A4, &w, &h);
    int a4 = pageFormatOf(w, h, PAPER_PLAIN);
    CHECK(a4 > 0 && !strcmp(pageFormatAt(a4)->name, "A4"));
    pageDimensions(SIZE_LETTER, &w, &h);
    CHECK(pageFormatOf(w, h, PAPER_RULED) > 0);
    CHECK(pageFormatOf(pageUnits(1000), pageUnits(1000), PAPER_PLAIN) == -1);  // One's own.
    for (int i = 0; i < n; i++) {
        const PageFormat *f = pageFormatAt(i);
        CHECK(f->name && f->name[0]);
        CHECK(pagePx(f->w) >= PAGE_PX_MIN && pagePx(f->w) <= PAGE_PX_MAX);
        CHECK(pagePx(f->h) >= PAGE_PX_MIN && pagePx(f->h) <= PAGE_PX_MAX);
        Paper paper = f->cell ? paperCells(f->cell) : PAPER_DOTS;
        CHECK(pageFormatOf(f->w, f->h, paper) == i);
        if (f->cell) {  // Pixel art: whole cells, and only with their paper.
            CHECK(pagePx(f->w) % f->cell == 0 && pagePx(f->h) % f->cell == 0);
            CHECK(pageFormatOf(f->w, f->h, PAPER_PLAIN) != i);
        }
    }
    CHECK(pageFormatStep(-1, 1) == 0 && pageFormatStep(-1, -1) == n - 1);
    CHECK(pageFormatStep(0, -1) == n - 1 && pageFormatStep(n - 1, 1) == 0 && pageFormatStep(2, 1) == 3);
}

static void proportion(void)
{
    PageSizeEdit e = {pageUnits(1920), pageUnits(1080), true, 0, 0};
    pageSizeTakeRatio(&e);
    pageSizeSetSide(&e, true, 1280);
    CHECK(pagePx(e.w) == 1280 && pagePx(e.h) == 720);
    pageSizeSetSide(&e, false, 1080);
    CHECK(pagePx(e.w) == 1920 && pagePx(e.h) == 1080);
    pageSizeStepSide(&e, true, 1, PAGE_PX_STEP);
    CHECK(pagePx(e.w) == 1930 && pagePx(e.h) == 1086);  // 1930 * 9 / 16 = 1085.6.
    pageSizeSetSide(&e, true, 4000);  // The height would pass its limit too: both stay within.
    CHECK(pagePx(e.w) == PAGE_PX_MAX && pagePx(e.h) == 1152);
    pageSizeSetSide(&e, false, 50);
    CHECK(pagePx(e.h) == PAGE_PX_MIN && pagePx(e.w) == 256);
    e = (PageSizeEdit){pageUnits(144), pageUnits(2048), true, 0, 0};  // Tall: the width can't go lower.
    pageSizeTakeRatio(&e);
    pageSizeSetSide(&e, false, 1000);
    CHECK(pagePx(e.h) == 2048 && pagePx(e.w) == 144);
    e.keep = false;
    pageSizeSetSide(&e, true, 999);
    CHECK(pagePx(e.w) == 999 && pagePx(e.h) == 2048);  // Free: only that side.
    pageSizeStepSide(&e, false, -1, 16);
    CHECK(pagePx(e.h) == 2032 && pagePx(e.w) == 999);
}

static void cellPapers(void)
{
    CHECK(paperCells(8) == PAPER_PX8 && paperCells(24) == PAPER_PX24);  // The four suggested keep their numbers.
    Paper p13 = paperCells(13);
    CHECK(p13 == PAPER_CELLS_BASE + 13 && pixelCellPixels(p13) == 13 && pixelAcross(p13) == 0);
    CHECK(paperCells(1) == paperCells(PIXEL_CELL_MIN) && paperCells(9999) == paperCells(PIXEL_CELL_MAX));
    CHECK(paperValid(PAPER_PX24) && paperValid(p13) && !paperValid(-1) && !paperValid(PAPER_COUNT));
    CHECK(!paperValid(PAPER_CELLS_BASE) && !paperValid(PAPER_CELLS_BASE + PIXEL_CELL_MAX + 1));
    CHECK(paperStep(PAPER_PLAIN, -1) == PAPER_PX24 && paperStep(PAPER_PX24, 1) == PAPER_PLAIN);
    CHECK(paperStep(p13, 1) == PAPER_PX16 && paperStep(p13, -1) == PAPER_PX12);
    CHECK(paperStep(paperCells(5), -1) == PAPER_PIXEL64 && paperStep(paperCells(30), 1) == PAPER_PLAIN);
    CHECK(!strcmp(paperName(p13), "Pixels, cells of %d px"));
    char title[64];
    paperTitle(p13, title, sizeof(title));
    CHECK(!strcmp(title, "Pixels, cells of 13 px"));
    paperTitle(PAPER_GRID, title, sizeof(title));
    CHECK(!strcmp(title, "Grid"));
    // A page of one's own with cells of 13 px: whole cells, and a picture of one pixel each.
    Page page;
    pageInit(&page);
    page.w = pageUnits(13 * 20 + 5), page.h = pageUnits(13 * 11), page.paper = p13;
    CHECK(pixelSide(&page) == 13 * PIXEL_UNITS_PER_PX && pixelColumns(&page) == 20 && pixelRows(&page) == 11);
    size_t size = 0;
    unsigned char *png = exportPixelsPng(&page, &size);
    int w = 0, h = 0, channels = 0;
    CHECK(png && stbi_info_from_memory(png, (int)size, &w, &h, &channels) && w == 20 && h == 11);
    free(png);
    int ew, eh;
    exportSize(&page, &ew, &eh);
    CHECK(ew == 13 * 20 + 5 && eh == 13 * 11);  // The picture is the size chosen, pixel for pixel.
    pageFree(&page);
}

// Made with a size of one's own, saved, read back; cells of any size make it format 6, a size alone doesn't.
static void saved(void)
{
    StoreError error;
    cutClean(FOLDER);
    Store *s = storeCreateSized(PATH, "Sized", pageUnits(1000), pageUnits(700), PAPER_GRID, 1, &error);
    CHECK(s && storeFormat(s) == 1);  // KaiCanvas 1.0 reads it as it is.
    NotebookInfo info;
    CHECK(s && storeLoadInfo(s, &info) && info.pages[0].w == pageUnits(1000) && info.pages[0].h == pageUnits(700));
    if (s)
        notebookInfoFree(&info);
    CHECK(s && storeBegin(s) && storeSetPaper(s, 1, paperCells(13)) && storeCommit(s) && storeFormat(s) == 6);
    storeClose(s);
    s = storeOpen(PATH, true, &error);
    CHECK(s && storeLoadInfo(s, &info) && info.pages[0].paper == paperCells(13));
    if (s)
        notebookInfoFree(&info);
    storeClose(s);
    remove(PATH);
    CHECK(!storeCreateSized(PATH, "Small", pageUnits(100), pageUnits(700), PAPER_GRID, 1, &error));
    CHECK(!storeCreateSized(PATH, "Big", pageUnits(700), PAGE_SIZE_MAX + 1, PAPER_GRID, 1, &error));
}

static void settings(void)
{
    Prefs p;
    prefsDefaults(&p);
    int w, h;
    pageDimensions(SIZE_SCREEN, &w, &h);
    CHECK(p.new_w == w && p.new_h == h && p.new_paper == PAPER_PLAIN && !p.new_keep);
    cutClean(FOLDER);
    const char *file = FOLDER "/settings.txt";
    FILE *f = fopen(file, "w");  // KaiCanvas 1.0's: a size by its number.
    if (f) {
        fputs("new_size = 1\nnew_paper = 9\n# end\n", f);
        fclose(f);
    }
    CHECK(prefsLoad(&p, file));
    pageDimensions(SIZE_A4, &w, &h);
    CHECK(p.new_w == w && p.new_h == h && p.new_paper == PAPER_PX12);
    p.new_w = pageUnits(333), p.new_h = pageUnits(444), p.new_paper = paperCells(13), p.new_keep = true;
    CHECK(prefsSave(&p, file));
    Prefs q;
    prefsDefaults(&q);
    CHECK(prefsLoad(&q, file) && q.new_w == p.new_w && q.new_h == p.new_h && q.new_paper == p.new_paper && q.new_keep);
    f = fopen(file, "w");  // Out of the limits, or a paper that isn't: the defaults stay.
    if (f) {
        fprintf(f, "new_w = %d\nnew_h = 5\nnew_paper = %d\n# end\n", PAGE_SIZE_MAX * 2, PAPER_CELLS_BASE + 1);
        fclose(f);
    }
    prefsDefaults(&q);
    CHECK(prefsLoad(&q, file) && q.new_w == pageUnits(1920) && q.new_h == pageUnits(1080) && q.new_paper == PAPER_PLAIN);
}

// Pages of sizes of one's own, left as PDFs with the CPU's pictures of them for make pdfcheck: a tall one on
// cells of 17 px, filled cells among strokes, and a narrow one on a grid.
static void forPdfCheck(void)
{
    static const struct {
        int w, h, cell;
        Paper paper;
        const char *name;
    } PAGES[] = {{918, 1600, 17, PAPER_PLAIN, "sized_cells"}, {333, 777, 0, PAPER_GRID, "sized_grid"}};
    mkdir(TMP_ROOT "/pdfcheck", 0777);
    for (int k = 0; k < 2; k++) {
        Page p;
        pageInit(&p);
        p.w = pageUnits(PAGES[k].w), p.h = pageUnits(PAGES[k].h);
        p.paper = PAGES[k].cell ? paperCells(PAGES[k].cell) : PAGES[k].paper;
        for (int i = 1; i <= 12; i++) {
            InkItem item = strokeItem(i, 30);
            for (int j = 0; j < item.count; j++)  // Into the page, whatever its size.
                item.points[j].x %= p.w, item.points[j].y = (item.points[j].y * 3) % p.h;
            item.box = inkBoxOf(item.points, item.count);
            CHECK(pageAdd(&p, item, i));
        }
        InkPoint cells[64];
        int n = pixelSide(&p) ? pixelLine(&p, 1000, 2000, (float)p.w - 1000, (float)p.h - 2000, cells, 0, 64) : 0;
        if (n) {
            InkItem item = {.id = 100, .kind = INK_PIXELS, .color = 0x1F4FD8, .width = 1, .count = n};
            item.points = malloc((size_t)n * sizeof(InkPoint));
            memcpy(item.points, cells, (size_t)n * sizeof(InkPoint));
            item.box = inkBoxOf(item.points, n);
            CHECK(pageAdd(&p, item, 100));
        }
        char pdf[128], png[128];
        snprintf(pdf, sizeof(pdf), TMP_ROOT "/pdfcheck/%s.pdf", PAGES[k].name);
        snprintf(png, sizeof(png), TMP_ROOT "/pdfcheck/%s.png", PAGES[k].name);
        PdfDoc *d = pdfBegin(pdf, PAGES[k].name);
        bool written = d && pdfAddPage(d, &p);
        written = pdfEnd(d) && written;
        CHECK(written && exportPage(&p, png));
        pageFree(&p);
    }
}

void testPageSize(void)
{
    pixelsAndUnits();
    formats();
    proportion();
    cellPapers();
    saved();
    settings();
    forPdfCheck();
}
