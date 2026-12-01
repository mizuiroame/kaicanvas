// SPDX-License-Identifier: AGPL-3.0-or-later
// The app's thread and the saver's at once, for ThreadSanitizer: drawing,
// undoing, loading pages, opening and closing notebooks without waiting.
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "helpers.h"
#include "saver.h"

#define FOLDER "/tmp/kaicanvas_tsan"

int g_failures, g_checks;

static bool waitFor(SaverResultKind kind, SaverResult *out)
{
    for (int i = 0; i < 20000; i++) {
        while (saverPoll(out)) {
            if (out->kind == kind)
                return true;
            saverResultFree(out);
        }
        struct timespec t = {0, 1000000};
        nanosleep(&t, NULL);
    }
    return false;
}

static void draw(int64_t first)
{
    for (int i = 0; i < 40; i++) {
        InkItem item = strokeItem(first + i, 40);
        CHECK(saverAdd(1, &item, first + i, 1));
        inkItemFree(&item);
        if (i % 10 == 9)
            CHECK(saverUndo(1, first + i, 1) && saverRedo(1, first + i, 1));
        if (i % 15 == 0)
            saverFlush();
        (void)saverState();
    }
}

int main(void)
{
    SaverResult r;
    mkdir(FOLDER, 0777);
    for (int round = 0; round < 10; round++) {
        CHECK(saverStart(FOLDER));
        saverCreate("Race", SIZE_SCREEN, PAPER_GRID, 1);
        CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK);
        char name[LIBRARY_NAME_MAX];
        strcpy(name, r.name);
        saverResultFree(&r);
        draw(1);
        saverLoadPage(1);
        draw(101);
        CHECK(waitFor(SAVER_PAGE, &r) && pageShown(&r.page) == 40);
        saverResultFree(&r);
        saverClose();
        saverOpen(name, 2);
        saverLoadPage(1);
        CHECK(waitFor(SAVER_PAGE, &r) && pageShown(&r.page) == 80);
        saverResultFree(&r);
        draw(201);
        saverScan(false);
        CHECK(waitFor(SAVER_LIST, &r) && r.list.count == round + 1);
        saverResultFree(&r);
        CHECK(saverStop());
    }
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
