// SPDX-License-Identifier: AGPL-3.0-or-later
// The only thread that touches SQLite and the notebooks' folder. The screens
// hand it jobs and never wait for the SD card; what it finds comes back
// through saverPoll. Drawing is saved as soon as a stroke ends, at most twice a
// second (what comes meanwhile goes together). If saving fails (a full card) the
// strokes are kept and tried again until they're saved.
#pragma once

#include "export.h"
#include "library.h"
#include "page.h"

#define SAVER_GROUP_MS 500    // Changes are saved together at most this often.
#define SAVER_RETRY_MS 3000   // After a failure.

typedef enum {
    SAVER_OPENED,    // info; error: why not.
    SAVER_PAGE,      // page.
    SAVER_CLOSED,
    SAVER_LIST,      // list: a folder's notebooks (trash: the trash's).
    SAVER_CHANGED,   // The library changed (trashed, duplicated, renamed...); error if it couldn't.
    SAVER_RESTORED,  // A damaged notebook's backup is in its place.
    SAVER_FAILING,   // Saving failed, and it'll be tried again: error.
    SAVER_SAVED,     // Saved again after failing.
    SAVER_EXPORTED,  // Pages saved as pictures: count of them, the first's file name; error if not all could be.
} SaverResultKind;

typedef struct {
    SaverResultKind kind;
    StoreError error;
    char name[LIBRARY_NAME_MAX];
    NotebookInfo info;
    Page page;
    LibraryList list;
    bool trash;
    bool has_backup;
    int count;                    // SAVER_EXPORTED: pages saved.
    bool pdf;                     // SAVER_EXPORTED: as one PDF, not pictures.
    char file[EXPORT_NAME_MAX];   // SAVER_EXPORTED: the first picture's name, in exports/.
} SaverResult;

typedef enum { SAVER_ALL_SAVED, SAVER_SAVING, SAVER_ERROR } SaverState;

// folder: the notebooks'. False if the thread can't start.
bool saverStart(const char *folder);
// Saves what's left, closes the notebook and ends the thread. False if something couldn't be saved.
bool saverStop(void);
// The next thing that happened. False if there's none. Free it with saverResultFree.
bool saverPoll(SaverResult *out);
void saverResultFree(SaverResult *r);
SaverState saverState(void);
// Saves what's pending now, without waiting for the group.
void saverFlush(void);

// The library. now: Unix seconds.
void saverScan(bool trash);
void saverCreate(const char *title, PageSize size, Paper paper, int64_t now);  // SAVER_OPENED follows.
void saverCreateSized(const char *title, int w, int h, Paper paper, int64_t now);  // Units, as storeCreateSized.
void saverTrash(const char *name);
void saverUntrash(const char *name);
void saverDelete(const char *name);
void saverDuplicate(const char *name, const char *title, int64_t now);
void saverRename(const char *name, const char *title, int64_t now);  // A closed notebook.
void saverRestore(const char *name);

// The open notebook (one at a time).
void saverOpen(const char *name, int64_t now);
void saverLoadPage(int64_t page);
void saverClose(void);
// The open notebook's page saved as a picture (exports/), after the changes before it; page 0: every page.
void saverExport(int64_t page);
// The same as one PDF (page 0: every page in it).
void saverExportPdf(int64_t page);
// Whether the exports asked for from now on have the paper's guides (main thread; on at first).
void saverSetExportGuides(bool shown);

// Changes, as page.h's, to the open notebook. False only if there's no memory for them.
bool saverAdd(int64_t page, const InkItem *item, int64_t op, int64_t now);
bool saverErase(int64_t page, const int64_t *ids, int count, int64_t op, int64_t now);
// With erase_count 0: the items added as one operation.
bool saverReplace(int64_t page, const int64_t *erase, int erase_count, const InkItem *add, int add_count,
                  int64_t op, int64_t now);
bool saverUndo(int64_t page, int64_t op, int64_t now);
bool saverRedo(int64_t page, int64_t op, int64_t now);
bool saverAddPage(int64_t id, int position, int w, int h, Paper paper, int64_t now);
bool saverDeletePage(int64_t id, int64_t now);
bool saverSetPaper(int64_t page, Paper paper, int64_t now);
// The page's layers changed, as operation op (page.h's pageSetLayers).
bool saverSetLayers(int64_t page, const Layers *before, const Layers *after, int64_t op, int64_t now);
bool saverSetTitle(const char *title, int64_t now);
bool saverSetLastPage(int64_t page);
