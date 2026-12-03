// SPDX-License-Identifier: AGPL-3.0-or-later
// The lasso. Drawn around strokes, cells and texts of the active layer it
// chooses them; dragged from inside what's chosen it moves them, from the
// corner handle it scales them; a tap away lets them go. A move or a scale
// is one replacing operation, which undo takes back whole. On a pixel paper
// cells move by whole cells, stay on the grid and aren't scaled.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "lang.h"
#include "lasso.h"
#include "pixel.h"

#define HANDLE_PX 28.0f     // How near the corner a finger counts as on the handle, layout pixels.
#define SCALE_MIN 0.1f
#define SCALE_MAX 10.0f
#define LASSO_STEP_PX 3.0f  // Points of the lasso closer than this aren't kept, layout pixels.
#define NUDGE_PX 10.0f      // A d-pad step, layout pixels.

static bool pushPoint(Canvas *c, float x, float y)
{
    if (c->lasso_count == c->lasso_capacity) {
        int capacity = c->lasso_capacity ? c->lasso_capacity * 2 : 256;
        if (capacity > INK_POINTS_MAX)
            return false;
        InkPoint *more = realloc(c->lasso, (size_t)capacity * sizeof(*more));
        if (!more)
            return false;
        c->lasso = more, c->lasso_capacity = capacity;
    }
    c->lasso[c->lasso_count++] = (InkPoint){(int32_t)lroundf(x), (int32_t)lroundf(y), 0};
    return true;
}

static bool pushChosen(Canvas *c, int64_t id)
{
    if (c->chosen_count == c->chosen_capacity) {
        int capacity = c->chosen_capacity ? c->chosen_capacity * 2 : 64;
        int64_t *more = realloc(c->chosen, (size_t)capacity * sizeof(*more));
        if (!more)
            return false;
        c->chosen = more, c->chosen_capacity = capacity;
    }
    c->chosen[c->chosen_count++] = id;
    return true;
}

// What's chosen shown on its tiles, or hidden there (while it's drawn where it's dragged).
static void showChosen(App *app, bool shown)
{
    Canvas *c = &app->canvas;
    for (int i = 0; i < c->chosen_count; i++) {
        InkItem *item = pageFind(&c->page, c->chosen[i]);
        if (item && item->hidden == shown) {
            item->hidden = !shown;
            tilesStale(&c->tiles, item->box);
        }
    }
}

void lassoClear(App *app)
{
    Canvas *c = &app->canvas;
    showChosen(app, true);
    c->chosen_count = c->lasso_count = 0;
    c->lasso_mode = LASSO_NONE;
}

int lassoChosen(App *app)
{
    Canvas *c = &app->canvas;
    int n = 0;
    for (int i = 0; i < c->chosen_count; i++) {
        const InkItem *item = pageFind(&c->page, c->chosen[i]);
        if (item && (pageShows(item) || item->hidden) && item->deleted_op == 0 && item->layer == c->page.active_layer)
            c->chosen[n++] = c->chosen[i];
    }
    c->chosen_count = n;  // Undone, erased or on another layer now: let go.
    return n;
}

InkBox lassoBox(App *app)
{
    Canvas *c = &app->canvas;
    InkBox box = inkBoxEmpty();
    lassoChosen(app);
    for (int i = 0; i < c->chosen_count; i++)
        box = inkBoxJoin(box, pageFind(&c->page, c->chosen[i])->box);
    return box;
}

bool lassoCanScale(App *app)
{
    Canvas *c = &app->canvas;
    lassoChosen(app);
    for (int i = 0; i < c->chosen_count; i++)
        if (pageFind(&c->page, c->chosen[i])->kind == INK_PIXELS)
            return false;
    return c->chosen_count > 0;
}

// The cells' box among what's chosen (empty if none).
static InkBox cellsBox(App *app)
{
    Canvas *c = &app->canvas;
    InkBox box = inkBoxEmpty();
    for (int i = 0; i < c->chosen_count; i++) {
        const InkItem *item = pageFind(&c->page, c->chosen[i]);
        if (item->kind == INK_PIXELS)
            box = inkBoxJoin(box, item->box);
    }
    return box;
}

// The move kept on whole cells and inside the grid, on a pixel paper with cells chosen.
static void snapMove(App *app, float *dx, float *dy)
{
    const Page *p = &app->canvas.page;
    int side = pixelSide(p);
    InkBox cells = cellsBox(app);
    if (side && cells.x1 >= cells.x0)
        lassoSnap(cells, side, pixelColumns(p) * side, pixelRows(p) * side, dx, dy);
}

static bool onLayer(const Canvas *c, const InkItem *item)
{
    return pageShows(item) && item->layer == c->page.active_layer;
}

static void choose(App *app)
{
    Canvas *c = &app->canvas;
    c->chosen_count = 0;
    for (int i = 0; i < c->page.item_count; i++) {
        const InkItem *item = &c->page.items[i];
        if (onLayer(c, item) && lassoHolds(c->lasso, c->lasso_count, item) && !pushChosen(c, item->id))
            break;
    }
}

void lassoChooseAll(App *app)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app))
        return;
    lassoClear(app);
    for (int i = 0; i < c->page.item_count; i++)
        if (onLayer(c, &c->page.items[i]) && !pushChosen(c, c->page.items[i].id))
            break;
    if (c->chosen_count == 0)
        appNotice(app, NOTICE_INFO, T("There's nothing on this layer to choose."));
}

void lassoBegin(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    float near = HANDLE_PX / fmaxf(c->view.scale, 1e-6f);
    InkBox box = lassoBox(app);
    c->lasso_x = x, c->lasso_y = y, c->lasso_dx = c->lasso_dy = 0, c->lasso_scale = 1;
    c->lasso_count = 0;
    if (c->chosen_count && lassoCanScale(app) && fabsf(x - (float)box.x1) < near && fabsf(y - (float)box.y1) < near) {
        c->lasso_mode = LASSO_SCALING;
    } else if (c->chosen_count && x >= (float)box.x0 - near && x <= (float)box.x1 + near && y >= (float)box.y0 - near &&
               y <= (float)box.y1 + near) {
        c->lasso_mode = LASSO_MOVING;
    } else {
        showChosen(app, true);
        c->chosen_count = 0;
        c->lasso_mode = LASSO_DRAWING;
        pushPoint(c, x, y);
    }
}

void lassoMove(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    if (c->lasso_mode == LASSO_DRAWING) {
        const InkPoint *last = c->lasso_count ? &c->lasso[c->lasso_count - 1] : NULL;
        if (!last || hypotf(x - (float)last->x, y - (float)last->y) * c->view.scale >= LASSO_STEP_PX)
            pushPoint(c, x, y);
        return;
    }
    if (c->lasso_mode == LASSO_NONE)
        return;
    InkBox box = lassoBox(app);
    showChosen(app, false);  // Shown where they go instead (lassoShown), until they're let go.
    if (c->lasso_mode == LASSO_MOVING) {
        c->lasso_dx = x - c->lasso_x, c->lasso_dy = y - c->lasso_y;
        snapMove(app, &c->lasso_dx, &c->lasso_dy);
    } else {
        float w = fmaxf((float)(box.x1 - box.x0), 1), h = fmaxf((float)(box.y1 - box.y0), 1);
        float s = fmaxf((x - (float)box.x0) / w, (y - (float)box.y0) / h);
        c->lasso_scale = fminf(fmaxf(s, SCALE_MIN), SCALE_MAX);
    }
}

// What's chosen, replaced by its moved or scaled copies (which are chosen then).
static void applyChange(App *app)
{
    Canvas *c = &app->canvas;
    InkBox box = lassoBox(app);
    int n = c->chosen_count, made = 0;
    InkItem *copies = calloc((size_t)(n ? n : 1), sizeof(*copies));
    for (int i = 0; copies && i < n; i++)
        made += inkItemTransformed(&copies[made], pageFind(&c->page, c->chosen[i]), (float)box.x0, (float)box.y0,
                                   c->lasso_scale, c->lasso_dx, c->lasso_dy);
    showChosen(app, true);
    if (!copies || made < n) {
        for (int i = 0; i < made; i++)
            inkItemFree(&copies[i]);
        free(copies);
        appNotice(app, NOTICE_ERROR, T("There isn't enough memory: the page is read again."));
        return;
    }
    if (!canvasReplace(app, c->chosen, n, copies, made)) {
        free(copies);
        appNotice(app, NOTICE_ERROR, T("This page is full: go on in another."));
        return;
    }
    free(copies);
    const PageOp *op = &c->page.ops[c->page.op_count - 1];
    c->chosen_count = 0;
    for (int i = 0; i < op->added_count; i++)
        pushChosen(c, op->added[i]);  // Never more than there were: there's room.
}

void lassoEnd(App *app)
{
    Canvas *c = &app->canvas;
    LassoMode mode = c->lasso_mode;
    c->lasso_mode = LASSO_NONE;
    if (mode == LASSO_DRAWING) {
        if (c->lasso_count >= 3)
            choose(app);
        c->lasso_count = 0;
    } else if (mode != LASSO_NONE) {
        bool changed = c->lasso_dx != 0 || c->lasso_dy != 0 || c->lasso_scale != 1;
        if (changed && lassoChosen(app))
            applyChange(app);
        else
            showChosen(app, true);
    }
    c->lasso_dx = c->lasso_dy = 0, c->lasso_scale = 1;
}

void lassoCancel(App *app)
{
    Canvas *c = &app->canvas;
    showChosen(app, true);
    c->lasso_mode = LASSO_NONE;
    c->lasso_count = 0;
    c->lasso_dx = c->lasso_dy = 0, c->lasso_scale = 1;
}

void lassoDelete(App *app)
{
    Canvas *c = &app->canvas;
    if (lassoChosen(app) == 0)
        return;
    showChosen(app, true);
    canvasEraseItems(app, c->chosen, c->chosen_count);
    c->chosen_count = 0;
}

void lassoNudge(App *app, int x, int y)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app) || c->stroke != STROKE_NONE || lassoChosen(app) == 0 || (x == 0 && y == 0))
        return;
    int side = pixelSide(&c->page);
    float step = side && cellsBox(app).x1 >= cellsBox(app).x0 ? (float)side : NUDGE_PX / fmaxf(c->view.scale, 1e-6f);
    c->lasso_dx = (float)x * step, c->lasso_dy = (float)y * step, c->lasso_scale = 1;
    snapMove(app, &c->lasso_dx, &c->lasso_dy);
    if (c->lasso_dx != 0 || c->lasso_dy != 0)
        applyChange(app);
    c->lasso_dx = c->lasso_dy = 0;
}

bool lassoShown(App *app, float *ox, float *oy, float *scale, float *dx, float *dy)
{
    Canvas *c = &app->canvas;
    if (c->lasso_mode != LASSO_MOVING && c->lasso_mode != LASSO_SCALING)
        return false;
    InkBox box = lassoBox(app);
    *ox = (float)box.x0, *oy = (float)box.y0, *scale = c->lasso_scale, *dx = c->lasso_dx, *dy = c->lasso_dy;
    return true;
}
