// SPDX-License-Identifier: AGPL-3.0-or-later
// A notebook's contents in and out of SQLite.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "idlist.h"
#include "layers.h"
#include "inktext.h"
#include "pixel.h"
#include "store_private.h"

#define OPS_LOAD_MAX (4 * PAGE_HISTORY)

// --- Reading ---

static int64_t numberOr(Store *s, const char *sql, int64_t otherwise)
{
    int64_t v = otherwise;
    storeNumber(s, sql, &v);
    s->error = STORE_OK;
    return v;
}

static int64_t metaNumber(Store *s, const char *key)
{
    sqlite3_stmt *st = storePrepare(s, "SELECT value FROM meta WHERE key=?1");
    if (!st)
        return 0;
    sqlite3_bind_text(st, 1, key, -1, SQLITE_STATIC);
    int64_t v = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_int64(st, 0) : 0;
    sqlite3_finalize(st);
    return v;
}

// Text that is whole UTF-8 characters without control characters, cut to fit.
static void cleanTitle(const char *text, char *out, size_t size)
{
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p;) {
        size_t len = *p < 0x80 ? 1 : *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC2 ? 2 : 0, i = 1;
        while (i < len && (p[i] & 0xC0) == 0x80)
            i++;
        if (len == 0 || i < len || *p < 0x20 || *p == 0x7F || *p > 0xF4) {
            p++;
            continue;
        }
        if (n + len >= size)
            break;
        memcpy(out + n, p, len);
        n += len;
        p += len;
    }
    out[n] = 0;
}

static bool loadTitle(Store *s, char *out, size_t size)
{
    sqlite3_stmt *st = storePrepare(s, "SELECT value FROM meta WHERE key='title'");
    if (!st)
        return false;
    bool found = sqlite3_step(st) == SQLITE_ROW;
    cleanTitle(found ? (const char *)sqlite3_column_text(st, 0) : "", out, size);
    sqlite3_finalize(st);
    return true;
}

static bool readPageInfo(sqlite3_stmt *st, PageInfo *p)
{
    int64_t w = sqlite3_column_int64(st, 1), h = sqlite3_column_int64(st, 2), paper = sqlite3_column_int64(st, 3);
    p->id = sqlite3_column_int64(st, 0);
    p->w = (int)w, p->h = (int)h;
    p->paper = paperValid(paper) ? (Paper)paper : PAPER_PLAIN;
    return p->id > 0 && w >= PAGE_SIZE_MIN && w <= PAGE_SIZE_MAX && h >= PAGE_SIZE_MIN && h <= PAGE_SIZE_MAX;
}

static bool loadPages(Store *s, NotebookInfo *info)
{
    sqlite3_stmt *st = storePrepare(s, "SELECT id, w, h, paper FROM pages ORDER BY pos, id LIMIT 2001");
    if (!st)
        return false;
    info->pages = calloc(STORE_PAGES_MAX, sizeof(*info->pages));
    int rc = SQLITE_NOMEM;
    bool sane = true;
    while (info->pages && sane && (rc = sqlite3_step(st)) == SQLITE_ROW) {
        sane = info->page_count < STORE_PAGES_MAX && readPageInfo(st, &info->pages[info->page_count]);
        info->page_count += sane;
    }
    sqlite3_finalize(st);
    if (sane && rc == SQLITE_DONE && info->page_count > 0)
        return true;
    storeFailed(s, rc == SQLITE_DONE || rc == SQLITE_ROW ? SQLITE_CORRUPT : rc, "reading the pages");
    return false;
}

bool storeLoadInfo(Store *s, NotebookInfo *info)
{
    memset(info, 0, sizeof(*info));
    if (!loadTitle(s, info->title, sizeof(info->title)) || !loadPages(s, info)) {
        notebookInfoFree(info);
        return false;
    }
    info->modified = metaNumber(s, "modified");
    info->last_page = metaNumber(s, "last_page");
    info->backed_up = metaNumber(s, "backed_up");
    info->next_item = numberOr(s, "SELECT max(id) FROM items", 0) + 1;
    info->next_op = numberOr(s, "SELECT max(id) FROM ops", 0) + 1;
    info->next_page = numberOr(s, "SELECT max(id) FROM pages", 0) + 1;
    if (info->next_item > 0 && info->next_op > 0 && info->next_page > 0 && info->next_item < INT64_MAX / 2 &&
        info->next_op < INT64_MAX / 2 && info->next_page < INT64_MAX / 2)
        return true;
    notebookInfoFree(info);
    return storeFailed(s, SQLITE_CORRUPT, "ids out of range");
}

void notebookInfoFree(NotebookInfo *info)
{
    free(info->pages);
    info->pages = NULL;
    info->page_count = 0;
}

static bool readText(sqlite3_stmt *st, InkItem *item)
{
    if (item->width < INK_TEXT_SIZE_MIN || item->width > INK_TEXT_SIZE_MAX ||
        !inkTextDecode(sqlite3_column_blob(st, 4), sqlite3_column_bytes(st, 4), item))
        return false;
    item->box = inkTextBox(item);  // Never the saved one: it could lie.
    return true;
}

// A pixel item: its cells, each with a radius (half its side).
static bool readPixels(sqlite3_stmt *st, InkItem *item)
{
    const void *data = sqlite3_column_blob(st, 4);
    item->points = inkDecode(data, sqlite3_column_bytes(st, 4), &item->count);
    if (!item->points || item->count > PIXEL_CELLS_MAX)
        return false;
    for (int i = 0; i < item->count; i++)
        if (item->points[i].r < 1)
            return false;
    item->box = inkBoxOf(item->points, item->count);
    return true;
}

static bool readItem(sqlite3_stmt *st, InkItem *item)
{
    *item = (InkItem){.id = sqlite3_column_int64(st, 0)};
    int kind = sqlite3_column_int(st, 1);
    item->color = (uint32_t)sqlite3_column_int64(st, 2) & 0xFFFFFF;
    int width = sqlite3_column_int(st, 3);
    item->deleted_op = sqlite3_column_int64(st, 5);
    int64_t layer = sqlite3_column_int64(st, 6);
    item->layer = (int32_t)layer;
    if (item->id < 1 || width < 1 || layer < 0 || layer > LAYER_ID_MAX)
        return false;
    item->kind = (InkKind)kind;
    item->width = (uint16_t)(width > 0xFFFF ? 0 : width);
    if (kind == INK_TEXT)
        return readText(st, item);
    if (kind == INK_PIXELS)
        return readPixels(st, item);
    bool brushed = kind == INK_PENCIL || kind == INK_MARKER || kind == INK_SOFT;
    if ((kind != INK_PEN && kind != INK_HIGHLIGHTER && !brushed) || width > INK_WIDTH_MAX)
        return false;
    const void *data = sqlite3_column_blob(st, 4);
    item->points = inkDecode(data, sqlite3_column_bytes(st, 4), &item->count);
    if (!item->points)
        return false;
    item->box = inkBoxOf(item->points, item->count);  // Never the saved one: it could lie.
    return true;
}

static bool loadItems(Store *s, int64_t page, Page *out)
{
    sqlite3_stmt *st =
        storePrepare(s, "SELECT id, kind, color, width, data, deleted_op, layer FROM items WHERE page=?1 ORDER BY id");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    int rc;
    StoreError error = STORE_OK;
    while (error == STORE_OK && (rc = sqlite3_step(st)) == SQLITE_ROW) {
        InkItem item;
        if (!readItem(st, &item)) {
            error = STORE_DAMAGED;
        } else if (!pageLoadItem(out, item)) {
            inkItemFree(&item);
            error = STORE_TOO_BIG;
        }
    }
    sqlite3_finalize(st);
    if (error == STORE_OK && rc != SQLITE_DONE)
        return storeFailed(s, rc, "reading the items");
    s->error = error;
    return error == STORE_OK;
}

// The layers as they were (column 2) and as they became (3).
static bool readLayersOp(sqlite3_stmt *st, PageOp *op)
{
    op->layers_before = malloc(sizeof(Layers));
    op->layers_after = malloc(sizeof(Layers));
    if (op->layers_before && op->layers_after &&
        layersDecode(sqlite3_column_blob(st, 2), sqlite3_column_bytes(st, 2), op->layers_before) &&
        layersDecode(sqlite3_column_blob(st, 3), sqlite3_column_bytes(st, 3), op->layers_after))
        return true;
    free(op->layers_before);
    free(op->layers_after);
    op->layers_before = op->layers_after = NULL;
    return false;
}

static bool readOp(sqlite3_stmt *st, PageOp *op)
{
    int kind = sqlite3_column_int(st, 1), column = kind == OP_ADD ? 3 : 2;
    *op = (PageOp){.id = sqlite3_column_int64(st, 0), .kind = (OpKind)kind};
    if (kind == OP_LAYERS)
        return readLayersOp(st, op);
    if (kind != OP_ADD && kind != OP_ERASE && kind != OP_REPLACE)
        return false;
    op->items = idListDecode(sqlite3_column_blob(st, column), sqlite3_column_bytes(st, column), &op->count);
    if (op->items && kind == OP_REPLACE) {
        op->added = idListDecode(sqlite3_column_blob(st, 3), sqlite3_column_bytes(st, 3), &op->added_count);
        if (!op->added) {
            free(op->items);
            op->items = NULL;
        }
    }
    return op->items != NULL;
}

static void opFree(PageOp *op)
{
    free(op->items);
    free(op->added);
    free(op->layers_before);
    free(op->layers_after);
}

static void layersKey(int64_t page, char *out, size_t size)
{
    snprintf(out, size, "layers %lld", (long long)page);
}

// The page's layers as saved (meta 'layers <page>'), or the one a page without them has.
static bool loadLayers(Store *s, int64_t page, Layers *out)
{
    char key[40];
    layersKey(page, key, sizeof(key));
    sqlite3_stmt *st = storePrepare(s, "SELECT value FROM meta WHERE key=?1");
    if (!st)
        return false;
    sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    bool ok = rc == SQLITE_DONE ||
              (rc == SQLITE_ROW && layersDecode(sqlite3_column_blob(st, 0), sqlite3_column_bytes(st, 0), out));
    sqlite3_finalize(st);
    if (rc == SQLITE_DONE)
        layersDefault(out);
    return ok || storeFailed(s, rc == SQLITE_ROW ? SQLITE_CORRUPT : rc, "reading the layers");
}

static bool loadOps(Store *s, int64_t page, int64_t undo_pos, Page *out)
{
    sqlite3_stmt *st =
        storePrepare(s, "SELECT id, kind, items_before, items_after FROM ops WHERE page=?1 ORDER BY id LIMIT ?2");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    sqlite3_bind_int(st, 2, OPS_LOAD_MAX);
    int rc;
    bool ok = true;
    while (ok && (rc = sqlite3_step(st)) == SQLITE_ROW) {
        PageOp op;
        ok = readOp(st, &op);
        if (ok && !pageLoadOp(out, op)) {
            opFree(&op);
            ok = false;
        }
        if (ok && op.id <= undo_pos)
            out->op_position = out->op_count;
    }
    sqlite3_finalize(st);
    return (ok && rc == SQLITE_DONE) || storeFailed(s, ok ? rc : SQLITE_CORRUPT, "reading the history");
}

bool storeLoadPage(Store *s, int64_t page, Page *out)
{
    pageInit(out);
    sqlite3_stmt *st = storePrepare(s, "SELECT id, w, h, paper, undo_pos FROM pages WHERE id=?1");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    PageInfo info = {0};
    int rc = sqlite3_step(st);
    bool ok = rc == SQLITE_ROW && readPageInfo(st, &info);
    int64_t undo_pos = ok ? sqlite3_column_int64(st, 4) : 0;
    sqlite3_finalize(st);
    if (!ok)
        return storeFailed(s, rc == SQLITE_ROW || rc == SQLITE_DONE ? SQLITE_CORRUPT : rc, "reading a page");
    out->id = info.id, out->w = info.w, out->h = info.h, out->paper = info.paper;
    if (loadItems(s, page, out) && loadOps(s, page, undo_pos, out) && loadLayers(s, page, &out->layers)) {
        out->active_layer = out->layers.at[out->layers.count - 1].id;
        return true;
    }
    pageFree(out);
    return false;
}

// --- Changing ---

// The undone operations and what they added go: there's a new one after the last done.
static bool forgetUndone(Store *s, int64_t page)
{
    sqlite3_stmt *st = storePrepare(
        s, "DELETE FROM ops WHERE page=?1 AND id>(SELECT undo_pos FROM pages WHERE id=?1)");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    if (!storeRun(s, st))
        return false;
    if (!sqlite3_changes(s->db))
        return true;
    st = storePrepare(s, "DELETE FROM items WHERE page=?1 AND deleted_op<0");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    return storeRun(s, st);
}

// The operations before the last PAGE_HISTORY go, with what they erased.
static bool trimHistory(Store *s, int64_t page)
{
    static const char *const CUT = "SELECT id FROM ops WHERE page=?1 ORDER BY id DESC LIMIT 1 OFFSET ?2";
    sqlite3_stmt *st = storePrepare(s, CUT);
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    sqlite3_bind_int(st, 2, PAGE_HISTORY);
    int rc = sqlite3_step(st);
    int64_t cut = rc == SQLITE_ROW ? sqlite3_column_int64(st, 0) : 0;
    sqlite3_finalize(st);
    if (rc == SQLITE_DONE)
        return true;
    if (rc != SQLITE_ROW)
        return storeFailed(s, rc, CUT);
    static const char *const SQL[2] = {"DELETE FROM items WHERE page=?1 AND deleted_op>0 AND deleted_op<=?2",
                                       "DELETE FROM ops WHERE page=?1 AND id<=?2"};
    for (int i = 0; i < 2; i++) {
        st = storePrepare(s, SQL[i]);
        if (!st)
            return false;
        sqlite3_bind_int64(st, 1, page);
        sqlite3_bind_int64(st, 2, cut);
        if (!storeRun(s, st))
            return false;
    }
    return true;
}

static bool setUndoPosition(Store *s, int64_t page, int64_t op)
{
    sqlite3_stmt *st = storePrepare(s, "UPDATE pages SET undo_pos=?2, rev=rev+1 WHERE id=?1");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    sqlite3_bind_int64(st, 2, op);
    return storeRun(s, st) && (sqlite3_changes(s->db) == 1 || storeFailed(s, SQLITE_CORRUPT, "no such page"));
}

// An id list's saved form bound to a statement's place (none if count is 0). False if there's no memory.
static bool bindList(Store *s, sqlite3_stmt *st, int place, const int64_t *ids, int count)
{
    if (count < 1)
        return true;
    uint8_t *list = malloc((size_t)ID_LIST_ENCODED_MAX(count));
    if (!list)
        return storeFailed(s, SQLITE_NOMEM, "an operation");
    sqlite3_bind_blob(st, place, list, idListEncode(ids, count, list), free);
    return true;
}

// The page's layers in meta: none kept for the one a page without them has.
static bool writeLayers(Store *s, int64_t page, const Layers *layers)
{
    char key[40];
    layersKey(page, key, sizeof(key));
    bool plain = layersAreDefault(layers);
    sqlite3_stmt *st = storePrepare(s, plain ? "DELETE FROM meta WHERE key=?1"
                                             : "INSERT OR REPLACE INTO meta(key, value) VALUES(?1, ?2)");
    if (!st)
        return false;
    uint8_t data[LAYERS_ENCODED_MAX];
    sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
    if (!plain)
        sqlite3_bind_blob(st, 2, data, layersEncode(layers, data), SQLITE_TRANSIENT);
    return storeRun(s, st);
}

bool storeSetLayers(Store *s, int64_t page, const Layers *before, const Layers *after, int64_t op)
{
    if (!storeNeedFormat(s, 4) || !forgetUndone(s, page) || !writeLayers(s, page, after))
        return false;
    sqlite3_stmt *st =
        storePrepare(s, "INSERT INTO ops(id, page, kind, item, items_before, items_after) VALUES(?1,?2,?3,0,?4,?5)");
    if (!st)
        return false;
    uint8_t was[LAYERS_ENCODED_MAX], now[LAYERS_ENCODED_MAX];
    sqlite3_bind_int64(st, 1, op);
    sqlite3_bind_int64(st, 2, page);
    sqlite3_bind_int(st, 3, OP_LAYERS);
    sqlite3_bind_blob(st, 4, was, layersEncode(before, was), SQLITE_TRANSIENT);
    sqlite3_bind_blob(st, 5, now, layersEncode(after, now), SQLITE_TRANSIENT);
    return storeRun(s, st) && setUndoPosition(s, page, op) && trimHistory(s, page);
}

// An operation: what it erased (before) and what it added (after).
static bool addOp(Store *s, int64_t page, int64_t op, OpKind kind, const int64_t *before, int before_count,
                  const int64_t *after, int after_count)
{
    sqlite3_stmt *st =
        storePrepare(s, "INSERT INTO ops(id, page, kind, item, items_before, items_after) VALUES(?1,?2,?3,?4,?5,?6)");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, op);
    sqlite3_bind_int64(st, 2, page);
    sqlite3_bind_int(st, 3, (int)kind);
    sqlite3_bind_int64(st, 4, after_count > 0 ? after[0] : before[0]);
    if (!bindList(s, st, 5, before, before_count) || !bindList(s, st, 6, after, after_count)) {
        sqlite3_finalize(st);
        return false;
    }
    return storeRun(s, st) && setUndoPosition(s, page, op) && trimHistory(s, page);
}

// The item's saved form (free it): its bytes in size; NULL, with the error kept, if it can't be kept.
static uint8_t *encodeItem(Store *s, const InkItem *item, int *size)
{
    bool text = item->kind == INK_TEXT;
    uint8_t *data = malloc(text ? INK_TEXT_ENCODED_MAX : (size_t)INK_ENCODED_MAX(item->count));
    *size = !data ? 0 : text ? inkTextEncode(item, data) : inkEncode(item->points, item->count, data);
    bool brushed = item->kind == INK_PENCIL || item->kind == INK_MARKER || item->kind == INK_SOFT;
    int format = text ? 2 : item->kind == INK_PIXELS ? 3 : brushed ? 5 : 1;
    if (*size > 0 && (format == 1 || storeNeedFormat(s, format)))
        return data;
    free(data);
    if (*size <= 0)
        storeFailed(s, data ? SQLITE_MISMATCH : SQLITE_NOMEM, "an item");
    return NULL;
}

static bool insertItem(Store *s, int64_t page, const InkItem *item)
{
    int size;
    uint8_t *data = encodeItem(s, item, &size);
    sqlite3_stmt *st = data ? storePrepare(s, "INSERT INTO items(id, page, layer, z, kind, color, width, x0, y0, x1, "
                                              "y1, data) VALUES(?1,?2,?11,?1,?3,?4,?5,?6,?7,?8,?9,?10)")
                            : NULL;
    if (!st) {
        free(data);
        return false;
    }
    const int32_t box[4] = {item->box.x0, item->box.y0, item->box.x1, item->box.y1};
    sqlite3_bind_int64(st, 1, item->id);
    sqlite3_bind_int64(st, 2, page);
    sqlite3_bind_int(st, 3, (int)item->kind);
    sqlite3_bind_int64(st, 4, item->color);
    sqlite3_bind_int(st, 5, item->width);
    for (int i = 0; i < 4; i++)
        sqlite3_bind_int(st, 6 + i, box[i]);
    sqlite3_bind_blob(st, 10, data, size, free);
    sqlite3_bind_int(st, 11, item->layer);
    return storeRun(s, st);
}

bool storeAdd(Store *s, int64_t page, const InkItem *item, int64_t op)
{
    return forgetUndone(s, page) && insertItem(s, page, item) && addOp(s, page, op, OP_ADD, NULL, 0, &item->id, 1);
}

bool storeAddMany(Store *s, int64_t page, const InkItem *items, int count, int64_t op)
{
    int64_t *ids = count > 0 ? malloc((size_t)count * sizeof(*ids)) : NULL;
    bool ok = ids && forgetUndone(s, page);
    for (int i = 0; ok && i < count; i++) {
        ids[i] = items[i].id;
        ok = insertItem(s, page, &items[i]);
    }
    ok = ok && addOp(s, page, op, OP_ADD, NULL, 0, ids, count);
    free(ids);
    return ok;
}

// deleted_op of the items, where it's old.
static bool markItems(Store *s, const int64_t *ids, int count, int64_t to, int64_t old)
{
    sqlite3_stmt *st = storePrepare(s, "UPDATE items SET deleted_op=?2 WHERE id=?1 AND deleted_op=?3");
    if (!st)
        return false;
    int rc = SQLITE_DONE;
    for (int i = 0; i < count && rc == SQLITE_DONE; i++) {
        sqlite3_reset(st);
        sqlite3_bind_int64(st, 1, ids[i]);
        sqlite3_bind_int64(st, 2, to);
        sqlite3_bind_int64(st, 3, old);
        rc = sqlite3_step(st);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_DONE || storeFailed(s, rc, "marking items");
}

bool storeErase(Store *s, int64_t page, const int64_t *ids, int count, int64_t op)
{
    return count > 0 && forgetUndone(s, page) && markItems(s, ids, count, op, 0) &&
           addOp(s, page, op, OP_ERASE, ids, count, NULL, 0);
}

bool storeReplace(Store *s, int64_t page, const int64_t *erase, int erase_count, const InkItem *add, int add_count,
                  int64_t op)
{
    int64_t *added = add_count > 0 ? malloc((size_t)add_count * sizeof(*added)) : NULL;
    bool ok = erase_count > 0 && added && storeNeedFormat(s, 2) && forgetUndone(s, page);
    for (int i = 0; ok && i < add_count; i++) {
        added[i] = add[i].id;
        ok = insertItem(s, page, &add[i]);
    }
    ok = ok && markItems(s, erase, erase_count, op, 0) &&
         addOp(s, page, op, OP_REPLACE, erase, erase_count, added, add_count);
    free(added);
    return ok;
}

// The operation's items as before it (undo) or after it.
static bool applyOp(Store *s, int64_t page, const PageOp *op, bool undo)
{
    int64_t id = op->id;
    if (op->kind == OP_LAYERS)
        return writeLayers(s, page, undo ? op->layers_before : op->layers_after);
    if (op->kind == OP_ADD)
        return undo ? markItems(s, op->items, op->count, -id, 0) : markItems(s, op->items, op->count, 0, -id);
    bool ok = undo ? markItems(s, op->items, op->count, 0, id) : markItems(s, op->items, op->count, id, 0);
    return ok && (undo ? markItems(s, op->added, op->added_count, -id, 0)
                       : markItems(s, op->added, op->added_count, 0, -id));
}

static bool loadOp(Store *s, int64_t page, int64_t id, PageOp *op)
{
    sqlite3_stmt *st = storePrepare(s, "SELECT id, kind, items_before, items_after FROM ops WHERE id=?1 AND page=?2");
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, id);
    sqlite3_bind_int64(st, 2, page);
    int rc = sqlite3_step(st);
    bool ok = rc == SQLITE_ROW && readOp(st, op);
    sqlite3_finalize(st);
    return ok || storeFailed(s, rc == SQLITE_ROW || rc == SQLITE_DONE ? SQLITE_CORRUPT : rc, "an operation");
}

bool storeUndo(Store *s, int64_t page, int64_t id)
{
    PageOp op;
    if (!loadOp(s, page, id, &op))
        return false;
    bool ok = applyOp(s, page, &op, true);
    opFree(&op);
    int64_t before = 0;
    sqlite3_stmt *st = ok ? storePrepare(s, "SELECT max(id) FROM ops WHERE page=?1 AND id<?2") : NULL;
    if (!st)
        return false;
    sqlite3_bind_int64(st, 1, page);
    sqlite3_bind_int64(st, 2, id);
    if (sqlite3_step(st) == SQLITE_ROW)
        before = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    return setUndoPosition(s, page, before);
}

bool storeRedo(Store *s, int64_t page, int64_t id)
{
    PageOp op;
    if (!loadOp(s, page, id, &op))
        return false;
    bool ok = applyOp(s, page, &op, false);
    opFree(&op);
    return ok && setUndoPosition(s, page, id);
}

// Runs a statement with up to five numbers.
static bool runNumbers(Store *s, const char *sql, const int64_t *v, int count)
{
    sqlite3_stmt *st = storePrepare(s, sql);
    if (!st)
        return false;
    for (int i = 0; i < count; i++)
        sqlite3_bind_int64(st, i + 1, v[i]);
    return storeRun(s, st);
}

// A paper of format 6 on (cells of a size in pixels, any of them): older versions would read it as blank.
static bool paperFormat(Store *s, Paper paper)
{
    return !pixelCellPixels(paper) || storeNeedFormat(s, 6);
}

bool storeAddPage(Store *s, int64_t id, int position, int w, int h, Paper paper)
{
    const int64_t place[1] = {position}, page[5] = {id, position, w, h, (int64_t)paper};
    return paperFormat(s, paper) && runNumbers(s, "UPDATE pages SET pos=pos+1 WHERE pos>=?1", place, 1) &&
           runNumbers(s, "INSERT INTO pages(id, pos, w, h, paper) VALUES(?1,?2,?3,?4,?5)", page, 5);
}

bool storeDeletePage(Store *s, int64_t id)
{
    return runNumbers(s, "UPDATE pages SET pos=pos-1 WHERE pos>(SELECT pos FROM pages WHERE id=?1)", &id, 1) &&
           runNumbers(s, "DELETE FROM items WHERE page=?1", &id, 1) &&
           runNumbers(s, "DELETE FROM ops WHERE page=?1", &id, 1) &&
           runNumbers(s, "DELETE FROM meta WHERE key='layers '||?1", &id, 1) &&
           runNumbers(s, "DELETE FROM pages WHERE id=?1", &id, 1);
}

bool storeSetPaper(Store *s, int64_t page, Paper paper)
{
    const int64_t v[2] = {page, (int64_t)paper};
    return paperFormat(s, paper) && runNumbers(s, "UPDATE pages SET paper=?2, rev=rev+1 WHERE id=?1", v, 2);
}

bool storeSetTitle(Store *s, const char *title)
{
    char clean[STORE_TITLE_MAX];
    cleanTitle(title, clean, sizeof(clean));
    sqlite3_stmt *st = storePrepare(s, "INSERT OR REPLACE INTO meta(key, value) VALUES('title', ?1)");
    if (!st)
        return false;
    sqlite3_bind_text(st, 1, clean, -1, SQLITE_STATIC);
    return storeRun(s, st);
}

bool storeSetNumber(Store *s, const char *key, int64_t value)
{
    sqlite3_stmt *st = storePrepare(s, "INSERT OR REPLACE INTO meta(key, value) VALUES(?1, ?2)");
    if (!st)
        return false;
    sqlite3_bind_text(st, 1, key, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 2, value);
    return storeRun(s, st);
}

// --- The thumbnail: its width, its height and RGB565 pixels ---

bool storeSetThumb(Store *s, const Thumb *thumb)
{
    sqlite3_stmt *st = storePrepare(s, "INSERT OR REPLACE INTO meta(key, value) VALUES('thumb', ?1)");
    size_t size = 4 + (size_t)thumb->w * thumb->h * 2;
    uint16_t *data = st ? malloc(size) : NULL;
    if (!data) {
        sqlite3_finalize(st);
        return st ? storeFailed(s, SQLITE_NOMEM, "a thumbnail") : false;
    }
    data[0] = (uint16_t)thumb->w;
    data[1] = (uint16_t)thumb->h;
    memcpy(data + 2, thumb->pixels, size - 4);
    sqlite3_bind_blob(st, 1, data, (int)size, SQLITE_STATIC);
    bool ok = storeRun(s, st);
    free(data);
    return ok;
}

bool storeLoadThumb(Store *s, Thumb *thumb)
{
    *thumb = (Thumb){0};
    sqlite3_stmt *st = storePrepare(s, "SELECT value FROM meta WHERE key='thumb'");
    if (!st)
        return false;
    uint16_t size[2] = {0, 0};
    const uint8_t *data = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_blob(st, 0) : NULL;
    int bytes = sqlite3_column_bytes(st, 0);
    if (data && bytes > 4)
        memcpy(size, data, sizeof(size));
    if (size[0] > 0 && size[0] <= THUMB_MAX && size[1] > 0 && size[1] <= THUMB_MAX && bytes == 4 + size[0] * size[1] * 2)
        thumb->pixels = malloc((size_t)bytes - 4);
    if (thumb->pixels) {
        memcpy(thumb->pixels, data + 4, (size_t)bytes - 4);
        thumb->w = size[0], thumb->h = size[1];
    }
    sqlite3_finalize(st);
    return thumb->pixels != NULL;
}
