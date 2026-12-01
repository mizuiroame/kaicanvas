// SPDX-License-Identifier: AGPL-3.0-or-later
#include "page.h"

#include <stdlib.h>
#include <string.h>

void pageInit(Page *p)
{
    memset(p, 0, sizeof(*p));
}

static void opFree(PageOp *op)
{
    free(op->items);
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
        if (p->ops[i].kind == OP_ERASE)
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
    appendOp(p, (PageOp){op_id, OP_ADD, ids, 1});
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

bool pageErase(Page *p, const int64_t *ids, int count, int64_t op_id)
{
    if (count < 1 || !roomForOp(p))
        return false;
    int64_t *erased = malloc((size_t)count * sizeof(*erased));
    if (!erased)
        return false;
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
    if (n == 0) {
        free(erased);
        return false;
    }
    forgetUndone(p);
    appendOp(p, (PageOp){op_id, OP_ERASE, erased, n});
    return true;
}

// Puts the operation's items in the state they have before it (undo) or after it.
static void apply(Page *p, const PageOp *op, bool undo, InkBox *changed)
{
    int64_t state = op->kind == OP_ADD ? (undo ? -op->id : 0) : (undo ? 0 : op->id);
    *changed = inkBoxEmpty();
    for (int i = 0; i < op->count; i++) {
        InkItem *item = pageFind(p, op->items[i]);
        if (!item)
            continue;
        item->deleted_op = state;
        *changed = inkBoxJoin(*changed, item->box);
    }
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
        if (pageShows(item) && inkTouches(item, x0, y0, x1, y1, radius))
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
