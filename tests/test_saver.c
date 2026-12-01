// SPDX-License-Identifier: AGPL-3.0-or-later
// The saver's thread: what's drawn is saved without the app waiting, and a card that fails loses nothing.
#include <string.h>
#include <time.h>

#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "saver.h"

#define FOLDER TMP_ROOT "/saver"

static void sleepMs(int ms)
{
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

// The next result of that kind (others are dropped), waiting for it. False after 10 seconds.
static bool waitFor(SaverResultKind kind, SaverResult *out)
{
    for (int i = 0; i < 2000; i++) {
        while (saverPoll(out)) {
            if (out->kind == kind)
                return true;
            saverResultFree(out);
        }
        sleepMs(5);
    }
    printf("saver: no result %d\n", (int)kind);
    return false;
}

static bool waitSaved(void)
{
    for (int i = 0; i < 2000; i++) {
        if (saverState() == SAVER_ALL_SAVED)
            return true;
        sleepMs(5);
    }
    return false;
}

static void addStrokes(int64_t page, int64_t first, int count)
{
    for (int i = 0; i < count; i++) {
        InkItem item = strokeItem(first + i, 30);
        CHECK(saverAdd(page, &item, first + i + (first > 20 ? 100 : 0), 100));
        inkItemFree(&item);
    }
}

static int shownOnPage(int64_t page)
{
    SaverResult r;
    saverLoadPage(page);
    if (!waitFor(SAVER_PAGE, &r))
        return -1;
    int n = r.error == STORE_OK ? pageShown(&r.page) : -1;
    saverResultFree(&r);
    return n;
}

static void drawsAndComesBack(char *name)
{
    SaverResult r;
    cutClean(FOLDER);
    CHECK(saverStart(FOLDER));
    saverCreate("First", SIZE_SCREEN, PAPER_GRID, 50);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK && r.info.page_count == 1);
    strcpy(name, r.name);
    saverResultFree(&r);
    addStrokes(1, 1, 20);
    CHECK(saverState() != SAVER_ERROR);
    const int64_t two[2] = {3, 4};
    CHECK(saverErase(1, two, 2, 21, 101) && saverUndo(1, 21, 102) && saverRedo(1, 21, 103));
    CHECK(saverAddPage(2, 1, INK_PT(960), INK_PT(540), PAPER_PLAIN, 104) && saverSetPaper(2, PAPER_DOTS, 105));
    CHECK(saverSetTitle("Renamed", 106) && saverSetLastPage(2));
    CHECK(shownOnPage(1) == 18);
    CHECK(waitSaved());
    saverClose();
    CHECK(waitFor(SAVER_CLOSED, &r));
    saverScan(false);
    CHECK(waitFor(SAVER_LIST, &r) && r.list.count == 1 && !strcmp(r.list.entries[0].title, "Renamed") &&
          r.list.entries[0].page_count == 2 && r.list.entries[0].modified == 106);
    CHECK(r.list.entries[0].thumb.pixels && r.list.entries[0].thumb.w == 256 && r.list.entries[0].thumb.h == 144);
    saverResultFree(&r);
    CHECK(saverStop());
    CHECK(saverStop());  // Again: nothing.
}

static void openedAgain(const char *name)
{
    SaverResult r;
    CHECK(saverStart(FOLDER));
    saverOpen(name, 200);
    CHECK(waitFor(SAVER_OPENED, &r) && r.info.last_page == 2 && r.info.next_item == 21 && r.has_backup);
    CHECK(r.info.pages[1].paper == PAPER_DOTS);
    saverResultFree(&r);
    CHECK(shownOnPage(1) == 18 && shownOnPage(77) == -1);
    CHECK(saverDeletePage(2, 201));
    // Stopping saves what's pending without waiting for its group.
    addStrokes(1, 21, 5);
    addStrokes(1, 26, 5);
    CHECK(saverStop());
    CHECK(saverStart(FOLDER));
    saverOpen(name, 300);
    CHECK(waitFor(SAVER_OPENED, &r) && r.info.page_count == 1);
    saverResultFree(&r);
    CHECK(shownOnPage(1) == 28);
    saverOpen("nb-FFFFFFFF", 300);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_MISSING);
    saverResultFree(&r);
    CHECK(saverStop());
}

static void libraryJobs(const char *name)
{
    SaverResult r;
    saverStart(FOLDER);
    saverDuplicate(name, "Copy", 400);
    CHECK(waitFor(SAVER_CHANGED, &r) && r.error == STORE_OK);
    saverRename(name, "Other name", 401);
    CHECK(waitFor(SAVER_CHANGED, &r) && r.error == STORE_OK);
    saverRename("nb-FFFFFFFF", "x", 401);
    CHECK(waitFor(SAVER_CHANGED, &r) && r.error == STORE_MISSING);
    saverScan(false);
    CHECK(waitFor(SAVER_LIST, &r) && r.list.count == 2);
    for (int i = 0; i < r.list.count; i++)
        CHECK(!strcmp(r.list.entries[i].title, strcmp(r.list.entries[i].name, name) ? "Copy" : "Other name"));
    saverResultFree(&r);
    saverTrash(name);
    CHECK(waitFor(SAVER_CHANGED, &r) && r.error == STORE_OK);
    saverScan(true);
    CHECK(waitFor(SAVER_LIST, &r) && r.trash && r.list.count == 1);
    saverResultFree(&r);
    saverUntrash(name);
    CHECK(waitFor(SAVER_CHANGED, &r) && r.error == STORE_OK);
    saverTrash(name);
    saverDelete(name);
    CHECK(waitFor(SAVER_CHANGED, &r) && waitFor(SAVER_CHANGED, &r) && r.error == STORE_OK);
    saverRestore("nb-FFFFFFFF");
    CHECK(waitFor(SAVER_RESTORED, &r) && r.error != STORE_OK);
    CHECK(saverStop());
}

// The card fills up while drawing: it's told, nothing is lost, and when there's room it's saved.
static void fullCard(void)
{
    SaverResult r;
    cutClean(FOLDER);
    saverStart(FOLDER);
    saverCreate("Full", SIZE_SCREEN, PAPER_PLAIN, 1);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK);
    char name[LIBRARY_NAME_MAX];
    strcpy(name, r.name);
    saverResultFree(&r);
    addStrokes(1, 1, 3);
    CHECK(waitSaved());
    cutFullAfter(6000);
    addStrokes(1, 4, 50);
    CHECK(waitFor(SAVER_FAILING, &r) && r.error == STORE_FULL && saverState() == SAVER_ERROR);
    addStrokes(1, 54, 10);  // Drawing goes on.
    cutFullAfter(-1);
    CHECK(waitFor(SAVER_SAVED, &r) && waitSaved());
    CHECK(shownOnPage(1) == 63);
    // Full until the end: the app is told that something was lost, and the file is as it was last saved.
    cutFullAfter(0);
    addStrokes(1, 64, 5);
    CHECK(!saverStop());
    cutFullAfter(-1);
    saverStart(FOLDER);
    saverOpen(name, 10);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK);
    saverResultFree(&r);
    CHECK(shownOnPage(1) == 63);
    CHECK(saverStop());
}

static void damagedOffersBackup(void)
{
    SaverResult r;
    cutClean(FOLDER);
    saverStart(FOLDER);
    saverCreate("Damaged", SIZE_SCREEN, PAPER_PLAIN, 1);
    CHECK(waitFor(SAVER_OPENED, &r));
    char name[LIBRARY_NAME_MAX], path[LIBRARY_PATH_MAX];
    strcpy(name, r.name);
    saverResultFree(&r);
    addStrokes(1, 1, 8);
    saverClose();
    CHECK(waitFor(SAVER_CLOSED, &r));
    saverOpen(name, 5);  // Its first backup is made now.
    CHECK(waitFor(SAVER_OPENED, &r) && r.has_backup);
    saverResultFree(&r);
    saverClose();
    CHECK(waitFor(SAVER_CLOSED, &r));
    libraryPath(FOLDER, name, path, sizeof(path));
    size_t size;
    char *data = fileRead(path, 1 << 24, &size);
    memset(data + 4096, 0x77, size - 4096);
    fileReplace(path, data, size);
    free(data);
    saverOpen(name, 6);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_DAMAGED && r.has_backup);
    saverResultFree(&r);
    saverRestore(name);
    CHECK(waitFor(SAVER_RESTORED, &r) && r.error == STORE_OK && !strcmp(r.name, name));
    saverOpen(name, 7);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK);
    saverResultFree(&r);
    CHECK(shownOnPage(1) == 8);
    CHECK(saverStop());
}

static void withoutThread(void)
{
    InkItem item = strokeItem(1, 2);
    SaverResult r;
    CHECK(!saverAdd(1, &item, 1, 1) && !saverUndo(1, 1, 1) && !saverErase(1, NULL, 0, 1, 1) && !saverPoll(&r));
    inkItemFree(&item);
    saverStart(FOLDER);
    addStrokes(1, 1, 2);  // No notebook open: nowhere to save them, and it doesn't hang.
    CHECK(saverStop());
}

void testSaver(void)
{
    char name[LIBRARY_NAME_MAX];
    int refused = cutDoubleOpens();
    drawsAndComesBack(name);
    openedAgain(name);
    libraryJobs(name);
    fullCard();
    damagedOffersBackup();
    withoutThread();
    CHECK(cutDoubleOpens() == refused);
}
