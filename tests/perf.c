// SPDX-License-Identifier: AGPL-3.0-or-later
// Times on the PC, for an idea of what grows and how: none of them is the console's.
#include <math.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "helpers.h"
#include "inkcpu.h"
#include "library.h"
#include "stroke.h"
#include "tiles.h"

#define FOLDER "/tmp/kaicanvas_perf"
#define PATH FOLDER "/nb-00000001.kcv"
#define STROKES 3000

int g_failures, g_checks;

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

static double since(const char *what, double start, double per)
{
    double ms = now() - start;
    printf("%-52s %9.2f ms", what, ms);
    if (per > 1)
        printf("  (%.3f ms each)", ms / per);
    printf("\n");
    return now();
}

static void storage(Page *page)
{
    StoreError error;
    double t = now();
    Store *s = storeCreate(PATH, "Perf", SIZE_SCREEN, PAPER_RULED, 1, &error);
    storeBegin(s);
    for (int i = 0; i < STROKES; i++)
        CHECK(storeAdd(s, 1, &page->items[i], i + 1));
    storeCommit(s);
    t = since("save 3000 strokes of 60 points, one commit", t, 1);
    for (int i = 1; i <= 100; i++) {
        InkItem item = strokeItem(STROKES + i, 60);
        CHECK(storeBegin(s) && storeAdd(s, 1, &item, STROKES + i) && storeCommit(s));
        inkItemFree(&item);
    }
    t = since("100 commits of a stroke (PC's disk)", t, 100);
    Page loaded;
    CHECK(storeLoadPage(s, 1, &loaded));
    t = since("load the page", t, 1);
    pageFree(&loaded);
    storeClose(s);
    s = storeOpen(PATH, true, &error);
    t = since("open with integrity_check", t, 1);
    CHECK(storeBackup(s, FOLDER "/nb-00000001.bak1"));
    t = since("backup", t, 1);
    storeClose(s);
    struct stat st;
    CHECK(stat(PATH, &st) == 0);
    printf("file: %.2f MB\n", (double)st.st_size / 1048576.0);
    char name[64];
    for (int i = 2; i <= 50; i++) {
        snprintf(name, sizeof(name), FOLDER "/nb-%08X.kcv", (unsigned)i);
        storeClose(storeCreate(name, "One of many", SIZE_A4, PAPER_PLAIN, i, &error));
    }
    LibraryList list;
    t = now();
    libraryScan(FOLDER, &list);
    since("list 50 notebooks", t, 50);
    CHECK(list.count == 50);
    libraryListFree(&list);
}

static void drawing(Page *page)
{
    static uint32_t pixels[512 * 512];
    static uint8_t mask[512 * 512];
    InkTarget target = {pixels, 512, 512, 512, mask};
    double t = now();
    inkCpuPage(&target, (InkView){0, 0, 512.0f / (float)page->w}, page);
    t = since("CPU: a tile with the whole page", t, 1);
    inkCpuPage(&target, (InkView){0, 0, 1920.0f / (float)page->w}, page);
    since("CPU: a tile at 1080p", t, 1);
    int64_t ids[STROKES];
    int touched = 0;
    t = now();
    for (int i = 0; i < 240; i++)
        touched += pageTouched(page, (float)i * 200, (float)i * 100, (float)i * 200 + 200, (float)i * 100 + 100, 400, ids, STROKES);
    since("eraser: 240 samples over 3000 strokes", t, 240);
    printf("touched %d\n", touched);
    StrokeBuilder s;
    StrokeStyle style = {128, 50, true};
    strokeInit(&s);
    InkPoint tail[STROKE_TAIL_MAX];
    t = now();
    for (int k = 0; k < 100; k++) {
        strokeBegin(&s, &style, 0, 0);
        for (int i = 1; i < 1000; i++) {
            strokeAdd(&s, (float)i * 40, 3000 * sinf((float)i / 20));
            strokeTail(&s, tail);
        }
        strokeEnd(&s);
    }
    since("builder: 100 strokes of 1000 samples", t, 100000);
    strokeFree(&s);
}

int main(void)
{
    Page page;
    pageInit(&page);
    pageDimensions(SIZE_SCREEN, &page.w, &page.h);
    page.paper = PAPER_RULED;
    for (int i = 1; i <= STROKES; i++)
        CHECK(pageLoadItem(&page, strokeItem(i, 60)));
    storage(&page);
    drawing(&page);
    pageFree(&page);
    return g_failures ? 1 : 0;
}
