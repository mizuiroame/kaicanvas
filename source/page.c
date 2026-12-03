// SPDX-License-Identifier: AGPL-3.0-or-later
#include "page.h"

#include <stdlib.h>
#include <string.h>

void pageInit(Page *p)
{
    memset(p, 0, sizeof(*p));
    layersDefault(&p->layers);
}

static void opFree(PageOp *op)
{
    free(op->items);
    free(op->added);
    free(op->layers_before);
    free(op->layers_after);
    *op = (PageOp){0};
}

void pageFree(Page *p)
{
    for (int i = 0; i < p->item_count; i++)
        inkItemFree(&p->items[i]);
    for (int i = 0; i < p->op_count; i++)
        opFree(&p->ops[i]);
    free(p->items);
    free(p->ops);
    pageInit(p);
}

void pageDimensions(PageSize size, int *w, int *h)
{
    static const int SIZES[SIZE_COUNT][2] = {
        {INK_PT(960), INK_PT(540)},          // 16:9.
        {INK_PT(595.28), INK_PT(841.89)},    // A4, 210 x 297 mm.
        {INK_PT(612), INK_PT(792)},          // Letter, 8.5 x 11 in.
    };
    int i = size >= 0 && size < SIZE_COUNT ? (int)size : SIZE_SCREEN;
    *w = SIZES[i][0];
    *h = SIZES[i][1];
}

static bool roomForItem(Page *p)
{
    if (p->item_count < p->item_capacity)
        return true;
    int capacity = p->item_capacity ? p->item_capacity * 2 : 256;
    InkItem *items = realloc(p->items, (size_t)capacity * sizeof(*items));
    if (!items)
        return false;
    p->items = items;
    p->item_capacity = capacity;
    return true;
}

static bool roomForOp(Page *p)
{
    if (p->op_count < p->op_capacity)
        return true;
    int capacity = p->op_capacity ? p->op_capacity * 2 : 64;
    PageOp *ops = realloc(p->ops, (size_t)capacity * sizeof(*ops));
    if (!ops)
        return false;
    p->ops = ops;
    p->op_capacity = capacity;
    return true;
}

static bool fits(const Page *p, const InkItem *item)
{
    return p->item_count < PAGE_ITEMS_MAX && p->point_count + (size_t)item->count <= PAGE_POINTS_MAX &&
           (p->item_count == 0 || p->items[p->item_count - 1].id < item->id);
}

static void appendItem(Page *p, InkItem item)
{
    p->items[p->item_count++] = item;
    p->point_count += (size_t)item.count;
}

// Removes the items for which deleted_op is op (or is negative, when op is 0).
static void forgetItems(Page *p, int64_t op)
{
    int kept = 0;
    for (int i = 0; i < p->item_count; i++) {
        InkItem *item = &p->items[i];
        if (op ? item->deleted_op == op : item->deleted_op < 0) {
            p->point_count -= (size_t)item->count;
            inkItemFree(item);
        } else {
            p->items[kept++] = *item;
        }
    }
    p->item_count = kept;
}

static void forgetUndone(Page *p)
{
    if (p->op_position == p->op_count)
        return;
    for (int i = p->op_position; i < p->op_count; i++)
        opFree(&p->ops[i]);
    p->op_count = p->op_position;
    forgetItems(p, 0);
}

void pageTrim(Page *p)
{
    int extra = p->op_count - PAGE_HISTORY;
    if (extra <= 0)
        return;
    extra = extra > p->op_position ? p->op_position : extra;
    for (int i = 0; i < extra; i++) {
        if (p->ops[i].kind != OP_ADD)
            forgetItems(p, p->ops[i].id);
        opFree(&p->ops[i]);
    }
    memmove(p->ops, p->ops + extra, (size_t)(p->op_count - extra) * sizeof(*p->ops));
    p->op_count -= extra;
    p->op_position -= extra;
}

static void appendOp(Page *p, PageOp op)
{
    p->ops[p->op_count++] = op;
    p->op_position = p->op_count;
    pageTrim(p);
}

bool pageAdd(Page *p, InkItem item, int64_t op_id)
{
    if (!fits(p, &item) || !roomForItem(p) || !roomForOp(p))
        return false;
    int64_t *ids = malloc(sizeof(*ids));
    if (!ids)
        return false;
    ids[0] = item.id;
    forgetUndone(p);
    item.deleted_op = 0;
    appendItem(p, item);
    appendOp(p, (PageOp){.id = op_id, .kind = OP_ADD, .items = ids, .count = 1});
    return true;
}

InkItem *pageFind(Page *p, int64_t id)
{
    int low = 0, high = p->item_count - 1;
    while (low <= high) {
        int mid = low + (high - low) / 2;
        if (p->items[mid].id == id)
            return &p->items[mid];
        if (p->items[mid].id < id)
            low = mid + 1;
        else
            high = mid - 1;
    }
    return NULL;
}

// The ids of the items on the page among ids, marked as erased by op_id; how many (none: nothing marked).
static int markErased(Page *p, const int64_t *ids, int count, int64_t op_id, int64_t *erased)
{
    int n = 0;
    for (int i = 0; i < count; i++) {
        InkItem *item = pageFind(p, ids[i]);
        if (item)
            item->hidden = false;
        if (item && item->deleted_op == 0) {
            item->deleted_op = op_id;
            erased[n++] = ids[i];
        }
    }
    return n;
}

bool pageErase(Page *p, const int64_t *ids, int count, int64_t op_id)
{
    if (count < 1 || !roomForOp(p))
        return false;
    int64_t *erased = malloc((size_t)count * sizeof(*erased));
    int n = erased ? markErased(p, ids, count, op_id, erased) : 0;
    if (n == 0) {
        free(erased);
        return false;
    }
    forgetUndone(p);
    appendOp(p, (PageOp){.id = op_id, .kind = OP_ERASE, .items = erased, .count = n});
    return true;
}

static bool fitsAll(const Page *p, const InkItem *add, int count)
{
    size_t points = p->point_count;
    int64_t last = p->item_count ? p->items[p->item_count - 1].id : 0;
    for (int i = 0; i < count; i++) {
        if (add[i].id <= last || add[i].count < 1)
            return false;
        last = add[i].id;
        points += (size_t)add[i].count;
    }
    return p->item_count + count <= PAGE_ITEMS_MAX && points <= PAGE_POINTS_MAX;
}

static bool roomForItems(Page *p, int count)
{
    int capacity = p->item_capacity ? p->item_capacity : 256;
    while (capacity < p->item_count + count)
        capacity *= 2;
    if (capacity == p->item_capacity)
        return true;
    InkItem *items = realloc(p->items, (size_t)capacity * sizeof(*items));
    if (!items)
        return false;
    p->items = items;
    p->item_capacity = capacity;
    return true;
}

bool pageReplace(Page *p, const int64_t *erase, int erase_count, InkItem *add, int add_count, int64_t op_id)
{
    if (erase_count < 1 || add_count < 1 || !fitsAll(p, add, add_count) || !roomForItems(p, add_count) ||
        !roomForOp(p))
        return false;
    int64_t *erased = malloc((size_t)erase_count * sizeof(*erased)), *added = malloc((size_t)add_count * sizeof(*added));
    int n = erased && added ? markErased(p, erase, erase_count, op_id, erased) : 0;
    if (n == 0) {
        free(erased);
        free(added);
        return false;
    }
    forgetUndone(p);
    for (int i = 0; i < add_count; i++) {
        add[i].deleted_op = 0;
        add[i].hidden = false;
        added[i] = add[i].id;
        appendItem(p, add[i]);
    }
    appendOp(p, (PageOp){.id = op_id, .kind = OP_REPLACE, .items = erased, .count = n, .added = added, .added_count = add_count});
    return true;
}

static void setState(Page *p, const int64_t *ids, int count, int64_t state, InkBox *changed)
{
    for (int i = 0; i < count; i++) {
        InkItem *item = pageFind(p, ids[i]);
        if (!item)
            continue;
        item->deleted_op = state;
        *changed = inkBoxJoin(*changed, item->box);
    }
}

bool pageAddMany(Page *p, InkItem *items, int count, int64_t op_id)
{
    if (count < 1 || !fitsAll(p, items, count) || !roomForItems(p, count) || !roomForOp(p))
        return false;
    int64_t *ids = malloc((size_t)count * sizeof(*ids));
    if (!ids)
        return false;
    forgetUndone(p);
    for (int i = 0; i < count; i++) {
        items[i].deleted_op = 0;
        items[i].hidden = false;
        ids[i] = items[i].id;
        appendItem(p, items[i]);
    }
    appendOp(p, (PageOp){.id = op_id, .kind = OP_ADD, .items = ids, .count = count});
    return true;
}

// Puts the operation's items in the state they have before it (undo) or after it.
static void apply(Page *p, const PageOp *op, bool undo, InkBox *changed)
{
    *changed = inkBoxEmpty();
    if (op->kind == OP_LAYERS) {
        p->layers = undo ? *op->layers_before : *op->layers_after;
        if (layersFind(&p->layers, p->active_layer) < 0)
            p->active_layer = p->layers.at[p->layers.count - 1].id;
        *changed = (InkBox){0, 0, p->w, p->h};
        return;
    }
    if (op->kind == OP_ADD) {
        setState(p, op->items, op->count, undo ? -op->id : 0, changed);
        return;
    }
    setState(p, op->items, op->count, undo ? 0 : op->id, changed);
    setState(p, op->added, op->added_count, undo ? -op->id : 0, changed);
}

bool pageCanUndo(const Page *p)
{
    return p->op_position > 0;
}

bool pageCanRedo(const Page *p)
{
    return p->op_position < p->op_count;
}

bool pageUndo(Page *p, InkBox *changed)
{
    if (!pageCanUndo(p))
        return false;
    apply(p, &p->ops[--p->op_position], true, changed);
    return true;
}

bool pageRedo(Page *p, InkBox *changed)
{
    if (!pageCanRedo(p))
        return false;
    apply(p, &p->ops[p->op_position++], false, changed);
    return true;
}

int pageTouched(const Page *p, float x0, float y0, float x1, float y1, float radius, int64_t *ids, int max)
{
    int n = 0;
    for (int i = 0; i < p->item_count && n < max; i++) {
        const InkItem *item = &p->items[i];
        if (pageShows(item) && item->layer == p->active_layer && inkTouches(item, x0, y0, x1, y1, radius))
            ids[n++] = item->id;
    }
    return n;
}

int pageShown(const Page *p)
{
    int n = 0;
    for (int i = 0; i < p->item_count; i++)
        n += pageShows(&p->items[i]);
    return n;
}

bool pageLoadItem(Page *p, InkItem item)
{
    if (!fits(p, &item) || !roomForItem(p))
        return false;
    appendItem(p, item);
    return true;
}

bool pageLoadOp(Page *p, PageOp op)
{
    if ((p->op_count > 0 && p->ops[p->op_count - 1].id >= op.id) || !roomForOp(p))
        return false;
    p->ops[p->op_count++] = op;
    return true;
}

// --- Layers ---

bool pageSetLayers(Page *p, const Layers *after, int64_t op_id)
{
    if (!roomForOp(p))
        return false;
    Layers *before = malloc(sizeof(*before)), *copy = malloc(sizeof(*copy));
    if (!before || !copy) {
        free(before);
        free(copy);
        return false;
    }
    *before = p->layers;
    *copy = *after;
    forgetUndone(p);
    p->layers = *after;
    if (layersFind(&p->layers, p->active_layer) < 0)
        p->active_layer = p->layers.at[p->layers.count - 1].id;
    appendOp(p, (PageOp){.id = op_id, .kind = OP_LAYERS, .layers_before = before, .layers_after = copy});
    return true;
}

int32_t pageNewLayerId(const Page *p)
{
    int32_t most = -1;
    for (int i = 0; i < p->layers.count; i++)
        most = p->layers.at[i].id > most ? p->layers.at[i].id : most;
    for (int i = 0; i < p->item_count; i++)
        most = p->items[i].layer > most ? p->items[i].layer : most;
    return most < LAYER_ID_MAX ? most + 1 : -1;
}

int pageActiveIndex(const Page *p)
{
    int i = layersFind(&p->layers, p->active_layer);
    return i >= 0 ? i : p->layers.count - 1;
}

bool pageDrawn(const Page *p, const InkItem *item)
{
    int i = pageShows(item) ? layersFind(&p->layers, item->layer) : -1;
    return i >= 0 && !p->layers.at[i].hidden && p->layers.at[i].opacity > 0;
}

bool pageOnTop(const Page *p, const InkItem *item)
{
    int at = layersFind(&p->layers, item->layer);
    if (at < 0 || p->layers.at[at].opacity < 100)
        return false;
    for (int i = 0; i < p->item_count; i++) {
        const InkItem *other = &p->items[i];
        if (other->layer != item->layer && pageDrawn(p, other) && layersFind(&p->layers, other->layer) > at &&
            inkBoxMeets(other->box, item->box))
            return false;
    }
    return true;
}
