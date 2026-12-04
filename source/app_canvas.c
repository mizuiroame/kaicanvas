// SPDX-License-Identifier: AGPL-3.0-or-later
// The open notebook: its pages, the view over them, and the canvas' controls.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "buttons.h"
#include "gfx.h"
#include "keyboard_system.h"
#include "lang.h"
#include "measure.h"
#include "ui.h"

#define SETTLE_NS 150000000ull     // After the zoom last changed, tiles are made for it.
#define PAN_SPEED 900.0f           // Layout pixels per second.
#define ZOOM_SPEED 2.2f            // Times per second.
#define ZOOM_STEP 1.25f

void canvasInit(Canvas *c)
{
    memset(c, 0, sizeof(*c));
    pageInit(&c->page);
    tilesInit(&c->tiles);
    strokeInit(&c->builder);
    gestureReset(&c->gesture);
}

static void forgetNotebook(Canvas *c)
{
    pageFree(&c->page);
    notebookInfoFree(&c->info);
    tilesForget(&c->tiles);
    strokeCancel(&c->builder);
    gestureReset(&c->gesture);
    c->stroke = STROKE_NONE;
    c->erasing_count = 0;
    c->text_id = c->text_hit = 0;
    c->chosen_count = c->lasso_count = 0;
    c->lasso_mode = LASSO_NONE;
    c->opening = c->loading = false;
}

void canvasFree(Canvas *c)
{
    forgetNotebook(c);
    tilesFree(&c->tiles);
    strokeFree(&c->builder);
    free(c->erasing);
    c->erasing = NULL;
    c->erasing_capacity = 0;
    free(c->cut_path);
    c->cut_path = NULL;
    free(c->pixels);
    c->pixels = NULL;
    c->pixel_count = 0;
    c->cut_count = c->cut_capacity = 0;
    free(c->lasso);
    free(c->chosen);
    c->lasso = NULL, c->chosen = NULL;
    c->lasso_count = c->lasso_capacity = c->chosen_count = c->chosen_capacity = 0;
}

bool canvasReady(const App *app)
{
    const Canvas *c = &app->canvas;
    return app->view == VIEW_CANVAS && !c->opening && !c->loading && c->page.w > 0;
}

void canvasArea(const App *app, float area[4])
{
    area[0] = app->prefs.toolbar_right ? 0 : UI_TOOLBAR_W;
    area[1] = UI_STRIP_H;
    area[2] = (float)GFX_WIDTH - (app->prefs.toolbar_right ? UI_TOOLBAR_W : 0);
    area[3] = (float)GFX_HEIGHT - (app->prefs.canvas_help ? UI_FOOTER_H : 0);
}

static void placePage(App *app)
{
    Canvas *c = &app->canvas;
    float a[4];
    canvasArea(app, a);
    viewportSet(&c->view, a[0], a[1], a[2] - a[0], a[3] - a[1], (float)c->page.w, (float)c->page.h);
    tilesForget(&c->tiles);
}

// --- Opening, pages, leaving ---

void canvasOpen(App *app, const char *name)
{
    Canvas *c = &app->canvas;
    forgetNotebook(c);
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->opening = true;
    app->view = VIEW_CANVAS;
    app->panel = PANEL_NONE;
    kineticStop(&app->kinetic);
}

static void loadPage(App *app, int index)
{
    Canvas *c = &app->canvas;
    drawEnd(app);
    measureWrite();
    c->page_index = index;
    c->text_id = 0;
    c->chosen_count = 0;
    c->loading = true;
    pageFree(&c->page);
    tilesForget(&c->tiles);
    saverLoadPage(c->info.pages[index].id);
}

void canvasOpened(App *app, SaverResult *r)
{
    Canvas *c = &app->canvas;
    if (c->opens_left_behind > 0) {  // Of one left before it opened.
        c->opens_left_behind--;
        return;
    }
    if (!c->opening)
        return;
    c->opening = false;
    if (r->error != STORE_OK) {
        app->view = VIEW_LIBRARY;
        if (r->error == STORE_DAMAGED && r->has_backup)
            appAsk(app, CONFIRM_RESTORE, r->name,
                   T("This notebook is damaged. Restore its last backup? The damaged file is kept."));
        else
            appNoticeError(app, r->error);
        return;
    }
    snprintf(c->name, sizeof(c->name), "%s", r->name);
    notebookInfoFree(&c->info);
    c->info = r->info;
    r->info.pages = NULL;  // The canvas' now.
    r->info.page_count = 0;
    int index = 0;
    for (int i = 0; i < c->info.page_count; i++)
        if (c->info.pages[i].id == c->info.last_page)
            index = i;
    loadPage(app, index);
}

void canvasPage(App *app, SaverResult *r)
{
    Canvas *c = &app->canvas;
    if (!c->loading || c->page_index >= c->info.page_count || r->page.id != c->info.pages[c->page_index].id)
        return;  // One asked for before going to another.
    c->loading = false;
    if (r->error != STORE_OK) {
        appNoticeError(app, r->error);
        return;
    }
    pageFree(&c->page);
    c->page = r->page;
    c->page.guides_hidden = app->prefs.guides_hidden;
    symmetryReset(app);
    pageInit(&r->page);
    placePage(app);
    c->cursor = (StickCursor){c->view.area_x + c->view.area_w / 2, c->view.area_y + c->view.area_h / 2, 0, 0};
}

void canvasLeave(App *app)
{
    Canvas *c = &app->canvas;
    drawEnd(app);
    if (saverState() == SAVER_ERROR) {
        appNotice(app, NOTICE_ERROR, T("The last strokes aren't saved yet. Make room on the SD card: it's tried again."));
        return;
    }
    measureWrite();
    c->opens_left_behind += c->opening;
    saverClose();
    forgetNotebook(c);
    app->view = VIEW_LIBRARY;
    appLibraryScan(app);
}

void canvasGoTo(App *app, int index)
{
    Canvas *c = &app->canvas;
    if (c->opening || index < 0 || index >= c->info.page_count || (index == c->page_index && !c->loading))
        return;
    loadPage(app, index);
    saverSetLastPage(c->info.pages[index].id);
}

void canvasAddPage(App *app)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app))
        return;
    if (c->info.page_count >= STORE_PAGES_MAX) {
        appNotice(app, NOTICE_ERROR, T("This notebook has all the pages it can have."));
        return;
    }
    drawEnd(app);
    int at = c->page_index + 1;
    PageInfo info = {c->info.next_page++, c->page.w, c->page.h, c->page.paper};
    memmove(&c->info.pages[at + 1], &c->info.pages[at], (size_t)(c->info.page_count - at) * sizeof(info));
    c->info.pages[at] = info;
    c->info.page_count++;
    saverAddPage(info.id, at, info.w, info.h, info.paper, appNow());
    canvasGoTo(app, at);
}

void canvasNext(App *app)
{
    Canvas *c = &app->canvas;
    if (c->page_index + 1 < c->info.page_count)
        canvasGoTo(app, c->page_index + 1);
    else if (canvasReady(app) && pageShown(&c->page) > 0)
        canvasAddPage(app);
    else if (canvasReady(app))
        appNotice(app, NOTICE_INFO, T("This is the last page, and it's empty."));
}

void canvasDeletePage(App *app)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app) || c->info.page_count < 2)
        return;
    drawCancel(app);
    int at = c->page_index;
    saverDeletePage(c->info.pages[at].id, appNow());
    c->info.page_count--;
    memmove(&c->info.pages[at], &c->info.pages[at + 1], (size_t)(c->info.page_count - at) * sizeof(*c->info.pages));
    int next = at < c->info.page_count ? at : at - 1;
    loadPage(app, next);
    saverSetLastPage(c->info.pages[next].id);
}

void canvasClearPage(App *app)
{
    Canvas *c = &app->canvas;
    int n = 0;
    if (!canvasReady(app))
        return;
    drawCancel(app);
    int64_t *ids = malloc(((size_t)c->page.item_count + 1) * sizeof(*ids));
    for (int i = 0; ids && i < c->page.item_count; i++)
        if (pageShows(&c->page.items[i]))
            ids[n++] = c->page.items[i].id;
    if (n > 0 && pageErase(&c->page, ids, n, c->info.next_op)) {
        saverErase(c->page.id, ids, n, c->info.next_op++, appNow());
        tilesForget(&c->tiles);
    }
    free(ids);
}

void canvasSetPaper(App *app, Paper paper)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app))
        return;
    c->page.paper = c->info.pages[c->page_index].paper = paper;
    saverSetPaper(c->page.id, paper, appNow());
    tilesForget(&c->tiles);
}

void canvasRename(App *app)
{
    Canvas *c = &app->canvas;
    char title[STORE_TITLE_MAX];
    if (c->opening || systemKeyboardInput(T("The notebook's title"), c->info.title, title, sizeof(title),
                                          STORE_TITLE_MAX / 4) != SYSTEM_KEYBOARD_OK || !title[0])
        return;
    snprintf(c->info.title, sizeof(c->info.title), "%s", title);
    saverSetTitle(title, appNow());
}

void canvasExport(App *app, bool every_page)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app) || c->page_index < 0 || c->page_index >= c->info.page_count)
        return;
    saverExport(every_page ? 0 : c->info.pages[c->page_index].id);
    appNotice(app, NOTICE_INFO, every_page ? T("Making the pictures...") : T("Making the picture..."));
}

void canvasExportPdf(App *app, bool every_page)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app) || c->page_index < 0 || c->page_index >= c->info.page_count)
        return;
    saverExportPdf(every_page ? 0 : c->info.pages[c->page_index].id);
    appNotice(app, NOTICE_INFO, T("Making the PDF..."));
}

// --- Undo ---

void canvasUndo(App *app)
{
    Canvas *c = &app->canvas;
    InkBox box;
    if (!canvasReady(app))
        return;
    drawEnd(app);
    if (!pageCanUndo(&c->page)) {
        appNotice(app, NOTICE_INFO, T("There's nothing to undo on this page."));
        return;
    }
    saverUndo(c->page.id, c->page.ops[c->page.op_position - 1].id, appNow());
    pageUndo(&c->page, &box);
    tilesStale(&c->tiles, box);
}

void canvasRedo(App *app)
{
    Canvas *c = &app->canvas;
    InkBox box;
    if (!canvasReady(app))
        return;
    drawEnd(app);
    if (!pageCanRedo(&c->page)) {
        appNotice(app, NOTICE_INFO, T("There's nothing to redo on this page."));
        return;
    }
    saverRedo(c->page.id, c->page.ops[c->page.op_position].id, appNow());
    pageRedo(&c->page, &box);
    tilesStale(&c->tiles, box);
}

// --- Tools ---

int *canvasColor(App *app)
{
    return app->prefs.tool == TOOL_MARKER ? &app->prefs.marker_color
           : app->prefs.tool == TOOL_TEXT ? &app->prefs.text_color
                                          : &app->prefs.pen_color;  // Shapes are the pen's.
}

int *canvasWidth(App *app)
{
    return app->prefs.tool == TOOL_MARKER   ? &app->prefs.marker_width
           : app->prefs.tool == TOOL_ERASER ? &app->prefs.eraser_width
           : app->prefs.tool == TOOL_TEXT   ? &app->prefs.text_size
                                            : &app->prefs.pen_width;
}

void canvasSetTool(App *app, Tool tool)
{
    drawEnd(app);
    if (tool != TOOL_TEXT)
        app->canvas.text_id = 0;
    if (tool != TOOL_LASSO)
        lassoClear(app);
    app->prefs.tool = (int)tool;
}

void canvasStepColor(App *app, int by)
{
    drawEnd(app);
    int *color = canvasColor(app);
    *color = (*color + by + TOOL_COLORS) % TOOL_COLORS;
    textRestyle(app);
}

void canvasToggleGuides(App *app)
{
    app->prefs.guides_hidden = !app->prefs.guides_hidden;
    app->canvas.page.guides_hidden = app->prefs.guides_hidden;
    tilesForget(&app->canvas.tiles);
    appSaveSettings(app);
}

void canvasSetCustom(App *app, int value)
{
    drawEnd(app);
    bool marker = app->prefs.tool == TOOL_MARKER;
    int index = *canvasColor(app);
    (marker ? app->prefs.marker_custom : app->prefs.pen_custom)[index] = value;
    toolSetCustom(marker, index, value);
    textRestyle(app);
}

void canvasStepWidth(App *app, int by)
{
    drawEnd(app);
    int *width = canvasWidth(app), w = *width + by;
    *width = w < 0 ? 0 : w >= TOOL_WIDTHS ? TOOL_WIDTHS - 1 : w;
    textRestyle(app);
}

void canvasZoom(App *app, float factor, float x, float y)
{
    Canvas *c = &app->canvas;
    if (!canvasReady(app))
        return;
    if (factor == 0)
        viewportFit(&c->view);
    else
        viewportZoom(&c->view, factor, x, y);
    c->zoom_ns = app->now_ns;
    c->zooming = true;
}

// --- Buttons and sticks ---

// ZL held: the page's layers and pages, one press each (its own help line says so).
static bool shiftedButtons(App *app, uint64_t pressed)
{
    if (pressed & HidNpadButton_Up)
        canvasLayerStep(app, 1);
    else if (pressed & HidNpadButton_Down)
        canvasLayerStep(app, -1);
    else if (pressed & HidNpadButton_Left)
        canvasLayerToggle(app);
    else if (pressed & HidNpadButton_Right)
        canvasLayerNew(app);
    else if (pressed & HidNpadButton_R)
        canvasAddPage(app);
    else if (pressed & HidNpadButton_Minus)
        appEditLayers(app);
    else
        return false;
    return true;
}

static void pressedButtons(App *app, uint64_t pressed, uint64_t held)
{
    if ((held & HidNpadButton_ZL) && canvasReady(app) && shiftedButtons(app, pressed))
        return;
    static const uint64_t DPAD = HidNpadButton_Up | HidNpadButton_Down | HidNpadButton_Left | HidNpadButton_Right;
    Canvas *c = &app->canvas;
    if (pressed & HidNpadButton_B)
        canvasLeave(app);
    else if (pressed & HidNpadButton_Minus)
        appOpenPanel(app, PANEL_TOOLS);
    else if (pressed & HidNpadButton_Y)
        canvasUndo(app);
    else if (pressed & HidNpadButton_X)
        canvasRedo(app);
    else if (pressed & HidNpadButton_L)
        canvasGoTo(app, c->page_index - 1);
    else if (pressed & HidNpadButton_R)
        canvasNext(app);
    else if (app->prefs.tool == TOOL_LASSO && (pressed & DPAD))  // Moves what's chosen.
        lassoNudge(app, (pressed & HidNpadButton_Right ? 1 : 0) - (pressed & HidNpadButton_Left ? 1 : 0),
                   (pressed & HidNpadButton_Down ? 1 : 0) - (pressed & HidNpadButton_Up ? 1 : 0));
    else if (pressed & (HidNpadButton_Up | HidNpadButton_Down))
        canvasStepWidth(app, pressed & HidNpadButton_Up ? 1 : -1);
    else if (pressed & (HidNpadButton_Left | HidNpadButton_Right))
        canvasStepColor(app, pressed & HidNpadButton_Right ? 1 : -1);
    else if (pressed & HidNpadButton_StickR)
        canvasZoom(app, 0, 0, 0);
}

static void moveView(App *app, const PadInput *pad)
{
    Canvas *c = &app->canvas;
    float x, y;
    stickAxes(pad->rx, pad->ry, &x, &y);
    if (x == 0 && y == 0)
        return;
    if (pad->held & HidNpadButton_ZL)
        canvasZoom(app, powf(ZOOM_SPEED, -y * pad->seconds), c->cursor.x, c->cursor.y);
    else
        viewportPan(&c->view, -x * PAN_SPEED * pad->seconds, -y * PAN_SPEED * pad->seconds);
}

static void moveCursor(App *app, const PadInput *pad)
{
    static const float SPEEDS[PREFS_SPEED_STEPS] = {250, 400, 600, 850, 1200};
    Canvas *c = &app->canvas;
    float area[4];
    canvasArea(app, area);
    bool drawing = c->stroke != STROKE_NONE;
    if (stickCursorMove(&c->cursor, pad->lx, pad->ly, pad->seconds, SPEEDS[app->prefs.cursor_speed], drawing, area)) {
        c->cursor_shown = true;
        app->mouse.shown = false;
    }
    if (drawing)
        drawMove(app, c->cursor.x, c->cursor.y);
}

void canvasPad(App *app, const PadInput *pad)
{
    static const uint64_t DRAW = HidNpadButton_A | HidNpadButton_ZR;
    Canvas *c = &app->canvas;
    if (c->stroke != STROKE_NONE && c->by != DRAW_BY_PAD)
        return;  // A finger or the mouse is drawing.
    pressedButtons(app, pad->pressed, pad->held);
    if (!canvasReady(app) || app->panel != PANEL_NONE)
        return;
    moveView(app, pad);
    moveCursor(app, pad);
    if (pad->pressed & DRAW) {
        c->cursor_shown = true;
        app->mouse.shown = false;
        drawBegin(app, c->cursor.x, c->cursor.y, DRAW_BY_PAD);
    }
    c->straight = c->stroke == STROKE_INK && (pad->held & HidNpadButton_StickL);
    if (c->stroke != STROKE_NONE && !(pad->held & DRAW))
        drawEnd(app);
}

// --- Touch ---

void canvasGesture(App *app, const GestureSample *sample)
{
    static const float HAND_SHARE[PREFS_HAND_STEPS] = {0, 0.25f, 0.35f, 0.5f};
    Canvas *c = &app->canvas;
    float area[4];
    canvasArea(app, area);
    GestureOptions options = {.finger_pans = app->prefs.finger_pans};
    if (app->prefs.hand_zone > 0)
        options.hand_top = area[3] - (area[3] - area[1]) * HAND_SHARE[app->prefs.hand_zone];
    c->cursor_shown = app->mouse.shown = false;
    GestureEvent e = gestureFeed(&c->gesture, &options, sample);
    switch (e.kind) {
    case GESTURE_BEGIN:
        drawBegin(app, e.x, e.y, DRAW_BY_FINGER);
        break;
    case GESTURE_MOVE:
        if (c->by == DRAW_BY_FINGER)
            drawMove(app, e.x, e.y);
        break;
    case GESTURE_END:
        if (c->by == DRAW_BY_FINGER)
            drawEnd(app);
        break;
    case GESTURE_CANCEL:
        if (c->by == DRAW_BY_FINGER)
            drawCancel(app);
        break;
    case GESTURE_PAN:
        if (!canvasReady(app))
            break;
        viewportPan(&c->view, e.dx, e.dy);
        if (e.zoom != 1)
            canvasZoom(app, e.zoom, e.x, e.y);
        break;
    default:
        break;
    }
}

static void canvasLayerTap(App *app, int what)
{
    if (!canvasReady(app))
        return;
    switch (what) {
    case LAYER_HIT_UP:
    case LAYER_HIT_DOWN:
        canvasLayerStep(app, what == LAYER_HIT_UP ? 1 : -1);
        break;
    case LAYER_HIT_SHOWN:
        canvasLayerToggle(app);
        break;
    case LAYER_HIT_NEW:
        canvasLayerNew(app);
        break;
    default:
        appEditLayers(app);
        break;
    }
}

void canvasTap(App *app, const HitRegion *r)
{
    Canvas *c = &app->canvas;
    float cx = c->view.area_x + c->view.area_w / 2, cy = c->view.area_y + c->view.area_h / 2;
    switch (r->kind) {
    case HIT_BACK:
        canvasLeave(app);
        break;
    case HIT_TOOL:
        canvasSetTool(app, (Tool)r->arg);
        break;
    case HIT_COLOR:
        if (*canvasColor(app) == r->arg && app->prefs.tool != TOOL_ERASER && app->prefs.tool != TOOL_HAND) {
            appEditColor(app);  // The chosen one again: change it.
            break;
        }
        drawEnd(app);
        *canvasColor(app) = r->arg;
        textRestyle(app);
        break;
    case HIT_WIDTH:
        canvasStepWidth(app, r->arg ? 1 : -1);
        break;
    case HIT_TOOLS:
        appOpenPanel(app, PANEL_TOOLS);
        break;
    case HIT_GUIDES:
        canvasToggleGuides(app);
        break;
    case HIT_UNDO:
        canvasUndo(app);
        break;
    case HIT_REDO:
        canvasRedo(app);
        break;
    case HIT_PAGE:
        if (r->arg < 0)
            canvasGoTo(app, c->page_index - 1);
        else
            canvasNext(app);
        break;
    case HIT_ZOOM:
        canvasZoom(app, r->arg == 0 ? 0 : r->arg > 0 ? ZOOM_STEP : 1 / ZOOM_STEP, cx, cy);
        break;
    case HIT_PAGE_NEW:
        canvasAddPage(app);
        break;
    case HIT_EXPORT:
        appOpenExport(app);
        break;
    case HIT_LAYER:
        canvasLayerTap(app, r->arg);
        break;
    default:
        break;
    }
}

void canvasUpdate(App *app)
{
    Canvas *c = &app->canvas;
    if (c->gesture.state == GESTURE_TWO)
        c->zoom_ns = app->now_ns;
    else if (c->zooming && app->now_ns - c->zoom_ns >= SETTLE_NS)
        c->zooming = false;
    // The toolbar's side or the help line changed: the page is placed again.
    float a[4];
    canvasArea(app, a);
    if (canvasReady(app) && (c->view.area_x != a[0] || c->view.area_h != a[3] - a[1]))
        placePage(app);
}
