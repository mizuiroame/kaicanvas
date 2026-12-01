// SPDX-License-Identifier: AGPL-3.0-or-later
// The notebooks' folder: nb-XXXXXXXX.kcv files (their titles are inside),
// with up to three backups each (.bak1 the newest) and a trash folder. A damaged
// notebook is never removed: it's kept as .bad1, .bad2... All of it runs on the saver's thread.
#pragma once

#include "store.h"

#define LIBRARY_MAX 500
#define LIBRARY_PATH_MAX 480
#define LIBRARY_NAME_MAX 32
#define LIBRARY_BACKUPS 3
#define LIBRARY_BACKUP_SECONDS (24 * 3600)

typedef struct {
    char name[LIBRARY_NAME_MAX];  // "nb-0A1B2C3D", without its extension.
    char title[STORE_TITLE_MAX];
    int64_t modified;
    int page_count;
    StoreError error;             // Not STORE_OK: it can't be opened (its title is then empty).
    bool has_backup;
    Thumb thumb;                  // Its pixels may be NULL.
} LibraryEntry;

typedef struct {
    LibraryEntry *entries;
    int count;
} LibraryList;

// "<folder>/<name>.kcv". False if it doesn't fit.
bool libraryPath(const char *folder, const char *name, char *out, size_t size);
bool libraryMakeFolders(const char *folder);
// The notebooks of a folder (the library's or its trash), in no order.
void libraryScan(const char *folder, LibraryList *out);
void libraryListFree(LibraryList *list);
// A name no file of the folder or its trash has.
bool libraryNewName(const char *folder, char *out);
// Moves a closed notebook (and its backups) between the folder and its trash; or removes it from the trash, for good.
bool libraryTrash(const char *folder, const char *name);
bool libraryUntrash(const char *folder, const char *name);
bool libraryDelete(const char *folder, const char *name);
// A backup of the open notebook if the last is older than LIBRARY_BACKUP_SECONDS. False only if it failed.
bool libraryBackupIfDue(Store *s, const char *folder, const char *name, int64_t now);
bool libraryHasBackup(const char *folder, const char *name);
// The damaged notebook kept as .badN, and its newest good backup in its place. False if there's none.
bool libraryRestore(const char *folder, const char *name);
// A notebook whose file was being replaced when the power went (a .part is there): finished or undone.
void libraryRecover(const char *folder);
