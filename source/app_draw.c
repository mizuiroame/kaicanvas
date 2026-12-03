// SPDX-License-Identifier: AGPL-3.0-or-later
// Strokes: the pen's and the highlighter's, the eraser's, the hand's. Points
// come in layout pixels, from a finger, the stick's cursor or the mouse.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "brush.h"
#include "inkcut.h"
#include "inktext.h"
#include "pixel.h"
#include "shape.h"
#include "lang.h"

#define TOUCHED_MAX 256
#define SMOOTHING_STEP 25
#define CUT_PIECES_MAX 256  // Of one stroke cut by one pass: more are left out (erased).

void canvasReload(App *app)
{
    Canvas *c = &app->canvas;
    appNotice(app, NOTICE_ERROR, T("There isn't enough memory: the page is read again."));
    c->loading = true;
    saverLoadPage(c->info.pages[c->page_index].id);
}

// --- Ink ---

static bool beginInk(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    Tool tool = (Tool)app->prefs.tool;
    StrokeStyle style = {toolWidth(tool, *canvasWidth(app)), app->prefs.smoothing * SMOOTHING_STEP,
                         tool == TOOL_PEN && brushSpeedWidth((Brush)app->prefs.brush, app->prefs.speed_width)};
    c->straight = false;
    return strokeBegin(&c->builder, &style, x, y);
}

InkKind canvasInkKind(const App *app)
{
    Tool tool = (Tool)app->prefs.tool;
    return tool == TOOL_MARKER ? INK_HIGHLIGHTER : tool == TOOL_PEN ? brushKind((Brush)app->prefs.brush) : INK_PEN;
}

// The stroke built, as an item of the page. False if it's all off the page (and nothing is kept).
static bool keepInk(App *app)
{
    Canvas *c = &app->canvas;
    Tool tool = (Tool)app->prefs.tool;
    const StrokeBuilder *s = &c->builder;
    InkItem item = {.id = c->info.next_item, .kind = canvasInkKind(app),
                    .color = toolColor(tool, *canvasColor(app)), .width = (uint16_t)s->style.width,
                    .box = inkBoxOf(s->points, s->count), .points = s->points, .count = s->count,
                    .layer = c->page.active_layer};
    InkItem kept;
    if (s->count < 1 || !inkBoxMeets(item.box, (InkBox){0, 0, c->page.w, c->page.h}))
        return false;
    if (!inkItemCopy(&kept, &item)) {
        canvasReload(app);
        return false;
    }
    if (tool == TOOL_PEN && app->prefs.brush == BRUSH_CALLIGRAPHY) {  // The nib's radii, kept as a pen's.
        brushNib(kept.points, kept.count);
        item.box = kept.box = inkBoxOf(kept.points, kept.count);
        item.points = kept.points;
    }
    if (symmetryKeep(app, &kept))
        return true;
    if (!pageAdd(&c->page, kept, c->info.next_op)) {
        inkItemFree(&kept);
        appNotice(app, NOTICE_ERROR, T("This page is full: go on in another."));
        return false;
    }
    if (!saverAdd(c->page.id, &item, c->info.next_op, appNow()))
        canvasReload(app);
    c->info.next_item++;
    c->info.next_op++;
    tilesAdd(&c->tiles, &c->page, pageFind(&c->page, item.id));
    return true;
}

static void moveInk(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    if (app->prefs.tool == TOOL_SHAPE) {  // Only where it began and where it is.
        c->builder.raw_x = x, c->builder.raw_y = y;
        return;
    }
    if (strokeAdd(&c->builder, x, y) || c->straight)
        return;
    // The stroke is as long as one can be: it goes on as another.
    strokeEnd(&c->builder);
    keepInk(app);
    if (!beginInk(app, x, y))
        c->stroke = STROKE_NONE;
}

// The shape dragged, as a pen stroke.
static void keepShape(App *app)
{
    Canvas *c = &app->canvas;
    InkPoint points[SHAPE_POINTS_MAX];
    int n = canvasShape(app, points);
    if (pixelShape(app, points, n))
        return;
    InkItem item = {.kind = INK_PEN, .color = toolColor(TOOL_PEN, app->prefs.pen_color),
                    .width = (uint16_t)c->builder.style.width, .count = n};
    item.box = inkBoxOf(points, n);
    item.points = malloc((size_t)n * sizeof(InkPoint));
    if (!item.points) {
        canvasReload(app);
        return;
    }
    memcpy(item.points, points, (size_t)n * sizeof(InkPoint));
    if (inkBoxMeets(item.box, (InkBox){0, 0, c->page.w, c->page.h}))
        canvasAddItem(app, &item);
    else
        inkItemFree(&item);
}

int canvasShape(const App *app, InkPoint *out)
{
    const StrokeBuilder *b = &app->canvas.builder;
    return shapePoints((ShapeKind)app->prefs.shape, b->first_x, b->first_y, b->raw_x, b->raw_y, b->style.width / 2, out);
}

static void endInk(App *app)
{
    Canvas *c = &app->canvas;
    if (app->prefs.tool == TOOL_SHAPE) {
        keepShape(app);
        strokeCancel(&c->builder);
        return;
    }
    if (c->straight)
        strokeMakeStraight(&c->builder);
    strokeEnd(&c->builder);
    keepInk(app);
    strokeCancel(&c->builder);
}

// --- Items made whole (texts, shapes, moved or cut ones) ---

static void measured(App *app, InkItem *item)
{
    item->id = app->canvas.info.next_item++;
    item->deleted_op = 0;
    item->hidden = false;
    item->layer = app->canvas.page.active_layer;
    if (item->kind == INK_TEXT)
        item->box = inkTextBox(item);
    else
        item->box = inkBoxOf(item->points, item->count);
}

bool canvasAddItem(App *app, InkItem *item)
{
    Canvas *c = &app->canvas;
    if (symmetryKeep(app, item))
        return true;
    measured(app, item);
    InkItem saved = *item;
    if (!pageAdd(&c->page, *item, c->info.next_op)) {
        inkItemFree(item);
        appNotice(app, NOTICE_ERROR, T("This page is full: go on in another."));
        return false;
    }
    if (!saverAdd(c->page.id, &saved, c->info.next_op, appNow()))
        canvasReload(app);
    c->info.next_op++;
    tilesAdd(&c->tiles, &c->page, pageFind(&c->page, saved.id));
    return true;
}

bool canvasReplace(App *app, const int64_t *erase, int erase_count, InkItem *add, int add_count)
{
    Canvas *c = &app->canvas;
    InkBox changed = inkBoxEmpty();
    for (int i = 0; i < add_count; i++) {
        measured(app, &add[i]);
        changed = inkBoxJoin(changed, add[i].box);
    }
    for (int i = 0; i < erase_count; i++) {
        const InkItem *item = pageFind(&c->page, erase[i]);
        changed = item ? inkBoxJoin(changed, item->box) : changed;
    }
    bool done = erase_count > 0 ? pageReplace(&c->page, erase, erase_count, add, add_count, c->info.next_op)
                                : pageAddMany(&c->page, add, add_count, c->info.next_op);
    if (!done) {
        for (int i = 0; i < add_count; i++)
            inkItemFree(&add[i]);
        return false;
    }
    const PageOp *op = &c->page.ops[c->page.op_count - 1];
    InkItem *kept = malloc((size_t)add_count * sizeof(*kept));
    for (int i = 0; kept && i < add_count; i++)
        kept[i] = *pageFind(&c->page, erase_count > 0 ? op->added[i] : op->items[i]);  // The page's: the saver copies.
    if (!kept || !saverReplace(c->page.id, op->items, erase_count > 0 ? op->count : 0, kept, add_count, c->info.next_op,
                               appNow()))
        canvasReload(app);
    free(kept);
    c->info.next_op++;
    tilesStale(&c->tiles, changed);
    return true;
}

// --- The eraser ---

static bool rememberErased(Canvas *c, int64_t id)
{
    if (c->erasing_count == c->erasing_capacity) {
        int capacity = c->erasing_capacity ? c->erasing_capacity * 2 : TOUCHED_MAX;
        int64_t *ids = realloc(c->erasing, (size_t)capacity * sizeof(*ids));
        if (!ids)
            return false;
        c->erasing = ids;
        c->erasing_capacity = capacity;
    }
    c->erasing[c->erasing_count++] = id;
    return true;
}

static void rememberPath(Canvas *c, float x, float y)
{
    if (c->cut_count == c->cut_capacity) {
        int capacity = c->cut_capacity ? c->cut_capacity * 2 : 256;
        InkPoint *more = realloc(c->cut_path, (size_t)capacity * sizeof(*more));
        if (!more)
            return;  // The path so far is what cuts.
        c->cut_path = more, c->cut_capacity = capacity;
    }
    c->cut_path[c->cut_count++] = (InkPoint){(int32_t)lroundf(x), (int32_t)lroundf(y), 0};
}

// Hides what the eraser goes over, until it's lifted.
static void eraseTo(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    int64_t ids[TOUCHED_MAX];
    float radius = (float)toolWidth(TOOL_ERASER, app->prefs.eraser_width) / 2.0f;
    for (int n = TOUCHED_MAX; n == TOUCHED_MAX;) {  // More than fit at once: what's left, in another go.
        n = pageTouched(&c->page, c->erase_x, c->erase_y, x, y, radius, ids, TOUCHED_MAX);
        for (int i = 0; i < n; i++) {
            InkItem *item = pageFind(&c->page, ids[i]);
            if (!rememberErased(c, ids[i]))
                return;
            item->hidden = true;
            tilesStale(&c->tiles, item->box);
        }
    }
    c->erase_x = x;
    c->erase_y = y;
    if (app->prefs.eraser_cuts || pixelSide(&c->page))
        rememberPath(c, x, y);
}

static int compareIds(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return x < y ? -1 : x > y;
}

void canvasEraseItems(App *app, const int64_t *ids, int count)
{
    Canvas *c = &app->canvas;
    int64_t *sorted = count > 0 ? malloc((size_t)count * sizeof(*sorted)) : NULL;
    if (!sorted)
        return;
    memcpy(sorted, ids, (size_t)count * sizeof(*sorted));
    qsort(sorted, (size_t)count, sizeof(*sorted), compareIds);
    InkBox changed = inkBoxEmpty();
    for (int i = 0; i < count; i++) {
        InkItem *item = pageFind(&c->page, sorted[i]);
        changed = item ? inkBoxJoin(changed, item->box) : changed;
    }
    if (pageErase(&c->page, sorted, count, c->info.next_op)) {
        if (!saverErase(c->page.id, sorted, count, c->info.next_op, appNow()))
            canvasReload(app);
        c->info.next_op++;
        tilesStale(&c->tiles, changed);
    }
    free(sorted);
}

static float eraserRadius(const App *app)
{
    return (float)toolWidth(TOOL_ERASER, app->prefs.eraser_width) / 2.0f;
}

void canvasCutPieces(App *app, void (*fn)(void *context, const InkItem *piece), void *context)
{
    Canvas *c = &app->canvas;
    InkItem pieces[CUT_PIECES_MAX];
    if (c->stroke != STROKE_ERASING || !(app->prefs.eraser_cuts || pixelSide(&c->page)))
        return;
    for (int i = 0; i < c->erasing_count; i++) {
        const InkItem *item = pageFind(&c->page, c->erasing[i]);
        int n = item ? inkCut(item, c->cut_path, c->cut_count, eraserRadius(app), pieces, CUT_PIECES_MAX) : 0;
        for (int k = 0; k < n; k++) {
            fn(context, &pieces[k]);
            inkItemFree(&pieces[k]);
        }
        if (n == INK_CUT_UNTOUCHED && item)
            fn(context, item);
    }
}

// What the eraser that cuts went over, replaced by what's left of it (texts go whole).
static void endCutting(App *app)
{
    Canvas *c = &app->canvas;
    InkItem *all = NULL;
    int count = 0, kept = 0;
    int64_t *gone = malloc((size_t)c->erasing_count * sizeof(*gone));
    for (int i = 0; gone && i < c->erasing_count; i++) {
        InkItem *item = pageFind(&c->page, c->erasing[i]), pieces[CUT_PIECES_MAX];
        if (!item)
            continue;
        int n = inkCut(item, c->cut_path, c->cut_count, eraserRadius(app), pieces, CUT_PIECES_MAX);
        InkItem *more = n > 0 ? realloc(all, (size_t)(count + n) * sizeof(*more)) : all;
        if (n == INK_CUT_UNTOUCHED && item->kind != INK_TEXT) {
            item->hidden = false;  // Near, but not under it.
            continue;
        }
        if (n == INK_CUT_NO_MEMORY || (n > 0 && !more)) {
            for (int k = 0; k < n; k++)
                inkItemFree(&pieces[k]);
            item->hidden = false;
            continue;
        }
        all = more;
        memcpy(all + count, pieces, (size_t)(n > 0 ? n : 0) * sizeof(*pieces));
        count += n > 0 ? n : 0;
        gone[kept++] = c->erasing[i];
        item->hidden = false;
        tilesStale(&c->tiles, item->box);
    }
    if (count == 0)
        canvasEraseItems(app, gone, kept);  // Nothing left of them: as the other eraser (format 1 stays).
    else if (!canvasReplace(app, gone, kept, all, count))
        appNotice(app, NOTICE_ERROR, T("This page is full: go on in another."));
    free(all);
    free(gone);
}

static void endErasing(App *app)
{
    Canvas *c = &app->canvas;
    if (c->erasing_count > 0 && (app->prefs.eraser_cuts || pixelSide(&c->page))) {  // Pixels go cell by cell.
        endCutting(app);
    } else if (c->erasing_count > 0) {
        for (int i = 0; i < c->erasing_count; i++) {
            InkItem *item = pageFind(&c->page, c->erasing[i]);
            if (item)
                item->hidden = false;
        }
        canvasEraseItems(app, c->erasing, c->erasing_count);
    }
    c->erasing_count = 0;
    c->cut_count = 0;
}

static void cancelErasing(Canvas *c)
{
    for (int i = 0; i < c->erasing_count; i++) {
        InkItem *item = pageFind(&c->page, c->erasing[i]);
        if (!item)
            continue;
        item->hidden = false;
        tilesStale(&c->tiles, item->box);
    }
    c->erasing_count = 0;
}

// --- Any tool ---

void drawBegin(App *app, float x, float y, DrawBy by)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app))
        return;
    if (c->stroke != STROKE_NONE)
        drawEnd(app);
    c->by = by;
    if (app->prefs.tool != TOOL_HAND && canvasLayerHidden(app)) {
        appNotice(app, NOTICE_INFO, T("This layer is hidden: show it to draw on it."));
        return;
    }
    float px, py;
    viewportToPage(&c->view, x, y, &px, &py);
    c->erase_x = px, c->erase_y = py;
    if (app->prefs.tool == TOOL_HAND) {
        c->stroke = STROKE_PANNING;
        c->erase_x = x, c->erase_y = y;  // Here, where the hand was: pixels.
    } else if (app->prefs.tool == TOOL_ERASER) {
        c->stroke = STROKE_ERASING;
        c->cut_count = 0;
        eraseTo(app, px, py);
    } else if (app->prefs.tool == TOOL_TEXT) {
        c->stroke = STROKE_TEXT;
        textBegin(app, px, py);
    } else if (app->prefs.tool == TOOL_LASSO) {
        c->stroke = STROKE_LASSO;
        lassoBegin(app, px, py);
    } else if ((app->prefs.tool == TOOL_PEN || app->prefs.tool == TOOL_MARKER) && pixelSide(&c->page)) {
        if (pixelBegin(app, px, py))
            c->stroke = STROKE_PIXELS;
    } else if (beginInk(app, px, py)) {
        c->stroke = STROKE_INK;
    }
}

void drawMove(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    float px, py;
    viewportToPage(&c->view, x, y, &px, &py);
    if (c->stroke == STROKE_INK) {
        moveInk(app, px, py);
    } else if (c->stroke == STROKE_ERASING) {
        eraseTo(app, px, py);
    } else if (c->stroke == STROKE_TEXT) {
        textMove(app, px, py);
    } else if (c->stroke == STROKE_LASSO) {
        lassoMove(app, px, py);
    } else if (c->stroke == STROKE_PIXELS) {
        pixelMove(app, px, py);
    } else if (c->stroke == STROKE_PANNING) {
        viewportPan(&c->view, x - c->erase_x, y - c->erase_y);
        c->erase_x = x, c->erase_y = y;
    }
}

void drawEnd(App *app)
{
    Canvas *c = &app->canvas;
    StrokeState was = c->stroke;
    c->stroke = STROKE_NONE;
    if (was == STROKE_INK)
        endInk(app);
    else if (was == STROKE_ERASING)
        endErasing(app);
    else if (was == STROKE_TEXT)
        textEnd(app);
    else if (was == STROKE_LASSO)
        lassoEnd(app);
    else if (was == STROKE_PIXELS)
        pixelEnd(app);
}

void drawCancel(App *app)
{
    Canvas *c = &app->canvas;
    if (c->stroke == STROKE_INK)
        strokeCancel(&c->builder);
    else if (c->stroke == STROKE_ERASING)
        cancelErasing(c);
    else if (c->stroke == STROKE_TEXT)
        textCancel(app);
    else if (c->stroke == STROKE_LASSO)
        lassoCancel(app);
    else if (c->stroke == STROKE_PIXELS)
        pixelCancel(app);
    c->stroke = STROKE_NONE;
}
