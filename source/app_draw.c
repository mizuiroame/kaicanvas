// SPDX-License-Identifier: AGPL-3.0-or-later
// Strokes: the pen's and the highlighter's, the eraser's, the hand's. Points
// come in layout pixels, from a finger, the stick's cursor or the mouse.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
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
    if (strokeAdd(&c->builder, x, y) || c->straight)
        return;
    // The stroke is as long as one can be: it goes on as another.
    strokeEnd(&c->builder);
    keepInk(app);
    if (!beginInk(app, x, y))
        c->stroke = STROKE_NONE;
}

static void endInk(App *app)
{
    Canvas *c = &app->canvas;
    if (c->straight)
        strokeMakeStraight(&c->builder);
    strokeEnd(&c->builder);
    keepInk(app);
    strokeCancel(&c->builder);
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

void drawBegin(App *app, float x, float y, bool by_pad)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app))
        return;
    if (c->stroke != STROKE_NONE)
        drawEnd(app);
    c->by_pad = by_pad;
    float px, py;
    viewportToPage(&c->view, x, y, &px, &py);
    c->erase_x = px, c->erase_y = py;
    if (app->prefs.tool == TOOL_HAND) {
        c->stroke = STROKE_PANNING;
        c->erase_x = x, c->erase_y = y;  // Here, where the hand was: pixels.
    } else if (app->prefs.tool == TOOL_ERASER) {
        c->stroke = STROKE_ERASING;
        eraseTo(app, px, py);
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
}

void drawCancel(App *app)
{
    Canvas *c = &app->canvas;
    if (c->stroke == STROKE_INK)
        strokeCancel(&c->builder);
    else if (c->stroke == STROKE_ERASING)
        cancelErasing(c);
    c->stroke = STROKE_NONE;
}
