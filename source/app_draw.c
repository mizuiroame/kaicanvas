// SPDX-License-Identifier: AGPL-3.0-or-later
// Strokes: the pen's and the highlighter's, the eraser's, the hand's. Points
// come in layout pixels, from a finger, the stick's cursor or the mouse.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "inktext.h"
#include "shape.h"
#include "lang.h"

#define TOUCHED_MAX 256
#define SMOOTHING_STEP 25

static void reloadPage(App *app)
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
                         tool == TOOL_PEN && app->prefs.speed_width};
    c->straight = false;
    return strokeBegin(&c->builder, &style, x, y);
}

// The stroke built, as an item of the page. False if it's all off the page (and nothing is kept).
static bool keepInk(App *app)
{
    Canvas *c = &app->canvas;
    Tool tool = (Tool)app->prefs.tool;
    const StrokeBuilder *s = &c->builder;
    InkItem item = {.id = c->info.next_item, .kind = tool == TOOL_MARKER ? INK_HIGHLIGHTER : INK_PEN,
                    .color = toolColor(tool, *canvasColor(app)), .width = (uint16_t)s->style.width,
                    .box = inkBoxOf(s->points, s->count), .points = s->points, .count = s->count};
    InkItem kept;
    if (s->count < 1 || !inkBoxMeets(item.box, (InkBox){0, 0, c->page.w, c->page.h}))
        return false;
    if (!inkItemCopy(&kept, &item)) {
        reloadPage(app);
        return false;
    }
    if (!pageAdd(&c->page, kept, c->info.next_op)) {
        inkItemFree(&kept);
        appNotice(app, NOTICE_ERROR, T("This page is full: go on in another."));
        return false;
    }
    if (!saverAdd(c->page.id, &item, c->info.next_op, appNow()))
        reloadPage(app);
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
    InkItem item = {.kind = INK_PEN, .color = toolColor(TOOL_PEN, app->prefs.pen_color),
                    .width = (uint16_t)c->builder.style.width, .count = n};
    item.box = inkBoxOf(points, n);
    item.points = malloc((size_t)n * sizeof(InkPoint));
    if (!item.points) {
        reloadPage(app);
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
    if (item->kind == INK_TEXT)
        item->box = inkTextBox(item);
    else
        item->box = inkBoxOf(item->points, item->count);
}

bool canvasAddItem(App *app, InkItem *item)
{
    Canvas *c = &app->canvas;
    measured(app, item);
    InkItem saved = *item;
    if (!pageAdd(&c->page, *item, c->info.next_op)) {
        inkItemFree(item);
        appNotice(app, NOTICE_ERROR, T("This page is full: go on in another."));
        return false;
    }
    if (!saverAdd(c->page.id, &saved, c->info.next_op, appNow()))
        reloadPage(app);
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
    if (!pageReplace(&c->page, erase, erase_count, add, add_count, c->info.next_op)) {
        for (int i = 0; i < add_count; i++)
            inkItemFree(&add[i]);
        return false;
    }
    const PageOp *op = &c->page.ops[c->page.op_count - 1];
    InkItem *kept = malloc((size_t)add_count * sizeof(*kept));
    for (int i = 0; kept && i < add_count; i++)
        kept[i] = *pageFind(&c->page, op->added[i]);  // The page's: the saver copies them.
    if (!kept || !saverReplace(c->page.id, op->items, op->count, kept, add_count, c->info.next_op, appNow()))
        reloadPage(app);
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
}

static int compareIds(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return x < y ? -1 : x > y;
}

static void endErasing(App *app)
{
    Canvas *c = &app->canvas;
    if (c->erasing_count == 0)
        return;
    qsort(c->erasing, (size_t)c->erasing_count, sizeof(*c->erasing), compareIds);
    if (pageErase(&c->page, c->erasing, c->erasing_count, c->info.next_op)) {
        if (!saverErase(c->page.id, c->erasing, c->erasing_count, c->info.next_op, appNow()))
            reloadPage(app);
        c->info.next_op++;
    }
    c->erasing_count = 0;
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
    float px, py;
    viewportToPage(&c->view, x, y, &px, &py);
    c->erase_x = px, c->erase_y = py;
    if (app->prefs.tool == TOOL_HAND) {
        c->stroke = STROKE_PANNING;
        c->erase_x = x, c->erase_y = y;  // Here, where the hand was: pixels.
    } else if (app->prefs.tool == TOOL_ERASER) {
        c->stroke = STROKE_ERASING;
        eraseTo(app, px, py);
    } else if (app->prefs.tool == TOOL_TEXT) {
        c->stroke = STROKE_TEXT;
        textBegin(app, px, py);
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
    c->stroke = STROKE_NONE;
}
