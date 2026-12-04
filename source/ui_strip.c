// SPDX-License-Identifier: AGPL-3.0-or-later
// The canvas' strip at the top: the menu and Back at the left, the title; at the
// right Export, the layer drawn on (with the one above, the one below, shown or
// hidden, a new one), whether it's saved, the pages with a new one, the zoom, the clock.
// What's used most is one tap away here; the + menu has it all too.
#include <stdio.h>

#include "font.h"
#include "gfx.h"
#include "lang.h"
#include "ui.h"
#include "ui_common.h"

#define STRIP_Y 22.0f  // Its middle.
#define GAP 18
#define BUTTON 38      // A round button's target.
#define CHIP_W 150

void uiMinusPlus(float cx, float cy, float half, bool plus, Color color)
{
    gfxLine(cx - half, cy, cx + half, cy, 2.5f, color);
    if (plus)
        gfxLine(cx, cy - half, cx, cy + half, 2.5f, color);
}

// A round button of the strip, its middle at cx; its target.
static void stripButton(int cx, HitKind kind, int arg)
{
    gfxFillCircle(cx, (int)STRIP_Y, 15, COLOR_SURFACE_HI);
    uiHitAdd(cx - BUTTON / 2, 0, BUTTON, UI_STRIP_H, kind, arg);
}

static void drawRect(float x0, float y0, float x1, float y1, float t, Color color)
{
    gfxLine(x0, y0, x1, y0, t, color);
    gfxLine(x1, y0, x1, y1, t, color);
    gfxLine(x1, y1, x0, y1, t, color);
    gfxLine(x0, y1, x0, y0, t, color);
}

// Two sheets, one on the other.
static void drawLayersIcon(float cx, float cy, Color color)
{
    drawRect(cx - 8, cy - 2, cx + 4, cy + 8, 2.0f, color);
    gfxLine(cx - 4, cy - 6, cx + 8, cy - 6, 2.0f, color);
    gfxLine(cx + 8, cy - 6, cx + 8, cy + 4, 2.0f, color);
}

static void drawEye(float cx, float cy, bool shown, Color color)
{
    gfxArc(cx, cy + 9, 13.0f, 2.2f, 3.84f, 5.58f, color);
    gfxArc(cx, cy - 9, 13.0f, 2.2f, 0.70f, 2.44f, color);
    gfxFillCircle((int)cx, (int)cy, 3, color);
    if (!shown)
        gfxLine(cx - 10, cy + 9, cx + 10, cy - 9, 2.5f, COLOR_ACCENT);
}

// A small + at the bottom right of an icon.
static void drawBadgePlus(float cx, float cy)
{
    gfxFillCircle((int)cx + 7, (int)cy + 6, 6, COLOR_ACCENT);
    uiMinusPlus(cx + 7, cy + 6, 3.5f, true, COLOR_BG);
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
    uiMinusPlus(x, STRIP_Y, 6, true, COLOR_TEXT);
    fontDrawCentered(FONT_BOLD, 15, x - 46.0f, STRIP_Y, percent, COLOR_TEXT);
    uiHitAdd(x - 73, 0, 54, UI_STRIP_H, HIT_ZOOM, 0);
    stripButton(x - 92, HIT_ZOOM, -1);
    uiMinusPlus(x - 92.0f, STRIP_Y, 6, false, COLOR_TEXT);
    return x - 92 - 15;
}

// The page before, "2 / 5", the next (after the last, a new one), and a new page after this one.
static int drawPages(const App *app, int right)
{
    const Canvas *c = &app->canvas;
    char text[32];
    snprintf(text, sizeof(text), "%d / %d", c->page_index + 1, c->info.page_count);
    int x = right - 15;
    stripButton(x, HIT_PAGE_NEW, 0);
    drawRect(x - 7, STRIP_Y - 9, x + 5, STRIP_Y + 8, 2.0f, COLOR_TEXT);
    drawBadgePlus(x, STRIP_Y);
    x -= 44;
    stripButton(x, HIT_PAGE, 1);
    gfxFillTriangleRight(x - 4, (int)STRIP_Y - 7, 10, 14, COLOR_TEXT);
    fontDrawCentered(FONT_BOLD, 15, x - 52.0f, STRIP_Y, text, COLOR_TEXT);
    stripButton(x - 104, HIT_PAGE, -1);
    gfxFillTriangleLeft(x - 104 - 6, (int)STRIP_Y - 7, 10, 14, c->page_index ? COLOR_TEXT : COLOR_FAINT);
    return x - 104 - 15;
}

// The layer drawn on: its chip (a tap: the Layers panel), the one above and below, shown or hidden, a new one.
static int drawLayers(const App *app, int right)
{
    const Page *p = &app->canvas.page;
    int at = pageActiveIndex(p), x = right - 15;
    const Layer *l = &p->layers.at[at];
    stripButton(x, HIT_LAYER, LAYER_HIT_NEW);
    drawLayersIcon(x - 2, STRIP_Y, COLOR_TEXT);
    drawBadgePlus(x, STRIP_Y);
    x -= 42;
    stripButton(x, HIT_LAYER, LAYER_HIT_SHOWN);
    drawEye(x, STRIP_Y, !l->hidden, l->hidden ? COLOR_DIM : COLOR_TEXT);
    x -= 42;
    stripButton(x, HIT_LAYER, LAYER_HIT_DOWN);
    gfxTriangle(x - 7, STRIP_Y - 4, x + 7, STRIP_Y - 4, x, STRIP_Y + 5, at > 0 ? COLOR_TEXT : COLOR_FAINT);
    x -= 40;
    stripButton(x, HIT_LAYER, LAYER_HIT_UP);
    gfxTriangle(x - 7, STRIP_Y + 4, x + 7, STRIP_Y + 4, x, STRIP_Y - 5,
                at + 1 < p->layers.count ? COLOR_TEXT : COLOR_FAINT);
    int chip = x - 19 - 4 - CHIP_W;
    gfxFillRoundRect(chip, 6, CHIP_W, 32, 16, COLOR_SURFACE_HI);
    drawLayersIcon(chip + 20, STRIP_Y, COLOR_ACCENT);
    char name[LAYER_NAME_MAX], count[16];
    layerTitle(l, name, sizeof(name));
    snprintf(count, sizeof(count), "%d/%d", at + 1, p->layers.count);
    int cw = fontTextWidth(FONT_REGULAR, 14, count);
    fontDrawMiddle(FONT_REGULAR, 14, chip + CHIP_W - 12 - cw, STRIP_Y, count, COLOR_DIM);
    gfxSetClip(chip + 34, 0, CHIP_W - 34 - 18 - cw, UI_STRIP_H);
    fontDrawMiddle(FONT_BOLD, 15, chip + 34, STRIP_Y, name, l->hidden ? COLOR_DIM : COLOR_TEXT);
    gfxResetClip();
    uiHitAdd(chip - 2, 0, CHIP_W + 4, UI_STRIP_H, HIT_LAYER, LAYER_HIT_PANEL);
    return chip;
}

// Export: pictures and PDFs, in the accent's color so it's seen.
static int drawExport(int right)
{
    const char *label = T("Export");
    int w = fontTextWidth(FONT_BOLD, 16, label) + 48, x = right - w;
    gfxFillRoundRect(x, 6, w, 32, 16, COLOR_ACCENT);
    float ix = x + 20.0f;
    gfxLine(ix, STRIP_Y - 9, ix, STRIP_Y + 2, 2.5f, COLOR_BG);
    gfxTriangle(ix - 5, STRIP_Y - 1, ix + 5, STRIP_Y - 1, ix, STRIP_Y + 5, COLOR_BG);
    gfxLine(ix - 7, STRIP_Y + 3, ix - 7, STRIP_Y + 8, 2.0f, COLOR_BG);
    gfxLine(ix - 7, STRIP_Y + 8, ix + 7, STRIP_Y + 8, 2.0f, COLOR_BG);
    gfxLine(ix + 7, STRIP_Y + 8, ix + 7, STRIP_Y + 3, 2.0f, COLOR_BG);
    fontDrawMiddle(FONT_BOLD, 16, x + 36, STRIP_Y, label, COLOR_BG);
    uiHitAdd(x - 4, 0, w + 8, UI_STRIP_H, HIT_EXPORT, 0);
    return x;
}

void uiDrawStrip(App *app)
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
    int right = uiDrawStatus(&app->sys, app->prefs.clock_24h, GFX_WIDTH - 16, 11, COLOR_TEXT, COLOR_DIM) - GAP;
    if (canvasReady(app))
        right = drawZoom(app, right) - GAP;
    if (!c->opening && c->info.page_count > 0)
        right = drawPages(app, right) - GAP;
    right = drawSaveState(right) - GAP;
    if (canvasReady(app)) {
        right = drawLayers(app, right) - GAP;
        right = drawExport(right) - GAP;
    }
    int left = 64 + bw + 20;
    if (right > left)
        fontDrawClipped(FONT_BOLD, 18, left, 11, right - left, c->info.title, COLOR_TEXT);
}
