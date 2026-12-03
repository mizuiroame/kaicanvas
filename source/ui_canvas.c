// SPDX-License-Identifier: AGPL-3.0-or-later
// The canvas: the page, the strip at the top, the toolbar at a side, the cursor.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "font.h"
#include "gfx.h"
#include "lang.h"
#include "ui.h"
#include "ui_buttons.h"
#include "ui_common.h"
#include "brush.h"
#include "lasso.h"
#include "shape.h"
#include "symmetry.h"

#define DESK_COLOR GFX_RGB(0x2A, 0x2A, 0x30)
#define TOOL_H 50
#define SWATCH 30
#define STRIP_Y 22.0f  // Its middle.

static uint64_t nowNs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

static Color fromRgb(uint32_t rgb)
{
    return GFX_RGB(rgb >> 16 & 0xFF, rgb >> 8 & 0xFF, rgb & 0xFF);
}

// --- The page ---

static int minInt(int a, int b)
{
    return a < b ? a : b;
}

static int maxInt(int a, int b)
{
    return a > b ? a : b;
}

// The page's rectangle inside the canvas, layout pixels. False if it's out of it.
static bool pageRect(const App *app, int r[4])
{
    const Viewport *v = &app->canvas.view;
    r[0] = maxInt((int)ceilf(v->x), (int)v->area_x);
    r[1] = maxInt((int)ceilf(v->y), (int)v->area_y);
    r[2] = minInt((int)floorf(v->x + v->page_w * v->scale), (int)(v->area_x + v->area_w)) - r[0];
    r[3] = minInt((int)floorf(v->y + v->page_h * v->scale), (int)(v->area_y + v->area_h)) - r[1];
    return r[2] > 0 && r[3] > 0;
}

static void showPiece(void *context, const InkItem *piece)
{
    inkStrokeShow(*(const InkView *)context, piece->kind, piece->color, piece->points, piece->count);
}

static void drawStroke(App *app, InkView view)
{
    canvasCutPieces(app, showPiece, &view);
    static InkPoint points[INK_POINTS_MAX + STROKE_TAIL_MAX];
    const Canvas *c = &app->canvas;
    static InkPoint mirror[INK_POINTS_MAX + STROKE_TAIL_MAX];
    InkItem cells;
    if (canvasPixelStroke(app, &cells)) {
        inkItemShow(view, &cells);
        for (int k = 0; canvasMirror(app, k, cells.points, cells.count, mirror); k++) {
            InkItem copy = cells;
            copy.points = mirror;
            inkItemShow(view, &copy);
        }
    }
    if (c->stroke != STROKE_INK)
        return;
    int n = c->builder.count;
    if (c->straight) {
        float r = (float)c->builder.style.width / 2;
        points[0] = (InkPoint){(int)c->builder.first_x, (int)c->builder.first_y, (uint16_t)r};
        points[1] = (InkPoint){(int)c->builder.raw_x, (int)c->builder.raw_y, (uint16_t)r};
        n = 2;
    } else {
        memcpy(points, c->builder.points, (size_t)n * sizeof(InkPoint));
        n += strokeTail(&c->builder, points + n);
    }
    Tool tool = (Tool)app->prefs.tool;
    if (tool == TOOL_SHAPE)
        n = canvasShape(app, points);
    InkKind kind = tool == TOOL_SHAPE ? INK_PEN : canvasInkKind(app);
    if (tool == TOOL_PEN && app->prefs.brush == BRUSH_CALLIGRAPHY)
        brushNib(points, n);
    inkStrokeShow(view, kind, toolColor(tool, *canvasColor(app)), points, n);
    for (int k = 0; canvasMirror(app, k, points, n, mirror); k++)
        inkStrokeShow(view, kind, toolColor(tool, *canvasColor(app)), mirror, n);
}

// Symmetry's axes over the page, dashed in the accent color: the screen's only, never in a picture or a PDF.
static void drawAxes(App *app)
{
    const Canvas *c = &app->canvas;
    Symmetry mode = (Symmetry)app->prefs.symmetry;
    Tool tool = (Tool)app->prefs.tool;
    if (mode == SYMMETRY_OFF || !(tool == TOOL_PEN || tool == TOOL_MARKER || tool == TOOL_SHAPE))
        return;
    for (int axis = 0; axis < 2; axis++) {
        if (!(mode == SYMMETRY_BOTH || (axis == 0) == (mode == SYMMETRY_VERTICAL)))
            continue;
        float x0, y0, x1, y1;
        viewportToScreen(&c->view, axis ? 0 : (float)c->axis_x, axis ? (float)c->axis_y : 0, &x0, &y0);
        viewportToScreen(&c->view, axis ? (float)c->page.w : (float)c->axis_x, axis ? (float)c->axis_y : (float)c->page.h,
                         &x1, &y1);
        float length = axis ? x1 - x0 : y1 - y0;
        for (float d = 0; d < length; d += 24) {
            float e = d + 14 < length ? d + 14 : length;
            gfxLine(axis ? x0 + d : x0, axis ? y0 : y0 + d, axis ? x0 + e : x0, axis ? y0 : y0 + e, 2.0f, COLOR_ACCENT);
        }
    }
}

// The chosen text's frame, and a text being moved where it goes.
static void drawTextTool(App *app, InkView view)
{
    const Viewport *v = &app->canvas.view;
    float dx, dy;
    const InkItem *moving = textMoving(app, &dx, &dy), *chosen = textChosen(app);
    if (moving)
        inkItemShow((InkView){view.ox - dx, view.oy - dy, view.scale}, moving);
    if (app->prefs.tool != TOOL_TEXT || !(moving || chosen))
        return;
    const InkItem *item = moving ? moving : chosen;
    float off_x = moving ? dx : 0, off_y = moving ? dy : 0, pad = 4;
    float x0 = v->x + ((float)item->box.x0 + off_x) * v->scale - pad, y0 = v->y + ((float)item->box.y0 + off_y) * v->scale - pad;
    float x1 = v->x + ((float)item->box.x1 + off_x) * v->scale + pad, y1 = v->y + ((float)item->box.y1 + off_y) * v->scale + pad;
    const float corners[5][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
    for (int i = 0; i < 4; i++)
        gfxLine(corners[i][0], corners[i][1], corners[i + 1][0], corners[i + 1][1], 2.0f, COLOR_ACCENT);
}

static void drawFrame(float x0, float y0, float x1, float y1)
{
    const float corners[5][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
    for (int i = 0; i < 4; i++)
        gfxLine(corners[i][0], corners[i][1], corners[i + 1][0], corners[i + 1][1], 2.0f, COLOR_ACCENT);
}

// The lasso being drawn; what it chose, framed with the handle that scales it, and drawn where it's dragged.
static void drawLasso(App *app, InkView view)
{
    enum { LIVE_MAX = 400 };  // More chosen than this: only their frame moves while dragged.
    Canvas *c = &app->canvas;
    const Viewport *v = &c->view;
    for (int i = 0; i + 1 < c->lasso_count; i++)
        gfxLine(v->x + (float)c->lasso[i].x * v->scale, v->y + (float)c->lasso[i].y * v->scale,
                v->x + (float)c->lasso[i + 1].x * v->scale, v->y + (float)c->lasso[i + 1].y * v->scale, 2.0f,
                COLOR_ACCENT);
    if (app->prefs.tool != TOOL_LASSO || lassoChosen(app) == 0)
        return;
    float ox = 0, oy = 0, s = 1, dx = 0, dy = 0;
    if (lassoShown(app, &ox, &oy, &s, &dx, &dy) && c->chosen_count <= LIVE_MAX) {
        InkView moved = lassoView(view, ox, oy, s, dx, dy);
        for (int i = 0; i < c->chosen_count; i++) {
            InkItem shown = *pageFind(&c->page, c->chosen[i]);
            shown.hidden = false;
            inkItemShow(moved, &shown);
        }
    }
    InkBox b = lassoBox(app);
    float x0 = v->x + ((float)b.x0 + dx) * v->scale - 4, y0 = v->y + ((float)b.y0 + dy) * v->scale - 4;
    float x1 = v->x + ((float)b.x0 + (float)(b.x1 - b.x0) * s + dx) * v->scale + 4;
    float y1 = v->y + ((float)b.y0 + (float)(b.y1 - b.y0) * s + dy) * v->scale + 4;
    drawFrame(x0, y0, x1, y1);
    if (lassoCanScale(app)) {
        gfxFillRect((int)x1 - 9, (int)y1 - 9, 18, 18, COLOR_ACCENT);
        gfxFillRect((int)x1 - 5, (int)y1 - 5, 10, 10, COLOR_TEXT);
    }
}

static void drawPage(App *app)
{
    Canvas *c = &app->canvas;
    const Viewport *v = &c->view;
    int r[4];
    if (!pageRect(app, r))
        return;
    InkView view = {.scale = v->scale * GFX_SCALE};
    // While nothing moves, the page sits on whole pixels: its tiles are shown as they were made.
    bool settled = !c->zooming;
    float detail = gfxDetail(), px = GFX_SCALE * detail;
    view.ox = -roundf(v->x * px) / (view.scale * detail);
    view.oy = -roundf(v->y * px) / (view.scale * detail);
    const float area[4] = {r[0] * GFX_SCALE, r[1] * GFX_SCALE, (r[0] + r[2]) * GFX_SCALE, (r[1] + r[3]) * GFX_SCALE};
    gfxFillRect(r[0], r[1], r[2], r[3], fromRgb(PAPER_COLOR));
    gfxSetClip(r[0], r[1], r[2], r[3]);
    tilesShow(&c->tiles, &c->page, view, detail, area, settled, nowNs, TILE_BUDGET_NS);
    drawStroke(app, view);
    drawAxes(app);
    drawTextTool(app, view);
    drawLasso(app, view);
    gfxResetClip();
}

// Where the stick's cursor (or the mouse) would draw.
static void drawCursorAt(const App *app, float x, float y)
{
    float r = 8;
    if (app->prefs.tool != TOOL_HAND && app->prefs.tool != TOOL_LASSO)  // As big as what it draws.
        r = fmaxf((float)toolWidth((Tool)app->prefs.tool, *canvasWidth((App *)app)) / 2 * app->canvas.view.scale, 2);
    gfxArc(x, y, r + 1.5f, 3.0f, 0, 6.2832f, GFX_RGB(0xFF, 0xFF, 0xFF));
    gfxArc(x, y, r + 1.5f, 1.5f, 0, 6.2832f, GFX_RGB(0x10, 0x10, 0x14));
    if (r >= 6)
        return;
    for (int i = 0; i < 4; i++) {  // Too small to see: a cross around it.
        float dx = i < 2 ? (i ? 1.0f : -1.0f) : 0, dy = i < 2 ? 0 : (i == 2 ? 1.0f : -1.0f);
        gfxLine(x + dx * (r + 5), y + dy * (r + 5), x + dx * (r + 13), y + dy * (r + 13), 2.5f, GFX_RGB(0x10, 0x10, 0x14));
    }
}

static void drawCursor(const App *app)
{
    const Canvas *c = &app->canvas;
    if (c->cursor_shown && canvasReady(app) && app->panel == PANEL_NONE)
        drawCursorAt(app, c->cursor.x, c->cursor.y);
}

void uiDrawPointer(const App *app)
{
    const AppMouse *m = &app->mouse;
    if (!m->on || !m->shown)
        return;
    const HitRegion *r = uiHitFind((int)m->x, (int)m->y);
    if (r && r->kind == HIT_CANVAS && app->panel == PANEL_NONE) {
        drawCursorAt(app, m->x, m->y);
        return;
    }
    gfxTriangle(m->x - 2, m->y - 4, m->x - 2, m->y + 23, m->x + 17, m->y + 16, GFX_RGB(0x10, 0x10, 0x14));
    gfxTriangle(m->x, m->y, m->x, m->y + 19, m->x + 13, m->y + 14, GFX_RGB(0xFF, 0xFF, 0xFF));
}

// --- The strip ---

// A round button of the strip with a small drawing in it; its target.
static void stripButton(int cx, HitKind kind, int arg)
{
    gfxFillCircle(cx, (int)STRIP_Y, 15, COLOR_SURFACE_HI);
    uiHitAdd(cx - 19, 0, 38, UI_STRIP_H, kind, arg);
}

static void drawMinusPlus(float cx, float cy, float half, bool plus, Color color)
{
    gfxLine(cx - half, cy, cx + half, cy, 2.5f, color);
    if (plus)
        gfxLine(cx, cy - half, cx, cy + half, 2.5f, color);
}

static int drawSaveState(int right)
{
    SaverState state = saverState();
    const char *text = state == SAVER_ERROR ? T("Not saved") : state == SAVER_SAVING ? T("Saving...") : T("Saved");
    int w = fontTextWidth(FONT_REGULAR, 15, text);
    Color color = state == SAVER_ERROR ? COLOR_ERROR : state == SAVER_SAVING ? COLOR_TEXT : COLOR_DIM;
    fontDrawMiddle(FONT_REGULAR, 15, right - w, STRIP_Y, text, color);
    return right - w;
}

static int drawZoom(const App *app, int right)
{
    char percent[16];
    snprintf(percent, sizeof(percent), "%d%%", viewportPercent(&app->canvas.view));
    int x = right - 15;
    stripButton(x, HIT_ZOOM, 1);
    drawMinusPlus(x, STRIP_Y, 6, true, COLOR_TEXT);
    fontDrawCentered(FONT_BOLD, 15, x - 46.0f, STRIP_Y, percent, COLOR_TEXT);
    uiHitAdd(x - 73, 0, 54, UI_STRIP_H, HIT_ZOOM, 0);
    stripButton(x - 92, HIT_ZOOM, -1);
    drawMinusPlus(x - 92.0f, STRIP_Y, 6, false, COLOR_TEXT);
    return x - 92 - 15;
}

static int drawPages(const App *app, int right)
{
    const Canvas *c = &app->canvas;
    char text[32];
    bool last = c->page_index + 1 >= c->info.page_count;
    snprintf(text, sizeof(text), "%d / %d", c->page_index + 1, c->info.page_count);
    int x = right - 15;
    stripButton(x, HIT_PAGE, 1);
    if (last)  // After the last there's a new one.
        drawMinusPlus(x, STRIP_Y, 6, true, COLOR_TEXT);
    else
        gfxFillTriangleRight(x - 4, (int)STRIP_Y - 7, 10, 14, COLOR_TEXT);
    fontDrawCentered(FONT_BOLD, 15, x - 56.0f, STRIP_Y, text, COLOR_TEXT);
    stripButton(x - 112, HIT_PAGE, -1);
    gfxFillTriangleLeft(x - 112 - 6, (int)STRIP_Y - 7, 10, 14, c->page_index ? COLOR_TEXT : COLOR_FAINT);
    return x - 112 - 15;
}

static void drawStrip(App *app)
{
    const Canvas *c = &app->canvas;
    gfxFillRect(0, 0, GFX_WIDTH, UI_STRIP_H, COLOR_BG);
    for (int i = -1; i <= 1; i++)
        gfxLine(21.5f, STRIP_Y + i * 7, 38.5f, STRIP_Y + i * 7, 3.0f, COLOR_DIM);
    uiHitAdd(0, 0, 56, UI_STRIP_H, HIT_MENU_BUTTON, 0);
    int bw = fontTextWidth(FONT_BOLD, 16, T("Back")) + 40;
    gfxFillRoundRect(64, 6, bw, 32, 16, COLOR_SURFACE_HI);
    gfxFillTriangleLeft(76, 15, 10, 14, COLOR_TEXT);
    fontDrawMiddle(FONT_BOLD, 16, 92, STRIP_Y, T("Back"), COLOR_TEXT);
    uiHitAdd(58, 0, bw + 12, UI_STRIP_H, HIT_BACK, 0);
    int right = uiDrawStatus(&app->sys, app->prefs.clock_24h, GFX_WIDTH - 16, 11, COLOR_TEXT, COLOR_DIM) - 20;
    if (canvasReady(app))
        right = drawZoom(app, right) - 22;
    if (!c->opening && c->info.page_count > 0)
        right = drawPages(app, right) - 22;
    right = drawSaveState(right) - 22;
    int left = 64 + bw + 20;
    if (right > left)
        fontDrawClipped(FONT_BOLD, 18, left, 11, right - left, c->info.title, COLOR_TEXT);
}

// --- The toolbar ---

static void drawPenIcon(float cx, float cy, Color color)
{
    gfxLine(cx - 9, cy + 9, cx + 8, cy - 8, 5.0f, color);
    gfxTriangle(cx - 13, cy + 13, cx - 10.5f, cy + 6, cx - 6, cy + 10.5f, color);
}

static void drawMarkerIcon(float cx, float cy, Color color)
{
    gfxLine(cx - 5, cy + 5, cx + 8, cy - 8, 10.0f, color);
    gfxLine(cx - 12, cy + 13, cx + 12, cy + 13, 3.0f, color);
}

static void drawEraserIcon(float cx, float cy, Color color)
{
    gfxLine(cx - 5, cy + 5, cx + 5, cy - 5, 14.0f, color);
    gfxLine(cx - 1, cy + 13, cx + 13, cy + 13, 2.5f, color);
}

static void drawHandIcon(float cx, float cy, Color color)
{
    gfxLine(cx - 11, cy, cx + 11, cy, 2.5f, color);
    gfxLine(cx, cy - 11, cx, cy + 11, 2.5f, color);
    gfxTriangle(cx - 15, cy, cx - 9, cy - 5, cx - 9, cy + 5, color);
    gfxTriangle(cx + 15, cy, cx + 9, cy - 5, cx + 9, cy + 5, color);
    gfxTriangle(cx, cy - 15, cx - 5, cy - 9, cx + 5, cy - 9, color);
    gfxTriangle(cx, cy + 15, cx - 5, cy + 9, cx + 5, cy + 9, color);
}

static void drawTextIcon(float cx, float cy, Color color)
{
    gfxLine(cx - 10, cy - 11, cx + 10, cy - 11, 3.5f, color);
    gfxLine(cx, cy - 11, cx, cy + 12, 3.5f, color);
    gfxLine(cx - 5, cy + 12, cx + 5, cy + 12, 2.5f, color);
}

static void drawShapeIcon(float cx, float cy, Color color)
{
    const float r[4][4] = {{-13, -12, 5, -12}, {5, -12, 5, 4}, {5, 4, -13, 4}, {-13, 4, -13, -12}};
    for (int i = 0; i < 4; i++)
        gfxLine(cx + r[i][0], cy + r[i][1], cx + r[i][2], cy + r[i][3], 2.5f, color);
    gfxArc(cx + 5, cy + 5, 7.0f, 2.5f, 0, 6.2832f, color);
}

// A dashed loop with its tail.
static void drawLassoIcon(float cx, float cy, Color color)
{
    for (int i = 0; i < 12; i += 2)
        gfxArc(cx, cy - 3, 10.0f, 2.5f, (float)i * 0.5236f, (float)(i + 1) * 0.5236f, color);
    gfxLine(cx - 5, cy + 6, cx - 9, cy + 14, 2.5f, color);
}

static void drawCurvedArrow(float cx, float cy, bool left, Color color)
{
    float side = left ? -1.0f : 1.0f;
    gfxArc(cx - side, cy + 2, 7.5f, 3.0f, left ? 3.9f : 2.9f, left ? 6.6f : 5.6f, color);
    float tx = cx + side * 8, ty = cy - 2;
    gfxTriangle(tx - side * 7, ty + 1.5f, tx + side * 4, ty - 6, tx + side * 4, ty + 6, color);
}

static void drawTools(App *app, int x, int *y)
{
    static void (*const ICONS[TOOL_COUNT])(float, float, Color) = {drawPenIcon, drawMarkerIcon, drawEraserIcon,
                                                                  drawHandIcon, drawTextIcon, drawShapeIcon,
                                                                  drawLassoIcon};
    // Two columns, as the colors: the pen and the highlighter first.
    int half = UI_TOOLBAR_W / 2;
    for (int i = 0; i < TOOL_COUNT; i++) {
        int cx = x + (i % 2) * half, cy = *y + i / 2 * TOOL_H;
        bool on = app->prefs.tool == i;
        if (on)
            gfxFillRoundRect(cx + 3, cy + 1, half - 6, TOOL_H - 4, 10, COLOR_SURFACE_HI);
        ICONS[i](cx + half / 2.0f, cy + (TOOL_H - 2) / 2.0f, on ? COLOR_ACCENT : COLOR_DIM);
        uiHitAdd(cx, cy, half, TOOL_H, HIT_TOOL, i);
    }
    *y += (TOOL_COUNT + 1) / 2 * TOOL_H + 8;
}

static void drawColors(App *app, int x, int *y)
{
    Tool tool = (Tool)app->prefs.tool;
    if (tool != TOOL_PEN && tool != TOOL_MARKER && tool != TOOL_TEXT && tool != TOOL_SHAPE)
        return;
    for (int i = 0; i < TOOL_COLORS; i++) {
        int cx = x + UI_TOOLBAR_W / 2 + (i % 2 ? 17 : -17), cy = *y + SWATCH / 2 + i / 2 * (SWATCH + 4);
        if (i == *canvasColor(app))
            gfxFillCircle(cx, cy, 15, COLOR_ACCENT);
        gfxFillCircle(cx, cy, 12, COLOR_TEXT);
        gfxFillCircle(cx, cy, 11, fromRgb(toolColor(tool, i)));
        uiHitAdd(cx - 17, cy - 17, 34, 34, HIT_COLOR, i);
    }
    *y += 4 * (SWATCH + 4) + 8;
}

static void drawWidth(App *app, int x, int *y)
{
    Tool tool = (Tool)app->prefs.tool;
    if (tool == TOOL_HAND || tool == TOOL_LASSO)
        return;
    float cx = x + UI_TOOLBAR_W / 2.0f, cy = *y + 18.0f;
    float r = fminf(fmaxf((float)toolWidth(tool, *canvasWidth(app)) / 128.0f * 1.2f, 1.2f), 13);
    gfxFillCircle((int)cx, (int)cy, 15, COLOR_TEXT);
    gfxArc(cx, cy, r / 2, r, 0, 6.2832f, tool == TOOL_ERASER ? COLOR_FAINT : fromRgb(toolColor(tool, *canvasColor(app))));
    *y += 38;
    for (int i = 0; i < 2; i++) {
        int bx = x + UI_TOOLBAR_W / 2 + (i ? 17 : -17);
        gfxFillCircle(bx, *y + 15, 14, COLOR_SURFACE_HI);
        drawMinusPlus(bx, *y + 15.0f, 6, i == 1, COLOR_TEXT);
        uiHitAdd(bx - 17, *y - 2, 34, 36, HIT_WIDTH, i);
    }
    *y += 42;
}

static void drawUndo(App *app, int x, int *y)
{
    const Page *p = &app->canvas.page;
    bool can[2] = {pageCanUndo(p), pageCanRedo(p)};
    for (int i = 0; i < 2; i++) {
        int cx = x + UI_TOOLBAR_W / 2 + (i ? 17 : -17);
        gfxFillRoundRect(cx - 16, *y, 32, 38, 10, COLOR_SURFACE);
        drawCurvedArrow(cx, *y + 19.0f, i == 0, can[i] ? COLOR_TEXT : COLOR_FAINT);
        uiHitAdd(cx - 17, *y - 2, 34, 42, i ? HIT_REDO : HIT_UNDO, 0);
    }
    *y += 48;
}

// A small grid: the paper's guides; crossed out while they're hidden.
static void drawGuidesButton(App *app, int x, int *y)
{
    float cx = x + UI_TOOLBAR_W / 2.0f, cy = *y + 18.0f;
    bool hidden = app->prefs.guides_hidden;
    Color color = hidden ? COLOR_DIM : COLOR_TEXT;
    gfxFillRoundRect((int)cx - 22, *y, 44, 36, 10, COLOR_SURFACE);
    for (int i = -1; i <= 1; i++) {
        gfxLine(cx - 12, cy + (float)i * 7, cx + 12, cy + (float)i * 7, 1.5f, color);
        gfxLine(cx + (float)i * 7, cy - 12, cx + (float)i * 7, cy + 12, 1.5f, color);
    }
    if (hidden)
        gfxLine(cx - 14, cy + 14, cx + 14, cy - 14, 2.5f, COLOR_ACCENT);
    uiHitAdd(x, *y - 2, UI_TOOLBAR_W, 40, HIT_GUIDES, 0);
    *y += 44;
}

static void drawToolbar(App *app)
{
    int x = app->prefs.toolbar_right ? GFX_WIDTH - UI_TOOLBAR_W : 0, y = UI_STRIP_H + 4;
    gfxFillRect(x, UI_STRIP_H, UI_TOOLBAR_W, GFX_HEIGHT - UI_STRIP_H, COLOR_BG);
    drawTools(app, x, &y);
    drawUndo(app, x, &y);
    drawColors(app, x, &y);
    drawWidth(app, x, &y);
    drawGuidesButton(app, x, &y);
    for (int i = -1; i <= 1; i++)
        gfxFillCircle(x + UI_TOOLBAR_W / 2 + i * 10, y + 14, 3, COLOR_TEXT);
    uiHitAdd(x, y, UI_TOOLBAR_W, 32, HIT_TOOLS, 0);
}

void uiDrawCanvas(App *app, uint64_t now_ns)
{
    Canvas *c = &app->canvas;
    float a[4];
    canvasArea(app, a);
    gfxFillRect((int)a[0], (int)a[1], (int)(a[2] - a[0]), (int)(a[3] - a[1]), DESK_COLOR);
    if (canvasReady(app)) {
        drawPage(app);
        uiHitAdd((int)a[0], (int)a[1], (int)(a[2] - a[0]), (int)(a[3] - a[1]), HIT_CANVAS, 0);
    } else if (c->opening || c->loading) {
        uiDrawSpinner((a[0] + a[2]) / 2, (a[1] + a[3]) / 2, 26, now_ns, COLOR_ACCENT);
    }
    if (canvasReady(app) && app->prefs.hand_zone > 0) {
        static const float SHARE[PREFS_HAND_STEPS] = {0, 0.25f, 0.35f, 0.5f};
        int top = (int)(a[3] - (a[3] - a[1]) * SHARE[app->prefs.hand_zone]);
        gfxBlendRect((int)a[0], top, (int)(a[2] - a[0]), 2, COLOR_ACCENT, 120);
    }
    drawCursor(app);
    drawStrip(app);
    if (canvasReady(app))
        drawToolbar(app);
    else
        gfxFillRect(app->prefs.toolbar_right ? GFX_WIDTH - UI_TOOLBAR_W : 0, UI_STRIP_H, UI_TOOLBAR_W,
                    GFX_HEIGHT - UI_STRIP_H, COLOR_BG);
    if (app->prefs.canvas_help && app->panel == PANEL_NONE)
        uiDrawFooter(!canvasReady(app) ? T("[B] Back  [+] Menu")
                     : app->prefs.tool == TOOL_LASSO
                         ? T("[ZR] Choose, drag  [^v<>] Move it  [Y] Undo  [X] Redo  [L][R] Pages  [-] Tools  [B] Back  [+] Menu")
                     : app->prefs.tool == TOOL_TEXT
                         ? T("[ZR] Write  [Y] Undo  [X] Redo  [L][R] Pages  [^v] Size  [<>] Color  [-] Tools  [B] Back  [+] Menu")
                         : T("[ZR] Draw  [Y] Undo  [X] Redo  [L][R] Pages  [^v] Width  [<>] Color  [-] Tools  [B] Back  [+] Menu"));
}
