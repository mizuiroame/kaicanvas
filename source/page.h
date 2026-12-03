// SPDX-License-Identifier: AGPL-3.0-or-later
// A page in memory: its items (also the erased ones that undo can bring
// back) and its history of operations. Pure: the app draws from it, and the
// store (store.h) saves the same operations in the same order.
#pragma once

#include <stddef.h>

#include "ink.h"
#include "layers.h"

#define PAGE_HISTORY 500        // Operations that can be undone, per page.
#define PAGE_ITEMS_MAX 50000
#define PAGE_POINTS_MAX 4000000  // About 48 MB.
#define PAGE_SIZE_MIN INK_PT(72)
#define PAGE_SIZE_MAX INK_PT(2000)

typedef enum {
    PAPER_PLAIN,
    PAPER_RULED,
    PAPER_GRID,
    PAPER_DOTS,
    PAPER_PIXEL8,  // Pixel art: cells, 8 across the page (pixel.h).
    PAPER_PIXEL16,
    PAPER_PIXEL32,
    PAPER_PIXEL64,
    PAPER_PX8,  // Pixel art: cells 8 pixels wide in the page's picture (pixel.h; format 6 on).
    PAPER_PX12,
    PAPER_PX16,
    PAPER_PX24,
    PAPER_COUNT
} Paper;
typedef enum { SIZE_SCREEN, SIZE_A4, SIZE_LETTER, SIZE_COUNT } PageSize;  // SIZE_SCREEN: 16:9, the default.
// OP_REPLACE (format 2 on): some items erased and others in their place, as one step (moved, cut, edited).
// OP_LAYERS (format 4 on): the page's layers as they were and as they became (added, removed, moved, changed).
typedef enum { OP_ADD = 1, OP_ERASE = 2, OP_REPLACE = 3, OP_LAYERS = 4 } OpKind;

typedef struct {
    int64_t id;
    OpKind kind;
    int64_t *items;  // The items added (OP_ADD) or erased (OP_ERASE, OP_REPLACE).
    int count;
    int64_t *added;  // OP_REPLACE: the items put in their place.
    int added_count;
    Layers *layers_before, *layers_after;  // OP_LAYERS.
} PageOp;

typedef struct {
    int64_t id;
    int w, h;  // Units.
    Paper paper;
    bool guides_hidden;  // Not kept: drawn without the paper's lines, grid or dots.
    Layers layers;       // Bottom first.
    int32_t active_layer;  // Not kept: the one drawn on, erased, chosen from (always one of layers).
    InkItem *items;  // By id: oldest (at the bottom) first.
    int item_count, item_capacity;
    size_t point_count;
    PageOp *ops;     // Oldest first; those from op_position on are undone (they can be redone).
    int op_count, op_capacity, op_position;
} Page;

void pageInit(Page *p);
void pageFree(Page *p);
void pageDimensions(PageSize size, int *w, int *h);

// Adds an item (its points become the page's) with operation op_id. The undone operations are forgotten.
// False, with nothing changed and the points still the caller's, if there's no room.
bool pageAdd(Page *p, InkItem item, int64_t op_id);
// Erases the items (on the page) as one operation. False if nothing changed.
bool pageErase(Page *p, const int64_t *ids, int count, int64_t op_id);
// Erases some items (on the page) and adds others (their ids above every other, growing; their points and
// words become the page's) as one operation. False, with nothing changed and the items still the caller's, if
// none of the erased is on the page or there's no room.
// Adds several items as one operation (undone together). False as pageAdd.
bool pageAddMany(Page *p, InkItem *items, int count, int64_t op_id);
bool pageReplace(Page *p, const int64_t *erase, int erase_count, InkItem *add, int add_count, int64_t op_id);
// Undoes the last operation, or redoes the last undone one: the area that changed. False if there's none.
bool pageUndo(Page *p, InkBox *changed);
bool pageRedo(Page *p, InkBox *changed);
bool pageCanUndo(const Page *p);
bool pageCanRedo(const Page *p);
// The operations older than PAGE_HISTORY are forgotten, with what they erased. pageAdd and pageErase call it.
void pageTrim(Page *p);

InkItem *pageFind(Page *p, int64_t id);
// The layers become after, as one operation that undo takes back. False if there's no memory.
bool pageSetLayers(Page *p, const Layers *after, int64_t op_id);
// An id for a new layer: above every layer's and every item's (an erased layer's items keep theirs). -1: none left.
int32_t pageNewLayerId(const Page *p);
// The active layer's place in layers.
int pageActiveIndex(const Page *p);
// Shown, and on a layer that is shown (not removed, not hidden, not at 0 %).
bool pageDrawn(const Page *p, const InkItem *item);
// The item can be drawn over what's drawn now: its layer is at 100 % and nothing drawn is above it there.
bool pageOnTop(const Page *p, const InkItem *item);
static inline bool pageShows(const InkItem *item)
{
    return item->deleted_op == 0 && !item->hidden;
}
// The items of the active layer that the eraser's path touches: up to max ids; how many.
int pageTouched(const Page *p, float x0, float y0, float x1, float y1, float radius, int64_t *ids, int max);
// Items shown.
int pageShown(const Page *p);

// For the store's loading: appends an item (ids must grow) or an operation, as saved. False if they can't be.
bool pageLoadItem(Page *p, InkItem item);
bool pageLoadOp(Page *p, PageOp op);
