// SPDX-License-Identifier: AGPL-3.0-or-later
#include "store_private.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "applog.h"
#include "fileio.h"

#define APPLICATION_ID 0x4B435631  // "KCV1".
#define LENGTH_LIMIT (4 * 1024 * 1024)
#define CACHE_KB 2048

// As they are in sqlite_master of every notebook: a file with anything else isn't one.
static const char *const SCHEMA[] = {
    "CREATE TABLE meta(key TEXT PRIMARY KEY, value) WITHOUT ROWID",
    "CREATE TABLE pages(id INTEGER PRIMARY KEY, pos INTEGER NOT NULL, w INTEGER NOT NULL, h INTEGER NOT NULL, "
    "paper INTEGER NOT NULL, rev INTEGER NOT NULL DEFAULT 0, undo_pos INTEGER NOT NULL DEFAULT 0)",
    "CREATE TABLE items(id INTEGER PRIMARY KEY, page INTEGER NOT NULL, layer INTEGER NOT NULL DEFAULT 0, "
    "z INTEGER NOT NULL, kind INTEGER NOT NULL, color INTEGER NOT NULL, width INTEGER NOT NULL, "
    "x0 INTEGER NOT NULL, y0 INTEGER NOT NULL, x1 INTEGER NOT NULL, y1 INTEGER NOT NULL, data BLOB NOT NULL, "
    "deleted_op INTEGER NOT NULL DEFAULT 0)",
    "CREATE INDEX items_page ON items(page)",
    "CREATE TABLE ops(id INTEGER PRIMARY KEY, page INTEGER NOT NULL, kind INTEGER NOT NULL, item INTEGER NOT NULL, "
    "items_before BLOB, items_after BLOB)",
    "CREATE INDEX ops_page ON ops(page)",
};
#define SCHEMA_COUNT ((int)(sizeof(SCHEMA) / sizeof(SCHEMA[0])))

StoreError storeErrorOf(int rc)
{
    switch (rc & 0xFF) {
    case SQLITE_OK:
    case SQLITE_ROW:
    case SQLITE_DONE:
        return STORE_OK;
    case SQLITE_FULL:
        return STORE_FULL;
    case SQLITE_NOTADB:
        return STORE_FOREIGN;
    case SQLITE_CORRUPT:
    case SQLITE_SCHEMA:
    case SQLITE_MISMATCH:
        return STORE_DAMAGED;
    case SQLITE_NOMEM:
        return STORE_MEMORY;
    case SQLITE_CANTOPEN:
        return STORE_MISSING;
    default:
        return STORE_IO;
    }
}

bool storeFailed(Store *s, int rc, const char *what)
{
    s->error = storeErrorOf(rc);
    if (s->error == STORE_OK)
        s->error = STORE_IO;
    appLog("store: %s failed (%d): %s", what, rc, sqlite3_errmsg(s->db));
    return false;
}

sqlite3_stmt *storePrepare(Store *s, const char *sql)
{
    sqlite3_stmt *st = NULL;
    int rc = sqlite3_prepare_v2(s->db, sql, -1, &st, NULL);
    if (rc != SQLITE_OK) {
        storeFailed(s, rc, sql);
        return NULL;
    }
    return st;
}

bool storeRun(Store *s, sqlite3_stmt *st)
{
    int rc = sqlite3_step(st);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW)
        storeFailed(s, rc, sqlite3_sql(st));
    sqlite3_finalize(st);
    return rc == SQLITE_DONE || rc == SQLITE_ROW;
}

bool storeExec(Store *s, const char *sql)
{
    int rc = sqlite3_exec(s->db, sql, NULL, NULL, NULL);
    return rc == SQLITE_OK || storeFailed(s, rc, sql);
}

bool storeNumber(Store *s, const char *sql, int64_t *out)
{
    sqlite3_stmt *st = storePrepare(s, sql);
    if (!st)
        return false;
    int rc = sqlite3_step(st);
    if (rc == SQLITE_ROW)
        *out = sqlite3_column_int64(st, 0);
    else if (rc != SQLITE_DONE)
        storeFailed(s, rc, sql);
    sqlite3_finalize(st);
    return rc == SQLITE_ROW;
}

// --- Opening ---

// A file from anywhere: nothing in it may run (triggers, views, functions in its schema).
static void distrust(sqlite3 *db)
{
    sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, NULL);
    sqlite3_db_config(db, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, NULL);
    sqlite3_db_config(db, SQLITE_DBCONFIG_ENABLE_TRIGGER, 0, NULL);
    sqlite3_db_config(db, SQLITE_DBCONFIG_ENABLE_VIEW, 0, NULL);
    sqlite3_limit(db, SQLITE_LIMIT_LENGTH, LENGTH_LIMIT);
    sqlite3_limit(db, SQLITE_LIMIT_ATTACHED, 0);
}

static Store *openFile(const char *path, int flags, StoreError *error)
{
    Store *s = calloc(1, sizeof(*s));
    if (!s) {
        *error = STORE_MEMORY;
        return NULL;
    }
    int rc = sqlite3_open_v2(path, &s->db, flags, NULL);
    if (rc != SQLITE_OK) {
        *error = storeErrorOf(rc);
        storeClose(s);
        return NULL;
    }
    distrust(s->db);
    return s;
}

static bool settle(Store *s)
{
    char cache[48];
    snprintf(cache, sizeof(cache), "PRAGMA cache_size=-%d", CACHE_KB);
    return storeExec(s, "PRAGMA cell_size_check=ON") && storeExec(s, "PRAGMA journal_mode=TRUNCATE") &&
           storeExec(s, "PRAGMA synchronous=FULL") && storeExec(s, cache);
}

// True if sqlite_master has SCHEMA's statements and nothing else.
static bool schemaIsOurs(Store *s)
{
    sqlite3_stmt *st = storePrepare(s, "SELECT sql FROM sqlite_master WHERE sql IS NOT NULL LIMIT 64");
    if (!st)
        return false;
    int found = 0, rows = 0, rc;
    while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
        const char *sql = (const char *)sqlite3_column_text(st, 0);
        rows++;
        for (int i = 0; i < SCHEMA_COUNT; i++)
            found += sql && !strcmp(sql, SCHEMA[i]);
    }
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE)
        return storeFailed(s, rc, "reading the schema");
    if (found != SCHEMA_COUNT || rows != SCHEMA_COUNT) {
        s->error = STORE_FOREIGN;
        return false;
    }
    return true;
}

static bool isNotebook(Store *s)
{
    int64_t id = 0, version = 0;
    if (!storeNumber(s, "PRAGMA application_id", &id) || !storeNumber(s, "PRAGMA user_version", &version))
        return false;
    s->error = STORE_FOREIGN;
    if (id != APPLICATION_ID || version < 1)
        return false;
    s->error = STORE_NEWER;
    s->format = (int)version;
    return version <= STORE_SCHEMA_VERSION && schemaIsOurs(s);
}

static bool integrityOk(Store *s)
{
    sqlite3_stmt *st = storePrepare(s, "PRAGMA integrity_check(1)");
    if (!st)
        return false;
    int rc = sqlite3_step(st);
    bool ok = rc == SQLITE_ROW && sqlite3_column_text(st, 0) && !strcmp((const char *)sqlite3_column_text(st, 0), "ok");
    sqlite3_finalize(st);
    if (!ok)
        s->error = rc == SQLITE_ROW ? STORE_DAMAGED : storeErrorOf(rc);
    return ok;
}

Store *storeOpen(const char *path, bool check, StoreError *error)
{
    *error = STORE_MISSING;
    if (!fileExists(path))
        return NULL;
    Store *s = openFile(path, SQLITE_OPEN_READWRITE, error);
    if (!s)
        return NULL;
    if (!isNotebook(s) || (check && !integrityOk(s)) || !settle(s)) {
        *error = s->error;
        storeClose(s);
        return NULL;
    }
    *error = STORE_OK;
    s->error = STORE_OK;
    return s;
}

static bool fillNew(Store *s, const char *title, int w, int h, Paper paper, int64_t now)
{
    char pragmas[96];
    snprintf(pragmas, sizeof(pragmas), "PRAGMA application_id=%d; PRAGMA user_version=%d", APPLICATION_ID,
             STORE_FORMAT_FIRST);
    s->format = STORE_FORMAT_FIRST;
    if (!settle(s) || !storeBegin(s))
        return false;
    bool ok = storeExec(s, pragmas);
    for (int i = 0; ok && i < SCHEMA_COUNT; i++)
        ok = storeExec(s, SCHEMA[i]);
    ok = ok && storeSetTitle(s, title) && storeSetNumber(s, "modified", now) && storeAddPage(s, 1, 0, w, h, paper);
    if (ok && storeCommit(s))
        return true;
    storeRollback(s);
    return false;
}

Store *storeCreate(const char *path, const char *title, PageSize size, Paper paper, int64_t now, StoreError *error)
{
    int w, h;
    pageDimensions(size, &w, &h);
    return storeCreateSized(path, title, w, h, paper, now, error);
}

Store *storeCreateSized(const char *path, const char *title, int w, int h, Paper paper, int64_t now,
                        StoreError *error)
{
    *error = STORE_IO;
    if (w < PAGE_SIZE_MIN || w > PAGE_SIZE_MAX || h < PAGE_SIZE_MIN || h > PAGE_SIZE_MAX)
        return NULL;
    if (fileExists(path))
        return NULL;
    Store *s = openFile(path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, error);
    if (!s)
        return NULL;
    if (fillNew(s, title, w, h, paper, now)) {
        *error = STORE_OK;
        return s;
    }
    *error = s->error;
    storeClose(s);
    char journal[1024];
    snprintf(journal, sizeof(journal), "%s-journal", path);
    fileRemove(path);
    fileRemove(journal);
    return NULL;
}

void storeClose(Store *s)
{
    if (!s)
        return;
    if (sqlite3_close(s->db) != SQLITE_OK)
        appLog("store: close: %s", sqlite3_errmsg(s->db));
    free(s);
}

StoreError storeLastError(const Store *s)
{
    return s->error;
}

int storeFormat(const Store *s)
{
    return s->format;
}

bool storeNeedFormat(Store *s, int format)
{
    if (s->format >= format)
        return true;
    char sql[48];
    snprintf(sql, sizeof(sql), "PRAGMA user_version=%d", format);
    if (!storeExec(s, sql))
        return false;
    s->format = format;  // Back as it was if the transaction is rolled back: storeRollback.
    return true;
}

bool storeBegin(Store *s)
{
    return storeExec(s, "BEGIN IMMEDIATE");
}

bool storeCommit(Store *s)
{
    return storeExec(s, "COMMIT");
}

void storeRollback(Store *s)
{
    StoreError error = s->error;
    if (!sqlite3_get_autocommit(s->db))  // Else SQLite already did, as after a full card.
        storeExec(s, "ROLLBACK");
    int64_t version = s->format;
    if (storeNumber(s, "PRAGMA user_version", &version))  // The format may have gone back too.
        s->format = (int)version;
    s->error = error;
}

// --- Copies ---

static bool copyPages(Store *s, sqlite3 *to)
{
    sqlite3_backup *b = sqlite3_backup_init(to, "main", s->db, "main");
    if (!b)
        return storeFailed(s, sqlite3_errcode(to), "backup");
    int rc = sqlite3_backup_step(b, -1);
    int end = sqlite3_backup_finish(b);
    return (rc == SQLITE_DONE && end == SQLITE_OK) || storeFailed(s, rc == SQLITE_DONE ? end : rc, "backup");
}

static bool retitle(sqlite3 *db, const char *title, int64_t now)
{
    Store copy = {.db = db};
    return storeBegin(&copy) && storeSetTitle(&copy, title) && storeSetNumber(&copy, "modified", now) &&
           storeSetNumber(&copy, "backed_up", 0) && storeCommit(&copy);
}

static bool copyInto(Store *s, const char *path, const char *title, int64_t now)
{
    sqlite3 *to = NULL;
    int rc = sqlite3_open_v2(path, &to, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    bool ok = rc == SQLITE_OK ? copyPages(s, to) : storeFailed(s, rc, "opening the copy");
    if (ok && title)
        ok = retitle(to, title, now) || storeFailed(s, sqlite3_errcode(to), "the copy's title");
    return sqlite3_close(to) == SQLITE_OK && ok;
}

bool storeCopyTo(Store *s, const char *path, const char *title, int64_t now)
{
    char part[1024], journal[1040];
    int n = snprintf(part, sizeof(part), "%s.part", path);
    if (n < 0 || n >= (int)sizeof(part))
        return storeFailed(s, SQLITE_CANTOPEN, "a path too long");
    snprintf(journal, sizeof(journal), "%s-journal", part);
    fileRemove(part);
    fileRemove(journal);
    bool ok = copyInto(s, part, title, now);
    fileRemove(journal);
    if (ok && fileRemove(path) && rename(part, path) == 0)
        return true;
    fileRemove(part);
    return ok ? storeFailed(s, SQLITE_IOERR, "putting the copy in place") : false;
}

bool storeBackup(Store *s, const char *path)
{
    return storeCopyTo(s, path, NULL, 0);
}
