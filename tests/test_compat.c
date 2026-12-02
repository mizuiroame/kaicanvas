// SPDX-License-Identifier: AGPL-3.0-or-later
// A notebook written by KaiCanvas 0.1.1's own saver (fixtures/nb-456723C6.kcv,
// made from the v0.1.1 tag): this version reads it as it was, pages, strokes,
// erased ones and their history, and goes on writing to it.
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "saver.h"
#include "store.h"

#define FOLDER TMP_ROOT "/compat"
#define NOTEBOOK "nb-456723C6"
#define FIXTURE "fixtures/" NOTEBOOK ".kcv"  // From tests/, where they run.

// What 0.1.1 itself read back from it, page by page (gen_fixture.c, built from the v0.1.1 tag).
static const struct {
    int64_t id;
    int items, shown, ops, position;
    uint64_t digest;
} PAGES[2] = {
    {1, 30, 27, 32, 31, 4190412390483954992ull},
    {2, 12, 12, 12, 12, 6585179313960598360ull},
};

static void readsAsItWas(const char *path)
{
    StoreError error = STORE_OK;
    Store *s = storeOpen(path, true, &error);
    NotebookInfo info = {0};
    CHECK(s && error == STORE_OK && storeLoadInfo(s, &info));
    CHECK(info.page_count == 2 && !strcmp(info.title, "Física: ondas 波") && info.last_page == 2);
    for (int i = 0; i < info.page_count && i < 2; i++) {
        Page p;
        CHECK(info.pages[i].id == PAGES[i].id && storeLoadPage(s, info.pages[i].id, &p));
        CHECK(p.item_count == PAGES[i].items && pageShown(&p) == PAGES[i].shown && p.op_count == PAGES[i].ops &&
              p.op_position == PAGES[i].position && pageDigest(&p) == PAGES[i].digest);
        pageFree(&p);
    }
    CHECK(info.page_count < 1 || info.pages[0].paper == PAPER_RULED);
    notebookInfoFree(&info);
    if (s)
        storeClose(s);
}

static bool waitFor(SaverResultKind kind, SaverResult *out)
{
    for (int i = 0; i < 2000; i++) {
        while (saverPoll(out)) {
            if (out->kind == kind)
                return true;
            saverResultFree(out);
        }
        struct timespec t = {0, 5000000};
        nanosleep(&t, NULL);
    }
    return false;
}

// Through the saver, as the app opens it: listed with its title, opened, drawn on, saved as pictures.
static void usedByTheApp(void)
{
    SaverResult r;
    CHECK(saverStart(FOLDER "/notebooks"));
    saverScan(false);
    CHECK(waitFor(SAVER_LIST, &r) && r.list.count == 1 && !strcmp(r.list.entries[0].title, "Física: ondas 波") &&
          r.list.entries[0].page_count == 2 && r.list.entries[0].error == STORE_OK);
    saverResultFree(&r);
    saverOpen(NOTEBOOK, 1796090000);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK && r.info.page_count == 2);
    saverResultFree(&r);
    saverLoadPage(1);
    CHECK(waitFor(SAVER_PAGE, &r) && r.error == STORE_OK && pageShown(&r.page) == 27);
    saverResultFree(&r);
    InkItem item = strokeItem(31, 20);
    CHECK(saverAdd(1, &item, 33, 1796090001));  // After its own ids: the next ones 0.1.1 left.
    inkItemFree(&item);
    saverExport(0);
    CHECK(waitFor(SAVER_EXPORTED, &r) && r.error == STORE_OK && r.count == 2 && !strcmp(r.file, "Fisica_ ondas p1.png"));
    saverClose();
    CHECK(waitFor(SAVER_CLOSED, &r));
    saverOpen(NOTEBOOK, 1796090002);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK);
    saverResultFree(&r);
    saverLoadPage(1);
    CHECK(waitFor(SAVER_PAGE, &r) && r.error == STORE_OK && pageShown(&r.page) == 28);
    saverResultFree(&r);
    CHECK(saverStop());
}

void testCompat(void)
{
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    mkdir(FOLDER "/notebooks", 0777);
    const char *copy = FOLDER "/notebooks/" NOTEBOOK ".kcv";
    CHECK(fileCopy(FIXTURE, copy));
    readsAsItWas(copy);
    usedByTheApp();
}
