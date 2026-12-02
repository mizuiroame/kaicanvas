// SPDX-License-Identifier: AGPL-3.0-or-later
// Shared by store.c and store_data.c.
#pragma once

#include "sqlite3.h"
#include "store.h"

struct Store {
    sqlite3 *db;
    StoreError error;
    int format;  // PRAGMA user_version.
};

// The notebook becomes format (in the transaction under way) if it's older.
bool storeNeedFormat(Store *s, int format);

StoreError storeErrorOf(int rc);
// Remembers and logs what failed; always false.
bool storeFailed(Store *s, int rc, const char *what);
// NULL, with the error kept, if it can't be prepared.
sqlite3_stmt *storePrepare(Store *s, const char *sql);
// Steps once and finalizes.
bool storeRun(Store *s, sqlite3_stmt *st);
bool storeExec(Store *s, const char *sql);
// The first column of the first row. False if there's none.
bool storeNumber(Store *s, const char *sql, int64_t *out);
