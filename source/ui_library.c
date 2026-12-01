// SPDX-License-Identifier: AGPL-3.0-or-later
// The library: the header with its tabs, and the notebooks' covers (a
// picture of their first page), "New" first.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "font.h"
#include "gfx.h"
#include "lang.h"
#include "ui.h"
#include "ui_buttons.h"
#include "ui_common.h"

#define TAB_GAP 28
#define HINT_GAP 14
#define TAB_TEXT_MIDDLE 28.5f
#define CELL_GAP 22
#define CELL_W ((GFX_WIDTH - 2 * MARGIN - (LIBRARY_COLUMNS - 1) * CELL_GAP) / LIBRARY_COLUMNS)
#define COVER_H 128
#define DOTS_W 40

static const char *const TAB_NAMES[TAB_COUNT] = {N_("Notebooks"), N_("Recents"), N_("Trash")};

static void drawTabs(const App *app)
{
    int widths[TAB_COUNT], total = TAB_GAP * (TAB_COUNT - 1);
    for (int i = 0; i < TAB_COUNT; i++) {
        widths[i] = fontTextWidth((int)app->tab == i ? FONT_BOLD : FONT_REGULAR, 20, T(TAB_NAMES[i]));
        total += widths[i];
    }
    int x = (GFX_WIDTH - total) / 2;
    uiDrawButton(x - HINT_GAP - uiButtonWidth("ZL"), TAB_TEXT_MIDDLE, "ZL", COLOR_SURFACE_HI, COLOR_DIM);
    for (int i = 0; i < TAB_COUNT; i++) {
        bool active = (int)app->tab == i;
        fontDraw(active ? FONT_BOLD : FONT_REGULAR, 20, x, 18, T(TAB_NAMES[i]), active ? COLOR_TEXT : COLOR_DIM);
        uiHitAdd(x - TAB_GAP / 2, 4, widths[i] + TAB_GAP, HEADER_H - 8, HIT_TAB, i);
        if (active)
            gfxFillRoundRect(x, 48, widths[i], 3, 1, COLOR_ACCENT);
        x += widths[i] + TAB_GAP;
    }
    uiDrawButton(x - TAB_GAP + HINT_GAP, TAB_TEXT_MIDDLE, "ZR", COLOR_SURFACE_HI, COLOR_DIM);
}

// The cover's pixels, made the first time from its thumbnail.
static const uint32_t *coverOf(Notebook *b)
{
    const Thumb *t = &b->entry.thumb;
    if (b->cover || !t->pixels)
        return b->cover;
    b->cover = malloc((size_t)t->w * t->h * sizeof(*b->cover));
    for (int i = 0; b->cover && i < t->w * t->h; i++) {
        unsigned p = t->pixels[i], r = p >> 11 & 31, g = p >> 5 & 63, bl = p & 31;
        b->cover[i] = GFX_RGB(r << 3 | r >> 2, g << 2 | g >> 4, bl << 3 | bl >> 2);
    }
    return b->cover;
}

static void drawCover(Notebook *b, int x, int y)
{
    const Thumb *t = &b->entry.thumb;
    const uint32_t *pixels = coverOf(b);
    gfxFillRoundRect(x, y, CELL_W, COVER_H, 10, COLOR_SURFACE);
    if (pixels) {
        float scale = (float)(CELL_W - 12) / (float)t->w, high = (float)(COVER_H - 12) / (float)t->h;
        scale = scale < high ? scale : high;
        float w = t->w * scale, h = t->h * scale;
        gfxDrawImageScaledFb((x + (CELL_W - w) / 2) * GFX_SCALE, (y + (COVER_H - h) / 2) * GFX_SCALE, w * GFX_SCALE,
                             h * GFX_SCALE, t->w, t->h, pixels);
    } else if (b->entry.error != STORE_OK) {
        fontDrawCentered(FONT_BOLD, 34, x + CELL_W / 2.0f, y + COVER_H / 2.0f, "!", COLOR_ERROR);
    } else {  // Never closed since it was made: a blank page.
        gfxFillRoundRect(x + 24, y + 10, CELL_W - 48, COVER_H - 20, 4, GFX_RGB(0xF4, 0xF4, 0xF6));
    }
}

static const char *problem(StoreError error)
{
    return error == STORE_NEWER     ? T("From a newer KaiCanvas")
           : error == STORE_DAMAGED ? T("Damaged")
           : error == STORE_FOREIGN ? T("Not a notebook")
                                    : T("Can't be opened");
}

static void detailOf(const LibraryEntry *e, char *out, size_t size)
{
    if (e->error != STORE_OK) {
        snprintf(out, size, "%s", problem(e->error));
        return;
    }
    char date[32] = "";
    time_t when = (time_t)e->modified;
    struct tm local;
    if (e->modified > 0 && localtime_r(&when, &local))
        snprintf(date, sizeof(date), "  \xC2\xB7  %04d-%02d-%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    char pages[64];
    snprintf(pages, sizeof(pages), e->page_count == 1 ? T("%d page") : T("%d pages"), e->page_count);
    snprintf(out, size, "%s%s", pages, date);
}

static void drawBook(Notebook *b, int cell, int x, int y, bool on)
{
    drawCover(b, x, y);
    char detail[128];
    detailOf(&b->entry, detail, sizeof(detail));
    const char *title = b->entry.title[0] ? b->entry.title : b->entry.name;
    fontDrawClipped(on ? FONT_BOLD : FONT_REGULAR, 18, x + 4, y + COVER_H + 8, CELL_W - DOTS_W - 4, title, COLOR_TEXT);
    fontDrawClipped(FONT_REGULAR, 14, x + 4, y + COVER_H + 34, CELL_W - DOTS_W - 4, detail,
                    b->entry.error == STORE_OK ? COLOR_DIM : COLOR_ERROR);
    uiHitAdd(x, y, CELL_W, UI_CELL_H - 20, HIT_BOOK, cell);
    for (int i = -1; i <= 1; i++)
        gfxFillCircle(x + CELL_W - DOTS_W / 2, y + COVER_H + 28 + i * 8, 2, on ? COLOR_TEXT : COLOR_DIM);
    uiHitAdd(x + CELL_W - DOTS_W, y + COVER_H + 4, DOTS_W, UI_CELL_H - 24 - COVER_H, HIT_BOOK_OPTIONS, cell);
}

static void drawNew(int x, int y, bool on)
{
    gfxFillRoundRect(x, y, CELL_W, COVER_H, 10, COLOR_SURFACE);
    float cx = x + CELL_W / 2.0f, cy = y + COVER_H / 2.0f;
    gfxLine(cx - 18, cy, cx + 18, cy, 4.0f, COLOR_ACCENT);
    gfxLine(cx, cy - 18, cx, cy + 18, 4.0f, COLOR_ACCENT);
    fontDrawClipped(on ? FONT_BOLD : FONT_REGULAR, 18, x + 4, y + COVER_H + 8, CELL_W - 8, T("New notebook"), COLOR_TEXT);
    uiHitAdd(x, y, CELL_W, UI_CELL_H - 20, HIT_BOOK, 0);
}

static void drawCells(App *app)
{
    int cells = appLibraryCells(app);
    gfxSetClip(0, UI_LIST_TOP - 8, GFX_WIDTH, UI_LIST_H + 8);
    uiHitClip(UI_LIST_TOP - 8, UI_LIST_TOP + UI_LIST_H);
    uiHitAdd(0, UI_LIST_TOP - 8, GFX_WIDTH, UI_LIST_H + 8, HIT_LIST, 0);
    for (int i = 0; i < cells; i++) {
        int x = MARGIN + i % LIBRARY_COLUMNS * (CELL_W + CELL_GAP);
        int y = UI_LIST_TOP + i / LIBRARY_COLUMNS * UI_CELL_H - app->scroll;
        if (y + UI_CELL_H < UI_LIST_TOP - 8 || y > UI_LIST_TOP + UI_LIST_H)
            continue;
        bool on = i == app->cursor;
        if (on) {  // A frame in the accent.
            gfxFillRoundRect(x - 8, y - 8, CELL_W + 16, UI_CELL_H - 4, 14, COLOR_ACCENT);
            gfxFillRoundRect(x - 5, y - 5, CELL_W + 10, UI_CELL_H - 10, 12, COLOR_SURFACE_HI);
        }
        Notebook *b = appLibraryAt(app, i);
        if (b)
            drawBook(b, i, x, y, on);
        else
            drawNew(x, y, on);
    }
    uiHitClip(0, GFX_HEIGHT);
    gfxResetClip();
    int total = appLibraryRowsHeight(app);
    if (total > UI_LIST_H) {
        int bar = UI_LIST_H * UI_LIST_H / total;
        gfxFillRoundRect(GFX_WIDTH - 10, UI_LIST_TOP + (UI_LIST_H - bar) * app->scroll / (total - UI_LIST_H), 4, bar, 2,
                         COLOR_FAINT);
    }
}

// What there is, and the Sort button.
static void drawListHead(const App *app)
{
    char count[64];
    snprintf(count, sizeof(count), app->shown_count == 1 ? T("%d notebook") : T("%d notebooks"), app->shown_count);
    fontDraw(FONT_REGULAR, 16, MARGIN, 74, app->listing ? T("Looking...") : count, COLOR_DIM);
    if (app->tab == TAB_RECENTS)
        return;
    const char *label = app->prefs.sort_by_name ? T("By name") : T("Newest first");
    int w = fontTextWidth(FONT_BOLD, 15, label) + uiButtonWidth("-") + 34, x = GFX_WIDTH - MARGIN - w;
    gfxFillRoundRect(x, 68, w, 30, 15, COLOR_SURFACE_HI);
    uiDrawButton(x + 10, 83, "-", COLOR_SURFACE, COLOR_TEXT);
    fontDrawMiddle(FONT_BOLD, 15, x + 18 + uiButtonWidth("-"), 83, label, COLOR_TEXT);
    uiHitAdd(x - 6, 64, w + 12, 38, HIT_SORT, 0);
}

void uiDrawLibrary(App *app)
{
    uiDrawHeader("KaiCanvas");
    uiDrawStatus(&app->sys, app->prefs.clock_24h, GFX_WIDTH - MARGIN, 18, COLOR_TEXT, COLOR_DIM);
    drawTabs(app);
    drawListHead(app);
    drawCells(app);
    if (appLibraryCells(app) == 0 && !app->listing)
        fontDrawCentered(FONT_REGULAR, 20, GFX_WIDTH / 2.0f, 340,
                         app->tab == TAB_TRASH ? T("The trash is empty.") : T("No notebooks yet."), COLOR_DIM);
    uiDrawFooter(app->tab == TAB_TRASH     ? T("[A] Options  [-] Sort  [ZL][ZR] Tabs  [B] Notebooks  [+] Menu")
                 : app->tab == TAB_RECENTS ? T("[A] Open  [X] Options  [Y] New  [ZL][ZR] Tabs  [B] Notebooks  [+] Menu")
                                           : T("[A] Open  [X] Options  [Y] New  [-] Sort  [ZL][ZR] Tabs  [+] Menu"));
}
