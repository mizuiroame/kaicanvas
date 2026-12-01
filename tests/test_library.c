// SPDX-License-Identifier: AGPL-3.0-or-later
// The notebooks' folder: listed, trashed, backed up, restored.
#include <stdlib.h>
#include <string.h>

#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "library.h"

#define FOLDER TMP_ROOT "/library"
#define DAY (24 * 3600)

static void makeNotebook(const char *name, const char *title, int strokes)
{
    char path[LIBRARY_PATH_MAX];
    StoreError error;
    CHECK(libraryPath(FOLDER, name, path, sizeof(path)));
    Store *s = storeCreate(path, title, SIZE_A4, PAPER_PLAIN, 500, &error);
    CHECK(s != NULL);
    for (int i = 1; i <= strokes; i++) {
        InkItem item = strokeItem(i, 20);
        storeAdd(s, 1, &item, i);
        inkItemFree(&item);
    }
    storeClose(s);
}

static int strokesIn(const char *path)
{
    StoreError error;
    Page page;
    int n = -1;
    Store *s = storeOpen(path, true, &error);
    if (s && storeLoadPage(s, 1, &page)) {
        n = pageShown(&page);
        pageFree(&page);
    }
    storeClose(s);
    return n;
}

static const LibraryEntry *entryOf(const LibraryList *list, const char *name)
{
    for (int i = 0; i < list->count; i++)
        if (!strcmp(list->entries[i].name, name))
            return &list->entries[i];
    return NULL;
}

static void listed(void)
{
    cutClean(FOLDER);
    CHECK(libraryMakeFolders(FOLDER));
    makeNotebook("nb-0000000A", "Álgebra", 3);
    makeNotebook("nb-0000000B", "Physics", 0);
    fileReplace(FOLDER "/nb-0000000C.kcv", "not a notebook at all", 21);
    fileReplace(FOLDER "/nb-0000000D.kcv", "", 0);       // Left by a power cut: not shown.
    fileReplace(FOLDER "/notes.kcv", "x", 1);            // Not one of its names.
    fileReplace(FOLDER "/nb-0000000G.kcv", "x", 1);
    LibraryList list;
    libraryScan(FOLDER, &list);
    CHECK(list.count == 3);
    const LibraryEntry *a = entryOf(&list, "nb-0000000A"), *c = entryOf(&list, "nb-0000000C");
    CHECK(a && !strcmp(a->title, "Álgebra") && a->page_count == 1 && a->modified == 500 && a->error == STORE_OK);
    CHECK(c && c->error == STORE_FOREIGN && !c->title[0]);
    libraryListFree(&list);
    libraryScan("/no/such/folder", &list);
    CHECK(list.count == 0);
    libraryListFree(&list);
    char name[LIBRARY_NAME_MAX];
    CHECK(libraryNewName(FOLDER, name) && strlen(name) == 11 && strcmp(name, "nb-0000000A"));
    char tiny[8];
    CHECK(!libraryPath(FOLDER, "nb-0000000A", tiny, sizeof(tiny)));
}

static void trashed(void)
{
    LibraryList list;
    CHECK(libraryTrash(FOLDER, "nb-0000000A"));
    libraryScan(FOLDER "/trash", &list);
    CHECK(list.count == 1 && strokesIn(FOLDER "/trash/nb-0000000A.kcv") == 3);
    libraryListFree(&list);
    makeNotebook("nb-0000000A", "Another", 0);
    CHECK(!libraryUntrash(FOLDER, "nb-0000000A"));  // Its place was taken: nothing is written over.
    CHECK(strokesIn(FOLDER "/nb-0000000A.kcv") == 0 && strokesIn(FOLDER "/trash/nb-0000000A.kcv") == 3);
    CHECK(!libraryTrash(FOLDER, "nb-0000000A"));
    fileRemove(FOLDER "/nb-0000000A.kcv");
    CHECK(libraryUntrash(FOLDER, "nb-0000000A") && strokesIn(FOLDER "/nb-0000000A.kcv") == 3);
    CHECK(libraryTrash(FOLDER, "nb-0000000B") && libraryDelete(FOLDER, "nb-0000000B") &&
          !fileExists(FOLDER "/trash/nb-0000000B.kcv"));
}

static void backups(void)
{
    char path[LIBRARY_PATH_MAX];
    StoreError error;
    libraryPath(FOLDER, "nb-0000000A", path, sizeof(path));
    CHECK(!libraryHasBackup(FOLDER, "nb-0000000A"));
    for (int day = 1; day <= 5; day++) {
        Store *s = storeOpen(path, true, &error);
        CHECK(libraryBackupIfDue(s, FOLDER, "nb-0000000A", day * DAY));
        CHECK(libraryBackupIfDue(s, FOLDER, "nb-0000000A", day * DAY + 100));  // Not due: nothing.
        InkItem item = strokeItem(100 + day, 5);
        storeAdd(s, 1, &item, 100 + day);
        inkItemFree(&item);
        storeClose(s);
    }
    CHECK(libraryHasBackup(FOLDER, "nb-0000000A"));
    CHECK(strokesIn(FOLDER "/nb-0000000A.bak1") == 7 && strokesIn(FOLDER "/nb-0000000A.bak2") == 6 &&
          strokesIn(FOLDER "/nb-0000000A.bak3") == 5 && !fileExists(FOLDER "/nb-0000000A.bak4") &&
          !fileExists(FOLDER "/nb-0000000A.bak0"));
}

// The notebook and its newest backup damaged: the backup before is restored, and what was damaged is kept.
static void restored(void)
{
    size_t size;
    char *data = fileRead(FOLDER "/nb-0000000A.kcv", 1 << 24, &size);
    memset(data + 4096, 0x5A, size - 4096);
    fileReplace(FOLDER "/nb-0000000A.kcv", data, size);
    fileReplace(FOLDER "/nb-0000000A.bak1", data, size);
    free(data);
    CHECK(strokesIn(FOLDER "/nb-0000000A.kcv") == -1);
    fileReplace(FOLDER "/nb-0000000A.kcv-journal", "hot?", 4);
    CHECK(libraryRestore(FOLDER, "nb-0000000A") && strokesIn(FOLDER "/nb-0000000A.kcv") == 6);
    CHECK(fileExists(FOLDER "/nb-0000000A.bad1") && fileExists(FOLDER "/nb-0000000A.bad1-journal") &&
          fileExists(FOLDER "/nb-0000000A.bak2"));
    CHECK(!libraryRestore(FOLDER, "nb-0000000C"));  // It has no backup: it stays as it is.
    CHECK(fileExists(FOLDER "/nb-0000000C.kcv"));
    CHECK(libraryRestore(FOLDER, "nb-0000000A") && fileExists(FOLDER "/nb-0000000A.bad2"));
}

static void recovered(void)
{
    cutClean(FOLDER);
    libraryMakeFolders(FOLDER);
    makeNotebook("nb-0000000E", "E", 4);
    CHECK(fileCopy(FOLDER "/nb-0000000E.kcv", FOLDER "/nb-0000000F.kcv.part"));
    CHECK(fileCopy(FOLDER "/nb-0000000E.kcv", FOLDER "/nb-0000000E.kcv.part"));
    fileReplace(FOLDER "/nb-00000010.kcv.part", "half", 4);
    libraryRecover(FOLDER);
    CHECK(strokesIn(FOLDER "/nb-0000000F.kcv") == 4 && !fileExists(FOLDER "/nb-0000000E.kcv.part") &&
          !fileExists(FOLDER "/nb-00000010.kcv"));
    libraryRecover("/no/such/folder");
}

void testLibrary(void)
{
    int refused = cutDoubleOpens();
    listed();
    trashed();
    backups();
    restored();
    recovered();
    CHECK(cutDoubleOpens() == refused);
}
