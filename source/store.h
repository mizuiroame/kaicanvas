// SPDX-License-Identifier: AGPL-3.0-or-later
// A notebook's file: SQLite, one file per notebook, its title inside (the
// console hides files whose names aren't ASCII). A file may come from anywhere
// (a card, a PC): its schema must be exactly KaiCanvas', and everything read is
// checked. One thread at a time (SQLite is built without threads).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "page.h"

#define STORE_TITLE_MAX 128
#define STORE_PAGES_MAX 2000
// Formats (PRAGMA user_version): 1, strokes (KaiCanvas 0.1 and 0.2); 2, also texts and OP_REPLACE (1.0). A
// notebook stays at 1 until it gets one of those, so older versions keep opening it; then it becomes 2 in the
// same transaction, and they say it's from a newer version (STORE_NEWER) instead of misreading it.
// 3: pixel art; 4: layers (meta 'layers <page>', items.layer, OP_LAYERS); 5: the brushes' kinds (brush.h).
// 6 (1.1): pixel papers whose cells have a size in pixels (PAPER_PX8 to PAPER_PX24, and PAPER_CELLS_BASE + the
// size: pixel.h). Pages of any size need none: every version reads w and h from PAGE_SIZE_MIN to PAGE_SIZE_MAX.
#define STORE_SCHEMA_VERSION 6
#define STORE_FORMAT_FIRST 1
#define THUMB_MAX 256  // A thumbnail's longest side.

typedef enum {
    STORE_OK,
    STORE_MISSING,   // No such file, or it can't be opened.
    STORE_FOREIGN,   // Not a KaiCanvas notebook.
    STORE_NEWER,     // Made by a newer KaiCanvas.
    STORE_DAMAGED,
    STORE_FULL,      // The SD card is full.
    STORE_IO,        // Reading or writing failed.
    STORE_MEMORY,
    STORE_TOO_BIG,   // A page with more than KaiCanvas can show.
} StoreError;

typedef struct {
    int64_t id;
    int w, h;
    Paper paper;
} PageInfo;

typedef struct {
    char title[STORE_TITLE_MAX];
    int64_t modified;     // Unix seconds.
    int64_t last_page;    // The one last open.
    int64_t backed_up;    // Unix seconds of the last backup.
    int64_t next_item, next_op, next_page;  // Ids not used yet.
    PageInfo *pages;      // In order.
    int page_count;
} NotebookInfo;

typedef struct {
    int w, h;
    uint16_t *pixels;  // RGB565.
} Thumb;

typedef struct Store Store;

// A new notebook with one page. The file must not exist.
Store *storeCreate(const char *path, const char *title, PageSize size, Paper paper, int64_t now, StoreError *error);
// The same with a page of w x h units (PAGE_SIZE_MIN to PAGE_SIZE_MAX).
Store *storeCreateSized(const char *path, const char *title, int w, int h, Paper paper, int64_t now,
                        StoreError *error);
// check: the whole file's integrity too (for a notebook about to be used).
Store *storeOpen(const char *path, bool check, StoreError *error);
void storeClose(Store *s);
// What went wrong last.
StoreError storeLastError(const Store *s);

bool storeLoadInfo(Store *s, NotebookInfo *info);
void notebookInfoFree(NotebookInfo *info);
// The page's items and history.
bool storeLoadPage(Store *s, int64_t page, Page *out);

// Changes go between these two (storeRollback instead, if one fails).
bool storeBegin(Store *s);
bool storeCommit(Store *s);
void storeRollback(Store *s);

// The same changes as page.h's, in the same order.
bool storeAdd(Store *s, int64_t page, const InkItem *item, int64_t op);
bool storeErase(Store *s, int64_t page, const int64_t *ids, int count, int64_t op);
// Several items added as one operation (an add with their list: format 1).
bool storeAddMany(Store *s, int64_t page, const InkItem *items, int count, int64_t op);
bool storeReplace(Store *s, int64_t page, const int64_t *erase, int erase_count, const InkItem *add, int add_count,
                  int64_t op);
// The page's layers become after (format 4), as operation op that undo takes back.
bool storeSetLayers(Store *s, int64_t page, const Layers *before, const Layers *after, int64_t op);
// The notebook's format: 1, 2 (texts), 3 (pixel art), 4 (layers), 5 (brushes) or 6 (1.1's).
int storeFormat(const Store *s);
// Undoes or redoes the operation op, the next one in that direction.
bool storeUndo(Store *s, int64_t page, int64_t op);
bool storeRedo(Store *s, int64_t page, int64_t op);

// A page at a place (0 the first), the others after it moved one further; or one removed with all it has.
bool storeAddPage(Store *s, int64_t id, int position, int w, int h, Paper paper);
bool storeDeletePage(Store *s, int64_t id);
bool storeSetPaper(Store *s, int64_t page, Paper paper);
bool storeSetTitle(Store *s, const char *title);
bool storeSetNumber(Store *s, const char *key, int64_t value);  // "modified", "last_page", "backed_up".
bool storeSetThumb(Store *s, const Thumb *thumb);
// False if it has none. Free its pixels.
bool storeLoadThumb(Store *s, Thumb *thumb);

// A copy of the notebook, open as it is, into a file (through path.part). SQLite's backup: no second opening.
bool storeBackup(Store *s, const char *path);
// The same with another title (Duplicate).
bool storeCopyTo(Store *s, const char *path, const char *title, int64_t now);
