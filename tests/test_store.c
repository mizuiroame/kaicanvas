// SPDX-License-Identifier: AGPL-3.0-or-later
// A notebook's file: what's saved is what comes back, and nothing in a
// damaged or hostile file does harm.
#include <stdlib.h>
#include <string.h>

#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "sqlite3.h"
#include "store.h"

#define FOLDER TMP_ROOT "/store"
#define PATH FOLDER "/nb-00000001.kcv"

static Store *freshNotebook(void)
{
    StoreError error;
    cutClean(FOLDER);
    Store *s = storeCreate(PATH, "Notes", SIZE_SCREEN, PAPER_RULED, 1000, &error);
    CHECK(s && error == STORE_OK);
    return s;
}

static void createdAndReopened(void)
{
    StoreError error;
    Store *s = freshNotebook();
    CHECK(storeCreate(PATH, "Again", SIZE_A4, PAPER_PLAIN, 1, &error) == NULL);  // Never over another.
    NotebookInfo info;
    CHECK(storeLoadInfo(s, &info) && !strcmp(info.title, "Notes") && info.page_count == 1 && info.modified == 1000);
    CHECK(info.pages[0].paper == PAPER_RULED && info.next_item == 1 && info.next_op == 1 && info.next_page == 2);
    notebookInfoFree(&info);
    CHECK(storeSetTitle(s, "Matemáticas 日本\n\x01\xFF cont"));
    CHECK(storeSetNumber(s, "last_page", 1) && storeSetPaper(s, 1, PAPER_DOTS));
    storeClose(s);
    s = storeOpen(PATH, true, &error);
    CHECK(s && storeLoadInfo(s, &info) && !strcmp(info.title, "Matemáticas 日本 cont") && info.last_page == 1 &&
          info.pages[0].paper == PAPER_DOTS);
    notebookInfoFree(&info);
    char longer[400];
    memset(longer, 'x', sizeof(longer));
    memcpy(longer + 125, "é", 2);  // Would be cut in the middle: left out whole.
    longer[399] = 0;
    CHECK(storeSetTitle(s, longer) && storeLoadInfo(s, &info) && strlen(info.title) == 127);
    notebookInfoFree(&info);
    storeClose(s);
    CHECK(storeOpen(FOLDER "/nb-none.kcv", true, &error) == NULL && error == STORE_MISSING);
}

static void pagesInOrder(void)
{
    Store *s = freshNotebook();
    NotebookInfo info;
    CHECK(storeAddPage(s, 2, 1, INK_PT(595), INK_PT(842), PAPER_GRID) && storeAddPage(s, 3, 1, INK_PT(600), INK_PT(600), PAPER_PLAIN));
    CHECK(storeLoadInfo(s, &info) && info.page_count == 3 && info.pages[1].id == 3 && info.pages[2].id == 2);
    notebookInfoFree(&info);
    InkItem item = strokeItem(1, 20);
    CHECK(storeAdd(s, 3, &item, 1));
    inkItemFree(&item);
    CHECK(storeDeletePage(s, 3) && storeLoadInfo(s, &info) && info.page_count == 2 && info.pages[1].id == 2 &&
          info.next_item == 1 && info.next_op == 1);
    notebookInfoFree(&info);
    Page page;
    CHECK(!storeLoadPage(s, 3, &page) && storeLastError(s) == STORE_DAMAGED);
    CHECK(storeDeletePage(s, 1) && storeDeletePage(s, 2) && !storeLoadInfo(s, &info));  // No pages: not a notebook.
    storeClose(s);
}

// The same random operations on a page in memory and on its file must leave the same.
static void memoryAndFileAgree(void)
{
    Store *s = freshNotebook();
    StoreError error;
    Page page;
    CHECK(storeLoadPage(s, 1, &page));
    int64_t next_item = 1, next_op = 1;
    srand(42);
    for (int i = 0; i < 1600; i++) {
        int what = rand() % 10;
        InkBox box;
        int64_t ids[8];
        if (what < 5) {
            InkItem item = strokeItem(next_item++, 1 + rand() % 40);
            CHECK(storeAdd(s, 1, &item, next_op) && pageAdd(&page, item, next_op));
            next_op++;
        } else if (what < 6 && page.item_count > 0) {
            int n = 0;
            for (int k = 0; k < 3; k++) {
                InkItem *it = &page.items[rand() % page.item_count];
                if (pageShows(it) && (n == 0 || ids[n - 1] < it->id))
                    ids[n++] = it->id;
            }
            if (n > 0) {
                CHECK(storeErase(s, 1, ids, n, next_op) && pageErase(&page, ids, n, next_op));
                next_op++;
            }
        } else if (what < 8 && pageCanUndo(&page)) {
            CHECK(storeUndo(s, 1, page.ops[page.op_position - 1].id) && pageUndo(&page, &box));
        } else if (pageCanRedo(&page)) {
            CHECK(storeRedo(s, 1, page.ops[page.op_position].id) && pageRedo(&page, &box));
        }
        if (i % 100 == 99) {  // Closed and opened again: the same page, with its history.
            storeClose(s);
            s = storeOpen(PATH, true, &error);
            Page again;
            CHECK(s && storeLoadPage(s, 1, &again));
            CHECK(pageDigest(&again) == pageDigest(&page));
            pageFree(&again);
        }
    }
    CHECK(page.op_count > 200);
    storeClose(s);
    pageFree(&page);
}

static void historyTrimmedInFile(void)
{
    Store *s = freshNotebook();
    Page page, again;
    storeLoadPage(s, 1, &page);
    storeBegin(s);
    int64_t op = 1;
    for (int i = 1; i <= PAGE_HISTORY + 60; i++) {
        InkItem item = strokeItem(i, 3);
        storeAdd(s, 1, &item, op);
        CHECK(pageAdd(&page, item, op++));
        if (i % 10 == 0) {
            int64_t id = i - 5;
            CHECK(storeErase(s, 1, &id, 1, op) && pageErase(&page, &id, 1, op));
            op++;
        }
    }
    CHECK(storeCommit(s) && storeLoadPage(s, 1, &again) && pageDigest(&again) == pageDigest(&page));
    CHECK(again.op_count == PAGE_HISTORY && again.item_count < PAGE_HISTORY + 60);
    pageFree(&again);
    pageFree(&page);
    storeClose(s);
}

static void rollsBack(void)
{
    Store *s = freshNotebook();
    Page page;
    InkItem item = strokeItem(1, 10);
    CHECK(storeBegin(s) && storeAdd(s, 1, &item, 1));
    CHECK(!storeAdd(s, 99, &item, 2));  // The same id.
    storeRollback(s);
    storeRollback(s);  // Nothing to take back: no harm.
    CHECK(storeLoadPage(s, 1, &page) && page.item_count == 0 && page.op_count == 0);
    pageFree(&page);
    CHECK(!storeUndo(s, 1, 5) && !storeRedo(s, 1, 5) && !storeErase(s, 1, NULL, 0, 3));
    inkItemFree(&item);
    storeClose(s);
}

static void copiesAndThumbs(void)
{
    Store *s = freshNotebook();
    StoreError error;
    InkItem item = strokeItem(1, 100);
    CHECK(storeAdd(s, 1, &item, 1));
    inkItemFree(&item);
    uint16_t pixels[6] = {1, 2, 3, 4, 5, 6};
    Thumb thumb = {3, 2, pixels}, back;
    CHECK(!storeLoadThumb(s, &back) && storeSetThumb(s, &thumb) && storeLoadThumb(s, &back) && back.w == 3 &&
          back.pixels[5] == 6);
    free(back.pixels);
    int refused = cutDoubleOpens();
    CHECK(storeBackup(s, FOLDER "/nb-00000001.bak1") && storeBackup(s, FOLDER "/nb-00000001.bak1"));
    CHECK(storeCopyTo(s, FOLDER "/nb-00000002.kcv", "Copy", 2000));
    CHECK(cutDoubleOpens() == refused);  // The open file was never opened again.
    CHECK(!fileExists(FOLDER "/nb-00000002.kcv.part") && !fileExists(FOLDER "/nb-00000002.kcv.part-journal"));
    storeClose(s);
    s = storeOpen(FOLDER "/nb-00000002.kcv", true, &error);
    NotebookInfo info;
    Page page;
    CHECK(s && storeLoadInfo(s, &info) && !strcmp(info.title, "Copy") && info.modified == 2000);
    CHECK(storeLoadPage(s, 1, &page) && page.item_count == 1 && page.items[0].count == 100);
    pageFree(&page);
    notebookInfoFree(&info);
    CHECK(!storeBackup(s, FOLDER "/no/such/folder.bak"));
    storeClose(s);
}

void testStore(void)
{
    createdAndReopened();
    pagesInOrder();
    memoryAndFileAgree();
    historyTrimmedInFile();
    rollsBack();
    copiesAndThumbs();
}

// --- Hostile and damaged files ---

// A good notebook with something done to it by SQL, then opened and read whole.
static StoreError afterSql(const char *sql, bool *loaded)
{
    StoreError error;
    Store *s = freshNotebook();
    for (int i = 1; i <= 3; i++) {
        InkItem item = strokeItem(i, 30);
        storeAdd(s, 1, &item, i);
        inkItemFree(&item);
    }
    storeClose(s);
    sqlite3 *db = NULL;
    CHECK(sqlite3_open(PATH, &db) == SQLITE_OK);
    char *message = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &message) != SQLITE_OK)
        printf("afterSql: %s: %s\n", sql, message);
    sqlite3_free(message);
    sqlite3_close(db);
    s = storeOpen(PATH, true, &error);
    *loaded = false;
    if (!s)
        return error;
    NotebookInfo info;
    Page page;
    if (storeLoadInfo(s, &info)) {
        *loaded = storeLoadPage(s, info.pages[0].id, &page);
        if (*loaded)
            pageFree(&page);
        notebookInfoFree(&info);
    }
    error = *loaded ? STORE_OK : storeLastError(s);
    storeClose(s);
    return error;
}

static void hostileSql(void)
{
    static const struct {
        const char *sql;
        StoreError error;
    } CASES[] = {
        {"SELECT 1", STORE_OK},
        {"CREATE TRIGGER t AFTER INSERT ON items BEGIN DELETE FROM ops; END", STORE_FOREIGN},
        {"CREATE VIEW v AS SELECT 1", STORE_FOREIGN},
        {"CREATE TABLE other(a)", STORE_FOREIGN},
        {"DROP INDEX ops_page", STORE_FOREIGN},
        {"ALTER TABLE items ADD COLUMN extra", STORE_FOREIGN},
        {"PRAGMA user_version=7", STORE_NEWER},
        {"PRAGMA user_version=6", STORE_OK},  // Format 6 (1.1: cells of a size, pictures): this version's own.
        {"PRAGMA user_version=5", STORE_OK},  // Format 5 (brushes).
        {"PRAGMA user_version=4", STORE_OK},  // Format 4 (layers).
        {"PRAGMA user_version=3", STORE_OK},  // Format 3 (pixel art).
        {"INSERT INTO meta VALUES('layers 1', x'010200006400000100640003616263')", STORE_OK},
        {"INSERT INTO meta VALUES('layers 1', x'010200006400000000640000')", STORE_DAMAGED},  // Twice id 0.
        {"INSERT INTO meta VALUES('layers 1', x'0100')", STORE_DAMAGED},
        {"INSERT INTO meta VALUES('layers 1', 'text')", STORE_DAMAGED},
        {"INSERT INTO meta VALUES('layers 1', x'01010000FF0000')", STORE_DAMAGED},  // 255 %.
        {"INSERT INTO meta VALUES('layers 99', x'0100')", STORE_OK},  // Another page's.
        {"UPDATE items SET kind=5 WHERE id=2", STORE_OK},  // A pencil's (format 5).
        {"UPDATE items SET kind=7 WHERE id=2", STORE_OK},  // A soft brush's.
        {"UPDATE items SET kind=8 WHERE id=2", STORE_DAMAGED},
        {"UPDATE items SET layer=70000", STORE_DAMAGED},
        {"UPDATE items SET layer=-1", STORE_DAMAGED},
        {"UPDATE items SET layer=3", STORE_OK},  // A layer the page doesn't have: not drawn, kept.
        {"UPDATE ops SET kind=4, items_before=x'0100', items_after=x'0100' WHERE id=2", STORE_DAMAGED},
        {"UPDATE ops SET kind=4, items_before=x'01010000640000', items_after=x'01010000640000' WHERE id=2", STORE_OK},
        {"PRAGMA user_version=2", STORE_OK},  // Format 2 (texts).
        {"PRAGMA user_version=0", STORE_FOREIGN},
        {"PRAGMA application_id=7", STORE_FOREIGN},
        {"UPDATE pages SET w=0", STORE_DAMAGED},
        {"UPDATE pages SET h=1000000000000", STORE_DAMAGED},
        {"UPDATE pages SET w=-5000", STORE_DAMAGED},
        {"DELETE FROM pages", STORE_DAMAGED},
        {"UPDATE pages SET paper=99", STORE_OK},  // Plain, then.
        {"UPDATE items SET data=zeroblob(3000000) WHERE id=2", STORE_DAMAGED},
        {"UPDATE items SET data='text' WHERE id=2", STORE_DAMAGED},
        {"UPDATE items SET kind=9", STORE_DAMAGED},
        {"UPDATE items SET width=0", STORE_DAMAGED},
        {"UPDATE items SET width=99999999", STORE_DAMAGED},
        {"UPDATE items SET id=-id", STORE_DAMAGED},
        {"UPDATE items SET id=9223372036854775807 WHERE id=3", STORE_DAMAGED},
        {"UPDATE ops SET id=9223372036854775807 WHERE id=3", STORE_DAMAGED},
        {"UPDATE ops SET kind=5", STORE_DAMAGED},
        {"UPDATE ops SET items_after=NULL", STORE_DAMAGED},
        {"UPDATE ops SET items_after=zeroblob(4)", STORE_DAMAGED},
        {"UPDATE ops SET items_after=x'010000000000000000000080'", STORE_DAMAGED},
        {"UPDATE items SET x0=99999999, y1=-5", STORE_OK},  // The saved box is never believed.
        {"UPDATE items SET deleted_op=12345", STORE_OK},
        {"UPDATE meta SET value=zeroblob(100) WHERE key='title'", STORE_OK},
        {"DELETE FROM meta", STORE_OK},
        {"INSERT INTO meta VALUES('thumb', x'FFFFFFFF00')", STORE_OK},
        {"WITH RECURSIVE n(i) AS (SELECT 10 UNION ALL SELECT i+1 FROM n WHERE i<2100) "
         "INSERT INTO pages(id,pos,w,h,paper) SELECT i,i,10000,10000,0 FROM n", STORE_DAMAGED},
        {"WITH RECURSIVE n(i) AS (SELECT 10 UNION ALL SELECT i+1 FROM n WHERE i<51000) "
         "INSERT INTO items(id,page,z,kind,color,width,x0,y0,x1,y1,data) SELECT i,1,i,1,0,64,0,0,0,0,x'0101000002' FROM n",
         STORE_TOO_BIG},
    };
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); i++) {
        bool loaded;
        StoreError error = afterSql(CASES[i].sql, &loaded);
        if (error != CASES[i].error || loaded != (error == STORE_OK))
            printf("hostile: %s: error %d, expected %d\n", CASES[i].sql, (int)error, (int)CASES[i].error);
        CHECK(error == CASES[i].error && loaded == (error == STORE_OK));
        CHECK(fileExists(PATH));  // Whatever it is, it stays.
    }
}

static void readEverything(const char *path)
{
    StoreError error;
    for (int check = 0; check < 2; check++) {
        Store *s = storeOpen(path, check, &error);
        NotebookInfo info;
        Thumb thumb;
        if (s && storeLoadInfo(s, &info)) {
            for (int i = 0; i < info.page_count && i < 5; i++) {
                Page page;
                if (storeLoadPage(s, info.pages[i].id, &page))
                    pageFree(&page);
            }
            if (storeLoadThumb(s, &thumb))
                free(thumb.pixels);
            InkItem item = strokeItem(info.next_item, 5);
            storeAdd(s, info.pages[0].id, &item, info.next_op);  // Writing to it may fail, not crash.
            inkItemFree(&item);
            notebookInfoFree(&info);
        }
        storeClose(s);
    }
}

// Bytes changed, the file cut short: never a crash or a hang (the sanitizers and the time limit watch).
static void damagedBytes(void)
{
    Store *s = freshNotebook();
    for (int i = 1; i <= 60; i++) {
        InkItem item = strokeItem(i, 60);
        storeAdd(s, 1, &item, i);
        inkItemFree(&item);
    }
    storeClose(s);
    size_t size = 0;
    char *good = fileRead(PATH, 16 << 20, &size);
    char *bad = malloc(size);
    srand(5);
    for (int round = 0; good && round < 400; round++) {
        memcpy(bad, good, size);
        size_t length = round % 4 == 0 ? (size_t)rand() % size : size;
        for (int k = round % 4 == 0 ? 0 : 1 + rand() % 12; k > 0; k--)
            bad[(size_t)rand() % (round % 2 ? size : 200)] = (char)rand();
        fileRemove(PATH "-journal");
        fileReplace(FOLDER "/nb-damaged.kcv", bad, length);
        fileRemove(FOLDER "/nb-damaged.kcv-journal");
        readEverything(FOLDER "/nb-damaged.kcv");
        CHECK(fileExists(FOLDER "/nb-damaged.kcv"));
    }
    free(bad);
    free(good);
}

void testStoreHostile(void)
{
    hostileSql();
    damagedBytes();
}
